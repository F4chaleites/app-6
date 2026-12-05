#include "audio.h"
#include <stddef.h>
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"

#define AUDIO_I2C_SDA       8
#define AUDIO_I2C_SCL       7
#define AUDIO_I2S_MCLK      35
#define AUDIO_I2S_BCLK      18
#define AUDIO_I2S_WS        17
#define AUDIO_I2S_DOUT      12
#define AUDIO_I2S_DIN       34
#define AUDIO_MUESTRAS_HZ   16000

static const char *TAG = "audio";
static esp_codec_dev_handle_t s_codec_in = NULL;

esp_err_t audio_iniciar(void)
{
    i2c_master_bus_handle_t i2c_bus = NULL;
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = AUDIO_I2C_SDA,
        .scl_io_num = AUDIO_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &i2c_bus), TAG, "error I2C");

    i2s_chan_handle_t rx_chan = NULL;
    const i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, NULL, &rx_chan), TAG, "error canal I2S");

    const i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_MUESTRAS_HZ),
        ..slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
    .mclk = GPIO_NUM_35,
    .bclk = GPIO_NUM_18,
    .ws   = GPIO_NUM_17,
    .dout = GPIO_NUM_12,
    .din  = GPIO_NUM_34,
    .invert_flags = {
        .mclk_inv = false,
        .bclk_inv = false,
        .ws_inv   = false,
    },
}
        
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(rx_chan, &std_cfg), TAG, "error modo I2S");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(rx_chan), TAG, "error habilitar I2S");

    audio_codec_i2s_cfg_t i2s_cfg = {
    .port = I2S_NUM_0,
    .rx_handle = rx_chan,
};
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);

    audio_codec_i2c_cfg_t i2c_cfg = {
    .port = I2C_NUM_0,
    .addr = ES8311_CODEC_DEFAULT_ADDR,
    .bus_handle = i2c_bus,
};
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();

    es8311_codec_cfg_t es8311_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_ADC,
        .pa_pin = -1,
        .use_mclk = true,
        .hw_gain = {
            .pa_voltage = 5.0f,
            .codec_dac_voltage = 3.3f,
        },
    };
    const audio_codec_if_t *codec_if = es8311_codec_new(&es8311_cfg);

    esp_codec_dev_cfg_t dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN,
        .codec_if = codec_if,
        .data_if = data_if,
    };
    s_codec_in = esp_codec_dev_new(&dev_cfg);
    ESP_RETURN_ON_FALSE(s_codec_in != NULL, ESP_FAIL, TAG, "error creando codec");

    esp_codec_dev_sample_info_t fs = {
        .bits_per_sample = 16,
        .channel = 2,
        .sample_rate = AUDIO_MUESTRAS_HZ,
    };
    ESP_RETURN_ON_FALSE(esp_codec_dev_open(s_codec_in, &fs) == ESP_CODEC_DEV_OK,
                        ESP_FAIL, TAG, "error abriendo codec");
    ESP_RETURN_ON_FALSE(esp_codec_dev_set_in_gain(s_codec_in, 24.0f) == ESP_CODEC_DEV_OK,
                        ESP_FAIL, TAG, "error ganancia mic");
    return ESP_OK;
}

static uint32_t isqrt64(uint64_t n)
{
    if (n == 0) {
        return 0;
    }
    uint64_t x = n;
    uint64_t y = (x + 1) >> 1;
    while (y < x) {
        x = y;
        y = (x + n / x) >> 1;
    }
    return (uint32_t)x;
}

int32_t audio_medir_rms(void)
{
    if (s_codec_in == NULL) {
        return -1;
    }

    int16_t bloque[256];
    const size_t total_muestras = 1024; /* 64 ms a 16 kHz */
    uint64_t suma_cuadrados = 0;

    for (size_t leidas = 0; leidas < total_muestras; leidas += 256) {
        if (esp_codec_dev_read(s_codec_in, bloque, sizeof(bloque)) != ESP_CODEC_DEV_OK) {
            return -1;
        }
        for (size_t i = 0; i < 256; i++) {
            const int32_t v = bloque[i];
            suma_cuadrados += (uint64_t)(v * v);
        }
    }
    return (int32_t)isqrt64(suma_cuadrados / total_muestras);
}
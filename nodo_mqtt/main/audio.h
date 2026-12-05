#pragma once

#include <stdint.h>
#include "esp_err.h"

esp_err_t audio_iniciar(void);
int32_t   audio_medir_rms(void);

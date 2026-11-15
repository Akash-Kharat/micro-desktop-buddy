#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_SFX_STARTUP = 0,
    MICRO_SFX_CHIRP,
    MICRO_SFX_HAPPY,
    MICRO_SFX_SAD,
    MICRO_SFX_CURIOUS,
    MICRO_SFX_SURPRISED,
    MICRO_SFX_SLEEPY,
    MICRO_SFX_DIZZY,
    MICRO_SFX_ALARM,
    MICRO_SFX_BOOP,
} micro_sfx_t;

esp_err_t micro_audio_init(void);
void micro_audio_set_enabled(bool enabled);
bool micro_audio_is_enabled(void);
esp_err_t micro_audio_play_tone(uint32_t freq_hz, uint32_t duration_ms);
esp_err_t micro_audio_play_sfx(micro_sfx_t sfx);
esp_err_t micro_audio_stop(void);

#ifdef __cplusplus
}
#endif

#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_SFX_CHIRP = 0,
    MICRO_SFX_HAPPY,
    MICRO_SFX_SLEEPY,
    MICRO_SFX_DIZZY,
    MICRO_SFX_BOOP,
} micro_sfx_t;

/**
 * @brief Initialize passive buzzer LEDC PWM driver (idle-low safe).
 */
esp_err_t micro_audio_init(void);

/**
 * @brief Play a single tone at freq_hz for duration_ms (blocking).
 */
esp_err_t micro_audio_play_tone(uint32_t freq_hz, uint32_t duration_ms);

/**
 * @brief Play a built-in buddy sound effect.
 */
esp_err_t micro_audio_play_sfx(micro_sfx_t sfx);

/**
 * @brief Silence the buzzer and force GPIO low.
 */
esp_err_t micro_audio_stop(void);

#ifdef __cplusplus
}
#endif

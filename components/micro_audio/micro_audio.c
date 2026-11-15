#include "micro_audio.h"
#include "micro_board.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "micro_audio";

#define BUZZER_LEDC_TIMER   LEDC_TIMER_1
#define BUZZER_LEDC_MODE    LEDC_LOW_SPEED_MODE
#define BUZZER_LEDC_CHANNEL LEDC_CHANNEL_1
#define BUZZER_LEDC_RES     LEDC_TIMER_10_BIT

static bool s_initialized = false;

esp_err_t micro_audio_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    ledc_timer_config_t timer_cfg = {
        .speed_mode = BUZZER_LEDC_MODE,
        .duty_resolution = BUZZER_LEDC_RES,
        .timer_num = BUZZER_LEDC_TIMER,
        .freq_hz = 2000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

    ledc_channel_config_t ch_cfg = {
        .gpio_num = MICRO_PIN_BUZZER,
        .speed_mode = BUZZER_LEDC_MODE,
        .channel = BUZZER_LEDC_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = BUZZER_LEDC_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ch_cfg));
    ESP_ERROR_CHECK(micro_audio_stop());

    s_initialized = true;
    ESP_LOGI(TAG, "Passive buzzer initialized on GPIO%d", MICRO_PIN_BUZZER);
    return ESP_OK;
}

esp_err_t micro_audio_stop(void)
{
    return ledc_stop(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL, 0);
}

esp_err_t micro_audio_play_tone(uint32_t freq_hz, uint32_t duration_ms)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (freq_hz == 0) {
        micro_audio_stop();
        vTaskDelay(pdMS_TO_TICKS(duration_ms));
        return ESP_OK;
    }

    ESP_ERROR_CHECK(ledc_set_freq(BUZZER_LEDC_MODE, BUZZER_LEDC_TIMER, freq_hz));
    ESP_ERROR_CHECK(ledc_set_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL, 512)); /* 50% duty */
    ESP_ERROR_CHECK(ledc_update_duty(BUZZER_LEDC_MODE, BUZZER_LEDC_CHANNEL));
    vTaskDelay(pdMS_TO_TICKS(duration_ms));
    return micro_audio_stop();
}

esp_err_t micro_audio_play_sfx(micro_sfx_t sfx)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    switch (sfx) {
    case MICRO_SFX_CHIRP:
        micro_audio_play_tone(1200, 45);
        micro_audio_play_tone(1600, 55);
        break;
    case MICRO_SFX_HAPPY:
        micro_audio_play_tone(880, 60);
        micro_audio_play_tone(1175, 60);
        micro_audio_play_tone(1568, 90);
        break;
    case MICRO_SFX_SLEEPY:
        micro_audio_play_tone(523, 120);
        micro_audio_play_tone(392, 180);
        break;
    case MICRO_SFX_DIZZY:
        micro_audio_play_tone(700, 50);
        micro_audio_play_tone(500, 50);
        micro_audio_play_tone(700, 50);
        micro_audio_play_tone(450, 80);
        break;
    case MICRO_SFX_BOOP:
    default:
        micro_audio_play_tone(1046, 50);
        break;
    }
    return ESP_OK;
}

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "micro_net.h"
#include "micro_personality.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_SCREEN_BUDDY = 0,
    MICRO_SCREEN_CLOCK,
    MICRO_SCREEN_NET,
    MICRO_SCREEN_SETTINGS,
    MICRO_SCREEN_COUNT
} micro_screen_t;

/* One-shot things the user just did to the pet; the UI picks a (random) reaction. */
typedef enum {
    MICRO_PET_REACT_NONE = 0,
    MICRO_PET_REACT_POKE,       /* single tap */
    MICRO_PET_REACT_TICKLE,     /* 3+ fast taps */
    MICRO_PET_REACT_FEED,       /* double-tap */
    MICRO_PET_REACT_HUG,        /* long press */
} micro_pet_react_t;

typedef struct {
    const micro_personality_state_t *personality;
    const micro_net_info_t *net_info;
    micro_screen_t screen;
    bool swipe_right;
    struct tm now;
    bool rtc_valid;
    uint8_t battery_percent;
    bool low_battery;
    const char *banner_text;
    bool alarm_ringing;
    micro_pet_react_t pet_react;
} micro_ui_model_t;

esp_err_t micro_ui_init(void);
esp_err_t micro_ui_render(const micro_ui_model_t *model);

#ifdef __cplusplus
}
#endif

#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t micro_display_init(void);
esp_err_t micro_display_set_backlight(uint8_t percent);
esp_err_t micro_display_set_rotation(uint8_t rot); /* 0=0, 1=90, 2=180, 3=270 */
uint8_t micro_display_get_rotation(void);
int micro_display_get_width(void);
int micro_display_get_height(void);
lv_display_t *micro_display_get_lv_disp(void);

#ifdef __cplusplus
}
#endif

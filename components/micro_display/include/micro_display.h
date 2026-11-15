#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize ST7789V2 LCD panel, PWM backlight, and RGB565 framebuffer.
 */
esp_err_t micro_display_init(void);

/**
 * @brief Set backlight brightness (0..100%).
 */
esp_err_t micro_display_set_backlight(uint8_t percent);

/**
 * @brief Get pointer to the 240x280 RGB565 (big-endian for ST7789) framebuffer.
 */
uint16_t *micro_display_get_fb(void);

/**
 * @brief Clear framebuffer to a solid RGB565 color (native byte order).
 */
void micro_display_clear(uint16_t rgb565);

/**
 * @brief Flush the entire framebuffer to the ST7789V2 panel.
 */
esp_err_t micro_display_flush(void);

/**
 * @brief Convert 8-bit R, G, B to byte-swapped RGB565 for direct ST7789 SPI DMA.
 */
static inline uint16_t micro_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t c = ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
    return (uint16_t)((c >> 8) | (c << 8));
}

#ifdef __cplusplus
}
#endif

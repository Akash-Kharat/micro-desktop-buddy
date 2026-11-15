#pragma once

#include "driver/spi_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the display SPI master bus.
 */
esp_err_t micro_spi_init(void);

#ifdef __cplusplus
}
#endif

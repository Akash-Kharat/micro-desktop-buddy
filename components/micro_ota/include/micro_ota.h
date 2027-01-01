#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MICRO_OTA_IDLE = 0,
    MICRO_OTA_CHECKING,
    MICRO_OTA_DOWNLOADING,
    MICRO_OTA_READY,        /* new app written and selected: restart to run it */
    MICRO_OTA_UP_TO_DATE,
    MICRO_OTA_FAILED,
} micro_ota_state_t;

typedef struct {
    micro_ota_state_t state;
    uint8_t percent;              /* download progress, 0..100 */
    char running_version[32];
    char new_version[32];
    bool pending_verify;          /* this boot is a fresh update not yet marked healthy */
} micro_ota_status_t;

/** Log the running version and slot. Call once at start-up. */
esp_err_t micro_ota_init(void);

/**
 * Mark the running app as good, so the bootloader keeps it. Until this is called, a fresh update
 * that crashes or resets is rolled back to the previous app on the next boot.
 */
void micro_ota_mark_healthy(void);

/** Start a check (and download, if newer) in the background. Needs Wi-Fi. */
esp_err_t micro_ota_check_now(void);

void micro_ota_get_status(micro_ota_status_t *out);

#ifdef __cplusplus
}
#endif

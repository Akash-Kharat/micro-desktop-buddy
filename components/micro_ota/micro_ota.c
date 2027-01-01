#include "micro_ota.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "sdkconfig.h"

static const char *TAG = "micro_ota";

#define MANIFEST_MAX 1024
#define URL_MAX      512

static micro_ota_status_t s_status;
static SemaphoreHandle_t s_lock;
static volatile bool s_busy;

/* A release that keeps failing its trial run is rolled back each time; without a limit the device
 * would download it again forever. Count installs per version and give up after a few. More than
 * one, because unplugging during the trial also counts as a failure. */
#define MAX_TRIES 3
static const char *NVS_NS = "micro_ota";

static uint8_t tries_get(const char *ver)
{
    nvs_handle_t h;
    char saved[32] = "";
    uint8_t n = 0;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t len = sizeof(saved);
        if (nvs_get_str(h, "ver", saved, &len) != ESP_OK || strcmp(saved, ver) != 0 ||
            nvs_get_u8(h, "tries", &n) != ESP_OK) {
            n = 0;
        }
        nvs_close(h);
    }
    return n;
}

static void tries_set(const char *ver, uint8_t n)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        (void)nvs_set_str(h, "ver", ver);
        (void)nvs_set_u8(h, "tries", n);
        (void)nvs_commit(h);
        nvs_close(h);
    }
}

static void set_state(micro_ota_state_t st, uint8_t pct)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status.state = st;
    s_status.percent = pct;
    xSemaphoreGive(s_lock);
}

/* "1.2.3" -> 1002003; anything after the numbers ("-beta", "-dirty") is ignored. */
static uint32_t version_num(const char *v)
{
    uint32_t parts[3] = {0, 0, 0};
    for (int i = 0; i < 3 && v != NULL && *v != '\0'; i++) {
        char *end;
        parts[i] = (uint32_t)strtoul(v, &end, 10);
        if (end == v || *end != '.') {
            break;
        }
        v = end + 1;
    }
    return parts[0] * 1000000U + parts[1] * 1000U + parts[2];
}

/* Find "key": "value" or "key": 123 in a small flat JSON object. */
static bool json_get(const char *json, const char *key, char *out, size_t out_len)
{
    char pat[40];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (p == NULL) {
        return false;
    }
    p = strchr(p + strlen(pat), ':');
    if (p == NULL) {
        return false;
    }
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }
    bool quoted = (*p == '"');
    if (quoted) {
        p++;
    }
    size_t n = 0;
    while (*p != '\0' && n + 1 < out_len) {
        if (quoted ? (*p == '"') : (*p == ',' || *p == '}' || *p == ' ' || *p == '\r' || *p == '\n')) {
            break;
        }
        out[n++] = *p++;
    }
    out[n] = '\0';
    return n > 0;
}

static uint32_t assets_version(void)
{
    const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "assets");
    uint8_t hdr[8];
    if (part == NULL || esp_partition_read(part, 0, hdr, sizeof(hdr)) != ESP_OK || memcmp(hdr, "NKA1", 4) != 0) {
        return 0;
    }
    return (uint32_t)hdr[4] | ((uint32_t)hdr[5] << 8) | ((uint32_t)hdr[6] << 16) | ((uint32_t)hdr[7] << 24);
}

static esp_err_t fetch_manifest(const char *url, char *buf, size_t len)
{
    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .buffer_size = 4096,       /* GitHub release redirects have long headers */
        .buffer_size_tx = 2048,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (c == NULL) {
        return ESP_FAIL;
    }
    esp_err_t err = ESP_FAIL;
    /* open/fetch_headers/read does not follow redirects by itself, so loop on 3xx. */
    for (int hop = 0; hop < 5; hop++) {
        if (esp_http_client_open(c, 0) != ESP_OK) {
            break;
        }
        esp_http_client_fetch_headers(c);
        int code = esp_http_client_get_status_code(c);
        if (code >= 300 && code < 400) {
            esp_http_client_set_redirection(c);
            esp_http_client_close(c);
            continue;
        }
        if (code != 200) {
            ESP_LOGW(TAG, "manifest: HTTP %d", code);
            break;
        }
        int total = 0, n;
        while (total < (int)len - 1 && (n = esp_http_client_read(c, buf + total, (int)len - 1 - total)) > 0) {
            total += n;
        }
        buf[total] = '\0';
        err = total > 0 ? ESP_OK : ESP_FAIL;
        break;
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return err;
}

static bool do_update(void)
{
    const char *manifest_url = CONFIG_MICRO_OTA_MANIFEST_URL;
    if (manifest_url[0] == '\0') {
        ESP_LOGI(TAG, "updates are turned off (no manifest URL)");
        return false;
    }
    set_state(MICRO_OTA_CHECKING, 0);

    char *manifest = calloc(1, MANIFEST_MAX);
    char *url = calloc(1, URL_MAX);
    if (manifest == NULL || url == NULL) {
        free(manifest);
        free(url);
        return false;
    }
    bool ok = false;
    char ver[32] = "", min_assets[12] = "";
    if (fetch_manifest(manifest_url, manifest, MANIFEST_MAX) != ESP_OK ||
        !json_get(manifest, "version", ver, sizeof(ver)) || !json_get(manifest, "url", url, URL_MAX)) {
        ESP_LOGW(TAG, "could not read the update manifest");
        goto out;
    }
    if (version_num(ver) <= version_num(s_status.running_version)) {
        ESP_LOGI(TAG, "up to date (running %s, latest %s)", s_status.running_version, ver);
        set_state(MICRO_OTA_UP_TO_DATE, 0);
        ok = true;
        goto out;
    }
    uint8_t tries = tries_get(ver);
    if (tries >= MAX_TRIES) {
        ESP_LOGW(TAG, "skipping %s: it failed to run %u times; waiting for a newer version", ver, tries);
        goto out;
    }
    if (json_get(manifest, "min_assets", min_assets, sizeof(min_assets)) &&
        strtoul(min_assets, NULL, 10) > assets_version()) {
        ESP_LOGW(TAG, "%s needs cat assets v%s (have v%u): reflash over USB", ver, min_assets,
                 (unsigned)assets_version());
        goto out;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    strlcpy(s_status.new_version, ver, sizeof(s_status.new_version));
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "updating %s -> %s from %s", s_status.running_version, ver, url);

    esp_http_client_config_t http = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 20000,
        .keep_alive_enable = true,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
    };
    esp_https_ota_config_t ota_cfg = {.http_config = &http};
    esp_https_ota_handle_t h = NULL;
    if (esp_https_ota_begin(&ota_cfg, &h) != ESP_OK) {
        ESP_LOGE(TAG, "download failed to start");
        goto out;
    }
    esp_app_desc_t desc;
    if (esp_https_ota_get_img_desc(h, &desc) != ESP_OK || strcmp(desc.project_name, esp_app_get_description()->project_name) != 0) {
        ESP_LOGE(TAG, "image is not a micro firmware: refusing it");
        esp_https_ota_abort(h);
        goto out;
    }
    set_state(MICRO_OTA_DOWNLOADING, 0);
    esp_err_t err;
    while ((err = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        int size = esp_https_ota_get_image_size(h);
        int read = esp_https_ota_get_image_len_read(h);
        if (size > 0) {
            set_state(MICRO_OTA_DOWNLOADING, (uint8_t)((int64_t)read * 100 / size));
        }
    }
    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(h)) {
        ESP_LOGE(TAG, "download failed: %s", esp_err_to_name(err));
        esp_https_ota_abort(h);
        goto out;
    }
    /* Checks the image (and signature, when secure boot is on) and selects it for the next boot. */
    err = esp_https_ota_finish(h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "image rejected: %s", esp_err_to_name(err));
        goto out;
    }
    tries_set(ver, (uint8_t)(tries + 1U));
    ESP_LOGI(TAG, "update %s ready: restart to run it (try %u of %d)", ver, tries + 1U, MAX_TRIES);
    set_state(MICRO_OTA_READY, 100);
    ok = true;
out:
    free(manifest);
    free(url);
    return ok;
}

static void ota_task(void *arg)
{
    if (!do_update()) {
        set_state(MICRO_OTA_FAILED, 0);
    }
    s_busy = false;
    vTaskDelete(NULL);
}

esp_err_t micro_ota_init(void)
{
    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateMutex();
    }
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
    esp_ota_get_state_partition(running, &st);
    strlcpy(s_status.running_version, esp_app_get_description()->version, sizeof(s_status.running_version));
    s_status.pending_verify = (st == ESP_OTA_IMG_PENDING_VERIFY);
    ESP_LOGI(TAG, "running v%s from %s%s, cat assets v%u", s_status.running_version, running->label,
             s_status.pending_verify ? " (new: waiting to be marked healthy)" : "", (unsigned)assets_version());
    return ESP_OK;
}

void micro_ota_mark_healthy(void)
{
    if (!s_status.pending_verify) {
        return;
    }
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
        s_status.pending_verify = false;
        tries_set(s_status.running_version, 0);
        ESP_LOGI(TAG, "v%s marked healthy: no rollback", s_status.running_version);
    }
}

esp_err_t micro_ota_check_now(void)
{
    if (s_lock == NULL || s_busy) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_status.state == MICRO_OTA_READY) {
        return ESP_OK;   /* already downloaded; waiting for the restart */
    }
    s_busy = true;
    if (xTaskCreate(ota_task, "micro_ota", 8192, NULL, 4, NULL) != pdPASS) {
        s_busy = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void micro_ota_get_status(micro_ota_status_t *out)
{
    if (s_lock == NULL) {
        memset(out, 0, sizeof(*out));
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_status;
    xSemaphoreGive(s_lock);
}

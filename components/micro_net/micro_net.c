#include "micro_net.h"
#include "micro_power.h"
#include "micro_rtc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

/* NimBLE */
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "micro_net";
static const char *NVS_NS = "micro_net";

static SemaphoreHandle_t s_net_mutex = NULL;
static micro_net_info_t s_info = {
    .tz = "IST-5:30",
};
static esp_netif_t *s_sta_netif = NULL;
static esp_netif_t *s_ap_netif = NULL;
static httpd_handle_t s_httpd = NULL;
static uint8_t s_ble_addr_type = 0;
static uint16_t s_ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_hid_report_handle = 0;
static uint16_t s_bat_level_handle = 0;
static uint8_t s_hid_protocol_mode = 1;
static uint8_t s_wifi_retry_cnt = 0;
#define MICRO_WIFI_MAX_RETRIES 3

void ble_store_config_init(void);

static void lock_info(void)
{
    if (s_net_mutex != NULL) {
        xSemaphoreTake(s_net_mutex, portMAX_DELAY);
    }
}

static void unlock_info(void)
{
    if (s_net_mutex != NULL) {
        xSemaphoreGive(s_net_mutex);
    }
}

static void save_wifi_creds(const char *ssid, const char *pass, const char *tz)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    nvs_set_str(h, "ssid", ssid);
    nvs_set_str(h, "pass", pass);
    if (tz != NULL && tz[0] != '\0') {
        nvs_set_str(h, "tz", tz);
    }
    nvs_commit(h);
    nvs_close(h);
}

static bool load_wifi_creds(char *ssid, size_t ssid_len, char *pass, size_t pass_len, char *tz, size_t tz_len)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    size_t s_len = ssid_len;
    size_t p_len = pass_len;
    size_t t_len = tz_len;
    bool ok = (nvs_get_str(h, "ssid", ssid, &s_len) == ESP_OK && ssid[0] != '\0');
    if (nvs_get_str(h, "pass", pass, &p_len) != ESP_OK) {
        pass[0] = '\0';
    }
    if (nvs_get_str(h, "tz", tz, &t_len) != ESP_OK) {
        snprintf(tz, tz_len, "IST-5:30");
    }
    nvs_close(h);
    return ok;
}

static void sntp_sync_cb(struct timeval *tv)
{
    (void)tv;
    lock_info();
    setenv("TZ", s_info.tz, 1);
    unlock_info();
    tzset();

    time_t now = 0;
    struct tm tm_now = {0};
    time(&now);
    localtime_r(&now, &tm_now);

    if (tm_now.tm_year >= (2024 - 1900)) {
        (void)micro_rtc_set_time(&tm_now);
        lock_info();
        s_info.sntp_synced = true;
        unlock_info();
        ESP_LOGI(TAG, "SNTP synced & RTC updated: %04d-%02d-%02d %02d:%02d:%02d",
                 tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
                 tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec);
    }
}

static void url_decode(char *dst, const char *src, size_t max_len)
{
    size_t i = 0;
    while (*src && i + 1 < max_len) {
        if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else if (*src == '%' && isxdigit((unsigned char)src[1]) && isxdigit((unsigned char)src[2])) {
            char hex[3] = {src[1], src[2], '\0'};
            dst[i++] = (char)strtol(hex, NULL, 16);
            src += 3;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static void extract_form_field(const char *body, const char *key, char *out, size_t out_len)
{
    out[0] = '\0';
    size_t klen = strlen(key);
    const char *p = body;
    while (p != NULL && *p != '\0') {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            const char *val = p + klen + 1;
            const char *amp = strchr(val, '&');
            size_t raw_len = (amp != NULL) ? (size_t)(amp - val) : strlen(val);
            char raw[128];
            if (raw_len >= sizeof(raw)) {
                raw_len = sizeof(raw) - 1;
            }
            memcpy(raw, val, raw_len);
            raw[raw_len] = '\0';
            url_decode(out, raw, out_len);
            return;
        }
        const char *next = strchr(p, '&');
        p = (next != NULL) ? (next + 1) : NULL;
    }
}

static esp_err_t portal_get_handler(httpd_req_t *req)
{
    micro_net_info_t info;
    micro_net_get_info(&info);

    char html[1024];
    snprintf(html, sizeof(html),
             "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
             "<title>MICRO Setup</title></head><body style='font-family:sans-serif;background:#0e121b;color:#eef;padding:20px'>"
             "<h2>MICRO Wi-Fi Setup</h2>"
             "<p>Device MAC: %s<br>Status: %s (%s)<br>BLE: %s</p>"
             "<form method='POST' action='/save'>"
             "SSID:<br><input name='ssid' value='%s' style='width:100%%;padding:8px'><br><br>"
             "Password:<br><input name='pass' type='password' style='width:100%%;padding:8px'><br><br>"
             "POSIX TZ:<br><input name='tz' value='%s' style='width:100%%;padding:8px'><br><br>"
             "<button type='submit' style='padding:10px 20px'>Save & Connect</button>"
             "</form></body></html>",
             info.mac_str,
             info.wifi_connected ? "Connected" : "Offline",
             info.ip_str[0] ? info.ip_str : "-",
             info.ble_connected ? info.ble_peer_str : "Advertising",
             info.ssid,
             info.tz);
    httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static void apply_sta_creds(wifi_config_t *cfg, const char *ssid, const char *pass)
{
    memset(cfg->sta.ssid, 0, sizeof(cfg->sta.ssid));
    memset(cfg->sta.password, 0, sizeof(cfg->sta.password));
    size_t slen = strlen(ssid);
    if (slen > sizeof(cfg->sta.ssid)) {
        slen = sizeof(cfg->sta.ssid);
    }
    memcpy(cfg->sta.ssid, ssid, slen);
    size_t plen = strlen(pass);
    if (plen > sizeof(cfg->sta.password)) {
        plen = sizeof(cfg->sta.password);
    }
    memcpy(cfg->sta.password, pass, plen);
}

static esp_err_t portal_post_handler(httpd_req_t *req)
{
    char body[256] = {0};
    int len = httpd_req_recv(req, body, sizeof(body) - 1);
    if (len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    body[len] = '\0';

    char ssid[33], pass[65], tz[32];
    extract_form_field(body, "ssid", ssid, sizeof(ssid));
    extract_form_field(body, "pass", pass, sizeof(pass));
    extract_form_field(body, "tz", tz, sizeof(tz));

    if (ssid[0] != '\0') {
        save_wifi_creds(ssid, pass, tz);
        lock_info();
        snprintf(s_info.ssid, sizeof(s_info.ssid), "%s", ssid);
        if (tz[0] != '\0') {
            snprintf(s_info.tz, sizeof(s_info.tz), "%s", tz);
        }
        unlock_info();

        wifi_config_t sta_cfg = {0};
        apply_sta_creds(&sta_cfg, ssid, pass);
        esp_wifi_set_config(WIFI_IF_STA, &sta_cfg);
        esp_wifi_connect();
    }

    httpd_resp_sendstr(req, "<html><body><h3>Saved! Connecting to Wi-Fi...</h3></body></html>");
    return ESP_OK;
}

static void start_http_portal(void)
{
    if (s_httpd != NULL) {
        return;
    }
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    if (httpd_start(&s_httpd, &cfg) == ESP_OK) {
        httpd_uri_t get_uri = {.uri = "/", .method = HTTP_GET, .handler = portal_get_handler};
        httpd_uri_t post_uri = {.uri = "/save", .method = HTTP_POST, .handler = portal_post_handler};
        httpd_register_uri_handler(s_httpd, &get_uri);
        httpd_register_uri_handler(s_httpd, &post_uri);
        ESP_LOGI(TAG, "HTTP setup portal started at http://192.168.4.1");
    }
}

static void stop_http_portal(void)
{
    if (s_httpd != NULL) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
    }
}

/* After the quick retries fail, keep trying now and then, so the device (and its updates) comes
 * back by itself after a router outage. Spaced out to leave the shared radio to BLE. */
#define MICRO_WIFI_SLOW_RETRY_SEC 120
#define MICRO_WIFI_TX_POWER       34
static esp_timer_handle_t s_wifi_slow_retry;

static void wifi_slow_retry_cb(void *arg)
{
    (void)arg;
    lock_info();
    bool skip = s_info.wifi_connected || s_info.ap_active;   /* do not disturb the setup portal */
    unlock_info();
    if (!skip) {
        esp_wifi_connect();
    } else {
        (void)esp_timer_start_once(s_wifi_slow_retry, MICRO_WIFI_SLOW_RETRY_SEC * 1000000ULL);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        char ssid[33], pass[65], tz[32];
        if (load_wifi_creds(ssid, sizeof(ssid), pass, sizeof(pass), tz, sizeof(tz))) {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        lock_info();
        s_info.wifi_connected = false;
        s_info.ip_str[0] = '\0';
        s_info.rssi = 0;
        unlock_info();
        const wifi_event_sta_disconnected_t *d = (const wifi_event_sta_disconnected_t *)data;
        if (s_wifi_retry_cnt < MICRO_WIFI_MAX_RETRIES) {
            s_wifi_retry_cnt++;
            esp_wifi_connect();
        } else {
            ESP_LOGW(TAG, "Wi-Fi \"%.*s\" failed (reason %d, %d dBm): next try in %d s", d->ssid_len, (const char *)d->ssid,
                     d->reason, d->rssi, MICRO_WIFI_SLOW_RETRY_SEC);
            (void)esp_timer_stop(s_wifi_slow_retry);
            (void)esp_timer_start_once(s_wifi_slow_retry, MICRO_WIFI_SLOW_RETRY_SEC * 1000000ULL);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_wifi_retry_cnt = 0;
        (void)esp_timer_stop(s_wifi_slow_retry);
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        wifi_ap_record_t ap_info = {0};
        (void)esp_wifi_sta_get_ap_info(&ap_info);

        lock_info();
        s_info.wifi_connected = true;
        s_info.rssi = ap_info.rssi;
        snprintf(s_info.ssid, sizeof(s_info.ssid), "%s", (const char *)ap_info.ssid);
        snprintf(s_info.ip_str, sizeof(s_info.ip_str), IPSTR, IP2STR(&event->ip_info.ip));
        bool ap_on = s_info.ap_active;
        unlock_info();

        ESP_LOGI(TAG, "Wi-Fi connected: SSID=%s IP=%s RSSI=%d", s_info.ssid, s_info.ip_str, s_info.rssi);
        if (ap_on) {
            start_http_portal();
        }
        (void)micro_net_sync_time();
    }
}

/* ============================================================================
 * NimBLE Advertising & Connection Tracking
 * ============================================================================ */

static void ble_advertise(void);

static int gatt_dis_cb(uint16_t conn_handle, uint16_t attr_handle,
                       struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    const char *str = (const char *)arg;
    return (os_mbuf_append(ctxt->om, str, (uint16_t)strlen(str)) == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int gatt_buddy_cb(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        micro_net_info_t info;
        micro_net_get_info(&info);
        char msg[128];
        int n = snprintf(msg, sizeof(msg), "WIFI=%d;IP=%s;NTP=%d;MAC=%s",
                         info.wifi_connected ? 1 : 0,
                         info.ip_str[0] ? info.ip_str : "-",
                         info.sntp_synced ? 1 : 0,
                         info.mac_str);
        return (os_mbuf_append(ctxt->om, msg, (uint16_t)n) == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char buf[64] = {0};
        uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
        if (len >= sizeof(buf)) {
            len = sizeof(buf) - 1;
        }
        ble_hs_mbuf_to_flat(ctxt->om, buf, len, NULL);
        buf[len] = '\0';
        if (strncmp(buf, "TIME:", 5) == 0) {
            time_t ep = (time_t)strtoll(buf + 5, NULL, 10);
            if (ep > 1700000000) {
                struct timeval tv = {.tv_sec = ep, .tv_usec = 0};
                settimeofday(&tv, NULL);
                struct tm tm_now = {0};
                localtime_r(&ep, &tm_now);
                (void)micro_rtc_set_time(&tm_now);
            }
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const uint8_t s_hid_report_map[] = {
    0x05, 0x0C, /* Usage Page (Consumer) */
    0x09, 0x01, /* Usage (Consumer Control) */
    0xA1, 0x01, /* Collection (Application) */
    0x85, 0x01, /*   Report ID (1) */
    0x15, 0x00, /*   Logical Minimum (0) */
    0x25, 0x01, /*   Logical Maximum (1) */
    0x75, 0x01, /*   Report Size (1) */
    0x95, 0x06, /*   Report Count (6) */
    0x09, 0xCD, /*   Usage (Play/Pause) */
    0x09, 0xB5, /*   Usage (Scan Next Track) */
    0x09, 0xB6, /*   Usage (Scan Previous Track) */
    0x09, 0xE9, /*   Usage (Volume Increment) */
    0x09, 0xEA, /*   Usage (Volume Decrement) */
    0x09, 0xE2, /*   Usage (Mute) */
    0x81, 0x02, /*   Input (Data,Var,Abs) */
    0x75, 0x02, /*   Report Size (2) */
    0x95, 0x01, /*   Report Count (1) */
    0x81, 0x03, /*   Input (Const) */
    0xC0        /* End Collection */
};

static int gatt_bat_cb(uint16_t conn_handle, uint16_t attr_handle,
                       struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    int mv = 4000;
    (void)micro_power_read_battery_mv(&mv);
    uint8_t pct = micro_power_mv_to_percent(mv);
    return (os_mbuf_append(ctxt->om, &pct, 1) == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int gatt_hid_cb(uint16_t conn_handle, uint16_t attr_handle,
                       struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    int id = (int)(intptr_t)arg;
    if (id == 0) { /* HID Info */
        static const uint8_t info[4] = {0x11, 0x01, 0x00, 0x03};
        return (os_mbuf_append(ctxt->om, info, sizeof(info)) == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    } else if (id == 1) { /* Report Map */
        return (os_mbuf_append(ctxt->om, s_hid_report_map, sizeof(s_hid_report_map)) == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    } else if (id == 2) { /* Input Report */
        uint8_t zero = 0;
        return (os_mbuf_append(ctxt->om, &zero, 1) == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    } else if (id == 3) { /* HID Control Point */
        return 0;
    } else if (id == 4) { /* Protocol Mode */
        if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
            return (os_mbuf_append(ctxt->om, &s_hid_protocol_mode, 1) == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        } else if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR && OS_MBUF_PKTLEN(ctxt->om) >= 1) {
            ble_hs_mbuf_to_flat(ctxt->om, &s_hid_protocol_mode, 1, NULL);
            return 0;
        }
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int gatt_hid_dsc_cb(uint16_t conn_handle, uint16_t attr_handle,
                           struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    static const uint8_t ref[2] = {0x01, 0x01}; /* Report ID 1, Input */
    return (os_mbuf_append(ctxt->om, ref, sizeof(ref)) == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180A), /* Device Info */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(0x2A29),
                .access_cb = gatt_dis_cb,
                .arg = "MICRO",
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = BLE_UUID16_DECLARE(0x2A24),
                .access_cb = gatt_dis_cb,
                .arg = "ESP32-S3 Watch Buddy",
                .flags = BLE_GATT_CHR_F_READ,
            },
            {0}
        },
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180F), /* Battery Service */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(0x2A19),
                .access_cb = gatt_bat_cb,
                .val_handle = &s_bat_level_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
            },
            {0}
        },
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x1812), /* HID (HOGP Watch/Media Control) */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4A),
                .access_cb = gatt_hid_cb,
                .arg = (void *)0,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4B),
                .access_cb = gatt_hid_cb,
                .arg = (void *)1,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4D),
                .access_cb = gatt_hid_cb,
                .arg = (void *)2,
                .val_handle = &s_hid_report_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .descriptors = (struct ble_gatt_dsc_def[]) {
                    {
                        .uuid = BLE_UUID16_DECLARE(0x2908),
                        .att_flags = BLE_ATT_F_READ,
                        .access_cb = gatt_hid_dsc_cb,
                    },
                    {0}
                },
            },
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4C),
                .access_cb = gatt_hid_cb,
                .arg = (void *)3,
                .flags = BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = BLE_UUID16_DECLARE(0x2A4E),
                .access_cb = gatt_hid_cb,
                .arg = (void *)4,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {0}
        },
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0xFFE0), /* MICRO Buddy Custom Service */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(0xFFE1),
                .access_cb = gatt_buddy_cb,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,
            },
            {0}
        },
    },
    {0}
};

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        ESP_LOGI(TAG, "BLE connect status=%d handle=%u", event->connect.status, event->connect.conn_handle);
        if (event->connect.status == 0) {
            s_ble_conn_handle = event->connect.conn_handle;
            struct ble_gap_conn_desc desc;
            if (ble_gap_conn_find(event->connect.conn_handle, &desc) == 0) {
                const uint8_t *a = desc.peer_ota_addr.val;
                lock_info();
                s_info.ble_connected = true;
                snprintf(s_info.ble_peer_str, sizeof(s_info.ble_peer_str),
                         "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]);
                unlock_info();
            }
        } else {
            s_ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            ble_advertise();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "BLE disconnected (reason=0x%02X)", event->disconnect.reason);
        s_ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        lock_info();
        s_info.ble_connected = false;
        s_info.ble_peer_str[0] = '\0';
        unlock_info();
        ble_advertise();
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    default:
        break;
    }
    return 0;
}

static void ble_advertise(void)
{
    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.appearance = 0x00C0; /* Generic Watch */
    fields.appearance_is_present = 1;
    static const ble_uuid16_t hid_uuid[] = {BLE_UUID16_INIT(0x1812)};
    fields.uuids16 = (ble_uuid16_t *)hid_uuid;
    fields.num_uuids16 = 1;
    fields.uuids16_is_complete = 0;
    const char *name = ble_svc_gap_device_name();
    fields.name = (uint8_t *)name;
    fields.name_len = (uint8_t)strlen(name);
    fields.name_is_complete = 1;
    (void)ble_gap_adv_set_fields(&fields);

    struct ble_hs_adv_fields rsp_fields = {0};
    static const ble_uuid16_t adv_uuids[] = {
        BLE_UUID16_INIT(0x180F),
        BLE_UUID16_INIT(0x180A),
        BLE_UUID16_INIT(0xFFE0),
    };
    rsp_fields.uuids16 = (ble_uuid16_t *)adv_uuids;
    rsp_fields.num_uuids16 = 3;
    rsp_fields.uuids16_is_complete = 1;
    (void)ble_gap_adv_rsp_set_fields(&rsp_fields);

    struct ble_gap_adv_params adv_params = {0};
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    adv_params.itvl_min = BLE_GAP_ADV_FAST_INTERVAL1_MIN;
    adv_params.itvl_max = BLE_GAP_ADV_FAST_INTERVAL1_MAX;
    (void)ble_gap_adv_start(s_ble_addr_type, NULL, BLE_HS_FOREVER, &adv_params, ble_gap_event_cb, NULL);
}

static void ble_on_sync(void)
{
    ble_hs_id_infer_auto(0, &s_ble_addr_type);
    ble_advertise();
}

static void nimble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void fill_wpa2_ap_config(wifi_config_t *ap_cfg)
{
    memset(ap_cfg, 0, sizeof(*ap_cfg));
    snprintf((char *)ap_cfg->ap.ssid, sizeof(ap_cfg->ap.ssid), "MICRO-Buddy");
    ap_cfg->ap.ssid_len = 11;
    snprintf((char *)ap_cfg->ap.password, sizeof(ap_cfg->ap.password), "micro1234");
    ap_cfg->ap.channel = 1;
    ap_cfg->ap.max_connection = 4;
    ap_cfg->ap.authmode = WIFI_AUTH_WPA2_PSK;
}

esp_err_t micro_net_init(void)
{
    if (s_net_mutex != NULL) {
        return ESP_OK;
    }
    s_net_mutex = xSemaphoreCreateMutex();
    if (s_net_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_info.mac_str, sizeof(s_info.mac_str), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_sta_netif = esp_netif_create_default_wifi_sta();
    s_ap_netif = esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    const esp_timer_create_args_t retry_args = {.callback = wifi_slow_retry_cb, .name = "wifi_retry"};
    ESP_ERROR_CHECK(esp_timer_create(&retry_args, &s_wifi_slow_retry));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    char ssid[33] = {0}, pass[65] = {0}, tz[32] = {0};
    bool has_creds = load_wifi_creds(ssid, sizeof(ssid), pass, sizeof(pass), tz, sizeof(tz));
    if (tz[0] != '\0') {
        snprintf(s_info.tz, sizeof(s_info.tz), "%s", tz);
    }

    wifi_config_t sta_cfg = {0};
    if (has_creds) {
        snprintf(s_info.ssid, sizeof(s_info.ssid), "%s", ssid);
        apply_sta_creds(&sta_cfg, ssid, pass);
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
        s_info.ap_active = false;
    } else {
        wifi_config_t ap_cfg;
        fill_wpa2_ap_config(&ap_cfg);
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
        s_info.ap_active = true;
        start_http_portal();
    }

    ESP_ERROR_CHECK(esp_wifi_start());
    /* This board's antenna distorts at full power, so access points do not hear it: joins failed 4 of
     * 4 boots at the default power and worked 4 of 4 at 8.5 dBm (units of 0.25 dBm). */
    ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(MICRO_WIFI_TX_POWER));

    /* SNTP setup */
    esp_sntp_config_t sntp_cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sntp_cfg.sync_cb = sntp_sync_cb;
    esp_netif_sntp_init(&sntp_cfg);

    /* NimBLE setup */
    if (nimble_port_init() == ESP_OK) {
        ble_svc_gap_init();
        ble_svc_gatt_init();
        (void)ble_gatts_count_cfg(s_gatt_svcs);
        (void)ble_gatts_add_svcs(s_gatt_svcs);
        ble_svc_gap_device_name_set("MICRO-Buddy");
        ble_svc_gap_device_appearance_set(0x00C0);
        ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
        ble_hs_cfg.sm_bonding = 1;
        ble_hs_cfg.sm_mitm = 0;
        ble_hs_cfg.sm_sc = 1;
        ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
        ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
        ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
        ble_hs_cfg.sync_cb = ble_on_sync;
        ble_store_config_init();
        nimble_port_freertos_init(nimble_host_task);
        ESP_LOGI(TAG, "BLE advertising started as MICRO-Buddy");
    }

    return ESP_OK;
}

void micro_net_get_info(micro_net_info_t *out)
{
    if (out == NULL) {
        return;
    }
    lock_info();
    if (s_info.wifi_connected) {
        wifi_ap_record_t ap_info = {0};
        if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
            s_info.rssi = ap_info.rssi;
        }
    }
    *out = s_info;
    unlock_info();
}

esp_err_t micro_net_sync_time(void)
{
    if (!s_info.wifi_connected) {
        s_wifi_retry_cnt = 0;
        (void)esp_wifi_connect();
        return ESP_OK;
    }
    esp_sntp_restart();
    return ESP_OK;
}

esp_err_t micro_net_set_ap_enabled(bool enable)
{
    if (enable) {
        wifi_config_t ap_cfg;
        fill_wpa2_ap_config(&ap_cfg);
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
        start_http_portal();
    } else {
        stop_http_portal();
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    }
    lock_info();
    s_info.ap_active = enable;
    unlock_info();
    return ESP_OK;
}

esp_err_t micro_net_ble_disconnect(void)
{
    if (s_ble_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        return ESP_ERR_INVALID_STATE;
    }
    int rc = ble_gap_terminate(s_ble_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    s_ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    lock_info();
    s_info.ble_connected = false;
    s_info.ble_peer_str[0] = '\0';
    unlock_info();
    if (rc != 0) {
        ble_advertise();
    }
    return ESP_OK;
}

esp_err_t micro_net_ble_send_media_key(uint8_t key_mask)
{
    if (s_ble_conn_handle == BLE_HS_CONN_HANDLE_NONE || s_hid_report_handle == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(&key_mask, 1);
    if (om == NULL) {
        return ESP_ERR_NO_MEM;
    }
    int rc = ble_gatts_notify_custom(s_ble_conn_handle, s_hid_report_handle, om);
    if (rc != 0) {
        return ESP_FAIL;
    }
    vTaskDelay(pdMS_TO_TICKS(30));
    uint8_t zero = 0;
    struct os_mbuf *om_rel = ble_hs_mbuf_from_flat(&zero, 1);
    if (om_rel != NULL) {
        (void)ble_gatts_notify_custom(s_ble_conn_handle, s_hid_report_handle, om_rel);
    }
    return ESP_OK;
}

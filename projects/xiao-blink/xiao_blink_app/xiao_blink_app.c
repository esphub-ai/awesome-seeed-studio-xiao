#include "xiao_blink_app.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "driver/gpio.h"
#include "eh_agent.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "xiao_blink";

#if defined(CONFIG_IDF_TARGET_ESP32C5)
#define XIAO_LED_GPIO       GPIO_NUM_27
#define XIAO_BUTTON_GPIO    GPIO_NUM_28
#define XIAO_LED_ACTIVE_LOW 1
#define XIAO_SOC_NAME       "esp32c5"
#define XIAO_BOARD_LABEL    "Seeed Studio XIAO ESP32-C5"
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
#define XIAO_LED_GPIO       GPIO_NUM_15
#define XIAO_BUTTON_GPIO    GPIO_NUM_9
#define XIAO_LED_ACTIVE_LOW 1
#define XIAO_SOC_NAME       "esp32c6"
#define XIAO_BOARD_LABEL    "Seeed Studio XIAO ESP32-C6"
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
#define XIAO_LED_GPIO       GPIO_NUM_21
#define XIAO_BUTTON_GPIO    GPIO_NUM_0
#define XIAO_LED_ACTIVE_LOW 1
#define XIAO_SOC_NAME       "esp32s3"
#define XIAO_BOARD_LABEL    "Seeed Studio XIAO ESP32-S3"
#else
#error "Unsupported target for xiao-blink (expected esp32c5, esp32c6, or esp32s3)"
#endif

#define XIAO_DEFAULT_PERIOD_MS 500
#define XIAO_MIN_PERIOD_MS     100
#define XIAO_MAX_PERIOD_MS     2000
#define XIAO_POLL_MS           10
#define XIAO_DEBOUNCE_MS       30

extern const char web_ui_html_start[] asm("_binary_web_ui_html_start");

typedef enum {
    LED_MODE_BLINK = 0,
    LED_MODE_SOLID = 1,
    LED_MODE_OFF = 2,
} led_mode_t;

typedef struct {
    led_mode_t mode;
    bool led_on;
    uint32_t period_ms;
    uint32_t press_count;
    bool tunnel_enabled;
    int64_t last_toggle_ms;
} app_state_t;

static SemaphoreHandle_t s_lock = NULL;
static httpd_handle_t s_httpd = NULL;
static bool s_rebooting = false;
static app_state_t s_state = {
    .mode = LED_MODE_BLINK,
    .led_on = true,
    .period_ms = XIAO_DEFAULT_PERIOD_MS,
    .press_count = 0,
    .tunnel_enabled = false,
    .last_toggle_ms = 0,
};

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static const char *mode_to_str(led_mode_t mode)
{
    switch (mode) {
    case LED_MODE_BLINK:
        return "blink";
    case LED_MODE_SOLID:
        return "solid";
    case LED_MODE_OFF:
        return "off";
    default:
        return "blink";
    }
}

static bool parse_mode_str(const char *str, led_mode_t *out_mode, bool *is_toggle)
{
    if (!str) return false;
    if (is_toggle) *is_toggle = false;
    if (strcmp(str, "blink") == 0) {
        *out_mode = LED_MODE_BLINK;
        return true;
    }
    if (strcmp(str, "solid") == 0 || strcmp(str, "on") == 0) {
        *out_mode = LED_MODE_SOLID;
        return true;
    }
    if (strcmp(str, "off") == 0) {
        *out_mode = LED_MODE_OFF;
        return true;
    }
    if (is_toggle && strcmp(str, "toggle") == 0) {
        *is_toggle = true;
        return true;
    }
    return false;
}

static void led_hw_write(bool on)
{
    int level = XIAO_LED_ACTIVE_LOW ? (on ? 0 : 1) : (on ? 1 : 0);
    gpio_set_level(XIAO_LED_GPIO, level);
}

static void emit_state_event(const app_state_t *snap, const char *source)
{
    char payload[160];
    snprintf(payload, sizeof(payload),
             "{\"mode\":\"%s\",\"led_on\":%s,\"period_ms\":%" PRIu32
             ",\"press_count\":%" PRIu32 ",\"source\":\"%s\"}",
             mode_to_str(snap->mode),
             snap->led_on ? "true" : "false",
             snap->period_ms,
             snap->press_count,
             source ? source : "unknown");
    eh_event("led_state", payload);
}

static void state_snapshot(app_state_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_state;
    xSemaphoreGive(s_lock);
}

static void apply_state_locked(void)
{
    if (s_state.mode == LED_MODE_SOLID) {
        s_state.led_on = true;
    } else if (s_state.mode == LED_MODE_OFF) {
        s_state.led_on = false;
    } else {
        s_state.led_on = true;
        s_state.last_toggle_ms = now_ms();
    }
    led_hw_write(s_state.led_on);
}

static void set_led_mode(led_mode_t mode, bool update_period, uint32_t period_ms, const char *source)
{
    app_state_t snap;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_state.mode = mode;
    if (update_period) {
        s_state.period_ms = period_ms;
    }
    apply_state_locked();
    snap = s_state;
    xSemaphoreGive(s_lock);

    ESP_LOGI(TAG, "LED mode -> %s (period=%" PRIu32 " ms, source=%s)",
             mode_to_str(snap.mode), snap.period_ms, source ? source : "unknown");
    emit_state_event(&snap, source);
}

static void toggle_blink_solid(bool from_button, const char *source)
{
    app_state_t snap;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (from_button) {
        s_state.press_count++;
    }
    s_state.mode = (s_state.mode == LED_MODE_BLINK) ? LED_MODE_SOLID : LED_MODE_BLINK;
    apply_state_locked();
    snap = s_state;
    xSemaphoreGive(s_lock);

    ESP_LOGI(TAG, "LED toggled -> %s (presses=%" PRIu32 ", source=%s)",
             mode_to_str(snap.mode), snap.press_count, source ? source : "unknown");
    emit_state_event(&snap, source);
}

static void set_blink_period(uint32_t period_ms, const char *source)
{
    app_state_t snap;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_state.period_ms = period_ms;
    if (s_state.mode == LED_MODE_BLINK) {
        s_state.last_toggle_ms = now_ms();
    }
    snap = s_state;
    xSemaphoreGive(s_lock);

    ESP_LOGI(TAG, "Blink period -> %" PRIu32 " ms (source=%s)", snap.period_ms, source ? source : "unknown");
    emit_state_event(&snap, source);
}

static void get_sta_ip(char *buf, size_t len)
{
    snprintf(buf, len, "0.0.0.0");
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!sta) return;
    esp_netif_ip_info_t info;
    if (esp_netif_get_ip_info(sta, &info) == ESP_OK && info.ip.addr != 0) {
        snprintf(buf, len, IPSTR, IP2STR(&info.ip));
    }
}

static void xiao_io_task(void *arg)
{
    (void)arg;
    bool raw_prev = (gpio_get_level(XIAO_BUTTON_GPIO) == 0);
    bool stable_pressed = raw_prev;
    bool wait_release = raw_prev;
    int64_t changed_ms = now_ms();

    for (;;) {
        int64_t t = now_ms();

        /* Debounced BOOT button (active-low). Short press toggles blink <-> solid. */
        bool raw_pressed = (gpio_get_level(XIAO_BUTTON_GPIO) == 0);
        if (raw_pressed != raw_prev) {
            raw_prev = raw_pressed;
            changed_ms = t;
        } else if ((t - changed_ms) >= XIAO_DEBOUNCE_MS && raw_pressed != stable_pressed) {
            stable_pressed = raw_pressed;
            if (wait_release) {
                if (!stable_pressed) {
                    wait_release = false;
                }
            } else if (stable_pressed) {
                toggle_blink_solid(true, "button");
            }
        }

        /* Blink state machine */
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (s_state.mode == LED_MODE_BLINK && (t - s_state.last_toggle_ms) >= (int64_t)s_state.period_ms) {
            s_state.led_on = !s_state.led_on;
            s_state.last_toggle_ms = t;
            led_hw_write(s_state.led_on);
        }
        xSemaphoreGive(s_lock);

        vTaskDelay(pdMS_TO_TICKS(XIAO_POLL_MS));
    }
}

/* ---- HTTP Server --------------------------------------------------------------------- */

static esp_err_t send_status_json(httpd_req_t *req)
{
    app_state_t snap;
    state_snapshot(&snap);

    char ip[20];
    get_sta_ip(ip, sizeof(ip));
    int64_t uptime_s = now_ms() / 1000;

    char body[384];
    int n = snprintf(body, sizeof(body),
                     "{\"mode\":\"%s\",\"led_on\":%s,\"period_ms\":%" PRIu32
                     ",\"press_count\":%" PRIu32 ",\"soc\":\"%s\",\"board\":\"%s\""
                     ",\"led_gpio\":%d,\"button_gpio\":%d,\"tunnel\":%s"
                     ",\"tunnel_active\":%s,\"hub_connected\":%s,\"ip\":\"%s\""
                     ",\"uptime_s\":%" PRId64 "}",
                     mode_to_str(snap.mode),
                     snap.led_on ? "true" : "false",
                     snap.period_ms,
                     snap.press_count,
                     XIAO_SOC_NAME,
                     XIAO_BOARD_LABEL,
                     (int)XIAO_LED_GPIO,
                     (int)XIAO_BUTTON_GPIO,
                     snap.tunnel_enabled ? "true" : "false",
                     eh_tunnel_active() ? "true" : "false",
                     eh_connected() ? "true" : "false",
                     ip,
                     uptime_s);
    if (n < 0 || (size_t)n >= sizeof(body)) {
        return httpd_resp_send_500(req);
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body, n);
}

static esp_err_t send_bad_request(httpd_req_t *req, const char *msg)
{
    char body[160];
    snprintf(body, sizeof(body), "{\"error\":\"%s\"}", msg);
    httpd_resp_set_status(req, "400 Bad Request");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}

static esp_err_t handle_index(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, web_ui_html_start, (ssize_t)strlen(web_ui_html_start));
}

static esp_err_t handle_status(httpd_req_t *req)
{
    return send_status_json(req);
}

static esp_err_t handle_toggle(httpd_req_t *req)
{
    toggle_blink_solid(false, "web");
    return send_status_json(req);
}

static esp_err_t handle_mode(httpd_req_t *req)
{
    bool has_mode = false;
    bool is_toggle = false;
    led_mode_t next_mode = LED_MODE_BLINK;
    bool has_period = false;
    uint32_t next_period = XIAO_DEFAULT_PERIOD_MS;

    if (req->content_len > 0) {
        if (req->content_len > 256) {
            return send_bad_request(req, "request body too large");
        }
        char buf[257];
        size_t received = 0;
        while (received < req->content_len) {
            int r = httpd_req_recv(req, buf + received, req->content_len - received);
            if (r == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            if (r <= 0) {
                return ESP_FAIL;
            }
            received += (size_t)r;
        }
        buf[received] = '\0';

        cJSON *root = cJSON_Parse(buf);
        if (!root || !cJSON_IsObject(root)) {
            if (root) cJSON_Delete(root);
            return send_bad_request(req, "expected JSON object");
        }

        const cJSON *mode_item = cJSON_GetObjectItemCaseSensitive(root, "mode");
        if (mode_item != NULL) {
            if (!cJSON_IsString(mode_item) || !parse_mode_str(mode_item->valuestring, &next_mode, &is_toggle)) {
                cJSON_Delete(root);
                return send_bad_request(req, "mode must be blink, solid, off, or toggle");
            }
            has_mode = true;
        }

        const cJSON *period_item = cJSON_GetObjectItemCaseSensitive(root, "period_ms");
        if (period_item != NULL) {
            if (!cJSON_IsNumber(period_item) ||
                period_item->valueint < XIAO_MIN_PERIOD_MS ||
                period_item->valueint > XIAO_MAX_PERIOD_MS) {
                cJSON_Delete(root);
                return send_bad_request(req, "period_ms must be between 100 and 2000");
            }
            next_period = (uint32_t)period_item->valueint;
            has_period = true;
        }
        cJSON_Delete(root);
    } else {
        /* Also allow query params: POST /api/mode?mode=solid&period_ms=500 */
        char query[128];
        if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
            char val[32];
            if (httpd_query_key_value(query, "mode", val, sizeof(val)) == ESP_OK) {
                if (!parse_mode_str(val, &next_mode, &is_toggle)) {
                    return send_bad_request(req, "mode must be blink, solid, off, or toggle");
                }
                has_mode = true;
            }
            if (httpd_query_key_value(query, "period_ms", val, sizeof(val)) == ESP_OK) {
                long parsed = strtol(val, NULL, 10);
                if (parsed < XIAO_MIN_PERIOD_MS || parsed > XIAO_MAX_PERIOD_MS) {
                    return send_bad_request(req, "period_ms must be between 100 and 2000");
                }
                next_period = (uint32_t)parsed;
                has_period = true;
            }
        }
    }

    if (!has_mode && !has_period) {
        return send_bad_request(req, "provide mode and/or period_ms");
    }

    if (is_toggle) {
        if (has_period) {
            set_blink_period(next_period, "web");
        }
        toggle_blink_solid(false, "web");
    } else if (has_mode) {
        set_led_mode(next_mode, has_period, next_period, "web");
    } else {
        set_blink_period(next_period, "web");
    }

    return send_status_json(req);
}

static void bootloader_reboot_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_err_t err = eh_enter_bootloader();
    ESP_LOGE(TAG, "eh_enter_bootloader failed: %s", esp_err_to_name(err));
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_rebooting = false;
    xSemaphoreGive(s_lock);
    vTaskDelete(NULL);
}

static esp_err_t handle_bootloader(httpd_req_t *req)
{
    bool start_reboot = false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!s_rebooting) {
        s_rebooting = true;
        start_reboot = true;
    }
    xSemaphoreGive(s_lock);

    if (start_reboot) {
        if (xTaskCreate(bootloader_reboot_task, "eh_boot", 4096, NULL, 5, NULL) != pdPASS) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_rebooting = false;
            xSemaphoreGive(s_lock);
            return httpd_resp_send_500(req);
        }
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, "{\"ok\":true,\"restarting\":true}");
}

static esp_err_t start_http_server(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = 8;
    config.max_open_sockets = 5;
    config.stack_size = 6144;
    config.lru_purge_enable = true;

    esp_err_t err = httpd_start(&s_httpd, &config);
    if (err != ESP_OK) {
        return err;
    }

    static const httpd_uri_t routes[] = {
        { .uri = "/",               .method = HTTP_GET,  .handler = handle_index },
        { .uri = "/api/status",     .method = HTTP_GET,  .handler = handle_status },
        { .uri = "/api/mode",       .method = HTTP_POST, .handler = handle_mode },
        { .uri = "/api/toggle",     .method = HTTP_POST, .handler = handle_toggle },
        { .uri = "/api/bootloader", .method = HTTP_POST, .handler = handle_bootloader },
    };

    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        err = httpd_register_uri_handler(s_httpd, &routes[i]);
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}

/* ---- EspHub CLI Command -------------------------------------------------------------- */

static int cmd_led(int argc, char **argv, eh_out_t *out)
{
    if (argc < 2 || strcmp(argv[1], "status") == 0) {
        app_state_t snap;
        state_snapshot(&snap);
        char ip[20];
        get_sta_ip(ip, sizeof(ip));
        eh_outf(out, "board: %s (%s)\n", XIAO_BOARD_LABEL, XIAO_SOC_NAME);
        eh_outf(out, "mode: %s (led_on=%s, period=%" PRIu32 " ms)\n",
                mode_to_str(snap.mode), snap.led_on ? "true" : "false", snap.period_ms);
        eh_outf(out, "gpio: led=GPIO%d button=GPIO%d presses=%" PRIu32 "\n",
                (int)XIAO_LED_GPIO, (int)XIAO_BUTTON_GPIO, snap.press_count);
        eh_outf(out, "web: http://%s/ (tunnel=%s)\n",
                ip, snap.tunnel_enabled ? (eh_tunnel_active() ? "active" : "ready") : "lan-only");
        return 0;
    }

    bool is_toggle = false;
    led_mode_t mode = LED_MODE_BLINK;
    if (!parse_mode_str(argv[1], &mode, &is_toggle)) {
        eh_outf(out, "usage: led [status|blink [100..2000]|solid|off|toggle]\n");
        return 1;
    }

    if (is_toggle) {
        toggle_blink_solid(false, "cmd");
    } else if (mode == LED_MODE_BLINK && argc >= 3) {
        long parsed = strtol(argv[2], NULL, 10);
        if (parsed < XIAO_MIN_PERIOD_MS || parsed > XIAO_MAX_PERIOD_MS) {
            eh_outf(out, "period_ms must be between %d and %d\n",
                    XIAO_MIN_PERIOD_MS, XIAO_MAX_PERIOD_MS);
            return 1;
        }
        set_led_mode(LED_MODE_BLINK, true, (uint32_t)parsed, "cmd");
    } else {
        set_led_mode(mode, false, 0, "cmd");
    }

    app_state_t snap;
    state_snapshot(&snap);
    eh_outf(out, "mode=%s period_ms=%" PRIu32 "\n", mode_to_str(snap.mode), snap.period_ms);
    return 0;
}

/* ---- Public Entrypoints -------------------------------------------------------------- */

void xiao_blink_hardware_init(void)
{
#if defined(CONFIG_IDF_TARGET_ESP32C6)
    /* Enable XIAO ESP32-C6 RF switch control and select onboard ceramic antenna. */
    gpio_config_t rf_cfg = {
        .pin_bit_mask = (1ULL << GPIO_NUM_3) | (1ULL << GPIO_NUM_14),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&rf_cfg);
    gpio_set_level(GPIO_NUM_3, 0);
    gpio_set_level(GPIO_NUM_14, 0);
#endif

    gpio_config_t led_cfg = {
        .pin_bit_mask = (1ULL << XIAO_LED_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&led_cfg);
    led_hw_write(true);

    gpio_config_t btn_cfg = {
        .pin_bit_mask = (1ULL << XIAO_BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&btn_cfg);
}

esp_err_t xiao_blink_start(bool tunnel_enabled)
{
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) {
        return ESP_ERR_NO_MEM;
    }

    s_state.mode = LED_MODE_BLINK;
    s_state.led_on = true;
    s_state.period_ms = XIAO_DEFAULT_PERIOD_MS;
    s_state.press_count = 0;
    s_state.tunnel_enabled = tunnel_enabled;
    s_state.last_toggle_ms = now_ms();
    led_hw_write(true);

    esp_err_t err = eh_cmd_register("led", "Control XIAO USER LED: led [status|blink [ms]|solid|off|toggle]", cmd_led);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "eh_cmd_register(led) failed: %s", esp_err_to_name(err));
    }

    err = start_http_server();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server start failed: %s", esp_err_to_name(err));
        return err;
    }

    if (xTaskCreate(xiao_io_task, "xiao_io", 4096, NULL, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "%s ready: LED=GPIO%d (active-low), BOOT=GPIO%d, HTTP=:80, tunnel=%s",
             XIAO_BOARD_LABEL, (int)XIAO_LED_GPIO, (int)XIAO_BUTTON_GPIO,
             tunnel_enabled ? "enabled" : "lan-only");
    return ESP_OK;
}

// SPDX-License-Identifier: MIT
#include "app_ctrl.h"
#include "battery.h"
#include "ble_hid_keymap.h"
#include "ble_keyboard.h"
#include "board_config.h"
#include "idle.h"
#include "eh_agent.h"
#include "fp_zw111.h"
#include "store.h"
#include "web_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "cJSON.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "esp_wifi.h"

static const char *TAG = "fingertype";

typedef struct {
    bool requested;
    bool cancel;
    char name[FTYPE_MAX_NAME_LEN + 1];
    int8_t action;
    uint8_t mod;
    uint8_t key;
} enroll_req_t;

static SemaphoreHandle_t s_fp_mutex = NULL;
static SemaphoreHandle_t s_state_mutex = NULL;

static bool s_tunnel_enabled = false;
static bool s_wifi_started = false;
static bool s_stay_awake = false;
static bool s_sleep_requested = false;
static int64_t s_last_activity_us = 0;
static int64_t s_lockout_until_us = 0;
static const char *s_wake_cause_str = "cold_boot";

static enroll_req_t s_enroll_req = {0};
static app_enroll_state_t s_enroll_state = {
    .active = false,
    .step = 0,
    .target_id = -1,
    .state = "idle",
    .message = "",
};

static int64_t now_us(void) { return esp_timer_get_time(); }

static void set_user_led(bool on)
{
    /* XIAO ESP32-S3 user LED on GPIO21 is active LOW. */
    gpio_set_level((gpio_num_t)PIN_USER_LED, on ? 0 : 1);
}

void app_touch_activity(void)
{
    s_last_activity_us = now_us();
}

void app_set_stay_awake(bool stay)
{
    s_stay_awake = stay;
    app_touch_activity();
}

bool app_get_stay_awake(void)
{
    return s_stay_awake;
}

void app_request_sleep_now(void)
{
    s_sleep_requested = true;
}

esp_err_t app_ensure_wifi_started(void)
{
    if (s_wifi_started) {
        return ESP_OK;
    }
    esp_err_t err = eh_manage_wifi();
    if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) {
        s_wifi_started = true;
        (void)web_ui_start();
        ESP_LOGI(TAG, "Wi-Fi + EspHub + Web UI started");
        return ESP_OK;
    }
    ESP_LOGE(TAG, "eh_manage_wifi failed: %s", esp_err_to_name(err));
    return err;
}

static void set_enroll_state(bool active, int step, int target_id, const char *state, const char *msg)
{
    if (s_state_mutex && xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        s_enroll_state.active = active;
        s_enroll_state.step = step;
        s_enroll_state.target_id = target_id;
        snprintf(s_enroll_state.state, sizeof(s_enroll_state.state), "%s", state ? state : "");
        snprintf(s_enroll_state.message, sizeof(s_enroll_state.message), "%s", msg ? msg : "");
        xSemaphoreGive(s_state_mutex);
    }
}

void app_get_enroll_state(app_enroll_state_t *out)
{
    if (!out) return;
    if (s_state_mutex && xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        *out = s_enroll_state;
        xSemaphoreGive(s_state_mutex);
    }
}

esp_err_t app_start_enroll(const char *name, int8_t action, uint8_t mod, uint8_t key)
{
    if (!fp_is_online()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (action >= FTYPE_MAX_ACCOUNTS || action < FTYPE_ACTION_SHORTCUT) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(300)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    if (s_enroll_state.active || s_enroll_req.requested) {
        xSemaphoreGive(s_state_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    s_enroll_req.requested = true;
    s_enroll_req.cancel = false;
    snprintf(s_enroll_req.name, sizeof(s_enroll_req.name), "%s", (name && name[0]) ? name : "Finger");
    s_enroll_req.action = action;
    s_enroll_req.mod = mod;
    s_enroll_req.key = key;
    s_enroll_state.active = true;
    s_enroll_state.step = 0;
    s_enroll_state.target_id = -1;
    snprintf(s_enroll_state.state, sizeof(s_enroll_state.state), "waiting");
    snprintf(s_enroll_state.message, sizeof(s_enroll_state.message), "准备录入，请放上手指...");
    xSemaphoreGive(s_state_mutex);
    app_touch_activity();
    return ESP_OK;
}

void app_cancel_enroll(void)
{
    if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(300)) == pdTRUE) {
        s_enroll_req.cancel = true;
        xSemaphoreGive(s_state_mutex);
    }
}

esp_err_t app_bind_finger(uint16_t id, const char *name, int8_t action, uint8_t mod, uint8_t key)
{
    app_touch_activity();
    return store_set_finger(id, name, action, mod, key);
}

esp_err_t app_delete_finger(uint16_t id)
{
    app_touch_activity();
    if (xSemaphoreTake(s_fp_mutex, pdMS_TO_TICKS(3000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    if (fp_is_online()) {
        (void)fp_delete(id);
    }
    xSemaphoreGive(s_fp_mutex);
    return store_delete_finger(id);
}

esp_err_t app_clear_fingers(void)
{
    app_touch_activity();
    if (xSemaphoreTake(s_fp_mutex, pdMS_TO_TICKS(3000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    if (fp_is_online()) {
        (void)fp_clear_all();
    }
    xSemaphoreGive(s_fp_mutex);
    return store_clear_all_fingers();
}

static int32_t sleep_remaining_sec(const ftype_settings_t *cfg)
{
    return idle_remaining(cfg->idle_sleep_sec, now_us() - s_last_activity_us);
}

cJSON *app_build_status_json(void)
{
    battery_reading_t bat = {0};
    battery_get_cached(&bat);
    ble_kb_status_t ble = {0};
    ble_kb_get_status(&ble);
    ftype_settings_t cfg;
    store_get_settings(&cfg);
    app_enroll_state_t enr = {0};
    app_get_enroll_state(&enr);

    int tmpl_cnt = -1;
    if (fp_is_online() && xSemaphoreTake(s_fp_mutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        tmpl_cnt = fp_template_count();
        xSemaphoreGive(s_fp_mutex);
    }

    int64_t lock_rem_s = (s_lockout_until_us > now_us()) ? ((s_lockout_until_us - now_us()) / 1000000LL) : 0;

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "wake_cause", s_wake_cause_str);
    cJSON_AddNumberToObject(root, "uptime_sec", (double)(now_us() / 1000000LL));

    cJSON *jb = cJSON_AddObjectToObject(root, "battery");
    cJSON_AddBoolToObject(jb, "present", bat.present);
    cJSON_AddNumberToObject(jb, "pin_mv", bat.pin_mv);
    cJSON_AddNumberToObject(jb, "bat_mv", bat.bat_mv);
    cJSON_AddNumberToObject(jb, "percent", bat.percent);

    cJSON *jble = cJSON_AddObjectToObject(root, "ble");
    cJSON_AddStringToObject(jble, "device_name", ble.device_name);
    cJSON_AddBoolToObject(jble, "ready", ble.ready);
    cJSON_AddBoolToObject(jble, "connected", ble.connected);
    cJSON_AddBoolToObject(jble, "encrypted", ble.encrypted);
    cJSON_AddBoolToObject(jble, "advertising", ble.advertising);
    cJSON_AddNumberToObject(jble, "bond_count", ble.bond_count);
    cJSON_AddNumberToObject(jble, "battery_level", ble.battery_level);
    cJSON_AddNumberToObject(jble, "unlock_count", ble.unlock_count);
    cJSON_AddStringToObject(jble, "last_result", ble.last_result);

    cJSON *jfp = cJSON_AddObjectToObject(root, "fp");
    cJSON_AddBoolToObject(jfp, "online", fp_is_online());
    cJSON_AddNumberToObject(jfp, "capacity", fp_capacity());
    cJSON_AddNumberToObject(jfp, "template_count", tmpl_cnt);
    cJSON_AddBoolToObject(jfp, "touch_pin", fp_touch_pin_high());
    cJSON_AddNumberToObject(jfp, "fail_count", store_get_fail_count());
    cJSON_AddNumberToObject(jfp, "lockout_sec", (double)lock_rem_s);

    cJSON *jpw = cJSON_AddObjectToObject(root, "power");
    cJSON_AddBoolToObject(jpw, "stay_awake", s_stay_awake);
    cJSON_AddBoolToObject(jpw, "usb_attached", usb_serial_jtag_is_connected());
    cJSON_AddBoolToObject(jpw, "wifi_started", s_wifi_started);
    cJSON_AddNumberToObject(jpw, "sleep_in_sec", sleep_remaining_sec(&cfg));

    cJSON *jeh = cJSON_AddObjectToObject(root, "esphub");
    cJSON_AddStringToObject(jeh, "sdk_version", EH_SDK_VERSION);
    cJSON_AddBoolToObject(jeh, "connected", eh_connected());
    cJSON_AddBoolToObject(jeh, "tunnel_enabled", s_tunnel_enabled);
    cJSON_AddBoolToObject(jeh, "tunnel_active", eh_tunnel_active());

    cJSON *jenr = cJSON_AddObjectToObject(root, "enroll");
    cJSON_AddBoolToObject(jenr, "active", enr.active);
    cJSON_AddNumberToObject(jenr, "step", enr.step);
    cJSON_AddNumberToObject(jenr, "target_id", enr.target_id);
    cJSON_AddStringToObject(jenr, "state", enr.state);
    cJSON_AddStringToObject(jenr, "message", enr.message);

    cJSON *jaccs = cJSON_AddArrayToObject(root, "accounts");
    for (int i = 0; i < FTYPE_MAX_ACCOUNTS; i++) {
        ftype_account_t a;
        if (store_get_account(i, &a)) {
            cJSON *ja = cJSON_CreateObject();
            cJSON_AddNumberToObject(ja, "index", i);
            cJSON_AddStringToObject(ja, "name", a.name);
            cJSON_AddBoolToObject(ja, "auto_enter", a.auto_enter);
            cJSON_AddItemToArray(jaccs, ja);
        }
    }

    cJSON *jfps = cJSON_AddArrayToObject(root, "fingers");
    for (uint16_t id = 0; id < FTYPE_MAX_FINGERS; id++) {
        ftype_finger_t f;
        if (store_get_finger(id, &f)) {
            cJSON *jf = cJSON_CreateObject();
            cJSON_AddNumberToObject(jf, "id", id);
            cJSON_AddStringToObject(jf, "name", f.name);
            cJSON_AddNumberToObject(jf, "action", f.action);
            cJSON_AddNumberToObject(jf, "mod", f.mod);
            cJSON_AddNumberToObject(jf, "key", f.key);
            cJSON_AddItemToArray(jfps, jf);
        }
    }

    cJSON *jcfg = cJSON_AddObjectToObject(root, "settings");
    cJSON_AddNumberToObject(jcfg, "wake_delay_ms", cfg.wake_delay_ms);
    cJSON_AddNumberToObject(jcfg, "key_delay_ms", cfg.key_delay_ms);
    cJSON_AddBoolToObject(jcfg, "clear_before_type", cfg.clear_before_type);
    cJSON_AddNumberToObject(jcfg, "idle_sleep_sec", cfg.idle_sleep_sec);
    cJSON_AddNumberToObject(jcfg, "wifi_mode", cfg.wifi_mode);
    cJSON_AddBoolToObject(jcfg, "usb_keep_awake", cfg.usb_keep_awake);

    return root;
}

/* ---- Interactive 4-sample enrollment -------------------------------------- */

static void run_enrollment(const enroll_req_t *req)
{
    int free_id = fp_first_free_id();
    if (free_id < 0) {
        set_enroll_state(false, 0, -1, "error", "指纹库已满或读取失败");
        fp_led(FP_LED_FLASH, FP_COLOR_RED, 2);
        return;
    }

    fp_led(FP_LED_BREATH, FP_COLOR_BLUE, 0);
    for (int sample = 1; sample <= FTYPE_ENROLL_SAMPLES; sample++) {
        char msg[96];
        snprintf(msg, sizeof(msg), "第 %d/%d 次：请放上手指", sample, FTYPE_ENROLL_SAMPLES);
        set_enroll_state(true, sample - 1, free_id, "waiting", msg);

        int64_t deadline = now_us() + 20LL * 1000000LL;
        bool got_sample = false;
        while (now_us() < deadline) {
            if (s_enroll_req.cancel) {
                fp_led(FP_LED_OFF, FP_COLOR_NONE, 0);
                set_enroll_state(false, sample - 1, free_id, "cancelled", "已取消录入");
                return;
            }
            uint8_t rc = fp_get_image();
            if (rc == FP_OK) {
                uint8_t gc = fp_gen_char((uint8_t)sample);
                if (gc == FP_OK) {
                    got_sample = true;
                    break;
                }
                snprintf(msg, sizeof(msg), "采图不清晰 (%s)，请调整手指重试", fp_code_str(gc));
                set_enroll_state(true, sample - 1, free_id, "waiting", msg);
                fp_led(FP_LED_FLASH, FP_COLOR_RED, 1);
                vTaskDelay(pdMS_TO_TICKS(350));
                fp_led(FP_LED_BREATH, FP_COLOR_BLUE, 0);
            }
            vTaskDelay(pdMS_TO_TICKS(80));
        }

        if (!got_sample) {
            fp_led(FP_LED_FLASH, FP_COLOR_RED, 2);
            set_enroll_state(false, sample - 1, free_id, "error", "等待手指超时");
            return;
        }

        fp_led(FP_LED_FLASH, FP_COLOR_GREEN, 1);
        if (sample < FTYPE_ENROLL_SAMPLES) {
            snprintf(msg, sizeof(msg), "第 %d/%d 次成功，请抬起手指...", sample, FTYPE_ENROLL_SAMPLES);
            set_enroll_state(true, sample, free_id, "lift", msg);
            int64_t lift_deadline = now_us() + 10LL * 1000000LL;
            while (now_us() < lift_deadline) {
                if (s_enroll_req.cancel) {
                    fp_led(FP_LED_OFF, FP_COLOR_NONE, 0);
                    set_enroll_state(false, sample, free_id, "cancelled", "已取消录入");
                    return;
                }
                if (fp_get_image() == FP_NO_FINGER) {
                    break;
                }
                vTaskDelay(pdMS_TO_TICKS(80));
            }
            fp_led(FP_LED_BREATH, FP_COLOR_BLUE, 0);
        }
    }

    uint8_t rc = fp_reg_model();
    if (rc != FP_OK) {
        fp_led(FP_LED_FLASH, FP_COLOR_RED, 3);
        set_enroll_state(false, FTYPE_ENROLL_SAMPLES, free_id, "error", "合并特征失败，请重新录入");
        return;
    }
    rc = fp_store(1, (uint16_t)free_id);
    if (rc != FP_OK) {
        fp_led(FP_LED_FLASH, FP_COLOR_RED, 3);
        set_enroll_state(false, FTYPE_ENROLL_SAMPLES, free_id, "error", "保存模板失败");
        return;
    }

    (void)store_set_finger((uint16_t)free_id, req->name, req->action, req->mod, req->key);
    fp_led(FP_LED_ON, FP_COLOR_GREEN, 0);
    vTaskDelay(pdMS_TO_TICKS(500));
    fp_led(FP_LED_OFF, FP_COLOR_NONE, 0);

    char done_msg[96];
    snprintf(done_msg, sizeof(done_msg), "录入成功！指纹 #%d (%s)", free_id, req->name);
    set_enroll_state(false, FTYPE_ENROLL_SAMPLES, free_id, "done", done_msg);
    if (eh_connected()) {
        char ev[96];
        snprintf(ev, sizeof(ev), "{\"id\":%d,\"action\":%d}", free_id, req->action);
        eh_event("fp_enrolled", ev);
    }
}

/* ---- Fingerprint Match & Action Execution --------------------------------- */

static void execute_finger_match(uint16_t fid, uint16_t score)
{
    app_touch_activity();
    store_set_fail_count(0);
    s_lockout_until_us = 0;

    ftype_finger_t finger;
    bool known = store_get_finger(fid, &finger);
    ESP_LOGI(TAG, "Fingerprint matched: id=%u score=%u known=%d action=%d",
             (unsigned)fid, (unsigned)score, known ? 1 : 0, known ? finger.action : -99);

    if (!known || finger.action == FTYPE_ACTION_NONE) {
        fp_led(FP_LED_FLASH, FP_COLOR_BLUE, 2);
        return;
    }

    /* Wait up to 6s for BLE HID reconnect + encryption (crucial right after Deep Sleep wake). */
    fp_led(FP_LED_ON, FP_COLOR_BLUE, 0);
    if (!ble_kb_wait_ready(FTYPE_BLE_WAIT_MS)) {
        ESP_LOGW(TAG, "BLE HID not connected/encrypted within %d ms", FTYPE_BLE_WAIT_MS);
        fp_led(FP_LED_FLASH, FP_COLOR_RED, 3);
        if (eh_connected()) {
            eh_event("unlock_failed", "{\"reason\":\"ble_not_ready\"}");
        }
        return;
    }

    esp_err_t err = ESP_OK;
    if (finger.action == FTYPE_ACTION_SHORTCUT) {
        err = ble_kb_send_shortcut(finger.mod, finger.key);
        if (eh_connected()) {
            char ev[96];
            snprintf(ev, sizeof(ev), "{\"id\":%u,\"ok\":%s,\"mod\":%u,\"key\":%u}",
                     (unsigned)fid, err == ESP_OK ? "true" : "false", finger.mod, finger.key);
            eh_event("shortcut", ev);
        }
    } else if (finger.action >= 0 && finger.action < FTYPE_MAX_ACCOUNTS) {
        ftype_account_t acc;
        char pwd[FTYPE_MAX_PASSWORD_LEN + 1] = {0};
        ftype_settings_t cfg;
        store_get_settings(&cfg);

        if (!store_get_account(finger.action, &acc) ||
            !store_decrypt_password(finger.action, pwd, sizeof(pwd))) {
            ESP_LOGW(TAG, "Account %d missing or decrypt failed", finger.action);
            err = ESP_ERR_NOT_FOUND;
        } else {
            err = ble_kb_type_password(pwd, acc.auto_enter,
                                       cfg.wake_delay_ms, cfg.key_delay_ms, cfg.clear_before_type);
        }
        memset(pwd, 0, sizeof(pwd));
        if (eh_connected()) {
            char ev[96];
            snprintf(ev, sizeof(ev), "{\"id\":%u,\"account\":%d,\"ok\":%s}",
                     (unsigned)fid, finger.action, err == ESP_OK ? "true" : "false");
            eh_event("unlock", ev);
        }
    }

    if (err == ESP_OK) {
        fp_led(FP_LED_FLASH, FP_COLOR_GREEN, 2);
    } else {
        fp_led(FP_LED_FLASH, FP_COLOR_RED, 3);
    }
}

static void handle_finger_mismatch(void)
{
    app_touch_activity();
    uint32_t fails = store_get_fail_count() + 1;
    store_set_fail_count(fails);
    uint32_t lock_s = store_lockout_seconds(fails);
    if (lock_s > 0) {
        s_lockout_until_us = now_us() + (int64_t)lock_s * 1000000LL;
        ESP_LOGW(TAG, "Fingerprint mismatch #%lu -> locked for %lu s",
                 (unsigned long)fails, (unsigned long)lock_s);
    } else {
        ESP_LOGW(TAG, "Fingerprint mismatch #%lu", (unsigned long)fails);
    }
    fp_led(FP_LED_FLASH, FP_COLOR_RED, 2);
    if (eh_connected()) {
        char ev[80];
        snprintf(ev, sizeof(ev), "{\"fails\":%lu,\"lockout_sec\":%lu}",
                 (unsigned long)fails, (unsigned long)lock_s);
        eh_event("fp_mismatch", ev);
    }
}

/* ---- Deep Sleep Transition (Scheme B) ------------------------------------- */

static void enter_deep_sleep(void)
{
    battery_reading_t bat = {0};
    (void)battery_read(&bat);
    ESP_LOGI(TAG, "Entering Deep Sleep (bat=%u mV / %u%%, wake: EXT0 GPIO%d HIGH + EXT1 GPIO%d LOW)",
             bat.bat_mv, bat.percent, PIN_FP_TOUCH, PIN_BOOT_BTN);

    if (eh_connected()) {
        char ev[96];
        snprintf(ev, sizeof(ev), "{\"bat_mv\":%u,\"pct\":%u}", bat.bat_mv, bat.percent);
        eh_event("sleep_enter", ev);
        vTaskDelay(pdMS_TO_TICKS(150));
    }

    set_user_led(false);
    web_ui_stop();
    ble_kb_stop_for_sleep();
    if (s_wifi_started) {
        (void)esp_wifi_stop();
    }

    /* Cut ZW111 main VCC via AO3401A P-MOS + isolate UART pins to prevent back-power leakage. */
    fp_power_off_for_sleep();

    /* Configure EXT0 wakeup on ZW111 TOUCH_OUT (D1 / GPIO2 HIGH). */
    rtc_gpio_init((gpio_num_t)PIN_FP_TOUCH);
    rtc_gpio_set_direction((gpio_num_t)PIN_FP_TOUCH, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_dis((gpio_num_t)PIN_FP_TOUCH);
    rtc_gpio_pulldown_en((gpio_num_t)PIN_FP_TOUCH);
    ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_FP_TOUCH, 1));

    /* Configure EXT1 wakeup on onboard BOOT button (GPIO0 LOW) to wake directly into EspHub mode. */
    rtc_gpio_init((gpio_num_t)PIN_BOOT_BTN);
    rtc_gpio_set_direction((gpio_num_t)PIN_BOOT_BTN, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_dis((gpio_num_t)PIN_BOOT_BTN);
    rtc_gpio_pullup_en((gpio_num_t)PIN_BOOT_BTN);
    ESP_ERROR_CHECK(esp_sleep_enable_ext1_wakeup_io((1ULL << PIN_BOOT_BTN), ESP_EXT1_WAKEUP_ANY_LOW));

    /* Brief wait if finger is still resting on sensor so EXT0 doesn't immediately re-trigger. */
    int64_t wait_end = now_us() + 5LL * 1000000LL;
    while (rtc_gpio_get_level((gpio_num_t)PIN_FP_TOUCH) != 0 && now_us() < wait_end) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    esp_deep_sleep_start();
}

/* ---- EspHub CLI Commands -------------------------------------------------- */

static int cmd_status(int argc, char **argv, eh_out_t *out)
{
    (void)argc; (void)argv;
    app_touch_activity();
    cJSON *j = app_build_status_json();
    if (!j) return 1;
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!s) return 1;
    eh_outf(out, "%s\n", s);
    free(s);
    return 0;
}

static int cmd_battery(int argc, char **argv, eh_out_t *out)
{
    (void)argc; (void)argv;
    app_touch_activity();
    battery_reading_t r = {0};
    if (battery_read(&r) != ESP_OK) {
        eh_outf(out, "battery read failed\n");
        return 1;
    }
    ble_kb_set_battery_level(r.percent);
    eh_outf(out, "{\"present\":%s,\"pin_mv\":%u,\"bat_mv\":%u,\"percent\":%u}\n",
            r.present ? "true" : "false", r.pin_mv, r.bat_mv, r.percent);
    return 0;
}

static int cmd_account(int argc, char **argv, eh_out_t *out)
{
    app_touch_activity();
    if (argc < 2) {
        eh_outf(out, "usage: account list | set <0..3> <name> <pwd> [enter:0|1] | delete <0..3>\n");
        return 1;
    }
    if (strcmp(argv[1], "list") == 0) {
        for (int i = 0; i < FTYPE_MAX_ACCOUNTS; i++) {
            ftype_account_t a;
            if (store_get_account(i, &a)) {
                eh_outf(out, "#%d %s (auto_enter=%d)\n", i, a.name, a.auto_enter ? 1 : 0);
            }
        }
        return 0;
    }
    if (strcmp(argv[1], "set") == 0 && argc >= 5) {
        int idx = atoi(argv[2]);
        bool ent = (argc >= 6) ? (atoi(argv[5]) != 0) : true;
        esp_err_t err = store_set_account(idx, argv[3], argv[4], ent);
        if (err != ESP_OK) {
            eh_outf(out, "failed: %s\n", esp_err_to_name(err));
            return 1;
        }
        eh_outf(out, "saved account #%d (%s)\n", idx, argv[3]);
        return 0;
    }
    if (strcmp(argv[1], "delete") == 0 && argc >= 3) {
        int idx = atoi(argv[2]);
        esp_err_t err = store_delete_account(idx);
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    eh_outf(out, "invalid account subcommand\n");
    return 1;
}

static int cmd_fp(int argc, char **argv, eh_out_t *out)
{
    app_touch_activity();
    if (argc < 2) {
        eh_outf(out, "usage: fp list | enroll <name> [acc_idx|-1|-2] [mod_hex] [key_hex] | bind <id> <name> <action> [mod_hex] [key_hex] | delete <id> | clear | cancel\n");
        return 1;
    }
    if (strcmp(argv[1], "list") == 0) {
        eh_outf(out, "online=%d capacity=%u\n", fp_is_online() ? 1 : 0, (unsigned)fp_capacity());
        for (uint16_t id = 0; id < FTYPE_MAX_FINGERS; id++) {
            ftype_finger_t f;
            if (store_get_finger(id, &f)) {
                eh_outf(out, "#%u %s action=%d mod=0x%02x key=0x%02x\n",
                        (unsigned)id, f.name, f.action, f.mod, f.key);
            }
        }
        return 0;
    }
    if (strcmp(argv[1], "enroll") == 0 && argc >= 3) {
        int8_t act = (argc >= 4) ? (int8_t)atoi(argv[3]) : 0;
        uint8_t mod = (argc >= 5) ? (uint8_t)strtoul(argv[4], NULL, 16) : 0;
        uint8_t key = (argc >= 6) ? (uint8_t)strtoul(argv[5], NULL, 16) : 0;
        esp_err_t err = app_start_enroll(argv[2], act, mod, key);
        eh_outf(out, "%s\n", err == ESP_OK ? "enroll started: place finger 4 times" : esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (strcmp(argv[1], "bind") == 0 && argc >= 5) {
        uint16_t id = (uint16_t)atoi(argv[2]);
        int8_t act = (int8_t)atoi(argv[4]);
        uint8_t mod = (argc >= 6) ? (uint8_t)strtoul(argv[5], NULL, 16) : 0;
        uint8_t key = (argc >= 7) ? (uint8_t)strtoul(argv[6], NULL, 16) : 0;
        esp_err_t err = app_bind_finger(id, argv[3], act, mod, key);
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (strcmp(argv[1], "delete") == 0 && argc >= 3) {
        esp_err_t err = app_delete_finger((uint16_t)atoi(argv[2]));
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (strcmp(argv[1], "clear") == 0) {
        esp_err_t err = app_clear_fingers();
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (strcmp(argv[1], "cancel") == 0) {
        app_cancel_enroll();
        eh_outf(out, "cancelled\n");
        return 0;
    }
    eh_outf(out, "invalid fp subcommand\n");
    return 1;
}

static int cmd_power(int argc, char **argv, eh_out_t *out)
{
    app_touch_activity();
    ftype_settings_t cfg;
    store_get_settings(&cfg);
    if (argc < 2 || strcmp(argv[1], "status") == 0) {
        eh_outf(out, "stay_awake=%d idle_sleep_sec=%lu sleep_in=%ld wifi_mode=%s usb_keep_awake=%d usb_attached=%d\n",
                s_stay_awake ? 1 : 0, (unsigned long)cfg.idle_sleep_sec, (long)sleep_remaining_sec(&cfg),
                cfg.wifi_mode == FTYPE_WIFI_ALWAYS ? "always" : "on_demand",
                cfg.usb_keep_awake ? 1 : 0, usb_serial_jtag_is_connected() ? 1 : 0);
        return 0;
    }
    if (strcmp(argv[1], "sleep_now") == 0) {
        app_request_sleep_now();
        eh_outf(out, "sleeping\n");
        return 0;
    }
    if (strcmp(argv[1], "stay_awake") == 0 && argc >= 3) {
        bool on = (strcmp(argv[2], "on") == 0 || strcmp(argv[2], "1") == 0);
        app_set_stay_awake(on);
        eh_outf(out, "stay_awake=%d\n", on ? 1 : 0);
        return 0;
    }
    if (strcmp(argv[1], "idle") == 0 && argc >= 3) {
        cfg.idle_sleep_sec = (uint32_t)strtoul(argv[2], NULL, 10);
        esp_err_t err = store_set_settings(&cfg);
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (strcmp(argv[1], "wifi_mode") == 0 && argc >= 3) {
        cfg.wifi_mode = (strcmp(argv[2], "always") == 0) ? FTYPE_WIFI_ALWAYS : FTYPE_WIFI_ON_DEMAND;
        esp_err_t err = store_set_settings(&cfg);
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (strcmp(argv[1], "usb_awake") == 0 && argc >= 3) {
        cfg.usb_keep_awake = (strcmp(argv[2], "on") == 0 || strcmp(argv[2], "1") == 0);
        esp_err_t err = store_set_settings(&cfg);
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    eh_outf(out, "usage: power status | sleep_now | stay_awake <on|off> | idle <sec> | wifi_mode <on_demand|always> | usb_awake <on|off>\n");
    return 1;
}

static int cmd_ble(int argc, char **argv, eh_out_t *out)
{
    app_touch_activity();
    if (argc < 2 || strcmp(argv[1], "status") == 0) {
        ble_kb_status_t st;
        ble_kb_get_status(&st);
        eh_outf(out, "connected=%d encrypted=%d bonds=%d bat=%u%% unlocks=%lu last=%s\n",
                st.connected ? 1 : 0, st.encrypted ? 1 : 0, st.bond_count,
                st.battery_level, (unsigned long)st.unlock_count, st.last_result);
        return 0;
    }
    if (strcmp(argv[1], "wake") == 0) {
        esp_err_t err = ble_kb_send_wake();
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (strcmp(argv[1], "lock") == 0) {
        esp_err_t err = ble_kb_send_shortcut(BLE_HID_MOD_LCTRL | BLE_HID_MOD_LGUI, BLE_HID_KEY_Q);
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    if (strcmp(argv[1], "clear_bonds") == 0) {
        esp_err_t err = ble_kb_clear_bonds();
        eh_outf(out, "%s\n", esp_err_to_name(err));
        return err == ESP_OK ? 0 : 1;
    }
    eh_outf(out, "usage: ble status | wake | lock | clear_bonds\n");
    return 1;
}

/* ---- Main Worker Loop (FP polling + BOOT button + battery + sleep) -------- */

static void main_worker_loop(void)
{
    int64_t last_bat_us = now_us();
    int64_t boot_press_start_us = 0;
    bool boot_was_down = false;
    bool finger_present = false;

    while (true) {
        int64_t t = now_us();

        /* 1. Handle onboard BOOT button (GPIO0): short press -> start Wi-Fi/EspHub; 10s -> wipe ftype. */
        bool btn_down = (gpio_get_level((gpio_num_t)PIN_BOOT_BTN) == 0);
        if (btn_down && !boot_was_down) {
            boot_press_start_us = t;
            boot_was_down = true;
            set_user_led(true);
        } else if (btn_down && boot_was_down) {
            if ((t - boot_press_start_us) >= 10LL * 1000000LL) {
                ESP_LOGW(TAG, "BOOT held 10s -> wiping ftype NVS, fingerprints, and BLE bonds (keeping EspHub)");
                (void)app_clear_fingers();
                (void)store_wipe_namespace();
                (void)ble_kb_clear_bonds();
                fp_led(FP_LED_FLASH, FP_COLOR_RED, 5);
                set_user_led(false);
                while (gpio_get_level((gpio_num_t)PIN_BOOT_BTN) == 0) {
                    vTaskDelay(pdMS_TO_TICKS(50));
                }
                boot_was_down = false;
            }
        } else if (!btn_down && boot_was_down) {
            int64_t held_ms = (t - boot_press_start_us) / 1000LL;
            boot_was_down = false;
            set_user_led(false);
            if (held_ms >= 60 && held_ms < 3000) {
                app_touch_activity();
                (void)app_ensure_wifi_started();
                fp_led(FP_LED_FLASH, FP_COLOR_BLUE, 1);
            }
        }

        /* 2. Periodic battery ADC sample -> BLE Battery Service update. */
        if ((t - last_bat_us) >= (int64_t)BAT_UPDATE_PERIOD_MS * 1000LL) {
            last_bat_us = t;
            battery_reading_t bat = {0};
            if (battery_read(&bat) == ESP_OK) {
                ble_kb_set_battery_level(bat.percent);
            }
        }

        /* 3. Handle pending enrollment request. */
        enroll_req_t req = {0};
        if (xSemaphoreTake(s_state_mutex, 0) == pdTRUE) {
            if (s_enroll_req.requested) {
                req = s_enroll_req;
                s_enroll_req.requested = false;
            }
            xSemaphoreGive(s_state_mutex);
        }
        if (req.requested) {
            if (xSemaphoreTake(s_fp_mutex, pdMS_TO_TICKS(2000)) == pdTRUE) {
                run_enrollment(&req);
                app_touch_activity();
                xSemaphoreGive(s_fp_mutex);
            }
            finger_present = true;
            continue;
        }

        /* 4. Poll ZW111 fingerprint sensor (when online and not locked out). */
        bool finger_down = false;
        if (fp_is_online() && xSemaphoreTake(s_fp_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            uint8_t img_rc = fp_get_image();
            if (img_rc == FP_OK) {
                finger_down = true;
                if (!finger_present) {
                    finger_present = true;
                    if (now_us() < s_lockout_until_us) {
                        fp_led(FP_LED_FLASH, FP_COLOR_RED, 2);
                    } else {
                        uint8_t gc = fp_gen_char(1);
                        if (gc == FP_OK) {
                            uint16_t fid = 0, score = 0;
                            uint8_t sr = fp_search(1, &fid, &score);
                            xSemaphoreGive(s_fp_mutex);
                            if (sr == FP_OK) {
                                execute_finger_match(fid, score);
                            } else if (sr == FP_NOT_FOUND || sr == FP_NOT_MATCH) {
                                handle_finger_mismatch();
                            } else {
                                fp_led(FP_LED_FLASH, FP_COLOR_RED, 1);
                            }
                            continue;
                        }
                    }
                }
            } else if (img_rc == FP_NO_FINGER) {
                if (finger_present) app_touch_activity();
                finger_present = false;
            }
            xSemaphoreGive(s_fp_mutex);
        }

        /* 5. Two-stage sleep check (Scheme B: idle_sleep_sec -> Deep Sleep). */
        ftype_settings_t cfg;
        store_get_settings(&cfg);
        bool usb_blocks = cfg.usb_keep_awake && usb_serial_jtag_is_connected();
        bool tunnel_blocks = eh_tunnel_active();
        /* Deep sleep resets the in-RAM lockout and a held finger would wake us at once. */
        bool idle_expired = idle_can_sleep(sleep_remaining_sec(&cfg), finger_down,
                                          now_us() < s_lockout_until_us);

        if (s_sleep_requested || (idle_expired && !s_stay_awake && !usb_blocks && !tunnel_blocks)) {
            s_sleep_requested = false;
            enter_deep_sleep();
        }

        vTaskDelay(pdMS_TO_TICKS(FP_POLL_INTERVAL_MS));
    }
}

void fingertype_run(void)
{
    s_fp_mutex = xSemaphoreCreateMutex();
    s_state_mutex = xSemaphoreCreateMutex();
    app_touch_activity();

    /* Configure onboard user LED (active LOW) & BOOT button. */
    gpio_config_t led_cfg = {
        .pin_bit_mask = (1ULL << PIN_USER_LED),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&led_cfg);
    set_user_led(true);

    rtc_gpio_deinit((gpio_num_t)PIN_BOOT_BTN);
    gpio_config_t btn_cfg = {
        .pin_bit_mask = (1ULL << PIN_BOOT_BTN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&btn_cfg);

    /* Identify wakeup cause before initializing peripherals. */
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    bool start_wifi_on_boot = true;
    switch (cause) {
    case ESP_SLEEP_WAKEUP_EXT0:
        s_wake_cause_str = "touch_ext0";
        start_wifi_on_boot = false;
        break;
    case ESP_SLEEP_WAKEUP_EXT1:
        s_wake_cause_str = "button_ext1";
        start_wifi_on_boot = true;
        break;
    default:
        s_wake_cause_str = "cold_boot";
        start_wifi_on_boot = true;
        break;
    }

    /* 1. Power up ZW111 via AO3401A P-MOS immediately so boot overlaps with BLE init. */
    fp_power_on_and_init();

    /* 2. Configure EspHub reverse tunnel before eh_agent_start() so hello advertises it. */
    eh_tunnel_config_t tunnel = EH_TUNNEL_CONFIG_DEFAULT();
    tunnel.local_port = 80;
    tunnel.max_streams = 3;
    s_tunnel_enabled = (eh_tunnel_enable(&tunnel) == ESP_OK);

    /* 3. Start EspHub SDK (initializes shared NVS safely, never touches Wi-Fi yet). */
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(store_init());

    /* Register EspHub CLI commands. */
    (void)eh_cmd_register("status",  "Show Fingertype JSON status", cmd_status);
    (void)eh_cmd_register("battery", "Read battery ADC and update BLE BAS", cmd_battery);
    (void)eh_cmd_register("account", "Manage encrypted accounts (list|set|delete)", cmd_account);
    (void)eh_cmd_register("fp",      "Manage ZW111 fingerprints (list|enroll|bind|delete|clear)", cmd_fp);
    (void)eh_cmd_register("power",   "Sleep & Wi-Fi power settings", cmd_power);
    (void)eh_cmd_register("ble",     "BLE HID keyboard actions (status|wake|lock|clear_bonds)", cmd_ble);

    /* 4. Read initial battery level and start BLE HID Keyboard + Battery Service. */
    (void)battery_init();
    battery_reading_t bat = {0};
    battery_get_cached(&bat);
    ESP_ERROR_CHECK(ble_kb_init(bat.percent));

    /* 5. Probe ZW111 fingerprint module. */
    if (fp_probe()) {
        ESP_LOGI(TAG, "HLK-ZW111 online (capacity=%u, templates=%d)",
                 (unsigned)fp_capacity(), fp_template_count());
    } else {
        ESP_LOGW(TAG, "HLK-ZW111 not detected on UART1 (TX=GPIO%d, RX=GPIO%d) — check wiring",
                 PIN_FP_TX, PIN_FP_RX);
    }

    /* 6. Start Wi-Fi + EspHub + Web UI according to wakeup cause and wifi_mode policy. */
    ftype_settings_t cfg;
    store_get_settings(&cfg);
    if (start_wifi_on_boot || cfg.wifi_mode == FTYPE_WIFI_ALWAYS) {
        (void)app_ensure_wifi_started();
    } else {
        ESP_LOGI(TAG, "Touch wake in on_demand Wi-Fi mode -> fast BLE-only path (tap BOOT for EspHub)");
    }

    ESP_LOGI(TAG, "Power policy: idle_sleep_sec=%lu usb_keep_awake=%d",
             (unsigned long)cfg.idle_sleep_sec, cfg.usb_keep_awake);
    app_touch_activity();
    set_user_led(false);
    main_worker_loop();
}

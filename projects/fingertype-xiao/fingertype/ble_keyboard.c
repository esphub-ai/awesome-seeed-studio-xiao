// SPDX-License-Identifier: MIT
#include "ble_keyboard.h"
#include "ble_hid_keymap.h"
#include "board_config.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "esp_bt.h"
#include "esp_check.h"
#include "esp_hidd.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/ble_hs_adv.h"
#include "host/ble_sm.h"
#include "host/ble_store.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"

static const char *TAG = "ble_kb";

#define REPORT_ID_KEYBOARD   1
#define KEYBOARD_REPORT_LEN  8

/* Standard 6-key USB HID keyboard report descriptor with 1-byte LED output report. */
static const uint8_t s_report_map[] = {
    0x05, 0x01,        /* Usage Page (Generic Desktop)       */
    0x09, 0x06,        /* Usage (Keyboard)                   */
    0xA1, 0x01,        /* Collection (Application)           */
    0x85, REPORT_ID_KEYBOARD,
    /* Modifier byte */
    0x05, 0x07,        /*   Usage Page (Keyboard/Keypad)     */
    0x19, 0xE0,        /*   Usage Min (Left Ctrl)            */
    0x29, 0xE7,        /*   Usage Max (Right GUI)            */
    0x15, 0x00,        /*   Logical Min (0)                  */
    0x25, 0x01,        /*   Logical Max (1)                  */
    0x75, 0x01,        /*   Report Size (1)                  */
    0x95, 0x08,        /*   Report Count (8)                 */
    0x81, 0x02,        /*   Input (Data,Var,Abs)             */
    /* Reserved byte */
    0x95, 0x01,        /*   Report Count (1)                 */
    0x75, 0x08,        /*   Report Size (8)                  */
    0x81, 0x01,        /*   Input (Const)                    */
    /* LED output report (Num, Caps, Scroll, Compose, Kana + 3 pad bits) */
    0x95, 0x05,        /*   Report Count (5)                 */
    0x75, 0x01,        /*   Report Size (1)                  */
    0x05, 0x08,        /*   Usage Page (LEDs)                */
    0x19, 0x01,        /*   Usage Min (Num Lock)             */
    0x29, 0x05,        /*   Usage Max (Kana)                 */
    0x91, 0x02,        /*   Output (Data,Var,Abs)            */
    0x95, 0x01,        /*   Report Count (1)                 */
    0x75, 0x03,        /*   Report Size (3)                  */
    0x91, 0x01,        /*   Output (Const)                   */
    /* 6-key rollover array */
    0x95, 0x06,        /*   Report Count (6)                 */
    0x75, 0x08,        /*   Report Size (8)                  */
    0x15, 0x00,        /*   Logical Min (0)                  */
    0x25, 0x65,        /*   Logical Max (101)                */
    0x05, 0x07,        /*   Usage Page (Keyboard/Keypad)     */
    0x19, 0x00,        /*   Usage Min (0)                    */
    0x29, 0x65,        /*   Usage Max (101)                  */
    0x81, 0x00,        /*   Input (Data,Array)               */
    0xC0,              /* End Collection                     */
};

static esp_hid_raw_report_map_t s_report_maps[] = {
    { .data = s_report_map, .len = sizeof(s_report_map) },
};

static const esp_hid_device_config_t s_hid_config = {
    .vendor_id = 0x303A,
    .product_id = 0x4005,
    .version = 0x0100,
    .device_name = FTYPE_BLE_DEVICE_NAME,
    .manufacturer_name = "Seeed XIAO",
    .serial_number = "FTYPE-XIAO-S3",
    .report_maps = s_report_maps,
    .report_maps_len = 1,
};

/* Provided by NimBLE's store/config module (no public header in IDF). */
void ble_store_config_init(void);

static SemaphoreHandle_t s_mutex = NULL;
static esp_hidd_dev_t *s_hid_dev = NULL;
static struct ble_hs_adv_fields s_adv_fields;
static struct ble_hs_adv_fields s_rsp_fields;

static bool s_ready = false;
static bool s_sleeping = false;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool s_connected = false;
static bool s_encrypted = false;
static uint8_t s_led_state = 0;
static uint8_t s_battery_level = 100;
static bool s_pending_clear_bonds = false;
static bool s_busy = false;
static uint32_t s_unlock_count = 0;
static char s_last_result[64] = "idle";

static void start_advertising(void);

static void set_last_result(const char *msg)
{
    if (!s_mutex) {
        return;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        snprintf(s_last_result, sizeof(s_last_result), "%s", msg ? msg : "");
        xSemaphoreGive(s_mutex);
    }
}

static int gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            ESP_LOGW(TAG, "BLE connect failed (status=%d)", event->connect.status);
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_connected = false;
            s_encrypted = false;
            if (!s_sleeping) {
                start_advertising();
            }
            break;
        }
        s_conn_handle = event->connect.conn_handle;
        s_connected = true;
        s_encrypted = false;
        s_led_state = 0;
        ESP_LOGI(TAG, "BLE host connected (handle=%u)", s_conn_handle);
        {
            struct ble_gap_conn_desc desc;
            if (ble_gap_conn_find(s_conn_handle, &desc) == 0) {
                if (desc.sec_state.encrypted) {
                    s_encrypted = true;
                } else {
                    int sec_rc = ble_gap_security_initiate(s_conn_handle);
                    if (sec_rc != 0) {
                        ESP_LOGW(TAG, "ble_gap_security_initiate rc=%d", sec_rc);
                    }
                }
            }
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "BLE host disconnected (reason=%d)", event->disconnect.reason);
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_connected = false;
        s_encrypted = false;
        s_led_state = 0;
        if (s_pending_clear_bonds) {
            s_pending_clear_bonds = false;
            int rc = ble_store_clear();
            ESP_LOGI(TAG, "Cleared BLE bonds after disconnect (rc=%d)", rc);
            set_last_result(rc == 0 ? "bonds_cleared" : "clear_bonds_failed");
        }
        if (!s_sleeping) {
            start_advertising();
        }
        break;

    case BLE_GAP_EVENT_ENC_CHANGE:
        if (event->enc_change.status == 0) {
            s_encrypted = true;
            ESP_LOGI(TAG, "BLE link encrypted (battery=%u%%)", s_battery_level);
            if (s_hid_dev) {
                esp_hidd_dev_battery_set(s_hid_dev, s_battery_level);
            }
        } else {
            s_encrypted = false;
            ESP_LOGW(TAG, "BLE encryption failed (status=%d)", event->enc_change.status);
        }
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        if (!s_sleeping && s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
            start_advertising();
        }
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

static void start_advertising(void)
{
    if (s_sleeping || ble_gap_adv_active() || s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        return;
    }
    if (ble_gap_adv_set_fields(&s_adv_fields) != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_set_fields failed");
        return;
    }
    (void)ble_gap_adv_rsp_set_fields(&s_rsp_fields);

    struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = BLE_GAP_ADV_ITVL_MS(30),
        .itvl_max = BLE_GAP_ADV_ITVL_MS(50),
    };
    int rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &params, gap_event_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_start failed: %d", rc);
        return;
    }
    ESP_LOGI(TAG, "BLE advertising started as '%s'", FTYPE_BLE_DEVICE_NAME);
}

static void hidd_event_cb(void *args, esp_event_base_t base, int32_t id, void *data)
{
    (void)args;
    (void)base;
    esp_hidd_event_data_t *param = (esp_hidd_event_data_t *)data;

    switch ((esp_hidd_event_t)id) {
    case ESP_HIDD_START_EVENT:
        ESP_LOGI(TAG, "HID device started (battery=%u%%)", s_battery_level);
        if (s_hid_dev) {
            esp_hidd_dev_battery_set(s_hid_dev, s_battery_level);
        }
        start_advertising();
        break;

    case ESP_HIDD_CONNECT_EVENT:
        s_connected = true;
        break;

    case ESP_HIDD_DISCONNECT_EVENT:
        s_connected = false;
        s_encrypted = false;
        s_led_state = 0;
        if (!s_sleeping && !s_pending_clear_bonds) {
            start_advertising();
        }
        break;

    case ESP_HIDD_OUTPUT_EVENT:
        if (param && param->output.data && param->output.length >= 1) {
            s_led_state = param->output.data[0];
        }
        break;

    default:
        break;
    }
}

static bool hid_ready_to_send(void)
{
    return s_hid_dev != NULL && s_connected && esp_hidd_dev_connected(s_hid_dev);
}

static esp_err_t send_key_report(uint8_t modifier, uint8_t keycode, uint16_t hold_ms, uint16_t gap_ms)
{
    if (!hid_ready_to_send()) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t report[KEYBOARD_REPORT_LEN] = { modifier, 0, keycode, 0, 0, 0, 0, 0 };
    esp_err_t err = esp_hidd_dev_input_set(s_hid_dev, 0, REPORT_ID_KEYBOARD, report, sizeof(report));
    if (err != ESP_OK) {
        return err;
    }
    vTaskDelay(pdMS_TO_TICKS(hold_ms));

    memset(report, 0, sizeof(report));
    err = esp_hidd_dev_input_set(s_hid_dev, 0, REPORT_ID_KEYBOARD, report, sizeof(report));
    if (err != ESP_OK) {
        return err;
    }
    if (gap_ms > 0) {
        vTaskDelay(pdMS_TO_TICKS(gap_ms));
    }
    return ESP_OK;
}

static void nimble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void init_adv_fields(void)
{
    static const ble_uuid16_t hid_uuid = BLE_UUID16_INIT(0x1812);

    memset(&s_adv_fields, 0, sizeof(s_adv_fields));
    s_adv_fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    s_adv_fields.appearance = ESP_HID_APPEARANCE_KEYBOARD;
    s_adv_fields.appearance_is_present = 1;
    s_adv_fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;
    s_adv_fields.tx_pwr_lvl_is_present = 1;
    s_adv_fields.name = (const uint8_t *)FTYPE_BLE_DEVICE_NAME;
    s_adv_fields.name_len = strlen(FTYPE_BLE_DEVICE_NAME);
    s_adv_fields.name_is_complete = 1;
    s_adv_fields.uuids16 = &hid_uuid;
    s_adv_fields.num_uuids16 = 1;
    s_adv_fields.uuids16_is_complete = 1;

    memset(&s_rsp_fields, 0, sizeof(s_rsp_fields));
    s_rsp_fields.name = (const uint8_t *)FTYPE_BLE_DEVICE_NAME;
    s_rsp_fields.name_len = strlen(FTYPE_BLE_DEVICE_NAME);
    s_rsp_fields.name_is_complete = 1;
}

esp_err_t ble_kb_init(uint8_t initial_battery_pct)
{
    if (s_ready) {
        return ESP_OK;
    }
    s_battery_level = (initial_battery_pct > 100) ? 100 : initial_battery_pct;
    s_sleeping = false;

    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
        if (!s_mutex) {
            return ESP_ERR_NO_MEM;
        }
    }

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_bt_controller_init(&bt_cfg), TAG, "bt controller init failed");
    ESP_RETURN_ON_ERROR(esp_bt_controller_enable(ESP_BT_MODE_BLE), TAG, "bt controller enable failed");
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_P6);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, ESP_PWR_LVL_P6);
    ESP_RETURN_ON_ERROR(esp_nimble_init(), TAG, "esp_nimble_init failed");

    init_adv_fields();

    /* Just Works + LE Secure Connections + NVS bonding (required by macOS for BLE HID). */
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ESP_RETURN_ON_ERROR(
        esp_hidd_dev_init(&s_hid_config, ESP_HID_TRANSPORT_BLE, hidd_event_cb, &s_hid_dev),
        TAG, "esp_hidd_dev_init failed");

    ble_svc_gap_device_name_set(FTYPE_BLE_DEVICE_NAME);
    ble_svc_gap_device_appearance_set(ESP_HID_APPEARANCE_KEYBOARD);

    ble_store_config_init();
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    ESP_RETURN_ON_ERROR(esp_nimble_enable(nimble_host_task), TAG, "esp_nimble_enable failed");

    s_ready = true;
    set_last_result("ready");
    return ESP_OK;
}

void ble_kb_set_battery_level(uint8_t pct)
{
    if (pct > 100) {
        pct = 100;
    }
    s_battery_level = pct;
    if (s_hid_dev) {
        esp_hidd_dev_battery_set(s_hid_dev, pct);
    }
}

bool ble_kb_wait_ready(uint32_t timeout_ms)
{
    int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000LL;
    while (esp_timer_get_time() < deadline) {
        if (hid_ready_to_send() && s_encrypted) {
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return hid_ready_to_send() && s_encrypted;
}

esp_err_t ble_kb_send_wake(void)
{
    if (!s_ready || !hid_ready_to_send()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    s_busy = true;
    esp_err_t err = send_key_report(BLE_HID_MOD_LSHIFT, BLE_HID_KEY_NONE, 30, 60);
    if (err == ESP_OK) {
        err = send_key_report(BLE_HID_MOD_NONE, BLE_HID_KEY_BACKSPACE, 30, 0);
    }
    s_busy = false;
    snprintf(s_last_result, sizeof(s_last_result), "%s", err == ESP_OK ? "wake_sent" : "wake_failed");
    xSemaphoreGive(s_mutex);
    return err;
}

esp_err_t ble_kb_send_shortcut(uint8_t mod, uint8_t keycode)
{
    if (!s_ready || !hid_ready_to_send()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    s_busy = true;
    esp_err_t err = ESP_OK;
    uint8_t report[KEYBOARD_REPORT_LEN] = { mod, 0, 0, 0, 0, 0, 0, 0 };
    if (mod != 0) {
        err = esp_hidd_dev_input_set(s_hid_dev, 0, REPORT_ID_KEYBOARD, report, sizeof(report));
        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(25));
        }
    }
    if (err == ESP_OK) {
        report[2] = keycode;
        err = esp_hidd_dev_input_set(s_hid_dev, 0, REPORT_ID_KEYBOARD, report, sizeof(report));
    }
    if (err == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(50));
        memset(report, 0, sizeof(report));
        err = esp_hidd_dev_input_set(s_hid_dev, 0, REPORT_ID_KEYBOARD, report, sizeof(report));
    }
    s_busy = false;
    snprintf(s_last_result, sizeof(s_last_result), "%s", err == ESP_OK ? "shortcut_sent" : "shortcut_failed");
    xSemaphoreGive(s_mutex);
    return err;
}

esp_err_t ble_kb_type_password(const char *password, bool auto_enter,
                               uint16_t wake_delay_ms, uint16_t key_delay_ms,
                               bool clear_before_type)
{
    if (!password || !password[0]) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ready || !hid_ready_to_send()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    s_busy = true;

    /* Step 1: Wake display & lock screen without inserting stray characters. */
    esp_err_t err = send_key_report(BLE_HID_MOD_LSHIFT, BLE_HID_KEY_NONE, 30, 60);
    if (err == ESP_OK) {
        err = send_key_report(BLE_HID_MOD_NONE, BLE_HID_KEY_BACKSPACE, 30, 0);
    }

    /* Step 2: Wait for macOS password box to appear and take focus. */
    uint32_t waited = 0;
    while (err == ESP_OK && waited < wake_delay_ms) {
        uint32_t step = (wake_delay_ms - waited > 100) ? 100 : (wake_delay_ms - waited);
        vTaskDelay(pdMS_TO_TICKS(step));
        waited += step;
        if (!hid_ready_to_send()) {
            err = ESP_ERR_INVALID_STATE;
        }
    }

    /* Step 3: Optionally clear stray characters in password input (Cmd+A, Backspace). */
    if (err == ESP_OK && clear_before_type) {
        err = send_key_report(BLE_HID_MOD_LGUI, BLE_HID_KEY_A, 30, 50);
        if (err == ESP_OK) {
            err = send_key_report(BLE_HID_MOD_NONE, BLE_HID_KEY_BACKSPACE, 30, 120);
        }
    }

    /* Step 4: Type password characters. */
    size_t len = strlen(password);
    uint16_t gap_ms = (uint16_t)(key_delay_ms + 10);
    for (size_t i = 0; err == ESP_OK && i < len; i++) {
        ble_hid_key_t k = {0};
        if (!ble_hid_ascii_to_key((uint8_t)password[i], &k)) {
            err = ESP_ERR_INVALID_ARG;
            break;
        }
        err = send_key_report(k.modifier, k.keycode, key_delay_ms, gap_ms);
    }

    /* Step 5: Optional Enter. */
    if (err == ESP_OK && auto_enter) {
        vTaskDelay(pdMS_TO_TICKS(90));
        err = send_key_report(BLE_HID_MOD_NONE, BLE_HID_KEY_ENTER, 35, 0);
    }

    s_busy = false;
    if (err == ESP_OK) {
        s_unlock_count++;
        snprintf(s_last_result, sizeof(s_last_result), "unlock_sent");
    } else {
        snprintf(s_last_result, sizeof(s_last_result), "failed:%s", esp_err_to_name(err));
    }
    xSemaphoreGive(s_mutex);
    return err;
}

esp_err_t ble_kb_clear_bonds(void)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        s_pending_clear_bonds = true;
        int rc = ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        if (rc != 0) {
            s_pending_clear_bonds = false;
            return ESP_FAIL;
        }
        set_last_result("clearing_bonds");
        return ESP_OK;
    }
    if (ble_gap_adv_active()) {
        ble_gap_adv_stop();
    }
    int rc = ble_store_clear();
    set_last_result(rc == 0 ? "bonds_cleared" : "clear_bonds_failed");
    start_advertising();
    return (rc == 0) ? ESP_OK : ESP_FAIL;
}

void ble_kb_stop_for_sleep(void)
{
    s_sleeping = true;
    if (!s_ready) {
        return;
    }
    if (ble_gap_adv_active()) {
        ble_gap_adv_stop();
    }
    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        (void)ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        vTaskDelay(pdMS_TO_TICKS(150));
    }
    (void)nimble_port_stop();
    (void)esp_bt_controller_disable();
}

void ble_kb_get_status(ble_kb_status_t *out)
{
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    snprintf(out->device_name, sizeof(out->device_name), "%s", FTYPE_BLE_DEVICE_NAME);

    int bonds = 0;
    if (s_ready) {
        int our_bonds = 0, peer_bonds = 0;
        ble_store_util_count(BLE_STORE_OBJ_TYPE_OUR_SEC, &our_bonds);
        ble_store_util_count(BLE_STORE_OBJ_TYPE_PEER_SEC, &peer_bonds);
        bonds = (our_bonds > peer_bonds) ? our_bonds : peer_bonds;
    }

    if (s_mutex && xSemaphoreTake(s_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        out->ready = s_ready;
        out->connected = s_connected;
        out->encrypted = s_encrypted;
        out->advertising = s_ready && ble_gap_adv_active();
        out->caps_lock = (s_led_state & 0x02) != 0;
        out->busy = s_busy;
        out->bond_count = bonds;
        out->battery_level = s_battery_level;
        out->unlock_count = s_unlock_count;
        snprintf(out->last_result, sizeof(out->last_result), "%s", s_last_result);
        xSemaphoreGive(s_mutex);
    }
}

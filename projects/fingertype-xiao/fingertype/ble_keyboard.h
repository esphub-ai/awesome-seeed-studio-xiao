// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool ready;
    bool connected;
    bool encrypted;
    bool advertising;
    bool caps_lock;
    bool busy;
    int bond_count;
    uint8_t battery_level;
    uint32_t unlock_count;
    char device_name[32];
    char last_result[64];
} ble_kb_status_t;

esp_err_t ble_kb_init(uint8_t initial_battery_pct);
void ble_kb_get_status(ble_kb_status_t *out);

/* Update BLE Battery Service level (0..100) so macOS Bluetooth menu displays real battery %. */
void ble_kb_set_battery_level(uint8_t pct);

/* Wait up to timeout_ms for BLE HID link to connect and encrypt (useful right after Deep Sleep wake). */
bool ble_kb_wait_ready(uint32_t timeout_ms);

/* Blocking HID typing helpers (safe to call from main/worker task; serialized by internal mutex). */
esp_err_t ble_kb_send_wake(void);
esp_err_t ble_kb_send_shortcut(uint8_t mod, uint8_t keycode);
esp_err_t ble_kb_type_password(const char *password, bool auto_enter,
                               uint16_t wake_delay_ms, uint16_t key_delay_ms,
                               bool clear_before_type);

/* Clear all stored BLE bonds in NVS and restart advertising. */
esp_err_t ble_kb_clear_bonds(void);

/* Cleanly stop advertising / disconnect before Deep Sleep. */
void ble_kb_stop_for_sleep(void);

#ifdef __cplusplus
}
#endif

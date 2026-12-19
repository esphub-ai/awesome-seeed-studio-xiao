// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "board_config.h"

#ifndef HOST_TEST
#include "esp_err.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool exists;
    char name[FTYPE_MAX_NAME_LEN + 1];
    bool auto_enter;
} ftype_account_t;

typedef struct {
    bool known;
    char name[FTYPE_MAX_NAME_LEN + 1];
    int8_t action;    /* 0..FTYPE_MAX_ACCOUNTS-1 = account, FTYPE_ACTION_SHORTCUT, FTYPE_ACTION_NONE */
    uint8_t mod;      /* HID modifier bitmask when action == FTYPE_ACTION_SHORTCUT */
    uint8_t key;      /* HID keycode when action == FTYPE_ACTION_SHORTCUT */
} ftype_finger_t;

typedef struct {
    uint16_t wake_delay_ms;
    uint16_t key_delay_ms;
    bool clear_before_type;
    uint32_t idle_sleep_sec;   /* 0 = disabled, otherwise 15..86400 */
    uint8_t wifi_mode;         /* FTYPE_WIFI_ON_DEMAND or FTYPE_WIFI_ALWAYS */
    bool usb_keep_awake;       /* Inhibit deep sleep while USB-Serial-JTAG host is attached */
} ftype_settings_t;

static inline bool store_idle_valid(uint32_t sec)
{
    return sec == 0 || (sec >= FTYPE_IDLE_SLEEP_MIN_SEC && sec <= FTYPE_IDLE_SLEEP_MAX_SEC);
}

/* The previous web UI also saved 1800 when only unrelated fields changed.
 * Interpret that legacy default only until the user saves the new setting. */
static inline uint32_t store_legacy_idle(uint32_t sec)
{
    return sec == 1800 || !store_idle_valid(sec) ? FTYPE_IDLE_SLEEP_DEF_SEC : sec;
}

/* Pure lockout duration calculation (host-testable):
 * <5 fails -> 0s; 5..9 -> 30s; 10..14 -> 60s; 15..19 -> 120s; capped at 600s. */
static inline uint32_t store_lockout_seconds(uint32_t fail_count)
{
    if (fail_count < FTYPE_LOCKOUT_AFTER) {
        return 0;
    }
    uint32_t tier = (fail_count - FTYPE_LOCKOUT_AFTER) / FTYPE_LOCKOUT_AFTER;
    if (tier >= 10) {
        return FTYPE_LOCKOUT_MAX_SEC;
    }
    uint32_t sec = (uint32_t)FTYPE_LOCKOUT_BASE_SEC << tier;
    return (sec > FTYPE_LOCKOUT_MAX_SEC) ? FTYPE_LOCKOUT_MAX_SEC : sec;
}

#ifndef HOST_TEST
esp_err_t store_init(void);

bool store_get_account(int idx, ftype_account_t *out);
/* If password is NULL or "", updates name/auto_enter for an existing account only. */
esp_err_t store_set_account(int idx, const char *name, const char *password, bool auto_enter);
esp_err_t store_delete_account(int idx);
/* Decrypts account password into caller buffer (caller MUST memset to 0 immediately after typing). */
bool store_decrypt_password(int idx, char *out, size_t cap);

bool store_get_finger(uint16_t id, ftype_finger_t *out);
esp_err_t store_set_finger(uint16_t id, const char *name, int8_t action, uint8_t mod, uint8_t key);
esp_err_t store_delete_finger(uint16_t id);
esp_err_t store_clear_all_fingers(void);

void store_get_settings(ftype_settings_t *out);
esp_err_t store_set_settings(const ftype_settings_t *in);

uint32_t store_get_fail_count(void);
void store_set_fail_count(uint32_t n);

/* Wipes ONLY the "ftype" namespace (never touches EspHub "eh" credentials or Wi-Fi!). */
esp_err_t store_wipe_namespace(void);
#endif

#ifdef __cplusplus
}
#endif

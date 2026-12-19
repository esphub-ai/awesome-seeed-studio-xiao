// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "board_config.h"
#include "cJSON.h"
#include "esp_err.h"
#include "store.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool active;
    int step;          /* 0..FTYPE_ENROLL_SAMPLES */
    int target_id;
    char state[24];    /* "idle", "waiting", "lift", "done", "error", "cancelled" */
    char message[96];
} app_enroll_state_t;

void fingertype_run(void);

/* Reset the two-stage idle sleep timer (called on finger touch, HTTP API, CLI command). */
void app_touch_activity(void);

/* Build full JSON status snapshot (caller must cJSON_Delete). Never contains passwords. */
cJSON *app_build_status_json(void);

/* Enrollment & fingerprint management (serialized against main FP polling loop). */
esp_err_t app_start_enroll(const char *name, int8_t action, uint8_t mod, uint8_t key);
void app_cancel_enroll(void);
void app_get_enroll_state(app_enroll_state_t *out);

esp_err_t app_bind_finger(uint16_t id, const char *name, int8_t action, uint8_t mod, uint8_t key);
esp_err_t app_delete_finger(uint16_t id);
esp_err_t app_clear_fingers(void);

/* Power & Wi-Fi controls */
void app_set_stay_awake(bool stay);
bool app_get_stay_awake(void);
void app_request_sleep_now(void);
esp_err_t app_ensure_wifi_started(void);

#ifdef __cplusplus
}
#endif

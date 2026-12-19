// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* HLK-ZW111 / ZW101 EF01 confirmation codes */
typedef enum {
    FP_OK                = 0x00,
    FP_ERR_PACKET        = 0x01,
    FP_NO_FINGER         = 0x02,
    FP_ERR_IMAGE         = 0x03,
    FP_ERR_TOO_DRY_WET   = 0x04,
    FP_ERR_TOO_MESSY     = 0x06,
    FP_ERR_FEATURE       = 0x07,
    FP_NOT_MATCH         = 0x08,
    FP_NOT_FOUND         = 0x09,
    FP_ERR_MERGE         = 0x0A,
    FP_ERR_ID_RANGE      = 0x0B,
    FP_ERR_STORE         = 0x18,
    FP_ERR_TIMEOUT       = 0xF0,
    FP_ERR_BAD_REPLY     = 0xF1,
    FP_ERR_CANCELLED     = 0xF2,
} fp_code_t;

/* ControlBLN (0x3C) ring LED modes & colors verified on HLK-ZW111 */
typedef enum {
    FP_LED_BREATH = 1,
    FP_LED_FLASH  = 2,
    FP_LED_ON     = 3,
    FP_LED_OFF    = 4,
} fp_led_mode_t;

typedef enum {
    FP_COLOR_NONE  = 0,
    FP_COLOR_BLUE  = 1,
    FP_COLOR_GREEN = 2,
    FP_COLOR_RED   = 4,
} fp_led_color_t;

/* Pure EF01 packet builder/validator helpers (also host-tested) */
static inline uint16_t fp_ef01_checksum(uint8_t pid, const uint8_t *payload, uint16_t payload_len)
{
    uint16_t total = (uint16_t)(payload_len + 2);
    uint16_t sum = (uint16_t)(pid + (total >> 8) + (total & 0xFF));
    for (uint16_t i = 0; i < payload_len; i++) {
        sum = (uint16_t)(sum + payload[i]);
    }
    return sum;
}

static inline size_t fp_ef01_build_cmd(const uint8_t *payload, uint16_t payload_len,
                                       uint8_t *out, size_t out_cap)
{
    size_t frame_len = (size_t)payload_len + 11;
    if (!payload || !out || out_cap < frame_len) {
        return 0;
    }
    uint16_t total = (uint16_t)(payload_len + 2);
    out[0] = 0xEF;
    out[1] = 0x01;
    out[2] = 0xFF;
    out[3] = 0xFF;
    out[4] = 0xFF;
    out[5] = 0xFF;
    out[6] = 0x01; /* PID_COMMAND */
    out[7] = (uint8_t)(total >> 8);
    out[8] = (uint8_t)(total & 0xFF);
    for (uint16_t i = 0; i < payload_len; i++) {
        out[9 + i] = payload[i];
    }
    uint16_t sum = fp_ef01_checksum(0x01, payload, payload_len);
    out[9 + payload_len] = (uint8_t)(sum >> 8);
    out[10 + payload_len] = (uint8_t)(sum & 0xFF);
    return frame_len;
}

const char *fp_code_str(uint8_t code);

#ifndef HOST_TEST
/* Power on ZW111 (via AO3401A P-MOS D2=LOW, plus bare-board D3=HIGH) and init UART1. */
void fp_power_on_and_init(void);

/* Safely shut down UART1, isolate TX/RX (prevent back-power leakage), and turn OFF AO3401A (D2=HIGH). */
void fp_power_off_for_sleep(void);

bool fp_touch_pin_high(void);
bool fp_probe(void);
bool fp_is_online(void);
uint16_t fp_capacity(void);

uint8_t fp_get_image(void);
uint8_t fp_gen_char(uint8_t buffer_id);
uint8_t fp_search(uint8_t buffer_id, uint16_t *out_id, uint16_t *out_score);
uint8_t fp_reg_model(void);
uint8_t fp_store(uint8_t buffer_id, uint16_t id);
uint8_t fp_delete(uint16_t id);
uint8_t fp_clear_all(void);
bool fp_read_index(uint8_t page, uint8_t bitmap[32]);
int fp_first_free_id(void);
int fp_template_count(void);
void fp_led(fp_led_mode_t mode, fp_led_color_t color, uint8_t cycles);
#endif

#ifdef __cplusplus
}
#endif

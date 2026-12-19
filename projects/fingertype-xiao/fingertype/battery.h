// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifndef HOST_TEST
#include "esp_err.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool present;       /* True when voltage divider + LiPo battery is detected (>= 2200 mV) */
    uint16_t pin_mv;    /* Calibrated voltage at ADC pin D0 (mV) */
    uint16_t bat_mv;    /* Reconstructed battery voltage after 2:1 divider (mV) */
    uint8_t percent;    /* 0..100; reports 100 when !present (USB bare-board mode) */
} battery_reading_t;

/* Piecewise-linear 1S LiPo discharge curve (mV -> 0..100%). Pure function for host tests. */
static inline uint8_t battery_mv_to_percent(uint16_t mv)
{
    static const struct {
        uint16_t mv;
        uint8_t pct;
    } k_lut[] = {
        { 3300,   0 },
        { 3500,   5 },
        { 3600,  10 },
        { 3680,  20 },
        { 3740,  30 },
        { 3790,  40 },
        { 3840,  50 },
        { 3890,  60 },
        { 3950,  70 },
        { 4020,  80 },
        { 4100,  90 },
        { 4180, 100 },
    };
    const size_t n = sizeof(k_lut) / sizeof(k_lut[0]);
    if (mv <= k_lut[0].mv) {
        return 0;
    }
    if (mv >= k_lut[n - 1].mv) {
        return 100;
    }
    for (size_t i = 1; i < n; i++) {
        if (mv <= k_lut[i].mv) {
            uint32_t span_mv = (uint32_t)(k_lut[i].mv - k_lut[i - 1].mv);
            uint32_t span_pct = (uint32_t)(k_lut[i].pct - k_lut[i - 1].pct);
            uint32_t delta = (uint32_t)(mv - k_lut[i - 1].mv);
            return (uint8_t)(k_lut[i - 1].pct + (delta * span_pct + span_mv / 2) / span_mv);
        }
    }
    return 100;
}

#ifndef HOST_TEST
esp_err_t battery_init(void);
esp_err_t battery_read(battery_reading_t *out);
void battery_get_cached(battery_reading_t *out);
#endif

#ifdef __cplusplus
}
#endif

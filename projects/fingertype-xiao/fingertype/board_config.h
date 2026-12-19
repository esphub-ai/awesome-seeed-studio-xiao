// SPDX-License-Identifier: MIT
#pragma once

#include <stdint.h>

/* ============================================================================
 * Seeed Studio XIAO ESP32-S3 + HLK-ZW111 + Scheme B Battery Pinout
 * ============================================================================
 *  XIAO Pin   GPIO     Function
 *  --------   ------   -------------------------------------------------------
 *  D0         GPIO1    ADC1_CH0: Battery voltage divider (200k / 200k + 104 cap)
 *  D1         GPIO2    ZW111 TOUCH_OUT (active HIGH -> EXT0 deep-sleep wake)
 *  D2         GPIO3    AO3401A P-MOS Gate (active LOW = ZW111 VCC ON; 10k pullup)
 *  D3         GPIO4    Optional V_Touch fallback (HIGH while awake for bare test)
 *  D4         GPIO5    UART1 TX -> ZW111 RX (NEVER use D6/GPIO43!)
 *  D7         GPIO44   UART1 RX <- ZW111 TX (57600 8N1)
 *  BOOT       GPIO0    Short press = start Wi-Fi/EspHub; 10s hold = reset ftype
 *  USER LED   GPIO21   Onboard orange LED (active LOW)
 */

#define PIN_BAT_ADC          1   /* D0 / ADC1_CH0 */
#define PIN_FP_TOUCH         2   /* D1 / RTC_GPIO2 */
#define PIN_FP_VCC_EN_N      3   /* D2 / RTC_GPIO3 (active LOW for AO3401A P-MOS) */
#define PIN_FP_TOUCH_PWR     4   /* D3 / optional bare-board V_Touch power */
#define PIN_FP_TX            5   /* D4 -> ZW111 RX */
#define PIN_FP_RX            44  /* D7 <- ZW111 TX */
#define PIN_BOOT_BTN         0   /* Onboard BOOT button (active LOW) */
#define PIN_USER_LED         21  /* Onboard orange LED (active LOW) */

#define FP_UART_NUM          1
#define FP_UART_BAUD         57600
#define FP_BOOT_DELAY_MS     260
#define FP_POLL_INTERVAL_MS  50

/* Battery voltage divider: R_top = 200k, R_bot = 200k => ratio = 2.0 */
#define BAT_DIVIDER_NUM      2
#define BAT_DIVIDER_DEN      1
#define BAT_PRESENT_MIN_MV   2200  /* Below 2.2V means divider/battery not attached */
#define BAT_SAMPLE_COUNT     16
#define BAT_UPDATE_PERIOD_MS (60 * 1000)

/* Security & multi-account / multi-finger limits */
#define FTYPE_MAX_ACCOUNTS     4
#define FTYPE_MAX_FINGERS      100
#define FTYPE_MAX_PASSWORD_LEN 127
#define FTYPE_MAX_NAME_LEN     31
#define FTYPE_ENROLL_SAMPLES   4

#define FTYPE_ACTION_NONE     (-1)
#define FTYPE_ACTION_SHORTCUT (-2)

/* Lockout policy: 5 consecutive fails -> 30s, doubling up to 10 min */
#define FTYPE_LOCKOUT_AFTER     5
#define FTYPE_LOCKOUT_BASE_SEC  30
#define FTYPE_LOCKOUT_MAX_SEC   600

/* BLE & keyboard defaults */
#define FTYPE_BLE_DEVICE_NAME   "Fingertype"
#define FTYPE_WAKE_DELAY_MIN    200
#define FTYPE_WAKE_DELAY_MAX    10000
#define FTYPE_WAKE_DELAY_DEF    800
#define FTYPE_KEY_DELAY_MIN     10
#define FTYPE_KEY_DELAY_MAX     200
#define FTYPE_KEY_DELAY_DEF     25
#define FTYPE_BLE_WAIT_MS       6000

/* Power / two-stage sleep defaults (Scheme B) */
#define FTYPE_IDLE_SLEEP_DEF_SEC 15
#define FTYPE_IDLE_SLEEP_MIN_SEC 15
#define FTYPE_IDLE_SLEEP_MAX_SEC 86400

/* Wi-Fi power policy */
#define FTYPE_WIFI_ON_DEMAND 0  /* Cold boot / BOOT button starts Wi-Fi; touch wake = BLE only */
#define FTYPE_WIFI_ALWAYS    1  /* Start Wi-Fi + EspHub on every wake */

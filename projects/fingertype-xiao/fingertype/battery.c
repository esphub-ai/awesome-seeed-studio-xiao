// SPDX-License-Identifier: MIT
#include "battery.h"
#include "board_config.h"

#include <string.h>

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "battery";

/* GPIO1 on ESP32-S3 is ADC1_CHANNEL_0 */
#define BAT_ADC_UNIT    ADC_UNIT_1
#define BAT_ADC_CHANNEL ADC_CHANNEL_0
#define BAT_ADC_ATTEN   ADC_ATTEN_DB_12

static adc_oneshot_unit_handle_t s_adc_handle = NULL;
static adc_cali_handle_t s_cali_handle = NULL;
static bool s_cali_enabled = false;
static battery_reading_t s_cached = {
    .present = false,
    .pin_mv = 0,
    .bat_mv = 0,
    .percent = 100,
};

esp_err_t battery_init(void)
{
    if (s_adc_handle) {
        return ESP_OK;
    }

    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = BAT_ADC_UNIT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_cfg, &s_adc_handle), TAG, "adc unit init failed");

    adc_oneshot_chan_cfg_t chan_cfg = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = BAT_ADC_ATTEN,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(s_adc_handle, BAT_ADC_CHANNEL, &chan_cfg),
                        TAG, "adc channel config failed");

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = BAT_ADC_UNIT,
        .chan = BAT_ADC_CHANNEL,
        .atten = BAT_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali_handle) == ESP_OK) {
        s_cali_enabled = true;
    }
#endif

    battery_reading_t r = {0};
    (void)battery_read(&r);
    ESP_LOGI(TAG, "Battery monitor ready (cali=%d, present=%d, bat=%u mV, pct=%u%%)",
             s_cali_enabled ? 1 : 0, r.present ? 1 : 0, r.bat_mv, r.percent);
    return ESP_OK;
}

esp_err_t battery_read(battery_reading_t *out)
{
    if (!s_adc_handle) {
        return ESP_ERR_INVALID_STATE;
    }

    int32_t sum_mv = 0;
    int valid = 0;
    for (int i = 0; i < BAT_SAMPLE_COUNT; i++) {
        int raw = 0;
        if (adc_oneshot_read(s_adc_handle, BAT_ADC_CHANNEL, &raw) != ESP_OK) {
            continue;
        }
        int mv = 0;
        if (s_cali_enabled && adc_cali_raw_to_voltage(s_cali_handle, raw, &mv) == ESP_OK) {
            sum_mv += mv;
            valid++;
        } else {
            /* Approximate fallback if eFuse calibration absent: 12dB ~ 3100mV full scale / 4095 */
            sum_mv += (raw * 3100) / 4095;
            valid++;
        }
    }

    if (valid == 0) {
        return ESP_FAIL;
    }

    uint16_t pin_mv = (uint16_t)(sum_mv / valid);
    uint16_t bat_mv = (uint16_t)(((uint32_t)pin_mv * BAT_DIVIDER_NUM) / BAT_DIVIDER_DEN);
    bool present = (bat_mv >= BAT_PRESENT_MIN_MV);

    battery_reading_t r = {
        .present = present,
        .pin_mv = pin_mv,
        .bat_mv = bat_mv,
        .percent = present ? battery_mv_to_percent(bat_mv) : 100,
    };
    s_cached = r;
    if (out) {
        *out = r;
    }
    return ESP_OK;
}

void battery_get_cached(battery_reading_t *out)
{
    if (out) {
        *out = s_cached;
    }
}

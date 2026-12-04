#pragma once

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Configure board LED, BOOT button, and any target-specific radio pins. */
void xiao_blink_hardware_init(void);

/** Start the LED/button task, EspHub commands, and HTTP Web UI on port 80. */
esp_err_t xiao_blink_start(bool tunnel_enabled);

#ifdef __cplusplus
}
#endif

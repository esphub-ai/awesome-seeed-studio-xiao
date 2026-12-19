// SPDX-License-Identifier: MIT
#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t web_ui_start(void);
void web_ui_stop(void);

#ifdef __cplusplus
}
#endif

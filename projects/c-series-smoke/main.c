// SPDX-License-Identifier: MIT
#include "eh_agent.h"
#include "esp_log.h"

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    ESP_LOGI("smoke", "XIAO C-series smoke build running");
}

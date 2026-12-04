#include "eh_agent.h"
#include "esp_err.h"
#include "esp_log.h"
#include "xiao_blink_app.h"

static const char *TAG = "xiao_blink";

void app_main(void)
{
    /* Configure board-specific GPIOs (USER LED, BOOT button, and C6 RF switch) early. */
    xiao_blink_hardware_init();

    ESP_ERROR_CHECK(eh_agent_start());

    /* Enable EspHub on-demand reverse HTTP tunnel (https://<slug>.esphub.sh -> 127.0.0.1:80)
     * before Wi-Fi connects so the initial Hub hello advertises tunnel capability.
     * Boards without PSRAM (such as XIAO ESP32-C6) continue in LAN-only HTTP mode. */
    bool tunnel_enabled = false;
    eh_tunnel_config_t tunnel_cfg = EH_TUNNEL_CONFIG_DEFAULT();
    tunnel_cfg.local_port = 80;
    tunnel_cfg.max_streams = 3;
    esp_err_t terr = eh_tunnel_enable(&tunnel_cfg);
    if (terr == ESP_OK) {
        tunnel_enabled = true;
    } else {
        ESP_LOGW(TAG, "eh_tunnel_enable skipped (%s); continuing LAN-only", esp_err_to_name(terr));
    }

    ESP_ERROR_CHECK(xiao_blink_start(tunnel_enabled));
    ESP_ERROR_CHECK(eh_manage_wifi());
}

#include "eh_agent.h"
#include "esp_err.h"

void edge_agent_main(void);

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    edge_agent_main();
}

#include "eh_agent.h"
#include "esp_err.h"

void lorahub_main(void);

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    lorahub_main();
}

set(upstream "$ENV{LORAHUB_SOURCE}/lorahub/main")
set(sources base64.c parson.c jitqueue.c config_nvs.c wifi.c http_server.c pkt_fwd.c main.c)
list(TRANSFORM sources PREPEND "${upstream}/")
idf_component_register(SRCS ${sources}
    PRIV_INCLUDE_DIRS "${upstream}"
    PRIV_REQUIRES eh_agent liblorahub radio_drivers esp_driver_gpio esp_driver_tsens esp_event
        esp_http_server esp_netif esp_wifi lwip nvs_flash pthread wifi_provisioning protocomm)
set_source_files_properties("${upstream}/main.c" PROPERTIES COMPILE_DEFINITIONS app_main=lorahub_main)

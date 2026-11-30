if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(REQUIRES nvs_flash esp_wifi esp_http_client esp_netif
        esp-tls esp_timer json driver lwip esp_driver_usb_serial_jtag eh_agent)
    return()
endif()

include(FetchContent)
set(ESPHUB_ZCLAW_SUPPORT "${CMAKE_CURRENT_LIST_DIR}")
FetchContent_Declare(zclaw
    URL https://codeload.github.com/tnm/zclaw/tar.gz/e3ad271244c1f2e01f4df6e81c2bab346e95d1b1
    URL_HASH SHA256=ae68dadb662a7f9a48a1d856e5e7be2bd185c49c21aed75a93038adb96bd222a
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${ESPHUB_ZCLAW_SUPPORT}/esphub.patch")
FetchContent_GetProperties(zclaw)
if(NOT zclaw_POPULATED)
    FetchContent_Populate(zclaw)
endif()

include("${zclaw_SOURCE_DIR}/main/CMakeLists.txt")
target_compile_definitions(${COMPONENT_LIB} PRIVATE app_main=zclaw_main)

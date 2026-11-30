cmake_minimum_required(VERSION 3.24)
project(prepare_esp_claw NONE)

include(FetchContent)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(IDF_PY idf.py REQUIRED)

FetchContent_Declare(esp_claw
    URL https://codeload.github.com/espressif/esp-claw/tar.gz/50072775cfa20d7ce25a9b27591d9d7c8b9dbab5
    URL_HASH SHA256=1a533792c9713772ae02397797e77c1caff33a81c806524147c3fecd475bd105
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/esphub.patch"
    SOURCE_SUBDIR application/edge_agent/no-add-subdirectory
)
FetchContent_MakeAvailable(esp_claw)

# Override the IDF 5.5 mqtt component so Claw and eh_agent share one library.
# This upstream release supplies the state API used by Claw's Lua MQTT module.
FetchContent_Declare(esp_mqtt
    URL https://codeload.github.com/espressif/esp-mqtt/tar.gz/1a1e5788a5cf57a0f44a3c6c061407f6c9be1026
    URL_HASH SHA256=22c3c6884fb20963e5db6f56b043e1448a61a85c06c67950406a3766af80aa1f
    SOURCE_DIR "${ESPHUB_WORK_DIR}/mqtt"
    SOURCE_SUBDIR no-add-subdirectory
)
FetchContent_MakeAvailable(esp_mqtt)

set(app "${esp_claw_SOURCE_DIR}/application/edge_agent")
file(WRITE "${app}/esphub-upstream.cmake"
    "list(APPEND EXTRA_COMPONENT_DIRS \"${esp_mqtt_SOURCE_DIR}\")\n")
configure_file("${CMAKE_CURRENT_LIST_DIR}/../main.c" "${app}/main/esphub_entry.c" COPYONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/Kconfig.projbuild" "${app}/main/Kconfig.projbuild" COPYONLY)
execute_process(
    # Match the ESP-IDF 5.5 constraint set used for local dependency resolution.
    COMMAND "${Python3_EXECUTABLE}" -m pip install
        esp-bmgr-assist==0.8.4 idf-component-manager==2.5.2 esp-idf-kconfig==2.5.4
    COMMAND_ERROR_IS_FATAL ANY
)
execute_process(
    COMMAND "${IDF_PY}" gen-bmgr-config -c ./boards -b xiao_esp32s3_sense
    WORKING_DIRECTORY "${app}"
    COMMAND_ERROR_IS_FATAL ANY
)
file(CREATE_LINK "${app}" "${ESPHUB_WORK_DIR}/project" SYMBOLIC)

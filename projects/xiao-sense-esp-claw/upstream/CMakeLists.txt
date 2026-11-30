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

set(app "${esp_claw_SOURCE_DIR}/application/edge_agent")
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

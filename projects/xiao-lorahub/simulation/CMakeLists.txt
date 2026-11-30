cmake_minimum_required(VERSION 3.16)
project(lorahub_host C)
include("../upstream.cmake")

set(main "${lorahub_source_SOURCE_DIR}/lorahub/main")
set(components "${lorahub_source_SOURCE_DIR}/components")
add_executable(capture capture.c "${main}/http_server.c" "${main}/parson.c"
    "${components}/liblorahub/lorahub_aux.c")
target_compile_definitions(capture PRIVATE CONFIG_RADIO_TYPE_SX1262=1)
target_include_directories(capture PRIVATE stubs "${main}" "${components}/liblorahub"
    "${components}/smtc_ral/src" "${components}/radio_drivers/sx126x_driver/src")
target_link_libraries(capture PRIVATE m)

include(FetchContent)
FetchContent_Declare(lorahub_source
    URL https://codeload.github.com/Lora-net/one_channel_hub/tar.gz/0d1023fe11a973421a945aeab7dee1ad7d63a241
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    URL_HASH SHA256=88aa4f6751d9f9c70836e86bc2473382e40381abbd14919a1e2df1b843d6cb97
    PATCH_COMMAND git apply --no-index --whitespace=nowarn "${CMAKE_CURRENT_LIST_DIR}/esphub.patch")
FetchContent_GetProperties(lorahub_source)
if(NOT lorahub_source_POPULATED)
    FetchContent_Populate(lorahub_source)
endif()

# Place the upstream menu in a registered component so both CMake and the
# standalone IDF linker generator see the same Kconfig.
configure_file(
    "${lorahub_source_SOURCE_DIR}/lorahub/main/Kconfig.projbuild"
    "${lorahub_source_SOURCE_DIR}/components/liblorahub/Kconfig.projbuild"
    COPYONLY)

set(ENV{LORAHUB_SOURCE} "${lorahub_source_SOURCE_DIR}")
foreach(component radio_drivers smtc_ral liblorahub)
    list(APPEND EXTRA_COMPONENT_DIRS "${lorahub_source_SOURCE_DIR}/components/${component}")
endforeach()

function(lorahub_driver name url hash)
    FetchContent_Declare(${name}
        URL "${url}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        URL_HASH "SHA256=${hash}"
        SOURCE_DIR "${lorahub_source_SOURCE_DIR}/components/radio_drivers/${name}")
    FetchContent_GetProperties(${name})
    if(NOT ${name}_POPULATED)
        FetchContent_Populate(${name})
    endif()
endfunction()

lorahub_driver(sx126x_driver https://codeload.github.com/Lora-net/sx126x_driver/tar.gz/refs/tags/v2.3.2
    5395eb32cb99f1314bdd4c3fc2c793ad677aaff59b51de0f40ac086e92bc5837)
lorahub_driver(llcc68_driver https://codeload.github.com/Lora-net/llcc68_driver/tar.gz/refs/tags/v2.3.2
    bca3cb049930942dc49f0d90d61b4eda259a613497b9247a09c49c1b3f21a1b1)
lorahub_driver(lr11xx_driver https://codeload.github.com/Lora-net/SWDR001/tar.gz/refs/tags/v2.4.1
    34b46aba6b13998fe29b497c05d3454bcbc7cf42fd54fed50bc21f1f7fe26d22)

cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/src")
set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;sdkconfig.secrets")
set(HAP_PATH "${CMAKE_CURRENT_LIST_DIR}/third_party/esp-homekit-sdk")

list(APPEND EXTRA_COMPONENT_DIRS
    "${HAP_PATH}/components"
    "${HAP_PATH}/components/homekit"
)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(esp32_ambilight)

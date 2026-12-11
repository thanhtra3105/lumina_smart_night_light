cmake_minimum_required(VERSION 3.5)

add_compile_options(-fdiagnostics-color=always)

if(NOT DEFINED ENV{RAIMAKER_PATH})
    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../esp-rainmaker")
        set(ENV{RAIMAKER_PATH} "${CMAKE_CURRENT_LIST_DIR}/../../esp-rainmaker")
    elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../../esp-rainmaker")
        set(ENV{RAIMAKER_PATH} "${CMAKE_CURRENT_LIST_DIR}/../../../esp-rainmaker")
    else()
        message(FATAL_ERROR "Please set RAIMAKER_PATH to esp-rainmaker repo")
    endif()
endif(NOT DEFINED ENV{RAIMAKER_PATH})

set(EXTRA_COMPONENT_DIRS
    ${CMAKE_CURRENT_LIST_DIR}/components/app_wifi
    ${CMAKE_CURRENT_LIST_DIR}/../components/app_storage
    $ENV{RAIMAKER_PATH}/components/esp_rainmaker
    $ENV{RAIMAKER_PATH}/examples/common/rmaker_app_reset
    $ENV{RAIMAKER_PATH}/examples/common/rmaker_app_insights
)

set(PROJECT_VER "1.0.0")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(lightstick)

cmake_minimum_required(VERSION 3.16)

if(P4_IPC_LP_OBSERVER AND COMPONENTS)
    list(APPEND COMPONENTS ulp esp_adc esp_driver_i2s esp_driver_uart)
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(p4linux_loader)


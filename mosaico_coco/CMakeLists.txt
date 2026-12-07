cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED ENV{MOSAICO_BSP_ROOT})
    get_filename_component(MOSAICO_BSP_DEFAULT
        "${CMAKE_CURRENT_LIST_DIR}/../../../esp-mosaico/esp-mosaico-bsp" ABSOLUTE)
    set(ENV{MOSAICO_BSP_ROOT} "${MOSAICO_BSP_DEFAULT}")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(mosaico_coco)

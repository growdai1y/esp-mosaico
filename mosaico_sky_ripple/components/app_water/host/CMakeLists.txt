cmake_minimum_required(VERSION 3.20)
project(water_backend LANGUAGES C)

if(NOT ESP_GSP_COMPONENT_DIR AND DEFINED ENV{ESP_GSP_COMPONENT_DIR})
    set(ESP_GSP_COMPONENT_DIR "$ENV{ESP_GSP_COMPONENT_DIR}")
endif()
if(NOT ESP_GSP_COMPONENT_DIR)
    foreach(candidate IN ITEMS
            "${CMAKE_CURRENT_LIST_DIR}/../../../managed_components/espressif__esp-gsp")
        get_filename_component(candidate "${candidate}" ABSOLUTE)
        if(EXISTS "${candidate}/tools/sim_bridge/CMakeLists.txt")
            set(ESP_GSP_COMPONENT_DIR "${candidate}")
            break()
        endif()
    endforeach()
endif()
if(NOT EXISTS "${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge/CMakeLists.txt")
    message(FATAL_ERROR
        "Install espressif/esp-gsp first, or set ESP_GSP_COMPONENT_DIR")
endif()

add_subdirectory("${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge" sim_bridge)
gsp_add_backend(water_backend
    SOURCES ../app_water.c ../water_model.c ../water_render.c ../water_clock.c ../water_constellation.c ../water_clock_ui.c ../water_timezone.c ../water_region_ui.c ../../../main/water_places_parse.c platform_pc.c
    INCLUDE_DIRECTORIES ../include ../../../main
    SCENES ../ui/main.json)

if(MSVC)
    target_compile_options(water_backend PRIVATE /utf-8)
endif()

if(UNIX)
    target_link_libraries(water_backend PRIVATE m)
endif()
if(WIN32)
    target_link_libraries(water_backend PRIVATE winhttp)
endif()

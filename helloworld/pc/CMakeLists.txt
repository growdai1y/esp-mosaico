cmake_minimum_required(VERSION 3.20)
project(water_backend LANGUAGES C)
if(NOT ESP_GSP_COMPONENT_DIR)
    set(ESP_GSP_COMPONENT_DIR "${CMAKE_CURRENT_LIST_DIR}/../managed_components/espressif__esp-gsp")
endif()
add_executable(water_physics_check ../tools/check_water_physics.c ../main/water_physics.c)
set_target_properties(water_physics_check PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/checks")
target_include_directories(water_physics_check PRIVATE ../main)
if(MSVC)
    target_compile_options(water_physics_check PRIVATE /UNDEBUG)
else()
    target_compile_options(water_physics_check PRIVATE -UNDEBUG)
    target_link_libraries(water_physics_check PRIVATE m)
endif()
add_subdirectory("${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge" sim_bridge)
gsp_add_backend(water_backend
    SOURCES ../main/water_ui.c ../main/water_settings.c ../main/water_physics.c platform_pc.c
    INCLUDE_DIRECTORIES ../main "${CMAKE_CURRENT_LIST_DIR}/../build-preview/generated-ui"
    SCENES ../build-preview/generated-ui/main.json)
if(NOT MSVC)
    target_link_libraries(water_backend PRIVATE m)
endif()

target_compile_definitions(water_backend PRIVATE WATER_GLYPH_PATH="${CMAKE_CURRENT_LIST_DIR}/../build-preview/generated-ui/water_glyphs.bin")

if(MSVC)
    target_compile_options(water_backend PRIVATE /utf-8)
endif()

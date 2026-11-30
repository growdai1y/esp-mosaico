cmake_minimum_required(VERSION 3.16)

# Use the ESP-IDF installation selected for this project.
if(NOT DEFINED ENV{IDF_PATH})
    message(FATAL_ERROR "Run C:/dev/esp-mosaico/activate.ps1 first")
endif()
set(IDF_TARGET "esp32s31" CACHE STRING "Mosaico chip")

# configdep 0.2.3 misreads Windows paths containing spaces ("10 projects").
# Normal compiler dependency tracking works without this optional accelerator.
set(CONFIGDEP_ENABLE OFF CACHE BOOL "Use standard compiler dependencies" FORCE)

# Keep the generated sdkconfig inside the build directory.
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Build this app and its dependencies, rather than every IDF component.
idf_build_set_property(MINIMAL_BUILD ON)
project(mosaico_helloworld)

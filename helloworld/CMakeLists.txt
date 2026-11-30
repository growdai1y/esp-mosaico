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

# GCC's Windows include search may exceed MAX_PATH before normalising its
# internal ../../ prefixes. Supply the same target headers via a canonical path.
if(CMAKE_HOST_WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" "@${CMAKE_BINARY_DIR}/toolchain/cxxflags" -print-multi-directory
        OUTPUT_VARIABLE cxx_multidir OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE multidir_result)
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -dumpversion
        OUTPUT_VARIABLE cxx_version OUTPUT_STRIP_TRAILING_WHITESPACE)
    get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(compiler_root "${compiler_bin}/.." ABSOLUTE)
    set(cxx_target_headers "${compiler_root}/riscv32-esp-elf/include/c++/${cxx_version}/riscv32-esp-elf/${cxx_multidir}")
    if(multidir_result EQUAL 0 AND EXISTS "${cxx_target_headers}/bits/error_constants.h")
        idf_build_set_property(CXX_COMPILE_OPTIONS "-isystem${cxx_target_headers}" APPEND)
    endif()
endif()

cmake_minimum_required(VERSION 3.20)

project(StepMania)

include(StepmaniaCore.cmake)

if(WIN32 AND SM_WIN32_ARCH STREQUAL "arm64")
  add_compile_definitions(
    "MBEDTLS_USER_CONFIG_FILE=\"${CMAKE_SOURCE_DIR}/extern/mbedtls_msvc_arm64.h\"")
endif()

# The external libraries need to be included.
add_subdirectory(extern)

# The internal libraries and eventual executable to be used.
add_subdirectory(src)

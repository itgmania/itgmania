set(SM_FFMPEG_CACHE_DIR "" CACHE PATH "Optional directory to reuse or populate prebuilt FFmpeg libraries and headers.")
if(SM_FFMPEG_CACHE_DIR)
  get_filename_component(_SM_FFMPEG_CACHE_ABS "${SM_FFMPEG_CACHE_DIR}" ABSOLUTE)
  if(EXISTS "${_SM_FFMPEG_CACHE_ABS}/lib/libavformat.a"
     AND EXISTS "${_SM_FFMPEG_CACHE_ABS}/lib/libavcodec.a"
     AND EXISTS "${_SM_FFMPEG_CACHE_ABS}/lib/libswscale.a"
     AND EXISTS "${_SM_FFMPEG_CACHE_ABS}/lib/libavutil.a"
     AND EXISTS "${_SM_FFMPEG_CACHE_ABS}/include/libavformat/avformat.h")
    message(STATUS "Using cached FFmpeg build from ${_SM_FFMPEG_CACHE_ABS}")
    add_custom_target("ffmpeg")
    set(SM_FFMPEG_LIB "${_SM_FFMPEG_CACHE_ABS}/lib")
    set(SM_FFMPEG_INCLUDE "${_SM_FFMPEG_CACHE_ABS}/include")
    return()
  endif()
endif()

set(SM_FFMPEG_SRC_DIR "${SM_EXTERN_DIR}/ffmpeg")
set(SM_FFMPEG_CONFIGURE_EXE "${SM_FFMPEG_SRC_DIR}/configure")

list(APPEND FFMPEG_CONFIGURE
            "${SM_FFMPEG_CONFIGURE_EXE}"
            "--disable-autodetect"
            "--disable-avdevice"
            "--disable-avfilter"
            "--disable-debug"
            "--disable-devices"
            "--disable-doc"
            "--disable-dwt"
            "--disable-encoders"
            "--disable-faan"
            "--disable-filters"
            "--disable-hwaccels"
            "--disable-iamf"
            "--disable-iconv"
            "--disable-lsp"
            "--disable-muxers"
            "--disable-network"
            "--disable-pixelutils"
            "--disable-programs"
            "--disable-protocols"
            "--disable-swresample"
            "--disable-unstable"
            "--enable-gpl"
            "--enable-pthreads"
            "--enable-static"
            "--enable-version3"
            "--enable-zlib"
            "--prefix=/")

set(FFMPEG_CC "${CMAKE_C_COMPILER}")
set(FFMPEG_CXX "${CMAKE_CXX_COMPILER}")
if(CMAKE_C_COMPILER_LAUNCHER)
  string(REPLACE ";" " " FFMPEG_C_LAUNCHER "${CMAKE_C_COMPILER_LAUNCHER}")
  set(FFMPEG_CC "${FFMPEG_C_LAUNCHER} ${FFMPEG_CC}")
endif()
if(CMAKE_CXX_COMPILER_LAUNCHER)
  string(REPLACE ";" " " FFMPEG_CXX_LAUNCHER "${CMAKE_CXX_COMPILER_LAUNCHER}")
  set(FFMPEG_CXX "${FFMPEG_CXX_LAUNCHER} ${FFMPEG_CXX}")
endif()
list(APPEND FFMPEG_CONFIGURE "--cc=${FFMPEG_CC}" "--cxx=${FFMPEG_CXX}")

if(CMAKE_C_FLAGS)
  list(APPEND FFMPEG_CONFIGURE "--extra-cflags=${CMAKE_C_FLAGS}")
endif()
if(CMAKE_CXX_FLAGS)
  list(APPEND FFMPEG_CONFIGURE "--extra-cxxflags=${CMAKE_CXX_FLAGS}")
endif()
if(CMAKE_EXE_LINKER_FLAGS)
  list(APPEND FFMPEG_CONFIGURE "--extra-ldflags=${CMAKE_EXE_LINKER_FLAGS}")
endif()

# Use ITGmania's bundled extern/zlib so FFmpeg does not rely on an undeclared
# system zlib installation.
list(APPEND FFMPEG_CONFIGURE
            "--extra-cflags=-I${SM_EXTERN_DIR}/zlib"
            "--extra-ldflags=-L$<TARGET_FILE_DIR:zlib>")

if(CMAKE_POSITION_INDEPENDENT_CODE)
  list(APPEND FFMPEG_CONFIGURE "--enable-pic")
endif()

if(MACOSX)
  list(APPEND FFMPEG_CONFIGURE "--enable-cross-compile")
  list(APPEND FFMPEG_CONFIGURE "--extra-cflags=-mmacosx-version-min=11")
  if(CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    list(APPEND FFMPEG_CONFIGURE "--arch=arm64" "--extra-cflags=-arch arm64" "--extra-ldflags=-arch arm64")
  elseif(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
    list(APPEND FFMPEG_CONFIGURE "--arch=x86_64" "--extra-cflags=-arch x86_64" "--extra-ldflags=-arch x86_64")
  else()
    message(FATAL_ERROR
      "Unsupported macOS architecture: ${CMAKE_OSX_ARCHITECTURES}, set CMAKE_OSX_ARCHITECTURES to either arm64 or x86_64"
    )
  endif()
endif()

if(NOT WITH_EXTERNAL_WARNINGS)
  list(APPEND FFMPEG_CONFIGURE "--extra-cflags=-w")
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode" OR CMAKE_GENERATOR MATCHES "Ninja")
  if(DEFINED ENV{CMAKE_BUILD_PARALLEL_LEVEL})
    set(NUM_CORES $ENV{CMAKE_BUILD_PARALLEL_LEVEL})
  else()
    cmake_host_system_information(RESULT NUM_CORES QUERY NUMBER_OF_LOGICAL_CORES)
  endif()
  list(APPEND SM_FFMPEG_MAKE "make" "-j${NUM_CORES}")
else()
  list(APPEND SM_FFMPEG_MAKE $(MAKE))
endif()
if(SM_FFMPEG_CACHE_DIR)
  list(APPEND SM_FFMPEG_MAKE "&&" "make" "DESTDIR=${_SM_FFMPEG_CACHE_ABS}" "install")
  set(_SM_FFMPEG_BYPRODUCT_DIR "${_SM_FFMPEG_CACHE_ABS}")
else()
  list(APPEND SM_FFMPEG_MAKE "&&" "make" "DESTDIR=./dest" "install")
  set(_SM_FFMPEG_BYPRODUCT_DIR "<BINARY_DIR>/dest")
endif()

externalproject_add("ffmpeg"
                    SOURCE_DIR "${SM_FFMPEG_SRC_DIR}"
                    CONFIGURE_COMMAND ${FFMPEG_CONFIGURE}
                    BUILD_COMMAND "${SM_FFMPEG_MAKE}"
                    UPDATE_COMMAND ""
                    INSTALL_COMMAND ""
                    TEST_COMMAND ""
                    BUILD_BYPRODUCTS
                      "${_SM_FFMPEG_BYPRODUCT_DIR}/lib/libavformat.a"
                      "${_SM_FFMPEG_BYPRODUCT_DIR}/lib/libavcodec.a"
                      "${_SM_FFMPEG_BYPRODUCT_DIR}/lib/libswscale.a"
                      "${_SM_FFMPEG_BYPRODUCT_DIR}/lib/libavutil.a")

if(SM_FFMPEG_CACHE_DIR)
  set(SM_FFMPEG_LIB "${_SM_FFMPEG_CACHE_ABS}/lib")
  set(SM_FFMPEG_INCLUDE "${_SM_FFMPEG_CACHE_ABS}/include")
else()
  externalproject_get_property("ffmpeg" BINARY_DIR)
  set(SM_FFMPEG_LIB ${BINARY_DIR}/dest/lib)
  set(SM_FFMPEG_INCLUDE ${BINARY_DIR}/dest/include)
endif()

if(WIN32 AND SM_WIN32_ARCH STREQUAL "arm64")
  set(MBEDTLS_USER_CONFIG_FILE
      "${CMAKE_SOURCE_DIR}/extern/mbedtls_msvc_arm64.h"
      CACHE FILEPATH "Mbed TLS user config file" FORCE)
endif()

include(CMakeProject-hidapi.cmake)
include(CMakeProject-lua.cmake)
include(CMakeProject-glew.cmake)
include(CMakeProject-json.cmake)
include(CMakeProject-mad.cmake)
include(CMakeProject-zlib.cmake)
if(TARGET ffmpeg)
  set_target_properties("zlib" PROPERTIES OUTPUT_NAME "z")
  add_dependencies(ffmpeg "zlib")
endif()
include(CMakeProject-ogg.cmake)
include(CMakeProject-vorbis.cmake)
include(CMakeProject-vorbisfile.cmake)
include(CMakeProject-pcre.cmake)
include(CMakeProject-tomcrypt.cmake)
include(CMakeProject-tommath.cmake)

if(WIN32 AND SM_WIN32_ARCH STREQUAL "arm64")
  target_compile_definitions(tomcrypt PUBLIC ENDIAN_LITTLE ENDIAN_64BITS)
  target_compile_definitions(tommath PUBLIC ENDIAN_LITTLE ENDIAN_64BITS)
endif()

include(CMakeProject-stb_image.cmake)
include(CMakeProject-stb_image_write.cmake)
include(CMakeProject-ixwebsocket.cmake)
include(CMakeProject-miniz.cmake)
include(CMakeProject-aubio.cmake)
include(CMakeProject-gtest.cmake)
include(CMakeProject-libsamplerate.cmake)

# External projects
include(CMakeProject-libusb.cmake)

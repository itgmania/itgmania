if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libtomcrypt/sources.cmake")
  include("libtomcrypt/sources.cmake")
  list(TRANSFORM SOURCES PREPEND "libtomcrypt/" OUTPUT_VARIABLE TOMCRYPT_SRC)
  list(TRANSFORM PUBLIC_HEADERS PREPEND "libtomcrypt/" OUTPUT_VARIABLE TOMCRYPT_HPP)
  unset(SOURCES)
  unset(PUBLIC_HEADERS)
  unset(PRIVATE_HEADERS)
else()
  file(GLOB_RECURSE TOMCRYPT_SRC CONFIGURE_DEPENDS "libtomcrypt/src/*.c")
  # Table files are #included directly by their parent source files in v1.18.2
  list(FILTER TOMCRYPT_SRC EXCLUDE REGEX "/(aes_tab|safer_tab|twofish_tab|whirltab|sober128tab)\\.c$")
  file(GLOB TOMCRYPT_HPP CONFIGURE_DEPENDS "libtomcrypt/src/headers/*.h")
endif()

source_group("" FILES ${TOMCRYPT_SRC} ${TOMCRYPT_HPP})

add_library("tomcrypt" STATIC ${TOMCRYPT_SRC} ${TOMCRYPT_HPP})

set_property(TARGET "tomcrypt" PROPERTY FOLDER "External Libraries")

# Required since building from the source.
target_compile_definitions("tomcrypt" PRIVATE LTC_SOURCE)

# Required since tommath is a dependency.
target_compile_definitions("tomcrypt" PUBLIC LTM_DESC)

# This was defined behind an always active block.
target_compile_definitions("tomcrypt" PRIVATE LTC_DEVRANDOM)

# Common formulas used by our app.
target_compile_definitions("tomcrypt" PRIVATE LTC_SHA256)
target_compile_definitions("tomcrypt" PRIVATE LTC_SHA1)
target_compile_definitions("tomcrypt" PRIVATE LTC_MD5)

# Use the full AES encryption items.
target_compile_definitions("tomcrypt" PRIVATE LTC_YARROW)
target_compile_definitions("tomcrypt" PRIVATE LTC_YARROW_AES=3)

# Other definitions we used in the past, but whose meanings are not clear.
target_compile_definitions("tomcrypt" PRIVATE LTC_NO_PKCS)
target_compile_definitions("tomcrypt" PRIVATE LTC_PKCS_1)
target_compile_definitions("tomcrypt" PRIVATE LTC_DER)
target_compile_definitions("tomcrypt" PRIVATE LTC_NO_MODES)
target_compile_definitions("tomcrypt" PRIVATE LTC_ECB_MODE)
target_compile_definitions("tomcrypt" PRIVATE LTC_CBC_MODE)
target_compile_definitions("tomcrypt" PRIVATE LTC_CTR_MODE)
target_compile_definitions("tomcrypt" PRIVATE LTC_NO_HASHES)
target_compile_definitions("tomcrypt" PRIVATE LTC_NO_MACS) # no MAC (message authentication code) support
target_compile_definitions("tomcrypt" PRIVATE LTC_NO_PRNGS)
target_compile_definitions("tomcrypt" PRIVATE LTC_RNG_GET_BYTES)
target_compile_definitions("tomcrypt" PRIVATE LTC_RNG_MAKE_PRNG)
target_compile_definitions("tomcrypt" PRIVATE LTC_TRY_URANDOM_FIRST)
target_compile_definitions("tomcrypt" PRIVATE LTC_NO_PK)
target_compile_definitions("tomcrypt" PRIVATE LTC_MRSA)
target_compile_definitions("tomcrypt" PRIVATE LTC_NO_PROTOTYPES)

if(WITH_PORTABLE_TOMCRYPT)
  target_compile_definitions("tomcrypt" PRIVATE LTC_NO_ASM)
endif()
if(WITH_NO_ROLC_TOMCRYPT)
  target_compile_definitions("tomcrypt" PRIVATE LTC_NO_ROLC)
endif()

# Fixes build failures due to clang warnings
# See itgmania/itgmania#107 for details
# TODO(teejusb/natano): Remove these two lines once these issues have been fixed upstream.
set_property(TARGET "tomcrypt" PROPERTY C_STANDARD 90)
set_property(TARGET "tomcrypt" PROPERTY C_STANDARD_REQUIRED ON)
if(APPLE)
  set_property(TARGET "tomcrypt" PROPERTY XCODE_ATTRIBUTE_GCC_NO_COMMON_BLOCKS "YES")
endif()
if(MSVC)
  target_compile_definitions("tomcrypt" PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

disable_project_warnings("tomcrypt")

target_link_libraries("tomcrypt" "tommath")

target_include_directories("tomcrypt" PUBLIC "libtomcrypt/src/headers")

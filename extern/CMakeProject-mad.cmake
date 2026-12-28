if(ENDIAN_BIG)
  set(WORDS_BIGENDIAN 1)
endif()

include(CheckTypeSize)
check_type_size(int SIZEOF_INT)
check_type_size(long SIZEOF_LONG)
check_type_size("long long" SIZEOF_LONG_LONG)

configure_file("config.mad.in.h" "libmad/config.h")

file(GLOB MAD_SRC CONFIGURE_DEPENDS "libmad/*.c")
list(FILTER MAD_SRC EXCLUDE REGEX "/minimad\\.c$")

file(GLOB MAD_HPP CONFIGURE_DEPENDS "libmad/*.h")
list(APPEND MAD_HPP "${CMAKE_CURRENT_BINARY_DIR}/libmad/config.h")
list(REMOVE_DUPLICATES MAD_HPP)

file(GLOB MAD_DAT CONFIGURE_DEPENDS "libmad/*.dat")

source_group("Source Files" FILES ${MAD_SRC})
source_group("Header Files" FILES ${MAD_HPP})
source_group("Data Files" FILES ${MAD_DAT})

add_library("mad" STATIC ${MAD_SRC} ${MAD_HPP} ${MAD_DAT})

set_property(TARGET "mad" PROPERTY FOLDER "External Libraries")

disable_project_warnings("mad")

target_compile_definitions("mad" PRIVATE $<$<CONFIG:Debug>:DEBUG>)
target_compile_definitions("mad" PRIVATE HAVE_CONFIG_H)

if(MSVC)
  target_compile_definitions("mad" PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_definitions("mad" PRIVATE $<$<CONFIG:Debug>:FPM_64BIT>)
  target_compile_definitions("mad" PRIVATE $<$<CONFIG:Release>:FPM_64BIT>)
  target_compile_definitions("mad" PRIVATE $<$<CONFIG:MinSizeRel>:FPM_64BIT>)
  target_compile_definitions("mad" PRIVATE $<$<CONFIG:RelWithDebInfo>:FPM_64BIT>)
  target_compile_definitions("mad" PRIVATE inline=__inline)
else()
  target_compile_definitions("mad" PRIVATE FPM_64BIT=1)
endif()

target_include_directories("mad" PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/libmad")
target_include_directories("mad" PUBLIC "libmad")

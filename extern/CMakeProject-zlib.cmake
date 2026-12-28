file(GLOB ZLIB_SRC CONFIGURE_DEPENDS "zlib/*.c")
file(GLOB ZLIB_HPP CONFIGURE_DEPENDS "zlib/*.h")

source_group("" FILES ${ZLIB_SRC} ${ZLIB_HPP})

add_library("zlib" STATIC ${ZLIB_SRC} ${ZLIB_HPP})
add_library(ZLIB::ZLIB ALIAS zlib)

set_property(TARGET "zlib" PROPERTY FOLDER "External Libraries")

# Fixes clang build failures
# See itgmania/itgmania#107 for details
# TODO(teejusb/natano): Remove these two lines once these issues have been fixed upstream.
set_property(TARGET "zlib" PROPERTY C_STANDARD 90)
set_property(TARGET "zlib" PROPERTY C_STANDARD_REQUIRED ON)

disable_project_warnings("zlib")

if(MSVC)
  target_compile_definitions("zlib" PRIVATE _MBCS)
endif(MSVC)

target_include_directories("zlib" PUBLIC "zlib")

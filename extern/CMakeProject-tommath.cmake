if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libtommath/sources.cmake")
  include("libtommath/sources.cmake")
  list(TRANSFORM SOURCES PREPEND "libtommath/" OUTPUT_VARIABLE TOMMATH_SRC)
  list(TRANSFORM HEADERS PREPEND "libtommath/" OUTPUT_VARIABLE TOMMATH_HPP)
  unset(SOURCES)
  unset(HEADERS)
else()
  file(GLOB TOMMATH_SRC CONFIGURE_DEPENDS "libtommath/bn_*.c")
  file(GLOB TOMMATH_HPP CONFIGURE_DEPENDS "libtommath/tommath*.h")
endif()

source_group("" FILES ${TOMMATH_SRC} ${TOMMATH_HPP})

add_library("tommath" STATIC ${TOMMATH_SRC} ${TOMMATH_HPP})

set_property(TARGET "tommath" PROPERTY FOLDER "External Libraries")

# tommath 1.2.0 depends on dead code elimination
if(MSVC)
  # with MSVC the only way I could find to enable dead code elimination is to
  # enable optimization altogether. This requires to disable RTC (run-time
  # error checks) though, because those two options are not compatible.
  string(REGEX REPLACE "/RTC1" "" CMAKE_C_FLAGS_DEBUG ${CMAKE_C_FLAGS_DEBUG})
  target_compile_options("tommath" PRIVATE "/Ox")
else()
  target_compile_options("tommath" PRIVATE "-Og")
endif()

disable_project_warnings("tommath")

target_include_directories("tommath" PUBLIC "libtommath")

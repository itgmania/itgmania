set(AUBIO_DIR "aubio/src")

file(GLOB AUBIO_SRC CONFIGURE_DEPENDS
  "${AUBIO_DIR}/*.c"
  "${AUBIO_DIR}/onset/*.c"
  "${AUBIO_DIR}/spectral/*.c"
  "${AUBIO_DIR}/temporal/*.c"
  "${AUBIO_DIR}/utils/*.c")

file(GLOB_RECURSE AUBIO_HPP CONFIGURE_DEPENDS "${AUBIO_DIR}/*.h")

source_group("" FILES ${AUBIO_SRC} ${AUBIO_HPP})

add_library("aubio" STATIC ${AUBIO_SRC} ${AUBIO_HPP})

set_property(TARGET "aubio" PROPERTY FOLDER "External Libraries")

disable_project_warnings("aubio")

target_compile_definitions("aubio" PRIVATE HAVE_STDLIB_H
                                           HAVE_STDIO_H
                                           HAVE_MATH_H
                                           HAVE_STRING_H
                                           HAVE_ERRNO_H
                                           HAVE_LIMITS_H
                                           HAVE_STDARG_H
                                           HAVE_C99_VARARGS_MACROS)

if(MSVC)
  target_compile_definitions("aubio" PRIVATE _CRT_SECURE_NO_WARNINGS)
endif(MSVC)

if(NOT WIN32)
  target_link_libraries("aubio" m)
endif()

target_include_directories("aubio" PUBLIC "${AUBIO_DIR}")

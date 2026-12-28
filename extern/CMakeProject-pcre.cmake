configure_file("config.pcre.in.h" "pcre/config.h" COPYONLY)
configure_file("pcre/pcre.h.generic" "pcre/pcre.h" COPYONLY)
configure_file("pcre/pcre_chartables.c.dist" "pcre/pcre_chartables.c" COPYONLY)

file(GLOB PCRE_SRC CONFIGURE_DEPENDS "pcre/pcre_*.c")
list(FILTER PCRE_SRC EXCLUDE REGEX "/(pcre_jit_test|pcre_printint)\\.c$")
list(APPEND PCRE_SRC "${CMAKE_CURRENT_BINARY_DIR}/pcre/pcre_chartables.c")
list(REMOVE_DUPLICATES PCRE_SRC)

set(PCRE_HPP "pcre/pcre_internal.h"
             "${CMAKE_CURRENT_BINARY_DIR}/pcre/pcre.h"
             "pcre/ucp.h")

source_group("" FILES ${PCRE_SRC} ${PCRE_HPP})

add_library("pcre" STATIC ${PCRE_SRC} ${PCRE_HPP})

set_property(TARGET "pcre" PROPERTY FOLDER "External Libraries")

disable_project_warnings("pcre")

target_compile_definitions("pcre" PRIVATE HAVE_CONFIG_H)
target_compile_definitions("pcre" PUBLIC PCRE_STATIC)

target_include_directories("pcre" PUBLIC
  "pcre"
  "${CMAKE_CURRENT_BINARY_DIR}/pcre"
)

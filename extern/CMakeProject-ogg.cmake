configure_file("config.ogg.types.in.h" "ogg/ogg/config_types.h")

file(GLOB OGG_SRC CONFIGURE_DEPENDS "ogg/src/*.c")
file(GLOB OGG_HPP CONFIGURE_DEPENDS "ogg/include/ogg/*.h")
list(APPEND OGG_HPP "${CMAKE_CURRENT_BINARY_DIR}/ogg/ogg/config_types.h")
list(REMOVE_DUPLICATES OGG_HPP)

source_group("Source Files" FILES ${OGG_SRC})
source_group("Header Files" FILES ${OGG_HPP})

add_library("ogg" STATIC ${OGG_SRC} ${OGG_HPP})

set_property(TARGET "ogg" PROPERTY FOLDER "External Libraries")

disable_project_warnings("ogg")

target_include_directories("ogg" PUBLIC
  "ogg/include"
  "${CMAKE_CURRENT_BINARY_DIR}/ogg"
)

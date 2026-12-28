file(GLOB VORBIS_SRC CONFIGURE_DEPENDS "vorbis/lib/*.c")
# Exclude standalone dev utilities, debug memory tracker, and vorbisfile (built as a separate target).
list(FILTER VORBIS_SRC EXCLUDE REGEX "/(barkmel|misc|psytune|tone|vorbisfile)\\.c$")

file(GLOB_RECURSE VORBIS_HPP CONFIGURE_DEPENDS
  "vorbis/lib/*.h"
  "vorbis/include/vorbis/*.h")

source_group("Source Files" FILES ${VORBIS_SRC})
source_group("Header Files" FILES ${VORBIS_HPP})

add_library("vorbis" STATIC ${VORBIS_SRC} ${VORBIS_HPP})

set_property(TARGET "vorbis" PROPERTY FOLDER "External Libraries")

disable_project_warnings("vorbis")

target_include_directories("vorbis" PUBLIC
  "ogg"
  "vorbis/lib"
  "vorbis/include"
)

target_link_libraries("vorbis" "ogg")

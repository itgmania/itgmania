# Resolve find_package(ZLIB) to ITGmania's in-tree zlib target when available.
if(TARGET zlib)
  set(ZLIB_FOUND TRUE)
  set(ZLIB_LIBRARIES zlib)
  get_target_property(ZLIB_INCLUDE_DIRS zlib INTERFACE_INCLUDE_DIRECTORIES)
  if(NOT TARGET ZLIB::ZLIB)
    add_library(ZLIB::ZLIB ALIAS zlib)
  endif()
  return()
endif()

include("${CMAKE_ROOT}/Modules/FindZLIB.cmake")

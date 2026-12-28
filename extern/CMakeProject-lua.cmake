file(GLOB LUA_SRC CONFIGURE_DEPENDS "lua-5.1/src/*.c")
list(FILTER LUA_SRC EXCLUDE REGEX "/(lua|luac|print)\\.c$")

file(GLOB LUA_HPP CONFIGURE_DEPENDS "lua-5.1/src/*.h")

source_group("" FILES ${LUA_SRC})
source_group("" FILES ${LUA_HPP})

add_library("lua-5.1" STATIC ${LUA_SRC} ${LUA_HPP})

set_property(TARGET "lua-5.1" PROPERTY FOLDER "External Libraries")

# include_directories(src)

if(MSVC)
  target_compile_definitions("lua-5.1" PRIVATE _CRT_SECURE_NO_WARNINGS)
  set_source_files_properties(${LUA_SRC} PROPERTIES LANGUAGE CXX)
endif(MSVC)

disable_project_warnings("lua-5.1")

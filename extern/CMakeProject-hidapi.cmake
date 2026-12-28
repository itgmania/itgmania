set(BUILD_SHARED_LIBS OFF)
set(HIDAPI_INSTALL_TARGETS OFF)
set(HIDAPI_WITH_TESTS OFF)
set(HIDAPI_WITH_LIBUSB OFF)
set(HIDAPI_WITH_HIDRAW ON)
set(HIDAPI_PRINT_VERSION OFF)
set(HIDAPI_BUILD_PP_DATA_DUMP OFF)
set(HIDAPI_BUILD_HIDTEST OFF)

add_subdirectory("hidapi")

get_target_property(_hidapi_target hidapi::hidapi ALIASED_TARGET)
set_property(TARGET "${_hidapi_target}" PROPERTY FOLDER "External Libraries")
disable_project_warnings("${_hidapi_target}")

if(MSVC)
  target_compile_definitions("${_hidapi_target}" PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

if(NOT TARGET hidapi)
  add_library(hidapi ALIAS "${_hidapi_target}")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

if(MSVC)
  # Add the mapconv program of the past to allow for debugging information.
  include("CMakeProject-mapconv.cmake")
  if(WITH_TEXTURE_GENERATOR OR WITH_FULL_RELEASE)
    include("CMakeProject-texture.cmake")
  endif()
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  set(CMAKE_XCODE_GENERATE_SCHEME ON)
endif()

# Keep the module path local for easier grabbing.
set(CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR})

# Main project is below.

include(CMakeData-arch.cmake)
include(CMakeData-rage.cmake)
include(CMakeData-os.cmake)
include(CMakeData-actor.cmake)
include(CMakeData-screen.cmake)
include(CMakeData-data.cmake)
include(CMakeData-file-types.cmake)
include(CMakeData-globals.cmake)
include(CMakeData-singletons.cmake)

list(APPEND SMDATA_ALL_FILES_SRC
            ${SMDATA_GLOBAL_FILES_SRC}
            ${SMDATA_GLOBAL_SINGLETON_SRC}
            ${SMDATA_ALL_ACTORS_SRC}
            ${SMDATA_ALL_ARCH_SRC}
            ${SMDATA_ALL_DATA_SRC}
            ${SMDATA_ALL_RAGE_SRC}
            ${SMDATA_ALL_SCREENS_SRC}
            ${SMDATA_OS_SRC}
            ${SMDATA_FILE_TYPES_SRC})
list(APPEND SMDATA_ALL_FILES_HPP
            ${SMDATA_GLOBAL_FILES_HPP}
            ${SMDATA_GLOBAL_SINGLETON_HPP}
            ${SMDATA_ALL_ACTORS_HPP}
            ${SMDATA_ALL_ARCH_HPP}
            ${SMDATA_ALL_DATA_HPP}
            ${SMDATA_ALL_RAGE_HPP}
            ${SMDATA_ALL_SCREENS_HPP}
            ${SMDATA_OS_HPP}
            ${SMDATA_FILE_TYPES_HPP})

if(APPLE)
  set(SM_ENTRYPOINT_SRC "archutils/Darwin/SMMain.mm")
  set(SM_EXECUTABLE_OPTIONS MACOSX_BUNDLE)
elseif(WIN32)
  set(SM_ENTRYPOINT_SRC "Main.cpp" "archutils/Win32/arch_setup.cpp")
  set(SM_EXECUTABLE_OPTIONS "")
else()
  set(SM_ENTRYPOINT_SRC "Main.cpp")
  set(SM_EXECUTABLE_OPTIONS "")
endif()
source_group("Entry Point" FILES ${SM_ENTRYPOINT_SRC})

function(sm_copy_runtime_libraries target)
  if(WIN32)
    add_custom_command(TARGET "${target}" POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              ${SM_FFMPEG_WIN32_DLL_FILES}
              "$<TARGET_FILE_DIR:${target}>"
      COMMENT "Copying FFmpeg runtime DLLs"
      VERBATIM)
  endif()
endfunction()

if(MSVC OR APPLE)
  set(SM_NAME_RELEASE "ITGmania")
  set(SM_NAME_DEBUG "ITGmania-debug")
  set(SM_NAME_MINSIZEREL "ITGmania-min-size")
  set(SM_NAME_RELWITHDEBINFO "ITGmania-release-symbols")
else()
  set(SM_NAME_RELEASE "itgmania")
  set(SM_NAME_DEBUG "itgmania-debug")
  set(SM_NAME_MINSIZEREL "itgmania-min-size")
  set(SM_NAME_RELWITHDEBINFO "itgmania-release-symbols")
endif()

add_library(itgmania_core OBJECT
            ${SMDATA_ALL_FILES_SRC}
            ${SMDATA_ALL_FILES_HPP})

add_executable("${SM_EXE_NAME}" ${SM_EXECUTABLE_OPTIONS}
               ${SM_ENTRYPOINT_SRC}
               ${SM_WINDOWS_RESOURCE_SRC})

target_link_libraries("${SM_EXE_NAME}" PRIVATE itgmania_core)

include("${SM_CMAKE_DIR}/DiscordSDK.cmake")
sm_copy_discord_runtime("${SM_EXE_NAME}")

set_target_properties("${SM_EXE_NAME}"
                      PROPERTIES OUTPUT_NAME "${SM_NAME_RELEASE}"
                                 RELEASE_OUTPUT_NAME "${SM_NAME_RELEASE}"
                                 DEBUG_OUTPUT_NAME "${SM_NAME_DEBUG}"
                                 MINSIZEREL_OUTPUT_NAME "${SM_NAME_MINSIZEREL}"
                                 RELWITHDEBINFO_OUTPUT_NAME "${SM_NAME_RELWITHDEBINFO}")

if(WITH_PORTABLE_TOMCRYPT)
  target_compile_definitions(itgmania_core PUBLIC LTC_NO_ASM)
endif()
if(WITH_NO_ROLC_TOMCRYPT)
  target_compile_definitions(itgmania_core PUBLIC LTC_NO_ROLC)
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
  target_compile_options(mbedcrypto PRIVATE -Wno-shorten-64-to-32)
endif()

# Compilation flags per project here.
target_compile_definitions(itgmania_core PUBLIC $<$<CONFIG:Debug>:DEBUG>)
target_compile_definitions(itgmania_core PUBLIC $<$<CONFIG:Release>:RELEASE>)
target_compile_definitions(itgmania_core PUBLIC $<$<CONFIG:MinSizeRel>:MINSIZEREL>)
target_compile_definitions(itgmania_core PUBLIC
                           $<$<CONFIG:RelWithDebInfo>:RELWITHDEBINFO>)

# For Apple Clang, CMAKE_<LANG>_COMPILER_ID will be set to AppleClang instead of Clang.
if (POLICY CMP0025)
  cmake_policy(SET CMP0025 NEW)
endif()

target_compile_options(itgmania_core PUBLIC
  $<$<CXX_COMPILER_ID:GNU>:
  -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wno-unknown-pragmas -Werror=type-limits>
  $<$<CXX_COMPILER_ID:Clang>:
    -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wno-unknown-pragmas -Wno-undefined-var-template>
  $<$<CXX_COMPILER_ID:AppleClang>:
    -Wall -Wextra -Wno-unused -Wno-unused-parameter -Wno-unknown-pragmas -Wno-undefined-var-template -Wno-deprecated-declarations -Wno-unused-command-line-argument>
  $<$<CXX_COMPILER_ID:MSVC>:
    /W4 /wd4100 /wd4189 /wd4201 /wd4244 /wd4267 /wd4702>
)

set(SM_EXTRA_COMPILE_OPTIONS "")

if(WITH_SSE2)
  if(MSVC)
    if(SM_WIN32_ARCH MATCHES "x86")
      list(APPEND SM_EXTRA_COMPILE_OPTIONS /arch:SSE2)
    endif()
  elseif(APPLE)
    set(_SM_APPLE_ARCH "${CMAKE_OSX_ARCHITECTURES}")
    if(NOT _SM_APPLE_ARCH)
      set(_SM_APPLE_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    if(_SM_APPLE_ARCH MATCHES "x86")
      list(APPEND SM_EXTRA_COMPILE_OPTIONS -msse2)
    endif()
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86")
    list(APPEND SM_EXTRA_COMPILE_OPTIONS -msse2)
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
    list(APPEND SM_EXTRA_COMPILE_OPTIONS -mtune=cortex-a72)
  else()
    message("Unrecognized host processor type")
  endif()
endif()

if(MSVC)
  # TODO: Find a way to do this cleanly for non MSVC users.
  list(APPEND SM_EXTRA_COMPILE_OPTIONS /MP /permissive- /utf-8)
endif()

target_compile_options(itgmania_core PUBLIC ${SM_EXTRA_COMPILE_OPTIONS})

set_target_properties("${SM_EXE_NAME}"
                      PROPERTIES OUTPUT_NAME_DEBUG "${SM_NAME_DEBUG}"
                                 OUTPUT_NAME_MINSIZEREL "${SM_NAME_MINSIZEREL}"
                                 OUTPUT_NAME_RELWITHDEBINFO "${SM_NAME_RELWITHDEBINFO}")

if(WIN32)
  target_compile_definitions(itgmania_core PUBLIC WINDOWS)
  target_compile_definitions(itgmania_core PUBLIC _WINDOWS) # TODO: Remove this potential duplicate.
  target_compile_definitions(itgmania_core PUBLIC _CRT_SECURE_NO_WARNINGS)
  target_compile_definitions(itgmania_core PUBLIC _WINSOCK_DEPRECATED_NO_WARNINGS)
  target_compile_definitions(itgmania_core PUBLIC NOMINMAX)
  target_compile_definitions(itgmania_core PUBLIC WIN32_LEAN_AND_MEAN)
  target_compile_definitions(itgmania_core PUBLIC VC_EXTRALEAN)

  target_link_directories(itgmania_core PUBLIC
    "${SM_EXTERN_DIR}/ffmpeg-w32/${SM_WIN32_ARCH}")
  target_link_options(itgmania_core PUBLIC
    "/LIBPATH:\"$(WindowsSdkDir)Lib\\um\\${SM_WIN32_ARCH}\""
    "/ERRORREPORT:SEND"
    "/SAFESEH:NO"
    "/NOLOGO"
    "/NODEFAULTLIB:wininet.lib"
    "/NODEFAULTLIB:msimg32.lib"
    "/NODEFAULTLIB:libci.lib"
    "$<$<CONFIG:Debug>:/NODEFAULTLIB:msvcrt.lib>")

  set_target_properties("${SM_EXE_NAME}"
                        PROPERTIES RUNTIME_OUTPUT_DIRECTORY
                                   "${SM_PROGRAM_DIR}"
                                   RUNTIME_OUTPUT_DIRECTORY_RELEASE
                                   "${SM_PROGRAM_DIR}"
                                   RUNTIME_OUTPUT_DIRECTORY_DEBUG
                                   "${SM_PROGRAM_DIR}"
                                   RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL
                                   "${SM_PROGRAM_DIR}"
                                   RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO
                                   "${SM_PROGRAM_DIR}")

  if(MSVC)
    # Allow for getting a virtualdub stack trace.
    add_custom_command(
      TARGET "${SM_EXE_NAME}" POST_BUILD
      COMMAND
        "mapconv"
        "${SM_PROGRAM_DIR}/$<$<CONFIG:DEBUG>:${SM_NAME_DEBUG}>$<$<CONFIG:MINSIZEREL>:${SM_NAME_MINSIZEREL}>$<$<CONFIG:RELWITHDEBINFO>:${SM_NAME_RELWITHDEBINFO}>$<$<CONFIG:RELEASE>:${SM_NAME_RELEASE}>.map"
        "${SM_PROGRAM_DIR}/$<$<CONFIG:DEBUG>:${SM_NAME_DEBUG}>$<$<CONFIG:MINSIZEREL>:${SM_NAME_MINSIZEREL}>$<$<CONFIG:RELWITHDEBINFO>:${SM_NAME_RELWITHDEBINFO}>$<$<CONFIG:RELEASE>:${SM_NAME_RELEASE}>.vdi"
      COMMENT "Generating file to allow for easier stack traces.")
  endif()
elseif(APPLE)
  # Use generic Unix backtrace for all Apple architectures
  target_compile_definitions(itgmania_core PUBLIC BACKTRACE_METHOD_GENERIC_UNIX)
  target_compile_definitions(itgmania_core PUBLIC BACKTRACE_METHOD_TEXT="generic unix backtrace")
  target_compile_definitions(itgmania_core PUBLIC BACKTRACE_LOOKUP_METHOD_TEXT="dladdr")
  target_compile_definitions(itgmania_core PUBLIC BACKTRACE_LOOKUP_METHOD_DLADDR)
  target_compile_definitions(itgmania_core PUBLIC MACOSX)
  set(_SM_APPLE_ARCH "${CMAKE_OSX_ARCHITECTURES}")
  if(NOT _SM_APPLE_ARCH)
    set(_SM_APPLE_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
  endif()
  if(_SM_APPLE_ARCH MATCHES "x86_64")
    target_compile_definitions(itgmania_core PUBLIC CPU_X86_64)
  elseif(_SM_APPLE_ARCH MATCHES "x86" OR _SM_APPLE_ARCH MATCHES "i686")
    target_compile_definitions(itgmania_core PUBLIC CPU_X86)
  elseif(_SM_APPLE_ARCH MATCHES "aarch64" OR _SM_APPLE_ARCH MATCHES "arm64")
    target_compile_definitions(itgmania_core PUBLIC CPU_AARCH64)
  endif()
  set_target_properties(
    "${SM_EXE_NAME}"
    PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY
      "${SM_ROOT_DIR}"
      RUNTIME_OUTPUT_DIRECTORY_RELEASE
      "${SM_ROOT_DIR}"
      RUNTIME_OUTPUT_DIRECTORY_DEBUG
      "${SM_ROOT_DIR}"
      RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL
      "${SM_ROOT_DIR}"
      RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO
      "${SM_ROOT_DIR}"
      MACOSX_BUNDLE_INFO_PLIST
      "${SM_XCODE_DIR}/Info.plist.in")

  set(APPLE_BUNDLE_RESOURCES
    "${SM_ROOT_DIR}/Announcers"
    "${SM_ROOT_DIR}/BackgroundEffects"
    "${SM_ROOT_DIR}/BackgroundTransitions"
    "${SM_ROOT_DIR}/BGAnimations"
    "${SM_ROOT_DIR}/Characters"
    "${SM_ROOT_DIR}/Courses"
    "${SM_ROOT_DIR}/Data"
    "${SM_ROOT_DIR}/NoteSkins"
    "${SM_ROOT_DIR}/Scripts"
    "${SM_ROOT_DIR}/Themes"
  )

  target_compile_definitions(itgmania_core PUBLIC _XOPEN_SOURCE)

  if(NOT WITH_MACOS_PORTABLE_APP)
    set(_SM_BUNDLE_RESOURCES_DIR "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources")

    # Xcode understands bundle resource directories directly. Other generators
    # (for example Unix Makefiles) end up emitting non-recursive copy commands.
    if(CMAKE_GENERATOR STREQUAL "Xcode")
      target_sources("${SM_EXE_NAME}" PUBLIC ${APPLE_BUNDLE_RESOURCES})
      set_source_files_properties(${APPLE_BUNDLE_RESOURCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    else()
      # Enumerate resource files at configure time for ninja dependency tracking.
      # CONFIGURE_DEPENDS causes cmake to re-run when files are added or removed,
      # keeping the dependency list current so new files are picked up automatically.
      set(_SM_ALL_RESOURCE_FILES "")
      foreach(RESOURCE_DIR IN LISTS APPLE_BUNDLE_RESOURCES)
        file(GLOB_RECURSE _dir_files CONFIGURE_DEPENDS "${RESOURCE_DIR}/*")
        list(APPEND _SM_ALL_RESOURCE_FILES ${_dir_files})
      endforeach()

      set(_SM_COPY_CMDS
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_SM_BUNDLE_RESOURCES_DIR}")
      foreach(RESOURCE_DIR IN LISTS APPLE_BUNDLE_RESOURCES)
        get_filename_component(RESOURCE_NAME "${RESOURCE_DIR}" NAME)
        list(APPEND _SM_COPY_CMDS
          COMMAND ${CMAKE_COMMAND} -E remove_directory
            "${_SM_BUNDLE_RESOURCES_DIR}/${RESOURCE_NAME}"
          COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${RESOURCE_DIR}"
            "${_SM_BUNDLE_RESOURCES_DIR}/${RESOURCE_NAME}")
      endforeach()

      # This target ensures we only copy files when they're out of date compared
      # to the stamp file.
      set(_SM_RESOURCES_STAMP "${CMAKE_CURRENT_BINARY_DIR}/resources-synced.stamp")
      add_custom_command(
        OUTPUT "${_SM_RESOURCES_STAMP}"
        ${_SM_COPY_CMDS}
        COMMAND ${CMAKE_COMMAND} -E touch "${_SM_RESOURCES_STAMP}"
        DEPENDS ${_SM_ALL_RESOURCE_FILES}
        COMMENT "Syncing changed resources to bundle"
      )
      add_custom_target(sync-resources ALL DEPENDS "${_SM_RESOURCES_STAMP}")
      add_dependencies("${SM_EXE_NAME}" sync-resources)
    endif()

    # Always wipe and recreate an empty Songs folder so stale songs from a prior
    # WITH_CLUB_FANTASTIC build don't persist in the bundle.
    add_custom_command(TARGET "${SM_EXE_NAME}" POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "${_SM_BUNDLE_RESOURCES_DIR}"
      COMMAND ${CMAKE_COMMAND} -E remove_directory "${_SM_BUNDLE_RESOURCES_DIR}/Songs"
      COMMAND ${CMAKE_COMMAND} -E make_directory "${_SM_BUNDLE_RESOURCES_DIR}/Songs"
      COMMAND ${CMAKE_COMMAND} -E copy "${SM_XCODE_DIR}/logo.icns" "${_SM_BUNDLE_RESOURCES_DIR}/")
  else()
    message(STATUS "WITH_MACOS_PORTABLE_APP is ON: creating empty .app Resources directories and bundling only the icon")

    add_custom_command(TARGET "${SM_EXE_NAME}" POST_BUILD
           COMMAND ${CMAKE_COMMAND} -E make_directory
             "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources")

    foreach(RESOURCE_DIR IN LISTS APPLE_BUNDLE_RESOURCES)
      get_filename_component(RESOURCE_NAME "${RESOURCE_DIR}" NAME)
      add_custom_command(TARGET "${SM_EXE_NAME}" POST_BUILD
                 COMMAND ${CMAKE_COMMAND} -E remove_directory
               "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources/${RESOURCE_NAME}"
             COMMAND ${CMAKE_COMMAND} -E make_directory
               "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources/${RESOURCE_NAME}")
    endforeach()

    add_custom_command(TARGET "${SM_EXE_NAME}" POST_BUILD
                       COMMAND ${CMAKE_COMMAND} -E remove_directory
                               "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources/Songs"
                       COMMAND ${CMAKE_COMMAND} -E make_directory
                               "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources/Songs")

    add_custom_command(TARGET "${SM_EXE_NAME}" POST_BUILD
           COMMAND ${CMAKE_COMMAND} -E copy
             "${SM_XCODE_DIR}/logo.icns"
             "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources/")
  endif()
else() # Linux
  set_target_properties("${SM_EXE_NAME}"
                        PROPERTIES RUNTIME_OUTPUT_DIRECTORY
                                   "${SM_ROOT_DIR}"
                                   RUNTIME_OUTPUT_DIRECTORY_RELEASE
                                   "${SM_ROOT_DIR}"
                                   RUNTIME_OUTPUT_DIRECTORY_DEBUG
                                   "${SM_ROOT_DIR}"
                                   RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL
                                   "${SM_ROOT_DIR}"
                                   RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO
                                   "${SM_ROOT_DIR}")

  if(${WITH_CRASH_HANDLER})
    if(LINUX)
      # used only in the ArchHooks_Unix.cpp file
      if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86" OR CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
        target_compile_definitions(itgmania_core PUBLIC BACKTRACE_METHOD_X86_LINUX)
        target_compile_definitions(itgmania_core PUBLIC
                                   BACKTRACE_METHOD_TEXT="x86 custom backtrace")
      elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
        target_compile_definitions(itgmania_core PUBLIC BACKTRACE_METHOD_GENERIC_UNIX)
        target_compile_definitions(itgmania_core PUBLIC
                                   BACKTRACE_METHOD_TEXT="generic unix backtrace")
      else()
        target_compile_definitions(itgmania_core PUBLIC
                                   BACKTRACE_METHOD_TEXT="no backtrace")
      endif()
      target_compile_definitions(itgmania_core PUBLIC
                                 BACKTRACE_LOOKUP_METHOD_TEXT="dladdr")
      target_compile_definitions(itgmania_core PUBLIC
                                 BACKTRACE_LOOKUP_METHOD_DLADDR)
    endif()
  endif()
  if(${HAS_PTHREAD})
    target_compile_definitions(itgmania_core PUBLIC HAVE_LIBPTHREAD)

    message("Host processor is ${CMAKE_SYSTEM_PROCESSOR}")
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
      message("Host processor is 64bit X86")
      target_compile_definitions(itgmania_core PUBLIC CPU_X86_64)
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86"
           OR CMAKE_SYSTEM_PROCESSOR MATCHES "i686")
      message("Host processor is 32bit X86")
      target_compile_definitions(itgmania_core PUBLIC CPU_X86)
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
      message("Host processor is 64bit ARM")
      target_compile_definitions(itgmania_core PUBLIC CPU_AARCH64)
    else()
      message("Unrecognized host processor type")
    endif()
  endif()
  if(${HAS_XINERAMA})
    target_compile_definitions(itgmania_core PUBLIC HAVE_XINERAMA)
  endif()

  if(BSD)
    target_compile_definitions(itgmania_core PUBLIC BSD)
  endif()

  if(GTK3_FOUND)
    target_compile_definitions(itgmania_core PUBLIC HAVE_GTK)
  endif()

  target_compile_definitions(itgmania_core PUBLIC UNIX)
  if("${CMAKE_SYSTEM}" MATCHES "Linux")
    target_compile_definitions(itgmania_core PUBLIC LINUX)
  endif()
endif()

set_property(TARGET itgmania_core PROPERTY FOLDER "Internal Libraries")
set_property(TARGET "${SM_EXE_NAME}" PROPERTY FOLDER "Internal Libraries")

list(APPEND SMDATA_LINK_LIB "lua-5.1" "miniz" "aubio")

list(APPEND SMDATA_LINK_LIB "mad"
                            "pcre"
                            "glew"
                            "tomcrypt"
                            "tommath"
                            "stb_image"
                            "stb_image_write"
                            "zlib"
                            "jsoncpp"
                            "vorbisfile"
                            "vorbis"
                            "ogg"
                            "ixwebsocket"
							"hidapi")

if(WIN32)
  list(APPEND SMDATA_LINK_LIB
              # The misc libraries are here.
              "${LIB_SWSCALE}"
              "${LIB_AVCODEC}"
              "${LIB_AVFORMAT}"
              "${LIB_AVUTIL}")

  list(APPEND SMDATA_LINK_LIB
              "dbghelp.lib"
              "setupapi.lib"
              "hid.lib")

  sm_add_link_flag("${SM_EXE_NAME}" "/MAPINFO:EXPORTS")
  sm_add_link_flag("${SM_EXE_NAME}" "/MAP")
  set_target_properties("${SM_EXE_NAME}"
                        PROPERTIES LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS")
  set_target_properties("${SM_EXE_NAME}"
                        PROPERTIES LINK_FLAGS_MINSIZEREL "/SUBSYSTEM:WINDOWS")

elseif(APPLE)
  list(INSERT SMDATA_LINK_LIB
              0
              ${MAC_FRAME_ACCELERATE}
              ${MAC_FRAME_CARBON}
              ${MAC_FRAME_COCOA}
              ${MAC_FRAME_IOKIT}
              ${MAC_FRAME_OPENGL}
              ${MAC_FRAME_COREFOUNDATION}
              ${MAC_FRAME_AUDIOTOOLBOX}
              ${MAC_FRAME_AUDIOUNIT}
              ${MAC_FRAME_COREAUDIO}
              ${MAC_FRAME_CORESERVICES}
              ${MAC_FRAME_SYSTEM}
              "${SM_FFMPEG_LIB}/libavformat.a"
              "${SM_FFMPEG_LIB}/libavcodec.a"
              "${SM_FFMPEG_LIB}/libswscale.a"
              "${SM_FFMPEG_LIB}/libavutil.a")
else() # Unix / Linux TODO: Remember to find and locate the zip archive files.
  list(APPEND SMDATA_LINK_LIB
              "${SM_FFMPEG_LIB}/libavformat.a"
              "${SM_FFMPEG_LIB}/libavcodec.a"
              "${SM_FFMPEG_LIB}/libswscale.a"
              "${SM_FFMPEG_LIB}/libavutil.a")

  list(REMOVE_ITEM SMDATA_LINK_LIB "zlib")
  list(APPEND SMDATA_LINK_LIB "zlib"
                              ${CMAKE_DL_LIBS}
                              "${OPENGL_LIBRARY}")

  list(APPEND SMDATA_LINK_LIB "${CMAKE_THREAD_LIBS_INIT}")

  if(HAS_ALSA)
    list(APPEND SMDATA_LINK_LIB ${ALSA_LIBRARIES})
  endif()

  if(HAS_JACK)
    list(APPEND SMDATA_LINK_LIB ${JACK_LIBRARIES})
  endif()

  if(HAS_PULSE)
    list(APPEND SMDATA_LINK_LIB ${PULSEAUDIO_LIBRARY})
  endif()

  list(APPEND SMDATA_LINK_LIB ${X11_LIBRARIES})

  list(APPEND SMDATA_LINK_LIB ${DBUS_LIBRARIES})

  list(APPEND SMDATA_LINK_LIB ${LIBUSB_LIBRARY})

  list(APPEND SMDATA_LINK_LIB ${XRANDR_LIBRARIES} ${XINERAMA_LIBRARIES})

  list(REMOVE_DUPLICATES SMDATA_LINK_LIB)
endif()

target_link_libraries(itgmania_core PUBLIC ${SMDATA_LINK_LIB})

list(APPEND SM_INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
            "${SM_GENERATED_SRC_DIR}")

if(APPLE)
  list(APPEND SM_INCLUDE_DIRS "archutils/Unix")

  add_dependencies(itgmania_core ffmpeg)
  list(APPEND SM_INCLUDE_DIRS "${SM_FFMPEG_INCLUDE}")
else()
  if(MSVC)
    list(APPEND SM_INCLUDE_DIRS "${SM_EXTERN_DIR}/ffmpeg-w32/include")
  else()
    add_dependencies(itgmania_core ffmpeg)
    list(APPEND SM_INCLUDE_DIRS "${SM_FFMPEG_INCLUDE}")

    list(APPEND SM_INCLUDE_DIRS "${X11_INCLUDE_DIR}")

    list(APPEND SM_INCLUDE_DIRS "${DBUS_INCLUDE_DIRS}")

    list(APPEND SM_INCLUDE_DIRS "${LIBUSB_INCLUDE_DIR}")
  endif()
endif()

target_include_directories(itgmania_core PUBLIC ${SM_INCLUDE_DIRS})

sm_copy_runtime_libraries("${SM_EXE_NAME}")

if(WIN32)
  set(SM_INSTALL_DESTINATION ".")
elseif(APPLE)
  set(SM_INSTALL_DESTINATION "ITGmania")
else()
  set(SM_INSTALL_DESTINATION "itgmania")
endif()

if(WIN32)
  set(SM_FULL_INSTALLATION_PATH_LIST "${SM_INSTALL_DESTINATION}" "Program")
  list(JOIN SM_FULL_INSTALLATION_PATH_LIST "/" SM_FULL_INSTALLATION_PATH)
  install(TARGETS "${SM_EXE_NAME}" DESTINATION "${SM_FULL_INSTALLATION_PATH}")
  if(WITH_FULL_RELEASE OR WITH_TEXTURE_GENERATOR)
    install(FILES "${SM_PROGRAM_DIR}/Texture Font Generator.exe"
            DESTINATION "${SM_FULL_INSTALLATION_PATH}")
  endif()
  foreach(_ffmpeg_dll IN LISTS SM_FFMPEG_WIN32_DLLS)
    install(FILES "${SM_PROGRAM_DIR}/${_ffmpeg_dll}"
            DESTINATION "${SM_FULL_INSTALLATION_PATH}")
  endforeach()
  install(FILES "${SM_PROGRAM_DIR}/parallel_lights_io.dll"
          DESTINATION "${SM_FULL_INSTALLATION_PATH}")
  install(FILES "${SM_PROGRAM_DIR}/ITGmania.vdi"
          DESTINATION "${SM_FULL_INSTALLATION_PATH}")
elseif(APPLE)
  # On macOS, just install the .app bundle - resources are already inside it
  install(TARGETS "${SM_EXE_NAME}" BUNDLE DESTINATION ".")
else()
  install(TARGETS "${SM_EXE_NAME}" DESTINATION "${SM_INSTALL_DESTINATION}")
  if(LINUX)
    install(FILES "${SM_ROOT_DIR}/itgmania.desktop"
            DESTINATION "${SM_INSTALL_DESTINATION}")
    install(PROGRAMS "${SM_ROOT_DIR}/Installer/setup.sh" DESTINATION ".")
  endif()
endif()

if(NOT APPLE)
  if(WITH_DISCORD_SDK)
    if(WIN32)
      install(FILES "${DISCORD_SDK_RUNTIME}" DESTINATION "${SM_FULL_INSTALLATION_PATH}")
      if(EXISTS "${DISCORD_SDK_NOTICES}")
        install(FILES "${DISCORD_SDK_NOTICES}" DESTINATION "${SM_FULL_INSTALLATION_PATH}" RENAME "Discord-SDK-Notices.txt")
      endif()
    else()
      install(FILES "${DISCORD_SDK_RUNTIME}" DESTINATION "${SM_INSTALL_DESTINATION}")
      if(EXISTS "${DISCORD_SDK_NOTICES}")
        install(FILES "${DISCORD_SDK_NOTICES}" DESTINATION "${SM_INSTALL_DESTINATION}" RENAME "Discord-SDK-Notices.txt")
      endif()
    endif()
  endif()
  install(DIRECTORY "${SM_ROOT_DIR}/Announcers" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/BGAnimations" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/Themes" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/Characters" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/Scripts" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/Courses" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/BackgroundEffects" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/Data" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/BackgroundTransitions" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/Docs" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(DIRECTORY "${SM_ROOT_DIR}/NoteSkins" DESTINATION "${SM_INSTALL_DESTINATION}")
  install(FILES "${SM_ROOT_DIR}/Songs/instructions.txt"
          DESTINATION "${SM_INSTALL_DESTINATION}/Songs")
endif()

if(WITH_CLUB_FANTASTIC)
  # Fetch ClubFantastic packs
  include(FetchContent)
  FetchContent_Declare(
    ClubFantastic
    URL https://download.clubfantastic.dance/club_fantastic_season2_songs_9ms.zip
    URL_HASH SHA256=845b62da6bb2994fc2ba7871b35da02f6eb36ea1ae78c2b9a59a6ec046946787
  )
  FetchContent_MakeAvailable(ClubFantastic)
  FetchContent_GetProperties(ClubFantastic SOURCE_DIR CLUB_FANTASTIC_DIR)

  if(APPLE)
    # Bundle songs inside the .app so the DMG is self-contained
    install(DIRECTORY "${CLUB_FANTASTIC_DIR}/Club Fantastic Season 1"
            DESTINATION "${SM_EXE_NAME}.app/Contents/Resources/Songs")
    install(DIRECTORY "${CLUB_FANTASTIC_DIR}/Club Fantastic Season 2"
            DESTINATION "${SM_EXE_NAME}.app/Contents/Resources/Songs")

    # Also copy into the live bundle produced by builds
    add_custom_command(TARGET "${SM_EXE_NAME}" POST_BUILD
                       COMMAND ${CMAKE_COMMAND} -E copy_directory
                               "${CLUB_FANTASTIC_DIR}/Club Fantastic Season 1"
                               "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources/Songs/Club Fantastic Season 1"
                       COMMAND ${CMAKE_COMMAND} -E copy_directory
                               "${CLUB_FANTASTIC_DIR}/Club Fantastic Season 2"
                               "$<TARGET_FILE_DIR:${SM_EXE_NAME}>/../Resources/Songs/Club Fantastic Season 2")
  else()
    install(DIRECTORY "${CLUB_FANTASTIC_DIR}/Club Fantastic Season 1"
            DESTINATION "${SM_INSTALL_DESTINATION}/Songs")
    install(DIRECTORY "${CLUB_FANTASTIC_DIR}/Club Fantastic Season 2"
            DESTINATION "${SM_INSTALL_DESTINATION}/Songs")
  endif()
endif()

add_executable(itgmania_unit_tests
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_discord_presence.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_high_score.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_main.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_msd.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_note_data.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ragefile.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_song_cache_binary.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_step_parity.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_steps_note_data.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_timing_data.cpp")

target_link_libraries(itgmania_unit_tests
  PRIVATE itgmania_core GTest::gtest)

target_compile_definitions(itgmania_unit_tests
  PRIVATE ITGMANIA_SOURCE_DIR="${SM_ROOT_DIR}")

sm_copy_runtime_libraries(itgmania_unit_tests)
sm_copy_discord_runtime(itgmania_unit_tests)

add_custom_target(run-tests
  COMMAND $<TARGET_FILE:itgmania_unit_tests>
  DEPENDS itgmania_unit_tests
  USES_TERMINAL)

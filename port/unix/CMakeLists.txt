cmake_minimum_required(VERSION 3.16)
project(earthbound C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Emit compile_commands.json so clangd/IDEs resolve include paths and types.
# A root-level symlink (../../compile_commands.json) points at this file.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Viewport. The desktop port defaults to 16:9 widescreen (400x224): the
# original 256x224 picture with 72 px side gutters. Override with
# -DEB_VIEWPORT_WIDTH=... -DEB_VIEWPORT_HEIGHT=... (320x240, 400x240 and
# 432x240 also work; the size must be tile-aligned, see src/core/types.h).
# 256x224 shows the original SNES frame with no gutters.
set(EB_VIEWPORT_WIDTH 400 CACHE STRING "Viewport width in pixels")
set(EB_VIEWPORT_HEIGHT 224 CACHE STRING "Viewport height in pixels")
# The aspect ratio can be changed in the settings menu (Video > Aspect ratio):
# the viewport size is chosen at runtime, and the size above is only the
# starting one. -DEB_RUNTIME_VIEWPORT=OFF fixes it at the size above.
option(EB_RUNTIME_VIEWPORT "Viewport size chosen at runtime (up to 496x240)" ON)

# The desktop build is warning-clean: warnings fail it (-DEB_WERROR=OFF to relax).
option(EB_WERROR "Treat compiler warnings as errors" ON)

# Smooth camera hooks (runtime option --smooth-camera / EB_SMOOTH_CAMERA=1)
set(EB_SMOOTH_CAMERA ON CACHE BOOL "Build the smooth-camera presentation hooks")

# Hold a button to go back (src/core/rewind.h; F1 > Saves > Rewind)
set(EB_REWIND ON CACHE BOOL "Keep recent play in memory so it can be rewound")

# 8-bit-per-channel output: full green is 255 (core/types.h PIXEL_GREEN_LSB)
set(EB_PIXEL_GREEN_LSB ON CACHE BOOL "Replicate green's top bit into its 6th bit")

# A phone call's End returns to the title instead of freezing (no power switch here)
set(EB_POWER_OFF_TO_TITLE ON CACHE BOOL "Return to the title after a phone call's End instead of freezing")

# Lost-frame check (core/lost_frame_check.h): on by default in Debug builds;
# -DEB_LOST_FRAME_CHECK=ON adds it to a Release build (the harness runs those).
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(EB_LOST_FRAME_CHECK ON CACHE BOOL "Log frames whose inline window ticks were never presented")
endif()

# Load assets at runtime from a pack built from the player's ROM on first
# launch (src/data/asset_pack.h), so the build itself needs no ROM or ebtools.
# -DEB_RUNTIME_ASSETS=OFF embeds them with INCBIN as before.
option(EB_RUNTIME_ASSETS "Load game assets from a runtime pack instead of embedding them" ON)

# Build game library from src/
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../src
                 ${CMAKE_CURRENT_BINARY_DIR}/game_lib)

# Find SDL2
if(ANDROID)
    add_subdirectory("${SV_SDL_SOURCE}" sdl EXCLUDE_FROM_ALL)
    set(SDL2_FOUND TRUE)
else()
    find_package(SDL2 QUIET)
endif()
if(NOT SDL2_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED sdl2)
endif()

# Platform executable. Use GLOB_RECURSE (not plain GLOB): a non-recursive
# `file(GLOB ... CONFIGURE_DEPENDS ...)` silently returns empty on some
# filesystems (notably the Docker Desktop virtiofs mount used by the i386 build
# in port/unix/docker), which drops every platform/*.c object and breaks the
# link. GLOB_RECURSE + CONFIGURE_DEPENDS works there and matches src/CMakeLists.txt.
# platform/ has no subdirectories, so this is equivalent to a flat glob.
file(GLOB_RECURSE PLATFORM_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/platform/*.c")
if(ANDROID)
    add_library(earthbound SHARED main.c ${PLATFORM_SOURCES} platform/sdl2_menu.cpp platform/sdl2_setup.cpp)
    set_target_properties(earthbound PROPERTIES OUTPUT_NAME main)
else()
    add_executable(earthbound main.c ${PLATFORM_SOURCES} platform/sdl2_menu.cpp platform/sdl2_setup.cpp)
endif()

# SDL supplies UTF-8 filenames. Use the same encoding for UCRT and Win32 file APIs.
if(MINGW)
    enable_language(RC)
    target_sources(earthbound PRIVATE earthbound.rc)
    set_source_files_properties(earthbound.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/earthbound.manifest")
endif()

# The setup screen's file dialog
if(APPLE)
    enable_language(OBJC)
    target_sources(earthbound PRIVATE platform/sdl2_setup_mac.m)
    target_link_libraries(earthbound "-framework Cocoa" "-framework UniformTypeIdentifiers")
endif()

target_link_libraries(earthbound earthbound_game)

# Characters for the randomizer, in one file next to the game
if(NOT ANDROID)
    set(CHARACTERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/eb-randomizer")
    file(GLOB_RECURSE CHARACTER_SHEETS CONFIGURE_DEPENDS "${CHARACTERS_DIR}/sprites/*.png")
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/characters.zip"
        COMMAND ${CMAKE_COMMAND} -E tar cf "${CMAKE_CURRENT_BINARY_DIR}/characters.zip" --format=zip sprites
        WORKING_DIRECTORY "${CHARACTERS_DIR}"
        DEPENDS ${CHARACTER_SHEETS}
        COMMENT "Packing the characters" VERBATIM)
    add_custom_target(characters ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/characters.zip")
    add_dependencies(earthbound characters)
endif()
if(WIN32)
    target_link_libraries(earthbound winhttp) # update checks and achievements
endif()
if(WIN32 AND EB_RUNTIME_ASSETS)
    target_link_libraries(earthbound comdlg32 shell32 gdi32)
endif()

# QA builds pass -DSV_ISOLATED_TEST in CMAKE_C_FLAGS only; the menu is C++.
if(CMAKE_C_FLAGS MATCHES "SV_ISOLATED_TEST")
    target_compile_definitions(earthbound PRIVATE SV_ISOLATED_TEST)
endif()

# Dear ImGui (vendor/imgui, MIT): the in-game settings menu (platform/sdl2_menu.cpp),
# drawn with the SDL_Renderer the port already uses. Third-party code, so it is
# built without the project's warning flags.
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer2.cpp)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_link_libraries(earthbound imgui)

# rcheevos (vendor/rcheevos, MIT): RetroAchievements (platform/sdl2_achievements.c).
# Third-party code too. Only what the port uses is here.
set(RCHEEVOS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/vendor/rcheevos)
file(GLOB_RECURSE RCHEEVOS_SOURCES CONFIGURE_DEPENDS "${RCHEEVOS_DIR}/src/*.c")
add_library(rcheevos STATIC ${RCHEEVOS_SOURCES})
target_include_directories(rcheevos PUBLIC ${RCHEEVOS_DIR}/include PRIVATE ${RCHEEVOS_DIR}/src)
target_compile_definitions(rcheevos PUBLIC RC_DISABLE_LUA)
if(MINGW)
    target_link_libraries(rcheevos PUBLIC winpthread) # clock_gettime
endif()
target_link_libraries(earthbound rcheevos)

if(TARGET SDL2::SDL2)
    # On Windows SDL.h renames main() to SDL_main(); SDL2main supplies the
    # real WinMain/main entry point that calls it. It must precede SDL2.
    if(TARGET SDL2::SDL2main AND NOT ANDROID)
        target_link_libraries(earthbound SDL2::SDL2main)
    endif()
    target_link_libraries(earthbound SDL2::SDL2)
    target_link_libraries(imgui PUBLIC SDL2::SDL2)
else()
    target_include_directories(imgui PUBLIC ${SDL2_INCLUDE_DIRS})
    target_include_directories(earthbound PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(earthbound ${SDL2_LIBRARIES})
    target_link_directories(earthbound PRIVATE ${SDL2_LIBRARY_DIRS})
endif()

# Platform code needs SDL2 headers and game library headers (inherited via PUBLIC)
target_include_directories(earthbound PRIVATE
    ${SDL2_INCLUDE_DIRS}
)

eb_target_warnings(earthbound)

# Sanitizer support
option(ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)

set(_SANITIZERS "")
if(ENABLE_ASAN)
    list(APPEND _SANITIZERS "address")
endif()
if(ENABLE_UBSAN)
    list(APPEND _SANITIZERS "undefined")
endif()

if(_SANITIZERS)
    list(JOIN _SANITIZERS "," _SANITIZER_FLAGS)
    target_compile_options(earthbound PRIVATE -fsanitize=${_SANITIZER_FLAGS} -fno-omit-frame-pointer)
    target_link_options(earthbound PRIVATE -fsanitize=${_SANITIZER_FLAGS})
endif()

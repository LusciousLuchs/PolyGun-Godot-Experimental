cmake_minimum_required(VERSION 3.16)
# ---- version: the one place to change it. See CHANGELOG.md.
#   0.1.0-dev: the editor and test bench worked out (dev1 to dev25).
#   0.2.x-alpha: barrels, posing, and first-person shooting.
project(Gunsmith3D VERSION 0.10.20 LANGUAGES C CXX)
set(GUNSMITH_STAGE "alpha" CACHE STRING "Release stage: dev, alpha, beta, rc, or empty for a release")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(TP ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
set(RL ${TP}/raylib/src)

# ---- platform
# Gunsmith3D ships for Windows (an installer and a zip) and Linux (a native build with an install script, from the
# release workflow). Building on Linux gives the headless core library and its tests by default (the physics needs no
# graphics); GUNSMITH_NATIVE_APP=ON also builds the app natively (X11): the Linux release, and automated screenshots.
# GUNSMITH_LINUX_RELEASE=ON links the C++ runtime in, so one build runs on older and newer distributions alike.
if(WIN32)
  set(GUNSMITH_BUILD_APP ON)
else()
  option(GUNSMITH_NATIVE_APP "Also build the app natively (X11)" OFF)
  option(GUNSMITH_LINUX_RELEASE "The Linux release build (the C++ runtime linked in)" OFF)
  set(GUNSMITH_BUILD_APP ${GUNSMITH_NATIVE_APP})
endif()

if(GUNSMITH_BUILD_APP)
# ---- raylib (compiled from source)
add_library(raylib STATIC
  ${RL}/rcore.c ${RL}/rshapes.c ${RL}/rtextures.c ${RL}/rtext.c
  ${RL}/rmodels.c ${RL}/utils.c ${RL}/raudio.c ${RL}/rglfw.c)
target_include_directories(raylib PUBLIC ${RL} PRIVATE ${RL}/external/glfw/include)
target_compile_definitions(raylib PUBLIC PLATFORM_DESKTOP GRAPHICS_API_OPENGL_33)
# pictures players add as textures: JPG, BMP and TGA as well as PNG
target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_JPG=1 SUPPORT_FILEFORMAT_BMP=1 SUPPORT_FILEFORMAT_TGA=1)
if(WIN32)
  target_link_libraries(raylib PUBLIC opengl32 gdi32 winmm)
else()
  # developer build: X11 only, system libraries loaded at runtime; fallback headers where the system ones are missing
  target_compile_definitions(raylib PRIVATE _GLFW_X11)
  target_compile_options(raylib PRIVATE "SHELL:-idirafter ${TP}/x11-fallback")
  target_link_libraries(raylib PUBLIC m dl pthread)
endif()
endif()

if(GUNSMITH_BUILD_APP)
# ---- the new graphics engine (bgfx: Vulkan, Direct3D 12, OpenGL) underneath raylib (see CLAUDE.md, "Renderer switch"):
# raylib's drawing layer (rlgl) is replaced by src/gfx2/rlgl_bgfx.cpp and its window has no OpenGL context. The
# engine is fetched at configure time, pinned (FETCHCONTENT_SOURCE_DIR_BGFXCMAKE=<dir> uses a local copy).
option(GUNSMITH_BGFX "Draw with the new graphics engine (bgfx); OFF builds the old raylib OpenGL renderer" ON)
if(GUNSMITH_BGFX)
  include(FetchContent)
  set(BGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BGFX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(BGFX_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
  set(BGFX_INSTALL OFF CACHE BOOL "" FORCE)
  set(BGFX_WITH_WAYLAND OFF CACHE BOOL "" FORCE)   # (our window is X11)
  FetchContent_Declare(bgfxcmake
    GIT_REPOSITORY https://github.com/bkaradzic/bgfx.cmake.git
    GIT_TAG v1.172.9657-622
    GIT_SHALLOW TRUE
    GIT_SUBMODULES_RECURSE TRUE)
  FetchContent_MakeAvailable(bgfxcmake)
  add_library(gfx2 STATIC src/gfx2/rlgl_bgfx.cpp)
  target_include_directories(gfx2 PRIVATE src/gfx2 ${RL} ${RL}/external/glfw/include)
  set_target_properties(gfx2 PROPERTIES CXX_STANDARD 20)   # (bx needs C++20; the game stays on C++17)
  target_link_libraries(gfx2 PRIVATE bgfx bx)   # (private: bx's compat headers would wrap raylib's dirent.h in windows.h)
  if(NOT WIN32)
    target_compile_options(gfx2 PRIVATE "SHELL:-idirafter ${TP}/x11-fallback")
  endif()
  target_compile_definitions(raylib PUBLIC GUNSMITH_BGFX)
  target_link_libraries(raylib PUBLIC gfx2)
endif()
endif()

# ---- the layers, each its own library. Dependencies only point downward:
#   core  design data, blueprints, cartridges, physics, the reliability test. No graphics, no UI.
#   app   app state, 3D rendering, editor tools, test bench, input (needs raylib).
#   ui    the editor panels (needs Dear ImGui).
#   main  startup and the main loop.
file(GLOB CORE_SRC CONFIGURE_DEPENDS src/core/*.cpp)
file(GLOB APP_SRC  CONFIGURE_DEPENDS src/app/*.cpp)
file(GLOB UI_SRC   CONFIGURE_DEPENDS src/ui/*.cpp)

set(GUNSMITH_VERSION ${PROJECT_VERSION})
if(GUNSMITH_STAGE)
  set(GUNSMITH_VERSION ${GUNSMITH_VERSION}-${GUNSMITH_STAGE})
endif()
set(GUNSMITH_BUILD "")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/.git)
  execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                  OUTPUT_VARIABLE GUNSMITH_BUILD OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
configure_file(src/core/version.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.hpp @ONLY)
# the main menu's "What's new" comes from the changelog (CMake runs again when it changes)
# (as a list of bytes: Microsoft's compiler can't take a string literal over 64 KB, and the changelog is bigger)
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md GS_CHANGELOG HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," GS_CHANGELOG "${GS_CHANGELOG}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md)
configure_file(src/ui/changelog.inc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/changelog.inc @ONLY)
message(STATUS "Gunsmith3D ${GUNSMITH_VERSION} ${GUNSMITH_BUILD}")

find_package(Threads REQUIRED)   # the reliability test runs on a worker thread
add_library(gunsmith_core STATIC ${CORE_SRC})
target_include_directories(gunsmith_core PUBLIC src/core ${TP}/json ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(gunsmith_core PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(gunsmith_core PUBLIC ws2_32 winhttp)   # internet radio (netradio.cpp)
endif()

if(GUNSMITH_BUILD_APP)
# ---- Dear ImGui + rlImGui
add_library(imgui STATIC
  ${TP}/imgui/imgui.cpp ${TP}/imgui/imgui_draw.cpp ${TP}/imgui/imgui_tables.cpp
  ${TP}/imgui/imgui_widgets.cpp ${TP}/rlImGui/rlImGui.cpp)
target_include_directories(imgui PUBLIC ${TP}/imgui ${TP}/rlImGui)
target_link_libraries(imgui PUBLIC raylib)
target_compile_definitions(imgui PUBLIC FONT_AWESOME_ICON_SIZE=13)

add_library(gunsmith_app STATIC ${APP_SRC})
target_include_directories(gunsmith_app PUBLIC src)
target_link_libraries(gunsmith_app PUBLIC gunsmith_core raylib imgui)
if(WIN32)
  target_link_libraries(gunsmith_app PUBLIC comdlg32 shell32 ole32 winhttp)  # the open-file box and "open folder"; the updater
endif()

add_library(gunsmith_ui STATIC ${UI_SRC})
target_link_libraries(gunsmith_ui PUBLIC gunsmith_app imgui)

# ---- the program
set(GUNSMITH_EXTRA_SRC "")
if(WIN32)  # version and description shown in the .exe's Properties > Details
  enable_language(RC)
  set(GUNSMITH_RC_FLAGS 0x0L)
  if(GUNSMITH_STAGE)
    set(GUNSMITH_RC_FLAGS 0x2L)  # VS_FF_PRERELEASE
  endif()
  set(GUNSMITH_ICON ${CMAKE_CURRENT_SOURCE_DIR}/assets/logo/gunsmith3d.ico)
  configure_file(src/gunsmith3d.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/gunsmith3d.rc @ONLY)
  set(GUNSMITH_EXTRA_SRC ${CMAKE_CURRENT_BINARY_DIR}/generated/gunsmith3d.rc)
endif()
add_executable(gunsmith3d src/main.cpp ${GUNSMITH_EXTRA_SRC})
if(NOT WIN32 AND GUNSMITH_LINUX_RELEASE)
  target_link_options(gunsmith3d PRIVATE -static-libstdc++ -static-libgcc)
endif()
target_link_libraries(gunsmith3d PRIVATE gunsmith_ui gunsmith_app gunsmith_core imgui raylib)
if(WIN32)
  set_target_properties(gunsmith3d PROPERTIES WIN32_EXECUTABLE ON)
  if(MSVC)
    target_link_options(gunsmith3d PRIVATE /ENTRY:mainCRTStartup /STACK:16777216)
  else()
    target_link_options(gunsmith3d PRIVATE -Wl,--stack,16777216)  # 16 MB: carving cuts solids recursively
  endif()
endif()
if(NOT MSVC)
  target_link_options(gunsmith3d PRIVATE -static-libstdc++ -static-libgcc)
endif()
endif()  # GUNSMITH_BUILD_APP

# ---- tests
add_executable(gunsmith3d_tests tests/solver_tests.cpp tests/map_tests.cpp)
target_link_libraries(gunsmith3d_tests PRIVATE gunsmith_core)
enable_testing()
add_test(NAME solver COMMAND gunsmith3d_tests)


# ---- the Godot plug-in (GDExtension): PolyGun on the Godot engine
# The core (physics, designs, cartridges) runs unchanged inside Godot as a plug-in; the Godot project in godot/ draws
# it with Godot's renderer. Off by default. godot-cpp is fetched pinned (FETCHCONTENT_SOURCE_DIR_GODOTCPP for a local
# copy); the plug-in is written into godot/bin/ where the project's polygun.gdextension finds it.
option(GUNSMITH_GODOT "Build the Godot plug-in (GDExtension) in godot/bin" OFF)
if(GUNSMITH_GODOT)
  set_target_properties(gunsmith_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
  include(FetchContent)
  set(GODOTCPP_DISABLE_EXCEPTIONS OFF CACHE BOOL "" FORCE)   # (the core's JSON reading uses exceptions)
  set(GODOTCPP_TARGET template_release CACHE STRING "" FORCE)
  FetchContent_Declare(godotcpp GIT_REPOSITORY https://github.com/godotengine/godot-cpp.git GIT_TAG godot-4.5-stable GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(godotcpp)
  file(GLOB GODOT_SRC CONFIGURE_DEPENDS src/godot/*.cpp)
  add_library(polygun_godot SHARED ${GODOT_SRC})
  target_include_directories(polygun_godot PRIVATE src/core src)
  target_link_libraries(polygun_godot PRIVATE gunsmith_core godot-cpp)
  if(WIN32)
    set(PG_PLATFORM windows)
    target_link_options(polygun_godot PRIVATE -static -static-libstdc++ -static-libgcc)
  else()
    set(PG_PLATFORM linux)
    target_link_options(polygun_godot PRIVATE -static-libstdc++ -static-libgcc)
  endif()
  set_target_properties(polygun_godot PROPERTIES
    CXX_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON PREFIX "lib"
    OUTPUT_NAME "polygun.${PG_PLATFORM}.x86_64"
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/godot/bin
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/godot/bin)
endif()

# SPDX-License-Identifier: GPL-3.0-or-later
# borealis UI library (xfangfang fork, Apache-2.0), pinned by commit and SHA-256.
# See docs/decisions/0017-borealis.md and THIRD_PARTY.md.
#
# Its resources/font/ folder holds Nintendo's and Morisawa's proprietary fonts
# (switch_font.ttf, switch_icons.ttf): the patch step deletes it right after the
# download, so those files never reach the build tree, the romfs or a package.
include(FetchContent)

set(FAINA_BOREALIS_COMMIT 8eb473b0fe179c4987152b6748ab4365968d9b10)
FetchContent_Declare(borealis
  URL https://github.com/xfangfang/borealis/archive/${FAINA_BOREALIS_COMMIT}.tar.gz
  URL_HASH SHA256=b49966770f39453dd08005883d4ea9fba0fe062af78662b1d6a8dabae6140f8b
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  PATCH_COMMAND ${CMAKE_COMMAND} -E rm -rf resources/font
  SOURCE_SUBDIR faina-no-subdir)
FetchContent_MakeAvailable(borealis)
if(EXISTS ${borealis_SOURCE_DIR}/resources/font)
  message(FATAL_ERROR "borealis resources/font must be removed (proprietary fonts)")
endif()

if(NOT FAINA_SWITCH)
  # GLFW fork used by borealis on desktop (git submodule library/lib/extern/glfw), zlib license.
  FetchContent_Declare(borealis_glfw
    URL https://github.com/xfangfang/glfw/archive/892256c3f630739fb02552544b8d83240883ec8a.tar.gz
    URL_HASH SHA256=4d325f5bec421537d563e3736ba2f508c5a09ce41393b7a921a5036a7018c504
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_DIR ${borealis_SOURCE_DIR}/library/lib/extern/glfw
    SOURCE_SUBDIR faina-no-subdir)
  FetchContent_MakeAvailable(borealis_glfw)
endif()

# What borealis' own toolchain.cmake would set; we keep devkitPro's toolchain file
# (borealis' one puts the portlibs include folder, with mbedTLS 2.28, first).
set(USE_GLFW ON)
set(USE_SDL2 OFF)
set(USE_DEKO3D OFF)
set(BOREALIS_USE_OPENGL ON)
set(BRLS_UNITY_BUILD OFF)
if(FAINA_SWITCH)
  set(PLATFORM_SWITCH ON)
else()
  set(PLATFORM_DESKTOP ON)
  set(USE_SYSTEM_GLFW OFF)
  set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
endif()
add_compile_definitions(__GLFW__)
# borealis and its bundled fmt use POSIX calls (fileno, fdopen) that newlib only
# declares in GNU mode; the engine (core/) stays strict C++17.
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_C_EXTENSIONS ON)
add_subdirectory(${borealis_SOURCE_DIR}/library ${CMAKE_BINARY_DIR}/borealis EXCLUDE_FROM_ALL)
if(FAINA_SWITCH)
  # GLFW, EGL and Mesa headers from the portlibs, for borealis and the app only: the
  # portlibs folder also holds mbedTLS 2.28 headers, which must never reach core/.
  target_include_directories(borealis SYSTEM PUBLIC ${DEVKITPRO}/portlibs/switch/include)
endif()

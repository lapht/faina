# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.20)

project(faina VERSION 0.2.0 LANGUAGES C CXX)
set(FAINA_VERSION_SUFFIX "-dev" CACHE STRING "Version suffix (e.g. -dev, -alpha.1, empty for releases)")
set(FAINA_VERSION_STRING "${PROJECT_VERSION}${FAINA_VERSION_SUFFIX}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NINTENDO_SWITCH)
  set(FAINA_SWITCH ON)
else()
  set(FAINA_SWITCH OFF)
endif()

option(FAINA_BUILD_CLI "Build faina-cli" ON)
option(FAINA_BUILD_TESTS "Build unit and integration tests" ON)
option(FAINA_BUILD_FUZZERS "Build libFuzzer targets (clang only)" OFF)
option(FAINA_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(FAINA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(FAINA_MBEDTLS_VERSION "3.6.8" CACHE STRING "mbedTLS release (3.6 LTS, same on PC and Switch)")
option(FAINA_MBEDTLS_SWITCH_CONFIG "PC: build mbedTLS with the Switch configuration (cmake/mbedtls)" OFF)

if(FAINA_BUILD_FUZZERS)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "FAINA_BUILD_FUZZERS requires clang (libFuzzer)")
  endif()
  # Coverage instrumentation for everything, the fuzzer runtime only for fuzz targets.
  add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(FAINA_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

include(cmake/Dependencies.cmake)

add_subdirectory(core)
add_subdirectory(app/logic)

option(FAINA_BUILD_APP "PC: build the app (borealis UI) as a desktop program" OFF)
if(FAINA_SWITCH OR FAINA_BUILD_APP)
  add_subdirectory(app)
endif()

if(NOT FAINA_SWITCH)
  if(FAINA_BUILD_CLI)
    add_subdirectory(cli)
  endif()
  if(FAINA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
  endif()
endif()

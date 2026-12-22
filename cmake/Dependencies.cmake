# SPDX-License-Identifier: GPL-3.0-or-later
# Third-party dependencies, pinned by version and SHA-256. See THIRD_PARTY.md.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# nlohmann/json (MIT), header-only.
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

# mbedTLS (Apache-2.0), 3.6 LTS, built from the same pinned tarball on PC and Switch.
# On Switch a user config (cmake/mbedtls/switch_config.h) replaces the platform entropy
# with libnx randomGet() and drops the Unix-only modules. The devkitPro portlibs ship
# mbedTLS 2.28 too: nothing may link it (checked in CI, docs/decisions/0014).
# FAINA_MBEDTLS_SWITCH_CONFIG on PC applies the same configuration with PC stand-ins for
# the libnx hooks, so the test suite exercises it (asan preset).
if(FAINA_SWITCH)
  set(FAINA_MBEDTLS_VERSION "3.6.8" CACHE STRING "" FORCE)
  set(FAINA_MBEDTLS_SWITCH_CONFIG ON CACHE BOOL "" FORCE)
endif()
if(FAINA_MBEDTLS_VERSION STREQUAL "3.6.8")
  set(_mbedtls_hash bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b)
else()
  message(FATAL_ERROR "Unsupported FAINA_MBEDTLS_VERSION=${FAINA_MBEDTLS_VERSION}")
endif()
FetchContent_Declare(mbedtls
  URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-${FAINA_MBEDTLS_VERSION}/mbedtls-${FAINA_MBEDTLS_VERSION}.tar.bz2
  URL_HASH SHA256=${_mbedtls_hash}
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(GEN_FILES OFF CACHE BOOL "" FORCE)
set(INSTALL_MBEDTLS_HEADERS OFF CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(DISABLE_PACKAGE_CONFIG_AND_INSTALL ON CACHE BOOL "" FORCE)
if(FAINA_MBEDTLS_SWITCH_CONFIG)
  set(MBEDTLS_USER_CONFIG_FILE ${CMAKE_CURRENT_LIST_DIR}/mbedtls/switch_config.h CACHE FILEPATH "" FORCE)
else()
  set(MBEDTLS_USER_CONFIG_FILE "" CACHE FILEPATH "" FORCE)
endif()
FetchContent_MakeAvailable(mbedtls)
if(FAINA_SWITCH)
  target_sources(mbedcrypto PRIVATE ${CMAKE_CURRENT_LIST_DIR}/mbedtls/switch_platform.c)
elseif(FAINA_MBEDTLS_SWITCH_CONFIG)
  target_sources(mbedcrypto PRIVATE ${CMAKE_CURRENT_LIST_DIR}/mbedtls/pc_platform.c)
endif()
add_library(faina_mbedtls INTERFACE)
target_link_libraries(faina_mbedtls INTERFACE mbedtls mbedx509 mbedcrypto)

if(NOT FAINA_SWITCH AND FAINA_BUILD_TESTS)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
    URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

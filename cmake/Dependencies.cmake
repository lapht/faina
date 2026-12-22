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

# mbedTLS (Apache-2.0).
#  - Switch: the devkitPro portlibs build (switch-mbedtls, 2.28.x).
#  - PC: fetched release tarball. 3.6 LTS by default; 2.28.10 to mirror the Switch build.
add_library(faina_mbedtls INTERFACE)
if(FAINA_SWITCH)
  find_library(MBEDTLS_LIB mbedtls REQUIRED)
  find_library(MBEDX509_LIB mbedx509 REQUIRED)
  find_library(MBEDCRYPTO_LIB mbedcrypto REQUIRED)
  find_path(MBEDTLS_INCLUDE_DIR mbedtls/ssl.h REQUIRED)
  target_include_directories(faina_mbedtls INTERFACE ${MBEDTLS_INCLUDE_DIR})
  target_link_libraries(faina_mbedtls INTERFACE ${MBEDTLS_LIB} ${MBEDX509_LIB} ${MBEDCRYPTO_LIB})
else()
  if(FAINA_MBEDTLS_VERSION STREQUAL "3.6.8")
    set(_mbedtls_hash bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b)
  elseif(FAINA_MBEDTLS_VERSION STREQUAL "2.28.10")
    set(_mbedtls_hash 19e5b81fdac0fe22009b9e2bdcd52d7dcafbf62bc67fc59cf0a76b5b5540d149)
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
  # mbedTLS 2.28 declares cmake_minimum_required(2.8.12); CMake 4 needs this to configure it.
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  FetchContent_MakeAvailable(mbedtls)
  unset(CMAKE_POLICY_VERSION_MINIMUM)
  target_link_libraries(faina_mbedtls INTERFACE mbedtls mbedx509 mbedcrypto)
endif()

if(NOT FAINA_SWITCH AND FAINA_BUILD_TESTS)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
    URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

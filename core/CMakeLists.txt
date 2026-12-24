# SPDX-License-Identifier: GPL-3.0-or-later
# Commit: GITHUB_SHA in CI (the devkitPro container may refuse to run git on the
# checkout), else git, else "unknown".
if(DEFINED ENV{GITHUB_SHA})
  string(SUBSTRING "$ENV{GITHUB_SHA}" 0 12 FAINA_GIT_COMMIT)
else()
  execute_process(COMMAND git rev-parse --short=12 HEAD WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
                  OUTPUT_VARIABLE FAINA_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT FAINA_GIT_COMMIT)
    set(FAINA_GIT_COMMIT unknown)
  endif()
endif()

# Mozilla CA list (curl's PEM extract): pinned by date and SHA-256 in cacert.json,
# checked here so a modified file never reaches a build (tools/update_ca_bundle.py).
set(FAINA_CA_BUNDLE ${PROJECT_SOURCE_DIR}/data/ca/cacert.pem CACHE INTERNAL "")
file(READ ${PROJECT_SOURCE_DIR}/data/ca/cacert.json _ca_meta)
string(JSON FAINA_CA_BUNDLE_DATE GET "${_ca_meta}" date)
string(JSON _ca_sha GET "${_ca_meta}" sha256)
file(SHA256 ${FAINA_CA_BUNDLE} _ca_actual)
if(NOT _ca_actual STREQUAL _ca_sha)
  message(FATAL_ERROR "data/ca/cacert.pem does not match the SHA-256 in data/ca/cacert.json")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${FAINA_CA_BUNDLE} ${PROJECT_SOURCE_DIR}/data/ca/cacert.json)

configure_file(src/version.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/version.cpp @ONLY)

# Build time, used as the lower bound of a plausible wall clock. Honors
# SOURCE_DATE_EPOCH for reproducible builds.
string(TIMESTAMP FAINA_BUILD_EPOCH "%s" UTC)

add_library(faina_core STATIC
  src/compare.cpp
  src/discovery.cpp
  src/dns_check.cpp
  src/engine.cpp
  src/findings.cpp
  src/http.cpp
  src/i18n.cpp
  src/ipv4.cpp
  src/keyboard_layout.cpp
  src/parsers.cpp
  src/privacy.cpp
  src/report.cpp
  src/scan.cpp
  src/script.cpp
  src/script_engine.cpp
  src/signatures.cpp
  src/text.cpp
  src/tls_cert.cpp
  src/tls_hello.cpp
  src/toolbox.cpp
  src/upnp.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/version.cpp)

if(FAINA_SWITCH)
  # newlib hides BSD socket options (IP_MULTICAST_TTL, ...) in strict -std=c++17 mode.
  target_compile_definitions(faina_core PRIVATE _DEFAULT_SOURCE)
else()
  target_sources(faina_core PRIVATE src/platform_posix.cpp)
  target_compile_definitions(faina_core PUBLIC FAINA_HAVE_POSIX_PLATFORM=1)
endif()

target_include_directories(faina_core PUBLIC include)
target_compile_definitions(faina_core PRIVATE FAINA_BUILD_EPOCH=${FAINA_BUILD_EPOCH})
target_link_libraries(faina_core PUBLIC nlohmann_json::nlohmann_json PRIVATE faina_mbedtls)
target_compile_features(faina_core PUBLIC cxx_std_17)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(faina_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
  if(FAINA_WARNINGS_AS_ERRORS)
    target_compile_options(faina_core PRIVATE -Werror)
  endif()
endif()

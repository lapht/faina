# SPDX-License-Identifier: GPL-3.0-or-later
configure_file(src/version.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/version.cpp @ONLY)

# Build time, used as the lower bound of a plausible wall clock. Honors
# SOURCE_DATE_EPOCH for reproducible builds.
string(TIMESTAMP FAINA_BUILD_EPOCH "%s" UTC)

add_library(faina_core STATIC
  src/discovery.cpp
  src/engine.cpp
  src/findings.cpp
  src/http.cpp
  src/i18n.cpp
  src/ipv4.cpp
  src/parsers.cpp
  src/report.cpp
  src/scan.cpp
  src/signatures.cpp
  src/text.cpp
  src/tls_cert.cpp
  src/tls_hello.cpp
  src/toolbox.cpp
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

# SPDX-License-Identifier: GPL-3.0-or-later
# libFuzzer targets for every parser that reads network or user data.
set(FAINA_FUZZERS fuzz_http fuzz_dns fuzz_tls_reply fuzz_signatures fuzz_text fuzz_toolbox fuzz_x509)
foreach(f ${FAINA_FUZZERS})
  add_executable(${f} ${f}.cpp)
  target_link_libraries(${f} PRIVATE faina_core faina_mbedtls)
  target_compile_definitions(${f} PRIVATE FAINA_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  target_link_options(${f} PRIVATE -fsanitize=fuzzer)
endforeach()

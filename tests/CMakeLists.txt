# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 COMPONENTS Interpreter)

add_executable(faina_tests
  unit/test_app_logic.cpp
  unit/test_case_log.cpp
  unit/test_engine.cpp
  unit/test_http_tls.cpp
  unit/test_i18n.cpp
  unit/test_ipv4.cpp
  unit/test_parsers.cpp
  unit/test_signatures.cpp
  unit/test_text.cpp
  unit/test_toolbox.cpp
  unit/test_trust_ledger.cpp
  unit/test_upnp.cpp
  unit/test_privacy.cpp
  unit/test_dns_check.cpp
  unit/test_guest_test.cpp
  unit/test_script.cpp
  unit/test_script_studio.cpp)
target_link_libraries(faina_tests PRIVATE faina_applogic faina_core faina_mbedtls GTest::gtest_main)
target_compile_definitions(faina_tests PRIVATE FAINA_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
include(GoogleTest)
gtest_discover_tests(faina_tests DISCOVERY_TIMEOUT 30 PROPERTIES TIMEOUT 60)

add_executable(faina-testcert tools/testcert.cpp)
target_link_libraries(faina-testcert PRIVATE faina_mbedtls)

if(Python3_FOUND)
  add_test(NAME i18n_check COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_i18n.py --root ${PROJECT_SOURCE_DIR})
  add_test(NAME i18n_checker_tests COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/i18n -v)
  add_test(NAME layouts_check COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_layouts.py)
  add_test(NAME tokens_check COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/check_tokens.py)
  add_test(NAME ca_bundle_check COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/update_ca_bundle.py --verify)
  add_test(NAME tools_tests COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tools -v)
  add_test(NAME cli_e2e COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/integration/e2e.py
           --cli $<TARGET_FILE:faina-cli> --testcert $<TARGET_FILE:faina-testcert>)
  set_tests_properties(cli_e2e PROPERTIES TIMEOUT 300)
endif()
add_test(NAME signatures_check COMMAND faina-cli --quiet signatures check ${PROJECT_SOURCE_DIR}/data/signatures)

if(FAINA_BUILD_FUZZERS)
  add_subdirectory(fuzz)
endif()

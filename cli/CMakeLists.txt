# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(faina-cli main.cpp)
target_link_libraries(faina-cli PRIVATE faina_core)
# Lets a build-tree binary find resources/, data/ and content/ without installing.
target_compile_definitions(faina-cli PRIVATE FAINA_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(faina-cli PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
  if(FAINA_WARNINGS_AS_ERRORS)
    target_compile_options(faina-cli PRIVATE -Werror)
  endif()
endif()

include(GNUInstallDirs)
install(TARGETS faina-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY ${PROJECT_SOURCE_DIR}/resources/i18n DESTINATION ${CMAKE_INSTALL_DATADIR}/faina/resources)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/data/signatures DESTINATION ${CMAKE_INSTALL_DATADIR}/faina/data)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/content/lessons DESTINATION ${CMAKE_INSTALL_DATADIR}/faina/content)

# SPDX-License-Identifier: GPL-3.0-or-later
# Switch homebrew (.nro). Configure with the devkitPro toolchain:
#   cmake -B build/switch -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake
add_executable(faina_app source/main.cpp source/platform_switch.cpp)
target_link_libraries(faina_app PRIVATE faina_core)
target_compile_options(faina_app PRIVATE -Wall -Wextra)
set_target_properties(faina_app PROPERTIES OUTPUT_NAME faina)

# romfs: translation files (borealis layout), lessons and signatures.
set(FAINA_ROMFS ${CMAKE_CURRENT_BINARY_DIR}/romfs)
file(REMOVE_RECURSE ${FAINA_ROMFS})
file(COPY ${PROJECT_SOURCE_DIR}/resources/i18n DESTINATION ${FAINA_ROMFS})
file(COPY ${PROJECT_SOURCE_DIR}/content/lessons DESTINATION ${FAINA_ROMFS})
file(COPY ${PROJECT_SOURCE_DIR}/data/signatures DESTINATION ${FAINA_ROMFS})

nx_generate_nacp(faina.nacp NAME "Faina" AUTHOR "Faina contributors" VERSION "${FAINA_VERSION_STRING}")
nx_create_nro(faina_app
  OUTPUT ${CMAKE_BINARY_DIR}/faina.nro
  NACP faina.nacp
  ICON ${PROJECT_SOURCE_DIR}/brand/placeholder-icon.jpg
  ROMFS ${FAINA_ROMFS})

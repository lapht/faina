# SPDX-License-Identifier: GPL-3.0-or-later
# Switch homebrew (.nro). Configure with the devkitPro toolchain:
#   cmake -B build/switch -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake
add_executable(faina_app source/main.cpp source/platform_switch.cpp)
target_link_libraries(faina_app PRIVATE faina_core)
target_compile_options(faina_app PRIVATE -Wall -Wextra)
# Link map: CI checks with tools/check_link_map.py that no library comes from the
# devkitPro portlibs mbedTLS 2.28 (docs/decisions/0014-mbedtls-36-on-switch.md).
target_link_options(faina_app PRIVATE "LINKER:-Map=${CMAKE_BINARY_DIR}/faina.map")
set_target_properties(faina_app PROPERTIES OUTPUT_NAME faina)

# romfs: translation files (borealis layout), lessons, signatures and the artwork the
# app needs, taken from brand/ at configure time. Editing any of these files re-runs
# the configure step, so the romfs never goes stale.
set(FAINA_ROMFS ${CMAKE_CURRENT_BINARY_DIR}/romfs)
set(FAINA_BRAND ${PROJECT_SOURCE_DIR}/brand)
file(REMOVE_RECURSE ${FAINA_ROMFS})
file(COPY ${PROJECT_SOURCE_DIR}/resources/i18n DESTINATION ${FAINA_ROMFS})
file(COPY ${PROJECT_SOURCE_DIR}/content/lessons DESTINATION ${FAINA_ROMFS})
file(COPY ${PROJECT_SOURCE_DIR}/data/signatures DESTINATION ${FAINA_ROMFS})
# Mozilla CA list (MPL 2.0), verified against data/ca/cacert.json in core/CMakeLists.txt.
file(COPY ${FAINA_CA_BUNDLE} ${PROJECT_SOURCE_DIR}/data/ca/cacert.json DESTINATION ${FAINA_ROMFS}/ca)

# Only what the app uses: PNG atlases (not SVG), scenes, fonts with their OFL texts, and
# the CC BY-SA license of the artwork. Mock-ups, sources and logo variants stay out.
file(GLOB FAINA_BRAND_SCENES CONFIGURE_DEPENDS ${FAINA_BRAND}/scenes/*.png)
file(GLOB FAINA_BRAND_FONTS CONFIGURE_DEPENDS ${FAINA_BRAND}/fonts/*.ttf ${FAINA_BRAND}/fonts/OFL-*.txt)
set(FAINA_BRAND_ATLASES
  ${FAINA_BRAND}/mascot/atlas.png ${FAINA_BRAND}/mascot/atlas.json
  ${FAINA_BRAND}/icons/atlas.png ${FAINA_BRAND}/icons/atlas.json)
file(COPY ${FAINA_BRAND}/mascot/atlas.png ${FAINA_BRAND}/mascot/atlas.json DESTINATION ${FAINA_ROMFS}/brand/mascot)
file(COPY ${FAINA_BRAND}/icons/atlas.png ${FAINA_BRAND}/icons/atlas.json DESTINATION ${FAINA_ROMFS}/brand/icons)
file(COPY ${FAINA_BRAND_SCENES} DESTINATION ${FAINA_ROMFS}/brand/scenes)
file(COPY ${FAINA_BRAND_FONTS} DESTINATION ${FAINA_ROMFS}/brand/fonts)
file(COPY ${FAINA_BRAND}/LICENSE DESTINATION ${FAINA_ROMFS}/brand)
set(FAINA_ICON ${FAINA_BRAND}/logo/icon-256.jpg)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${FAINA_BRAND_ATLASES} ${FAINA_BRAND_SCENES} ${FAINA_BRAND_FONTS} ${FAINA_BRAND}/LICENSE ${FAINA_ICON})

nx_generate_nacp(faina.nacp NAME "Faina" AUTHOR "Faina contributors" VERSION "${FAINA_VERSION_STRING}")
nx_create_nro(faina_app
  OUTPUT ${CMAKE_BINARY_DIR}/faina.nro
  NACP faina.nacp
  ICON ${FAINA_ICON}
  ROMFS ${FAINA_ROMFS})

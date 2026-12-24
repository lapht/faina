# SPDX-License-Identifier: GPL-3.0-or-later
# The Faina app: borealis UI on top of the engine. Builds as a Switch .nro (devkitPro
# toolchain) and as a desktop program on PC (-DFAINA_BUILD_APP=ON, preset "app").

# Resources: the romfs on Switch, ./resources next to the program on PC. Same content.
set(FAINA_RES ${CMAKE_CURRENT_BINARY_DIR}/resources)
set(BRLS_RESOURCES_DIR ${CMAKE_CURRENT_BINARY_DIR})
include(${PROJECT_SOURCE_DIR}/cmake/Borealis.cmake)

file(GLOB FAINA_APP_SOURCES CONFIGURE_DEPENDS source/*.cpp source/ui/*.cpp)
list(REMOVE_ITEM FAINA_APP_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/source/platform_switch.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/source/services_switch.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/source/services_pc.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/source/usb_keyboard_switch.cpp)
if(FAINA_SWITCH)
  list(APPEND FAINA_APP_SOURCES source/platform_switch.cpp source/services_switch.cpp
       # USB Studio keyboard (#20): NXHID's usb:ds code (MIT), Switch only.
       source/usb_keyboard_switch.cpp source/usb/usb_keyboard.c
       # Socket, romfs and service init/exit (userAppInit); see docs/decisions/0017-borealis.md.
       ${borealis_SOURCE_DIR}/library/lib/platforms/switch/switch_wrapper.c)
else()
  list(APPEND FAINA_APP_SOURCES source/services_pc.cpp)
endif()

add_executable(faina_app ${FAINA_APP_SOURCES})
target_include_directories(faina_app PRIVATE source ${PROJECT_SOURCE_DIR}/brand/tokens)
target_link_libraries(faina_app PRIVATE faina_applogic faina_core borealis)
target_compile_features(faina_app PRIVATE cxx_std_17)
target_compile_options(faina_app PRIVATE -Wall -Wextra)
set_target_properties(faina_app PROPERTIES OUTPUT_NAME faina)

# ---- resources (romfs) ----------------------------------------------------------------
# Translation files (borealis layout), lessons, quizzes, challenges, signatures, the CA
# list and the artwork the app draws, copied at configure time. Editing any of them
# re-runs the configure step. No font comes from borealis (decision 0017).
set(FAINA_BRAND ${PROJECT_SOURCE_DIR}/brand)
file(REMOVE_RECURSE ${FAINA_RES})
file(COPY ${PROJECT_SOURCE_DIR}/resources/i18n DESTINATION ${FAINA_RES})
file(COPY ${PROJECT_SOURCE_DIR}/content/lessons ${PROJECT_SOURCE_DIR}/content/quizzes
          ${PROJECT_SOURCE_DIR}/content/challenges ${PROJECT_SOURCE_DIR}/content/scripts DESTINATION ${FAINA_RES})
file(COPY ${PROJECT_SOURCE_DIR}/data/signatures ${PROJECT_SOURCE_DIR}/data/privacy ${PROJECT_SOURCE_DIR}/data/layouts
     DESTINATION ${FAINA_RES})
file(COPY ${FAINA_CA_BUNDLE} ${PROJECT_SOURCE_DIR}/data/ca/cacert.json DESTINATION ${FAINA_RES}/ca)
file(COPY ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/THIRD_PARTY.md DESTINATION ${FAINA_RES}/licenses)
file(COPY ${borealis_SOURCE_DIR}/LICENSE ${borealis_SOURCE_DIR}/NOTICE DESTINATION ${FAINA_RES}/licenses/borealis)
foreach(_lib fmt nanovg tweeny yoga)
  file(COPY ${borealis_SOURCE_DIR}/library/lib/extern/${_lib}/LICENSE DESTINATION ${FAINA_RES}/licenses/borealis/${_lib})
endforeach()
file(COPY ${borealis_SOURCE_DIR}/library/lib/extern/switch-libpulsar/LICENSE.md
     DESTINATION ${FAINA_RES}/licenses/borealis/switch-libpulsar)

file(GLOB FAINA_BRAND_SCENES CONFIGURE_DEPENDS ${FAINA_BRAND}/scenes/*.png)
file(GLOB FAINA_BRAND_FONTS CONFIGURE_DEPENDS ${FAINA_BRAND}/fonts/*.ttf ${FAINA_BRAND}/fonts/OFL-*.txt)
file(GLOB_RECURSE FAINA_CONTENT CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/content/* ${PROJECT_SOURCE_DIR}/resources/i18n/*
     ${PROJECT_SOURCE_DIR}/data/privacy/* ${PROJECT_SOURCE_DIR}/data/layouts/*)
set(FAINA_BRAND_ATLASES
  ${FAINA_BRAND}/mascot/atlas.png ${FAINA_BRAND}/mascot/atlas.json
  ${FAINA_BRAND}/icons/atlas.png ${FAINA_BRAND}/icons/atlas.json)
file(COPY ${FAINA_BRAND}/mascot/atlas.png ${FAINA_BRAND}/mascot/atlas.json DESTINATION ${FAINA_RES}/brand/mascot)
file(COPY ${FAINA_BRAND}/icons/atlas.png ${FAINA_BRAND}/icons/atlas.json DESTINATION ${FAINA_RES}/brand/icons)
file(COPY ${FAINA_BRAND_SCENES} DESTINATION ${FAINA_RES}/brand/scenes)
file(COPY ${FAINA_BRAND_FONTS} DESTINATION ${FAINA_RES}/brand/fonts)
file(COPY ${FAINA_BRAND}/LICENSE DESTINATION ${FAINA_RES}/brand)
set(FAINA_ICON ${FAINA_BRAND}/logo/icon-256.jpg)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${FAINA_BRAND_ATLASES} ${FAINA_BRAND_SCENES} ${FAINA_BRAND_FONTS} ${FAINA_BRAND}/LICENSE ${FAINA_ICON}
  ${FAINA_CONTENT})

if(FAINA_SWITCH)
  # Link map: CI checks with tools/check_link_map.py that no library comes from the
  # devkitPro portlibs mbedTLS 2.28 (docs/decisions/0014-mbedtls-36-on-switch.md).
  target_link_options(faina_app PRIVATE "LINKER:-Map=${CMAKE_BINARY_DIR}/faina.map")
  nx_generate_nacp(faina.nacp NAME "Faina" AUTHOR "Faina contributors" VERSION "${FAINA_VERSION_STRING}")
  nx_create_nro(faina_app
    OUTPUT ${CMAKE_BINARY_DIR}/faina.nro
    NACP faina.nacp
    ICON ${FAINA_ICON}
    ROMFS ${FAINA_RES})
endif()

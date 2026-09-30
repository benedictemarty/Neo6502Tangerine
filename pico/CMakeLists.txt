# SPDX-License-Identifier: EUPL-1.2
# Firmware Microtan 65 pour Olimex Neo6502.
#   cmake -S pico -B build/pico -G Ninja && ninja -C build/pico
cmake_minimum_required(VERSION 3.13)

if (NOT DEFINED ENV{PICO_SDK_PATH} AND NOT DEFINED PICO_SDK_PATH)
    set(PICO_SDK_PATH $ENV{HOME}/pico-sdk)
endif()
set(PICO_BOARD olimex_neo6502)
set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)

include(pico_sdk_import.cmake)
project(microtan_neo6502 C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(MT_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
set(PICODVI_PATH ${CMAKE_CURRENT_LIST_DIR}/lib/PicoDVI CACHE PATH "PicoDVI (scripts/fetch_pico_deps.sh)")
set(MT_ROM ${MT_ROOT}/roms/mt65/tanbug_orig.k3 CACHE FILEPATH "ROM moniteur 2 Ko")
set(MT_CHARSET ${MT_ROOT}/roms/mt65/charset.rom CACHE FILEPATH "Jeu de caractères 2 Ko")
set(MT_RAM_SIZE 0x400 CACHE STRING "RAM depuis $0000")

if (NOT EXISTS ${PICODVI_PATH}/software/libdvi/CMakeLists.txt)
    message(FATAL_ERROR "PicoDVI absent : lancer scripts/fetch_pico_deps.sh")
endif()
add_subdirectory(${PICODVI_PATH}/software/libdvi libdvi)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/mt_roms.h
    COMMAND Python3::Interpreter ${MT_ROOT}/tools/bin2c.py ${CMAKE_CURRENT_BINARY_DIR}/mt_roms.h
            mt_rom=${MT_ROM}:2048 mt_charset=${MT_CHARSET}:2048
    DEPENDS ${MT_ROOT}/tools/bin2c.py ${MT_ROM} ${MT_CHARSET}
    COMMENT "ROMs -> mt_roms.h")

add_executable(microtan
    main.c
    usb_kbd.c
    ${MT_ROOT}/src/microtan.c
    ${MT_ROOT}/src/hid_keys.c
    ${MT_ROOT}/src/scale.c
    ${CMAKE_CURRENT_BINARY_DIR}/mt_roms.h)

target_include_directories(microtan PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
    ${MT_ROOT}/src
    ${PICODVI_PATH}/software/include)

target_compile_definitions(microtan PRIVATE
    MT_PICO=1
    MT_RAM_SIZE=${MT_RAM_SIZE}
    DVI_DEFAULT_SERIAL_CONFIG=olimex_neo6502_cfg
    DVI_VERTICAL_REPEAT=1
    DVI_MONOCHROME_TMDS=1)

# Avertissements bloquants pour notre code seulement (pas pour PicoDVI ni le SDK).
set_source_files_properties(main.c usb_kbd.c ${MT_ROOT}/src/microtan.c ${MT_ROOT}/src/hid_keys.c ${MT_ROOT}/src/scale.c
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")

target_link_libraries(microtan
    pico_stdlib
    pico_multicore
    libdvi
    tinyusb_host)

pico_enable_stdio_uart(microtan 1)
pico_enable_stdio_usb(microtan 0)
pico_add_extra_outputs(microtan)

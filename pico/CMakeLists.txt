# SPDX-License-Identifier: EUPL-1.2
# Firmware Microtan 65 pour Olimex Neo6502.
#   cmake -S pico -B build/pico -G Ninja && ninja -C build/pico
cmake_minimum_required(VERSION 3.13)

if (NOT DEFINED ENV{PICO_SDK_PATH} AND NOT DEFINED PICO_SDK_PATH)
    set(PICO_SDK_PATH $ENV{HOME}/pico-sdk)
endif()
# TinyUSB 0.21.0 (règle commune Neo6502 : pilote hôte RP2040 corrigé) plutôt que la 0.18.0 du pico-sdk 2.2.0 :
# copie du projet avec le correctif Data Seq du socle (scripts/fetch_tinyusb.sh, make tinyusb) ;
# -DPICO_TINYUSB_PATH=… pour une autre copie.
if (NOT DEFINED PICO_TINYUSB_PATH AND NOT DEFINED ENV{PICO_TINYUSB_PATH})
    get_filename_component(PICO_TINYUSB_PATH ${CMAKE_CURRENT_LIST_DIR}/../build/tinyusb ABSOLUTE)
    if (NOT EXISTS ${PICO_TINYUSB_PATH}/NEO_PATCH)
        message(FATAL_ERROR "TinyUSB corrigée absente : make tinyusb")
    endif()
endif()
set(PICO_BOARD olimex_neo6502)
set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)

include(pico_sdk_import.cmake)
project(microtan_neo6502 C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(MT_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
# Briques du socle Neo6502 (ADR 0004), extraites par scripts/fetch_socle.sh (make socle).
set(MT_SOCLE ${MT_ROOT}/build/socle CACHE PATH "Briques du socle Neo6502Socle (étiquette épinglée)")
if (NOT EXISTS ${MT_SOCLE}/SOCLE)
    message(FATAL_ERROR "Socle absent : make socle")
endif()
set(PICODVI_PATH ${CMAKE_CURRENT_LIST_DIR}/lib/PicoDVI CACHE PATH "PicoDVI (scripts/fetch_pico_deps.sh)")
if (MT_COLOUR_VDU)
    set(MT_ROM_DEFAULT ${MT_ROOT}/roms/mt65/tanbug3b.k3)      # TANBUG V3B : affiche sur la Colour VDU, connaît TANDOS
else()
    set(MT_ROM_DEFAULT ${MT_ROOT}/roms/mt65/tanbug_orig.k3)
endif()
set(MT_ROM ${MT_ROM_DEFAULT} CACHE FILEPATH "ROM moniteur 2 Ko")
set(MT_CHARSET ${MT_ROOT}/roms/mt65/charset.rom CACHE FILEPATH "Jeu de caractères 2 Ko")
set(MT_RAM_SIZE 0x400 CACHE STRING "RAM depuis $0000 (TANEX la porte à $2000 au moins)")
option(MT_TANEX "Carte TANEX (BASIC, XBUG, VIA, RAM jusqu'à $1FFF)" ON)
option(MT_TANRAM "Carte TANRAM : 40 Ko de RAM en $2000-$BBFF (MAME tanram.cpp)" OFF)
option(MT_SOUND "Carte son Bulldog (2 x AY-3-8910, sortie PWM GPIO20 par audio.c du socle)" ON)
option(MT_COLOUR_VDU "Colour VDU de Mousepacket (64 x 25 Télétexte, F2 bascule d'écran) ; moniteur TANBUG V3B" OFF)
# Jeux .dmp intégrés au firmware (menu F1) ; non versionnés (references/, scripts/fetch_references.sh).
set(MT_GAMES_DIR ${MT_ROOT}/references/microtan65/programs CACHE PATH "Dossier des jeux .dmp/.m65 à intégrer")
set(MT_TANEX_ROM ${MT_ROOT}/roms/mt65/tanex.rom CACHE FILEPATH "ROM TANEX 14 Ko ($C000-$F7FF)")
# TANDOS : seul TANBUG V3B (variante Colour VDU) sait s'en servir.
if (MT_COLOUR_VDU)
    set(MT_TANDOS_DEFAULT ON)
else()
    set(MT_TANDOS_DEFAULT OFF)
endif()
option(MT_TANDOS "Carte TANDOS (WD1793, disquettes .img sur la clé USB ou le réseau net:)" ${MT_TANDOS_DEFAULT})
set(MT_TANDOS_ROM ${MT_ROOT}/roms/tandos.rom CACHE FILEPATH "ROM TANDOS 4 Ko (DBASIC $A800, TANDOS $B000)")

if (NOT EXISTS ${PICODVI_PATH}/software/libdvi/CMakeLists.txt)
    message(FATAL_ERROR "PicoDVI absent : lancer scripts/fetch_pico_deps.sh")
endif()
add_subdirectory(${PICODVI_PATH}/software/libdvi libdvi)
add_subdirectory(${MT_SOCLE}/platforms/rp2040/lib/fatfs/source fatfs)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(MT_ROM_ARGS mt_rom=${MT_ROM}:2048 mt_charset=${MT_CHARSET}:2048)
set(MT_ROM_DEPS ${MT_ROM} ${MT_CHARSET})
if (MT_TANEX)
    list(APPEND MT_ROM_ARGS mt_tanex_rom=${MT_TANEX_ROM}:14336)
    list(APPEND MT_ROM_DEPS ${MT_TANEX_ROM})
endif()
if (MT_TANDOS)
    list(APPEND MT_ROM_ARGS mt_tandos_rom=${MT_TANDOS_ROM}:4096)
    list(APPEND MT_ROM_DEPS ${MT_TANDOS_ROM})
endif()
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/mt_roms.h
    COMMAND Python3::Interpreter ${MT_ROOT}/tools/bin2c.py ${CMAKE_CURRENT_BINARY_DIR}/mt_roms.h ${MT_ROM_ARGS}
    DEPENDS ${MT_ROOT}/tools/bin2c.py ${MT_ROM_DEPS}
    COMMENT "ROMs -> mt_roms.h")

file(GLOB MT_GAME_FILES ${MT_GAMES_DIR}/*.m65 ${MT_GAMES_DIR}/*.dmp)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/mt_games.h
    COMMAND Python3::Interpreter ${MT_ROOT}/tools/games2c.py ${CMAKE_CURRENT_BINARY_DIR}/mt_games.h ${MT_GAMES_DIR} 14
    DEPENDS ${MT_ROOT}/tools/games2c.py ${MT_GAME_FILES}
    COMMENT "Jeux -> mt_games.h")

add_executable(microtan
    main.c
    ui.c
    usb_kbd.c
    ${MT_ROOT}/src/microtan.c
    ${MT_SOCLE}/src/chips/via6522.c
    ${MT_ROOT}/src/bulldog.c
    ${MT_ROOT}/src/mpvdu.c
    ${MT_ROOT}/src/teletext.c
    ${MT_ROOT}/src/tandos.c
    ${MT_ROOT}/src/tape.c
    ${MT_ROOT}/src/wavfile.c
    ${MT_ROOT}/src/tapfile.c
    ${MT_ROOT}/src/hexfile.c
    ${MT_ROOT}/src/disks.c
    ${MT_ROOT}/src/mt_menu.c
    ${MT_SOCLE}/platforms/rp2040/src/msc_app.c
    ${MT_SOCLE}/platforms/rp2040/src/neo_storage_fatfs.c
    ${MT_SOCLE}/platforms/rp2040/src/neo_cdc_serial.c
    ${MT_SOCLE}/platforms/rp2040/src/neo_net.c
    ${MT_SOCLE}/platforms/rp2040/src/audio.c
    ${MT_ROOT}/src/hid_keys.c
    ${MT_ROOT}/src/scale.c
    ${MT_ROOT}/src/snapshot.c
    ${CMAKE_CURRENT_BINARY_DIR}/mt_roms.h
    ${CMAKE_CURRENT_BINARY_DIR}/mt_games.h)

target_include_directories(microtan PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
    ${MT_ROOT}/src
    ${MT_SOCLE}/src/chips
    ${MT_SOCLE}/src/systems
    ${MT_SOCLE}/src
    ${MT_SOCLE}/platforms/rp2040/lib/fatfs/source
    ${MT_SOCLE}/platforms/rp2040/src
    ${PICODVI_PATH}/software/include)

target_compile_definitions(microtan PRIVATE
    MT_PICO=1
    PICO_HEAP_SIZE=0x7000       # 4 tampons TMDS de 5 760 octets (3 voies x 960 / 2 mots) + arrondi de malloc ; échec à l'édition des liens plutôt que sur la carte
    MT_RAM_SIZE=${MT_RAM_SIZE}
    DVI_DEFAULT_SERIAL_CONFIG=olimex_neo6502_cfg
    MSC_IO_TIMEOUT_US=5000000   # clé lente : 5 s avant abandon (un abandon rend la clé muette)
    DVI_N_TMDS_BUFFERS=4        # 3 voies (couleur) ; 2 retenus par le pipeline DMA, ~59 µs par tampon
    $<$<BOOL:${MT_TANEX}>:MT_TANEX=1>
    $<$<BOOL:${MT_SOUND}>:MT_SOUND=1>
    $<$<BOOL:${MT_COLOUR_VDU}>:MT_COLOUR_VDU=1>
    $<$<BOOL:${MT_TANDOS}>:MT_TANDOS=1>
    $<$<BOOL:${MT_TANRAM}>:MT_TANRAM=1>
    NEO_FATFS_FILES=9           # 8 unités TANDOS + MICROTAN.CFG
    NEO_FATFS_SYNC_DELAY_MS=500 # f_sync 500 ms après la dernière écriture, ou à la fermeture : un f_sync par
                                # tampon de cassette coûtait ≈ 100 ms (6502 à 329 kHz en enregistrant, v0.32.1)
    CFG_TUH_CDC=2               # modem Wi-Fi (Neo6502picowifi) : port AT + port TNFS (réseau net:)
    CFG_TUH_CDC_RX_BUFSIZE=256
    CFG_TUH_CDC_TX_BUFSIZE=256)

# Avertissements bloquants pour notre code seulement (pas pour PicoDVI ni le SDK).
# VIA unique du socle : fonctions appelées à chaque cycle de bus placées en RAM (comme l'Oric de reload).
set_source_files_properties(${MT_SOCLE}/src/chips/via6522.c PROPERTIES COMPILE_DEFINITIONS "VIA6522_HOT=__attribute__((section(\".time_critical.via\")))")
# Rendu du cœur 1 : pas de table de saut (switch), qui serait en flash.
set_source_files_properties(${MT_ROOT}/src/teletext.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror;-fno-jump-tables")
set_source_files_properties(main.c ui.c usb_kbd.c ${MT_ROOT}/src/microtan.c ${MT_ROOT}/src/bulldog.c ${MT_ROOT}/src/mpvdu.c ${MT_ROOT}/src/tandos.c ${MT_ROOT}/src/tape.c ${MT_ROOT}/src/wavfile.c ${MT_ROOT}/src/tapfile.c ${MT_ROOT}/src/hexfile.c ${MT_ROOT}/src/disks.c ${MT_ROOT}/src/mt_menu.c ${MT_ROOT}/src/snapshot.c ${MT_ROOT}/src/hid_keys.c ${MT_ROOT}/src/scale.c
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror")

target_link_libraries(microtan
    pico_stdlib
    pico_multicore
    libdvi
    tinyusb_host
    fatfs
    hardware_pwm
    hardware_dma)

pico_enable_stdio_uart(microtan 1)
pico_enable_stdio_usb(microtan 0)
pico_add_extra_outputs(microtan)

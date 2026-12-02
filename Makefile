CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -O2
# Tests unitaires : un débordement de mémoire ou un comportement indéfini arrête le test.
SANITIZE ?= -g -fsanitize=address,undefined -fno-sanitize-recover=all
# Cœur 65C02 validé SingleStepTests, lié depuis Phosphoneo (EUPL-1.2, même auteur).
PHOSPHONEO ?= $(HOME)/Projets/Phosphoneo
# Émulateur RP2040 (libemul) pour la co-simulation du firmware.
LOCI_EMUL_DIR ?= $(HOME)/loci/emul
PICO_SDK_PATH ?= $(HOME)/pico-sdk
PICO_BUILD = $(BUILD)/pico
# Briques du socle Neo6502 (Neo6502Socle) à une étiquette épinglée (ADR 0004) : scripts/fetch_socle.sh.
SOCLE = $(BUILD)/socle
SOCLE_TAG ?= socle-2026-11-11-32
CORE_SRC = src/microtan.c $(SOCLE)/src/chips/via6522.c src/bulldog.c src/mpvdu.c src/teletext.c src/tandos.c src/tape.c
CORE_DEP = $(CORE_SRC) src/microtan.h src/bulldog.h src/mpvdu.h src/teletext.h src/tandos.h src/tape.h $(SOCLE)/SOCLE
CORE_INC = -I$(SOCLE)/src/chips -I$(SOCLE)/src/systems -I$(SOCLE)/src
# TinyUSB 0.21.0 copiée dans le projet, avec le correctif Data Seq du socle : scripts/fetch_tinyusb.sh.
TINYUSB = $(BUILD)/tinyusb
# Menu OSD et disquettes par neo_storage (socle : osd.h, neo_storage.h)
MENU_SRC = src/disks.c src/mt_menu.c src/wavfile.c src/tapfile.c src/hexfile.c
MENU_DEP = $(MENU_SRC) src/disks.h src/mt_menu.h src/wavfile.h src/tapfile.h src/hexfile.h
# Second SDK (1.5.1, celui de Neo6502Socle et des autres projets Neo6502) : compatibilité du correctif PicoDVI.
PICO_SDK15_PATH ?= $(HOME)/Projets/Neo6502Socle/platforms/rp2040/lib/pico-sdk
PICO_TINYUSB15_PATH ?= $(HOME)/Projets/Neo6502Socle/platforms/rp2040/lib/tinyusb
BUILD   := build

.PHONY: tinyusb test-tinyusb test-version test-menu tnfsd all references roms socle test-core1 firmware-vdu test-teletext host firmware firmware-sdk15 pico-deps cosim test test-roms test-core test-via test-hid test-scale test-host test-golden test-cosim clean

all: test

references:
	./scripts/fetch_references.sh

roms:
	./scripts/extract_roms.sh

$(SOCLE)/SOCLE: scripts/fetch_socle.sh
	SOCLE_TAG=$(SOCLE_TAG) ./scripts/fetch_socle.sh

socle: $(SOCLE)/SOCLE

$(BUILD)/test_core: tests/test_core.c $(CORE_DEP) src/snapshot.c src/snapshot.h src/hexfile.c src/hexfile.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) $(CORE_INC) -o $@ tests/test_core.c $(CORE_SRC) src/snapshot.c src/hexfile.c

$(BUILD)/mt_host: host/mt_host.c $(CORE_DEP) $(MENU_DEP) src/snapshot.c src/snapshot.h $(PHOSPHONEO)/src/cpu/cpu65c02.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CORE_INC) -I$(SOCLE) -I$(PHOSPHONEO)/include -o $@ host/mt_host.c $(CORE_SRC) $(MENU_SRC) src/snapshot.c $(PHOSPHONEO)/src/cpu/cpu65c02.c

host: $(BUILD)/mt_host

# mt_host sous AddressSanitizer et UndefinedBehaviorSanitizer : mêmes scénarios que test-host, test-golden et test-cosim
$(BUILD)/mt_host_san: host/mt_host.c $(CORE_DEP) $(MENU_DEP) src/snapshot.c src/snapshot.h $(PHOSPHONEO)/src/cpu/cpu65c02.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) $(CORE_INC) -I$(SOCLE) -I$(PHOSPHONEO)/include -o $@ host/mt_host.c $(CORE_SRC) $(MENU_SRC) src/snapshot.c $(PHOSPHONEO)/src/cpu/cpu65c02.c

test-sanitize: $(BUILD)/mt_host_san $(BUILD)/tnfsd/bin/tnfsd
	MT_HOST=$(abspath $(BUILD)/mt_host_san) ./tests/test_host.sh
	MT_HOST=$(abspath $(BUILD)/mt_host_san) ./tests/test_golden_mame.sh

# tnfsd de référence (references/spectranet) recompilé sur un port privé : le port 16384 est fixé dans
# config.h, et une autre session (reload-emulator) peut y faire tourner son propre serveur.
TNFSD_SRC = references/spectranet/tnfs/tnfsd
TNFS_TEST_PORT = 16485
tnfsd: $(BUILD)/tnfsd/bin/tnfsd
$(BUILD)/tnfsd/bin/tnfsd:
	@[ -d $(TNFSD_SRC) ] || { echo "tnfsd : $(TNFSD_SRC) absent (make references)"; exit 1; }
	rm -rf $(BUILD)/tnfsd && mkdir -p $(BUILD) && cp -r $(TNFSD_SRC) $(BUILD)/tnfsd
	rm -f $(BUILD)/tnfsd/bin/* $(BUILD)/tnfsd/*.o
	sed -i 's/^#define TNFSD_PORT\t16384/#define TNFSD_PORT\t$(TNFS_TEST_PORT)/' $(BUILD)/tnfsd/config.h
	grep -q "TNFSD_PORT.$(TNFS_TEST_PORT)" $(BUILD)/tnfsd/config.h
	$(MAKE) -s -C $(BUILD)/tnfsd OS=LINUX >/dev/null 2>&1

$(BUILD)/test_via: tests/test_via.c $(CORE_DEP)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) $(CORE_INC) -o $@ tests/test_via.c $(CORE_SRC)

test-via: $(BUILD)/test_via
	./$(BUILD)/test_via

$(BUILD)/test_teletext: tests/test_teletext.c src/teletext.c src/teletext.h src/mpvdu.c src/mpvdu.h $(SOCLE)/SOCLE
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) $(CORE_INC) -o $@ tests/test_teletext.c src/teletext.c src/mpvdu.c

test-teletext: $(BUILD)/test_teletext
	./$(BUILD)/test_teletext

$(BUILD)/test_menu: tests/test_menu.c $(MENU_DEP) $(CORE_DEP)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) $(CORE_INC) -o $@ tests/test_menu.c $(MENU_SRC) $(CORE_SRC)

test-menu: $(BUILD)/test_menu
	./$(BUILD)/test_menu

$(BUILD)/test_hid_keys: tests/test_hid_keys.c src/hid_keys.c src/hid_keys.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) -o $@ tests/test_hid_keys.c src/hid_keys.c

test-hid: $(BUILD)/test_hid_keys
	./$(BUILD)/test_hid_keys

$(BUILD)/test_scale: tests/test_scale.c src/scale.c src/scale.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SANITIZE) -o $@ tests/test_scale.c src/scale.c

test-scale: $(BUILD)/test_scale
	./$(BUILD)/test_scale

pico-deps:
	./scripts/fetch_pico_deps.sh

$(TINYUSB)/NEO_PATCH: scripts/fetch_tinyusb.sh $(SOCLE)/SOCLE
	./scripts/fetch_tinyusb.sh

tinyusb: $(TINYUSB)/NEO_PATCH

# Firmware RP2040 : ignoré (SKIP) si pico-sdk, PicoDVI, TinyUSB ou arm-none-eabi-gcc manquent.
firmware: $(SOCLE)/SOCLE $(TINYUSB)/NEO_PATCH
	@if [ -d "$(PICO_SDK_PATH)" ] && [ -f pico/lib/PicoDVI/software/libdvi/CMakeLists.txt ] && [ -f $(TINYUSB)/NEO_PATCH ] && command -v arm-none-eabi-gcc >/dev/null; then \
		cmake -S pico -B $(PICO_BUILD) -G Ninja -DPICO_SDK_PATH=$(PICO_SDK_PATH) >/dev/null \
		&& { ninja -C $(PICO_BUILD) > $(BUILD)/pico-ninja.log 2>&1 || { tail -20 $(BUILD)/pico-ninja.log; echo "FAIL  firmware (journal : $(BUILD)/pico-ninja.log)"; exit 1; }; } \
		&& echo "PASS  firmware compilé ($(PICO_BUILD)/microtan.uf2)"; \
	else echo "SKIP  firmware (pico-sdk, PicoDVI, TinyUSB ou arm-none-eabi-gcc absent : make pico-deps)"; fi

# Le firmware doit aussi compiler avec le pico-sdk 1.5.1 (SKIP s'il est absent).
firmware-sdk15: $(SOCLE)/SOCLE
	@if [ -d "$(PICO_SDK15_PATH)" ] && [ -d "$(PICO_TINYUSB15_PATH)" ] && [ -f pico/lib/PicoDVI/software/libdvi/CMakeLists.txt ] && command -v arm-none-eabi-gcc >/dev/null; then \
		cmake -S pico -B $(BUILD)/pico-sdk15 -G Ninja -DPICO_SDK_PATH=$(PICO_SDK15_PATH) -DPICO_TINYUSB_PATH=$(PICO_TINYUSB15_PATH) >/dev/null \
		&& ninja -C $(BUILD)/pico-sdk15 >/dev/null && echo "PASS  firmware compilé avec le pico-sdk 1.5.1" \
		|| { echo "FAIL  firmware avec le pico-sdk 1.5.1"; exit 1; }; \
	else echo "SKIP  firmware avec le pico-sdk 1.5.1 ($(PICO_SDK15_PATH) absent)"; fi

$(BUILD)/mt_cosim: tests/cosim/mt_cosim.c $(PHOSPHONEO)/src/neo/cosim_bb.c $(PHOSPHONEO)/src/cpu/cpu65c02.c
	@mkdir -p $(BUILD)
	$(CC) -std=gnu11 -O2 -I$(PHOSPHONEO)/include -I$(LOCI_EMUL_DIR)/src -Wl,--wrap=emul_step_once -o $@ $^ $(LOCI_EMUL_DIR)/libemul.a -lpthread -lm

cosim:
	@if [ -f "$(LOCI_EMUL_DIR)/libemul.a" ]; then $(MAKE) --no-print-directory $(BUILD)/mt_cosim; \
	else echo "SKIP  mt_cosim ($(LOCI_EMUL_DIR)/libemul.a absent)"; fi

test-cosim: firmware firmware-vdu cosim $(BUILD)/mt_host
	./tests/test_cosim.sh

test-core1: firmware firmware-vdu
	./tests/test_core1_flash.sh
	ELF=$(BUILD)/pico-vdu/microtan.elf ./tests/test_core1_flash.sh

test-tinyusb: firmware firmware-vdu
	./tests/test_tinyusb.sh

# Variante Colour VDU (TANBUG V3B, F2 bascule d'écran).
firmware-vdu: $(SOCLE)/SOCLE $(TINYUSB)/NEO_PATCH
	@if [ -d "$(PICO_SDK_PATH)" ] && [ -f pico/lib/PicoDVI/software/libdvi/CMakeLists.txt ] && [ -f $(TINYUSB)/NEO_PATCH ] && command -v arm-none-eabi-gcc >/dev/null; then \
		cmake -S pico -B $(BUILD)/pico-vdu -G Ninja -DPICO_SDK_PATH=$(PICO_SDK_PATH) -DMT_COLOUR_VDU=ON >/dev/null \
		&& { ninja -C $(BUILD)/pico-vdu > $(BUILD)/pico-vdu-ninja.log 2>&1 || { tail -20 $(BUILD)/pico-vdu-ninja.log; echo "FAIL  firmware Colour VDU"; exit 1; }; } \
		&& echo "PASS  firmware Colour VDU compilé ($(BUILD)/pico-vdu/microtan.uf2)"; \
	else echo "SKIP  firmware Colour VDU"; fi

test-roms:
	./tests/test_roms.sh

test-core: $(BUILD)/test_core
	./$(BUILD)/test_core

test-host: $(BUILD)/mt_host $(BUILD)/tnfsd/bin/tnfsd
	./tests/test_host.sh

test-golden: $(BUILD)/mt_host
	./tests/test_golden_mame.sh

test-version:
	./tests/test_version.sh

test: test-version test-roms test-core test-teletext test-menu test-via test-hid test-scale test-host test-sanitize test-golden test-cosim test-core1 test-tinyusb firmware-sdk15

clean:
	rm -rf $(BUILD)

CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -O2
# Cœur 65C02 validé SingleStepTests, lié depuis Phosphoneo (EUPL-1.2, même auteur).
PHOSPHONEO ?= $(HOME)/Phosphoneo
# Émulateur RP2040 (libemul) pour la co-simulation du firmware.
LOCI_EMUL_DIR ?= $(HOME)/loci/emul
PICO_SDK_PATH ?= $(HOME)/pico-sdk
PICO_BUILD = $(BUILD)/pico
# Second SDK (1.5.1, celui de reload-emulator et des autres projets Neo6502) : compatibilité du correctif PicoDVI.
PICO_SDK15_PATH ?= $(HOME)/reload-emulator/platforms/rp2040/lib/pico-sdk
PICO_TINYUSB15_PATH ?= $(HOME)/reload-emulator/platforms/rp2040/lib/tinyusb
BUILD   := build

.PHONY: all references roms host firmware firmware-sdk15 pico-deps cosim test test-roms test-core test-via test-hid test-scale test-host test-golden test-cosim clean

all: test

references:
	./scripts/fetch_references.sh

roms:
	./scripts/extract_roms.sh

$(BUILD)/test_core: tests/test_core.c src/microtan.c src/microtan.h src/via6522.c src/via6522.h src/snapshot.c src/snapshot.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/test_core.c src/microtan.c src/via6522.c src/snapshot.c

$(BUILD)/mt_host: host/mt_host.c src/microtan.c src/microtan.h src/via6522.c src/via6522.h src/snapshot.c src/snapshot.h $(PHOSPHONEO)/src/cpu/cpu65c02.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -I$(PHOSPHONEO)/include -o $@ host/mt_host.c src/microtan.c src/via6522.c src/snapshot.c $(PHOSPHONEO)/src/cpu/cpu65c02.c

host: $(BUILD)/mt_host

$(BUILD)/test_via: tests/test_via.c src/via6522.c src/via6522.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/test_via.c src/via6522.c

test-via: $(BUILD)/test_via
	./$(BUILD)/test_via

$(BUILD)/test_hid_keys: tests/test_hid_keys.c src/hid_keys.c src/hid_keys.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/test_hid_keys.c src/hid_keys.c

test-hid: $(BUILD)/test_hid_keys
	./$(BUILD)/test_hid_keys

$(BUILD)/test_scale: tests/test_scale.c src/scale.c src/scale.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/test_scale.c src/scale.c

test-scale: $(BUILD)/test_scale
	./$(BUILD)/test_scale

pico-deps:
	./scripts/fetch_pico_deps.sh

# Firmware RP2040 : ignoré (SKIP) si pico-sdk, PicoDVI ou arm-none-eabi-gcc manquent.
firmware:
	@if [ -d "$(PICO_SDK_PATH)" ] && [ -f pico/lib/PicoDVI/software/libdvi/CMakeLists.txt ] && command -v arm-none-eabi-gcc >/dev/null; then \
		cmake -S pico -B $(PICO_BUILD) -G Ninja -DPICO_SDK_PATH=$(PICO_SDK_PATH) >/dev/null && ninja -C $(PICO_BUILD) | tail -1; \
	else echo "SKIP  firmware (pico-sdk, PicoDVI ou arm-none-eabi-gcc absent : make pico-deps)"; fi

# Le firmware doit aussi compiler avec le pico-sdk 1.5.1 (SKIP s'il est absent).
firmware-sdk15:
	@if [ -d "$(PICO_SDK15_PATH)" ] && [ -d "$(PICO_TINYUSB15_PATH)" ] && [ -f pico/lib/PicoDVI/software/libdvi/CMakeLists.txt ] && command -v arm-none-eabi-gcc >/dev/null; then \
		cmake -S pico -B $(BUILD)/pico-sdk15 -G Ninja -DPICO_SDK_PATH=$(PICO_SDK15_PATH) -DPICO_TINYUSB_PATH=$(PICO_TINYUSB15_PATH) >/dev/null \
		&& ninja -C $(BUILD)/pico-sdk15 >/dev/null && echo "PASS  firmware compilé avec le pico-sdk 1.5.1" \
		|| { echo "FAIL  firmware avec le pico-sdk 1.5.1"; exit 1; }; \
	else echo "SKIP  firmware avec le pico-sdk 1.5.1 ($(PICO_SDK15_PATH) absent)"; fi

$(BUILD)/mt_cosim: tests/cosim/mt_cosim.c $(PHOSPHONEO)/src/neo/cosim_bb.c $(PHOSPHONEO)/src/cpu/cpu65c02.c
	@mkdir -p $(BUILD)
	$(CC) -std=gnu11 -O2 -I$(PHOSPHONEO)/include -I$(LOCI_EMUL_DIR)/src -o $@ $^ $(LOCI_EMUL_DIR)/libemul.a -lpthread -lm

cosim:
	@if [ -f "$(LOCI_EMUL_DIR)/libemul.a" ]; then $(MAKE) --no-print-directory $(BUILD)/mt_cosim; \
	else echo "SKIP  mt_cosim ($(LOCI_EMUL_DIR)/libemul.a absent)"; fi

test-cosim: firmware cosim $(BUILD)/mt_host
	./tests/test_cosim.sh

test-roms:
	./tests/test_roms.sh

test-core: $(BUILD)/test_core
	./$(BUILD)/test_core

test-host: $(BUILD)/mt_host
	./tests/test_host.sh

test-golden: $(BUILD)/mt_host
	./tests/test_golden_mame.sh

test: test-roms test-core test-via test-hid test-scale test-host test-golden test-cosim firmware-sdk15

clean:
	rm -rf $(BUILD)

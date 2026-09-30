CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -O2
# Cœur 65C02 validé SingleStepTests, lié depuis Phosphoneo (EUPL-1.2, même auteur).
PHOSPHONEO ?= $(HOME)/Phosphoneo
BUILD   := build

.PHONY: all references roms host test test-roms test-core test-host test-golden clean

all: test

references:
	./scripts/fetch_references.sh

roms:
	./scripts/extract_roms.sh

$(BUILD)/test_core: tests/test_core.c src/microtan.c src/microtan.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/test_core.c src/microtan.c

$(BUILD)/mt_host: host/mt_host.c src/microtan.c src/microtan.h $(PHOSPHONEO)/src/cpu/cpu65c02.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -I$(PHOSPHONEO)/include -o $@ host/mt_host.c src/microtan.c $(PHOSPHONEO)/src/cpu/cpu65c02.c

host: $(BUILD)/mt_host

test-roms:
	./tests/test_roms.sh

test-core: $(BUILD)/test_core
	./$(BUILD)/test_core

test-host: $(BUILD)/mt_host
	./tests/test_host.sh

test-golden: $(BUILD)/mt_host
	./tests/test_golden_mame.sh

test: test-roms test-core test-host test-golden

clean:
	rm -rf $(BUILD)

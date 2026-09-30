CC      ?= cc
CFLAGS  ?= -std=c99 -Wall -Wextra -Werror -O2
BUILD   := build

.PHONY: all references roms test test-roms test-core clean

all: test

references:
	./scripts/fetch_references.sh

roms:
	./scripts/extract_roms.sh

$(BUILD)/test_core: tests/test_core.c src/microtan.c src/microtan.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tests/test_core.c src/microtan.c

test-roms:
	./tests/test_roms.sh

test-core: $(BUILD)/test_core
	./$(BUILD)/test_core

test: test-roms test-core

clean:
	rm -rf $(BUILD)

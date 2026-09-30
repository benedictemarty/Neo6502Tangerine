.PHONY: all references roms test

all: test

references:
	./scripts/fetch_references.sh

roms:
	./scripts/extract_roms.sh

test:
	./tests/test_roms.sh

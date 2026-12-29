# make jj2 lifts The Secret Files once, builds it and starts it; make help lists the rest.
TARGET ?= ubuntu
-include local.mk
# Where make unpack finds your zip files, and where it puts the games.
PACK  ?= jazzpack
GAMES ?= games
TARGETS := ubuntu raspberrypi windows webos wasm switch macos
IDS := battery-check jj2 jj2-christmas
.DEFAULT_GOAL := help
.PHONY: help unpack $(IDS) game wine-test network-test browser-network-test targets clean distclean

help:
	@echo "make unpack              take the games out of the zip files in $(PACK)/ into $(GAMES)/"
	@echo "make battery-check       Battery Check, from $(GAMES)/battery-check"
	@echo "make jj2                 Jazz Jackrabbit 2: The Secret Files, from $(GAMES)/jj2"
	@echo "make jj2-christmas       Jazz Jackrabbit 2: The Christmas Chronicles, from $(GAMES)/jj2-christmas"
	@echo "                         each is lifted into gen-ID/ once, built in build-ID/TARGET/ and started"
	@echo "make ID TARGET=NAME      build for another machine, packaged in build-ID/NAME/package/: $(TARGETS)"
	@echo "make wine-test           compare each game with its original in Wine (Docker, about 5 minutes)"
	@echo "make network-test        two copies of Jazz Jackrabbit 2 play each other, by address and through a list server (Docker, about 2 minutes)"
	@echo "make browser-network-test   a copy in Chrome plays with one outside it (Docker, about a minute)"
	@echo "make targets             build every target; each one that runs here must match ubuntu (an hour or more)"
	@echo "make clean | distclean   remove the builds | also the lifted code and work/"

unpack:
	python3 -I scripts/unpack.py "$(PACK)" "$(GAMES)"

$(IDS):
	@$(MAKE) --no-print-directory game ID=$@

game:
	@test -d "$(GAMES)/$(ID)" || { echo "No $(GAMES)/$(ID): put the zips in $(PACK)/ and run make unpack." >&2; exit 2; }
	test -f gen-$(ID)/include/program.h || GEN_DIR=$(CURDIR)/gen-$(ID) scripts/decompile.sh "$(GAMES)/$(ID)"
	GEN_DIR=$(CURDIR)/gen-$(ID) BUILD_DIR=$(CURDIR)/build-$(ID)/$(TARGET) scripts/recompile.sh $(TARGET)
	$(if $(filter ubuntu,$(TARGET)),build-$(ID)/$(TARGET)/$(ID) $(ARGS) "$(GAMES)/$(ID)")

wine-test:
	for id in $(IDS); do \
	  $(MAKE) --no-print-directory game ID=$$id TARGET=ubuntu ARGS='--headless --script 0:end' && \
	  for script in $$id $$id-pad; do python3 tests/test_wine.py build-$$id/ubuntu/$$id "$(GAMES)/$$id" tests/$$script.txt || exit 1; done || exit 1; done

network-test:
	$(MAKE) --no-print-directory game ID=jj2 TARGET=ubuntu ARGS='--headless --script 0:end'
	python3 tests/test_network.py build-jj2/ubuntu/jj2 "$(GAMES)/jj2"
	python3 tests/test_internet.py build-jj2/ubuntu/jj2 "$(GAMES)/jj2"

browser-network-test:
	$(MAKE) --no-print-directory game ID=jj2 TARGET=ubuntu ARGS='--headless --script 0:end'
	$(MAKE) --no-print-directory game ID=jj2 TARGET=wasm
	python3 tests/test_network_browser.py build-jj2/ubuntu/jj2 build-jj2/wasm "$(GAMES)/jj2"

targets:
	for id in $(IDS); do \
	  for t in $(TARGETS); do $(MAKE) --no-print-directory game ID=$$id TARGET=$$t ARGS='--headless --script 0:end' || exit 1; done; \
	  python3 tests/test_targets.py $$id "$(GAMES)/$$id" || exit 1; done
	python3 tests/test_targets.py jj2+extras "$(GAMES)/jj2"

clean:
	rm -rf $(addprefix build-,$(IDS))

distclean: clean
	rm -rf $(addprefix gen-,$(IDS)) work

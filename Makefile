# SPDX-License-Identifier: GPL-3.0-or-later
LCC ?= lcc
PYTHON ?= python3
APOGEE := experiments/native-cartridge/apogee-run

.PHONY: all roms web check check-cart check-roms clean
all: roms
roms:
	$(MAKE) -C examples/ble-scan LCC="$(LCC)"
	$(MAKE) -C examples/orbit-launcher LCC="$(LCC)"
	$(MAKE) -C "$(APOGEE)" LCC="$(LCC)" rom

web:
	$(MAKE) -C "$(APOGEE)" web

check: build/test-mailbox
	./build/test-mailbox
	$(MAKE) -C examples/orbit-launcher check
	$(MAKE) -C "$(APOGEE)" check

check-roms: roms
	$(PYTHON) -B tests/test_roms.py

check-cart:
	$(MAKE) -C "$(APOGEE)" LCC="$(LCC)" check-cart

build/test-mailbox: sdk/orbit_mailbox.c sdk/orbit_mailbox.h tests/test_mailbox.c Makefile
	mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror -DORBIT_TEST_BUS -Isdk -o "$@" sdk/orbit_mailbox.c tests/test_mailbox.c

clean:
	rm -rf build/ble-scan build/orbit-launcher build/apogee-run build/test-mailbox

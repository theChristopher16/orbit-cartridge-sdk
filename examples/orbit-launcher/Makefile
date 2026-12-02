# SPDX-License-Identifier: GPL-3.0-or-later
LCC ?= lcc
OUT ?= ../../build/orbit-launcher
SDK := ../../sdk
ROM := $(OUT)/chromatic-orbit-demo.gbc

.PHONY: all check
all: $(ROM)
check: $(OUT)/test-link
	"$(OUT)/test-link"

$(ROM): main.c $(SDK)/orbit_link.c $(SDK)/orbit_link.h Makefile
	mkdir -p "$(OUT)"
	"$(LCC)" -I"$(SDK)" -Wm-yc -Wm-yt0x19 -Wm-yo2 -Wm-ya0 -Wm-ynORBITDEMO -o "$@" main.c "$(SDK)/orbit_link.c"

$(OUT)/test-link: $(SDK)/orbit_link.c $(SDK)/orbit_link.h test_link.c Makefile
	mkdir -p "$(OUT)"
	$(CC) -std=c11 -Wall -Wextra -Werror -DORBIT_TEST_BUS -I"$(SDK)" -o "$@" "$(SDK)/orbit_link.c" test_link.c

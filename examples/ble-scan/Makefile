# SPDX-License-Identifier: GPL-3.0-or-later
LCC ?= lcc
OUT ?= ../../build/ble-scan
SDK := ../../sdk

.PHONY: all
all: $(OUT)/orbit-ble-scan.gbc

$(OUT)/orbit-ble-scan.gbc: main.c $(SDK)/orbit_mailbox.c $(SDK)/orbit_mailbox.h Makefile
	mkdir -p "$(OUT)"
	"$(LCC)" -I"$(SDK)" -Wm-yc -Wm-yt0x00 -Wm-yo2 -Wm-ya0 -Wm-ynORBITBLE -o "$@" main.c "$(SDK)/orbit_mailbox.c"

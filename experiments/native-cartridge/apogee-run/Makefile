# SPDX-License-Identifier: GPL-3.0-or-later
OUT ?= ../../../build/apogee-run
LCC ?= lcc
WASM_CC ?= clang
WASM_LD ?= wasm-ld
PYTHON ?= python3
TERRACE := ../lumen-terrace

.PHONY: all rom pack check web art
all: rom web
rom: $(OUT)/apogee-run.gbc
pack: $(OUT)/generated
$(OUT)/generated: pack.py course.json craft.json
	$(PYTHON) pack.py "$(OUT)" $(if $(CARTRIDGE_ID),--id "$(CARTRIDGE_ID)")
	touch "$@"

$(OUT)/apogee-run.pack: $(OUT)/generated
	test -f "$@"

$(OUT)/apogee-run.gbc: $(OUT)/generated $(TERRACE)/cartridge.c $(TERRACE)/terrace.h apogee.h
	"$(LCC)" -DAPOGEE_LAUNCHER -I"$(OUT)" -I"." -I"$(TERRACE)" -Wm-yC -Wl-yt0x1b -Wm-yo2 -Wm-ya1 -Wm-ynAPOGEERUN -o "$@" "$(TERRACE)/cartridge.c"

$(OUT)/check: apogee.c apogee.h check.c $(OUT)/generated
	$(CC) $(CFLAGS) -std=c11 -O2 -Wall -Wextra -Werror -I"$(OUT)" apogee.c check.c -o "$@"
check: $(OUT)/check
	"$(OUT)/check" "$(OUT)"

$(OUT)/engine.o: apogee.c apogee.h $(OUT)/generated
	"$(WASM_CC)" --target=wasm32 -ffreestanding -fno-builtin -O2 -I"$(OUT)" -c apogee.c -o "$@"
$(OUT)/web.o: web.c apogee.h $(OUT)/generated
	"$(WASM_CC)" --target=wasm32 -ffreestanding -fno-builtin -O2 -I"$(OUT)" -c web.c -o "$@"
$(OUT)/apogee.wasm: $(OUT)/engine.o $(OUT)/web.o
	"$(WASM_LD)" --no-entry --export-memory -O2 -o "$@" $^
$(OUT)/index.html: web.html $(OUT)/apogee.wasm $(OUT)/apogee-run.pack
	$(PYTHON) -c 'import base64,pathlib,sys; t,m,p,o=map(pathlib.Path,sys.argv[1:]); o.write_text(t.read_text().replace("@@WASM@@",base64.b64encode(m.read_bytes()).decode()).replace("@@CARTRIDGE_ID@@",p.read_bytes()[4:12].hex()))' $^ "$@"
web: $(OUT)/index.html
art:
	blender --background --factory-startup --python model.py -- "$(OUT)"

.PHONY: check-cart
check-cart: $(OUT)/apogee-run.gbc $(OUT)/mailbox-test.gbc $(OUT)/apogee-test.dylib
	$(PYTHON) -B test_launcher.py "$(OUT)/mailbox-test.gbc" "$(OUT)/apogee-test.dylib" "$(OUT)/apogee-run.pack"
$(OUT)/mailbox-test.gbc: $(OUT)/generated $(TERRACE)/cartridge.c $(TERRACE)/terrace.h apogee.h
	"$(LCC)" -DAPOGEE_LAUNCHER -DLT_TEST_MAILBOX -I"$(OUT)" -I"." -I"$(TERRACE)" -Wm-yC -Wl-yt0x1b -Wm-yo2 -Wm-ya1 -Wm-ynAPOGEERUN -o "$@" "$(TERRACE)/cartridge.c"
$(OUT)/apogee-test.dylib: apogee.c apogee.h $(TERRACE)/terrace.c $(TERRACE)/terrace_wire.c $(TERRACE)/terrace_wire.h $(OUT)/generated
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -shared -I"$(OUT)" apogee.c "$(TERRACE)/terrace.c" "$(TERRACE)/terrace_wire.c" -o "$@"

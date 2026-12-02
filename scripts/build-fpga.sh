#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "$0")/.." && pwd)
source "$repo_root/scripts/vendor-pins.sh"

prepare_only=false
case "${1:-}" in
    '') ;;
    --prepare-only) prepare_only=true ;;
    --help)
        printf 'Usage: %s [--prepare-only]\n' "$0"
        exit 0 ;;
    *)
        printf 'Unknown FPGA build option %s.\n' "$1" >&2
        exit 2 ;;
esac
if (( $# > 1 )); then
    printf 'Use one FPGA build option.\n' >&2
    exit 2
fi

if ! $prepare_only; then
    gowin_root=${CHROMAWHEATIE_GOWIN_ROOT:-'/Applications/GowinIDE.app/Contents/Resources/Gowin_EDA/IDE'}
    if [[ $(uname -s) == Darwin && -x "$gowin_root/bin/gw_sh" ]]; then
        export DYLD_LIBRARY_PATH="$gowin_root/lib${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}"
        export DYLD_FRAMEWORK_PATH="$gowin_root/lib${DYLD_FRAMEWORK_PATH:+:$DYLD_FRAMEWORK_PATH}"
        export TCL_LIBRARY="$gowin_root/lib/Tcl.framework/Versions/8.6/Resources/Scripts"
        export PATH="$gowin_root/bin:$PATH"
    fi
    if ! command -v gw_sh >/dev/null; then
        printf 'Add the licensed Gowin gw_sh executable to PATH before building.\n' >&2
        exit 1
    fi
fi

build_root=${CHROMAWHEATIE_BUILD_ROOT:-"$repo_root/build"}
mkdir -p "$build_root/fpga"
build_root=$(cd -- "$build_root" && pwd)
work=$(mktemp -d "$build_root/fpga/baseline.XXXXXXXX")
tree="$work/source"
checkout_vendor "$tree" "$FPGA_URL" "$FPGA_REV" "${CHROMAWHEATIE_FPGA_CACHE:-}"
mister_path=esp32t/src/Gameboy_MiSTer
if [[ $(git -C "$tree" ls-tree HEAD "$mister_path" | awk '{print $3}') != "$MISTER_REV" ]]; then
    printf 'Unexpected Gameboy_MiSTer gitlink.\n' >&2
    exit 1
fi
checkout_vendor "$tree/$mister_path" "$MISTER_URL" "$MISTER_REV" "${CHROMAWHEATIE_MISTER_CACHE:-}"

patch_dir="$repo_root/firmware/fpga"
apply_overlay "$tree" "$patch_dir/modretro-v18.14-mailbox.patch"
apply_overlay "$tree" "$patch_dir/gowin-macos-build.patch"
printf 'Prepared FPGA source: %s\n' "$tree"
if $prepare_only; then exit 0; fi

(
    cd -- "$tree/esp32t"
    gw_sh build.tcl
) 2>&1 | tee "$work/build.log"

pnr="$tree/esp32t/impl/pnr"
timing="$pnr/evt1_x2.tr"
if ! grep -Eq '^<Numbers of Setup Violated Endpoints>:[[:space:]]*0[[:space:]]*$' "$timing" ||
    ! grep -Eq '^<Numbers of Hold Violated Endpoints>:[[:space:]]*0[[:space:]]*$' "$timing"; then
    printf 'FPGA build has no timing-qualified output. Review %s.\n' "$timing" >&2
    exit 1
fi
if ! grep -a -q '^//Part Number: GW5A-EV25UG256CC1/I0' "$pnr/evt1_x2.fs" ||
    ! grep -a -q '^//Device Version: A' "$pnr/evt1_x2.fs"; then
    printf 'FPGA image has an unexpected part or revision header.\n' >&2
    exit 1
fi

mkdir -p "$work/images"
cp "$pnr/evt1_x2.fs" "$work/images/chromawheatie-fpga.fs"
cp "$timing" "$work/images/timing-report.tr"
(
    cd -- "$work/images"
    write_checksums chromawheatie-fpga.fs timing-report.tr > SHA256SUMS
)
printf 'FPGA image, timing report, and checksums: %s\n' "$work/images"

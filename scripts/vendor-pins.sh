#!/usr/bin/env bash

readonly MCU_URL=https://github.com/ModRetro/oss-chromatic-console-mcu.git
readonly MCU_REV=63ed3b62b16768ad2415c9e3b865b438ca40fcc6
readonly FPGA_URL=https://github.com/ModRetro/oss-chromatic-console-fpga.git
readonly FPGA_REV=a01aa375147943cbcd4a41f41585220d55e0c28a
readonly MISTER_URL=https://github.com/MiSTer-devel/Gameboy_MiSTer.git
readonly MISTER_REV=44f43d5797cf6e67480c156b47974d6f1ca9ce4a
readonly IDF_REV=1b459d9c4950395dec12ce19256c73f9a41e306f

checkout_vendor() {
    local tree="$1" url="$2" revision="$3" cache="$4"
    mkdir -p "$tree"
    if [[ -n "$cache" ]]; then
        if [[ $(git -C "$cache" remote get-url origin) != "$url" ]]; then
            printf 'The vendor cache must have origin %s.\n' "$url" >&2
            return 1
        fi
        git clone --quiet --shared --no-checkout -- "$cache" "$tree"
        git -C "$tree" remote set-url origin "$url"
        git -C "$tree" checkout --quiet --detach "$revision"
    else
        git -C "$tree" init --quiet
        git -C "$tree" remote add origin "$url"
        git -C "$tree" fetch --quiet --depth=1 origin "$revision"
        git -C "$tree" checkout --quiet --detach FETCH_HEAD
    fi

    if [[ $(git -C "$tree" rev-parse HEAD) != "$revision" ]]; then
        printf 'Vendor checkout did not resolve to %s.\n' "$revision" >&2
        return 1
    fi
}

apply_overlay() {
    local tree="$1" patch="$2"
    if [[ ! -f "$patch" ]]; then
        printf 'Missing firmware patch %s.\n' "$patch" >&2
        return 1
    fi
    git -C "$tree" apply --check "$patch"
    git -C "$tree" apply "$patch"
}

write_checksums() {
    if command -v shasum >/dev/null; then
        shasum -a 256 "$@"
    else
        sha256sum "$@"
    fi
}

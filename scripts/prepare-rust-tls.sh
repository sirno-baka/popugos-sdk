#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/common.sh"
prepare() {
    local name="$1" version="$2" hash="$3" dest="$SDK_ROOT/sources/$1" tmp archive cache
    if [[ -d "$dest" ]]; then
        return
    fi
    tmp=$(mktemp -d)
    trap 'rm -rf -- "$tmp"' RETURN
    archive="$tmp/$name-$version.crate"
    cache=$(find "${CARGO_HOME:-$HOME/.cargo}/registry/cache" -name "$name-$version.crate" -print -quit 2>/dev/null || true)
    if [[ -n "$cache" ]]; then
        cp "$cache" "$archive"
    else
        curl --fail --location --silent --show-error "https://static.crates.io/crates/$name/$name-$version.crate" -o "$archive"
    fi
    printf '%s  %s\n' "$hash" "$archive" | sha256sum --check --status
    mkdir "$tmp/src"
    tar -xf "$archive" --strip-components=1 -C "$tmp/src"
    patch -d "$tmp/src" -p1 < "$SDK_ROOT/patches/$name-$version.patch"
    mkdir -p "$SDK_ROOT/sources"
    mv "$tmp/src" "$dest"
    rm -rf -- "$tmp"
    trap - RETURN
}
prepare libc 0.2.192 8cccbe505377e09edd634cc071be482879f2a2c6e8503a71693da34dba924308
prepare native-tls 0.2.18 465500e14ea162429d264d44189adc38b199b62b1c21eea9f69e4b73cb03bbf2

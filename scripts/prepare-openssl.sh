#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/common.sh"
version=3.5.10
sha=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
patch_file="$SDK_ROOT/patches/openssl-$version.patch"
dest="$SOURCES_DIR/openssl"
patch_hash=$(sha256sum "$patch_file" | cut -d ' ' -f1)
marker="$version $sha $patch_hash"
if [[ -d "$dest" ]]; then
    if [[ -f "$dest/.popugos-patched" && "$(cat "$dest/.popugos-patched")" == "$marker" ]]; then
        exit 0
    fi
    echo 'Existing sources/openssl has no matching patch marker; move it aside or set OPENSSL_SRC to a prepared tree.' >&2
    exit 1
fi
mkdir -p "$SDK_ROOT/.state/downloads" "$SOURCES_DIR"
archive="${OPENSSL_ARCHIVE:-$SDK_ROOT/.state/downloads/openssl-$version.tar.gz}"
verify() { printf '%s  %s\n' "$sha" "$1" | sha256sum --check --status; }
tmp=$(mktemp -d "$SOURCES_DIR/.openssl-prepare.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
if [[ ! -f "$archive" ]]; then
    if [[ -n "${OPENSSL_ARCHIVE:-}" ]]; then
        echo 'OPENSSL_ARCHIVE does not exist.' >&2; exit 1
    fi
    curl --fail --location --silent --show-error \
        "https://github.com/openssl/openssl/releases/download/openssl-$version/openssl-$version.tar.gz" \
        -o "$tmp/archive.tar.gz"
    verify "$tmp/archive.tar.gz" || { echo 'OpenSSL archive checksum mismatch.' >&2; exit 1; }
    mv "$tmp/archive.tar.gz" "$archive"
fi
verify "$archive" || { echo 'OpenSSL archive checksum mismatch.' >&2; exit 1; }
mkdir "$tmp/source"
tar -xf "$archive" --strip-components=1 -C "$tmp/source"
patch --batch --forward -d "$tmp/source" -p1 < "$patch_file"
printf '%s\n' "$marker" > "$tmp/source/.popugos-patched"
mv "$tmp/source" "$dest"

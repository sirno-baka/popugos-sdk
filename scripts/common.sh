#!/usr/bin/env bash
set -euo pipefail

SDK_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SOURCES_DIR="$SDK_ROOT/sources"

# shellcheck disable=SC1091
source "$SDK_ROOT/repos.env"
if [[ -f "$SDK_ROOT/local.env" ]]; then
    # shellcheck disable=SC1091
    source "$SDK_ROOT/local.env"
fi

mkdir -p "$SOURCES_DIR"

RUST_SRC="$SOURCES_DIR/rust"
MIO_SRC="$SOURCES_DIR/mio"
SOCKET2_SRC="$SOURCES_DIR/socket2"
TOKIO_SRC="$SOURCES_DIR/tokio"

require_dir() {
    local path="$1"
    local name="$2"
    if [[ ! -d "$path" ]]; then
        echo "$name source not found: $path" >&2
        exit 1
    fi
}

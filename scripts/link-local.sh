#!/usr/bin/env bash
set -euo pipefail
# shellcheck disable=SC1091
source "$(dirname "$0")/common.sh"

link_one() {
    local src="$1"
    local dst="$2"
    local name="$3"

    if [[ -z "$src" || ! -d "$src" ]]; then
        echo "$name local source not found: $src" >&2
        exit 1
    fi

    if [[ -L "$dst" ]]; then
        rm "$dst"
    elif [[ -e "$dst" ]]; then
        echo "$dst is a real checkout, not a symlink; refusing to replace it." >&2
        echo "Move/remove it first if you want local-link mode." >&2
        exit 1
    fi

    ln -s "$src" "$dst"
    echo "$name -> $src"
}

link_one "${LOCAL_RUST:-}" "$RUST_SRC" rust
link_one "${LOCAL_MIO:-}" "$MIO_SRC" mio
link_one "${LOCAL_SOCKET2:-}" "$SOCKET2_SRC" socket2
link_one "${LOCAL_TOKIO:-}" "$TOKIO_SRC" tokio

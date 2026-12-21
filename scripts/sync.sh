#!/usr/bin/env bash
set -euo pipefail
# shellcheck disable=SC1091
source "$(dirname "$0")/common.sh"

sync_repo() {
    local name="$1"
    local url="$2"
    local branch="$3"
    local dst="$4"

    if [[ -L "$dst" ]]; then
        echo "$name: local-link mode -> $(readlink "$dst") (skip sync)"
        return 0
    fi

    if [[ -z "$url" ]]; then
        echo "$name: no repository URL configured; use make link-local or set ${name^^}_REPO" >&2
        return 1
    fi

    if [[ ! -d "$dst/.git" ]]; then
        echo "$name: clone $url [$branch]"
        git clone --branch "$branch" "$url" "$dst"
        return 0
    fi

    echo "$name: fetch/update [$branch]"
    git -C "$dst" fetch --all --prune
    git -C "$dst" checkout "$branch"
    git -C "$dst" pull --ff-only
}

sync_repo rust "$RUST_REPO" "$RUST_BRANCH" "$RUST_SRC"
sync_repo mio "$MIO_REPO" "$MIO_BRANCH" "$MIO_SRC"
sync_repo socket2 "$SOCKET2_REPO" "$SOCKET2_BRANCH" "$SOCKET2_SRC"
sync_repo tokio "$TOKIO_REPO" "$TOKIO_BRANCH" "$TOKIO_SRC"

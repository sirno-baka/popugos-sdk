#!/usr/bin/env bash
set -euo pipefail
# shellcheck disable=SC1091
source "$(dirname "$0")/common.sh"

sync_repo() {
    local name="$1"
    local url="$2"
    local branch="$3"
    local rev="$4"
    local dst="$5"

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
    else
        git -C "$dst" diff --quiet && git -C "$dst" diff --cached --quiet || {
            echo "$name: tracked local changes; refusing to sync over them" >&2
            return 1
        }
        git -C "$dst" fetch origin "$branch"
    fi

    if [[ -n "$rev" ]]; then
        git -C "$dst" cat-file -e "$rev^{commit}" 2>/dev/null || {
            echo "$name: pinned commit $rev is unavailable; publish the fork commit before syncing" >&2
            return 1
        }
        git -C "$dst" checkout --detach "$rev"
    else
        git -C "$dst" checkout "$branch"
        git -C "$dst" pull --ff-only origin "$branch"
    fi
}

sync_repo rust "$RUST_REPO" "$RUST_BRANCH" "${RUST_REV:-}" "$RUST_SRC"
sync_repo mio "$MIO_REPO" "$MIO_BRANCH" "${MIO_REV:-}" "$MIO_SRC"
sync_repo socket2 "$SOCKET2_REPO" "$SOCKET2_BRANCH" "${SOCKET2_REV:-}" "$SOCKET2_SRC"
sync_repo tokio "$TOKIO_REPO" "$TOKIO_BRANCH" "${TOKIO_REV:-}" "$TOKIO_SRC"

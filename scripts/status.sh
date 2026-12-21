#!/usr/bin/env bash
set -euo pipefail
# shellcheck disable=SC1091
source "$(dirname "$0")/common.sh"

show_one() {
    local name="$1"
    local path="$2"
    printf '%-8s %s' "$name" "$path"
    if [[ -L "$path" ]]; then
        printf ' -> %s' "$(readlink "$path")"
    fi
    echo

    if [[ -d "$path/.git" || ( -L "$path" && -d "$path/.git" ) ]]; then
        local branch head dirty
        branch="$(git -C "$path" branch --show-current 2>/dev/null || true)"
        head="$(git -C "$path" rev-parse --short HEAD 2>/dev/null || true)"
        dirty="$(git -C "$path" status --porcelain 2>/dev/null | head -n1 || true)"
        printf '         branch=%s commit=%s%s\n' "$branch" "$head" "$( [[ -n "$dirty" ]] && echo ' dirty' || true )"
    else
        echo '         missing'
    fi
}

show_one rust "$RUST_SRC"
show_one mio "$MIO_SRC"
show_one socket2 "$SOCKET2_SRC"
show_one tokio "$TOKIO_SRC"

echo
SYSROOT="$RUST_SRC/build/$HOST_TRIPLE/stage1"
if [[ -x "$SYSROOT/bin/rustc" ]]; then
    echo "stage1:  $SYSROOT"
else
    echo "stage1:  not built"
fi

if rustup toolchain list 2>/dev/null | grep -q "^$TOOLCHAIN_NAME"; then
    echo "rustup:  $TOOLCHAIN_NAME linked"
else
    echo "rustup:  $TOOLCHAIN_NAME not linked"
fi

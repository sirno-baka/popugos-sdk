#!/usr/bin/env bash
set -euo pipefail
# shellcheck disable=SC1091
source "$(dirname "$0")/common.sh"

SYSROOT="$RUST_SRC/build/$HOST_TRIPLE/stage1"
if [[ ! -x "$SYSROOT/bin/rustc" ]]; then
    echo "stage1 rustc not found: $SYSROOT/bin/rustc" >&2
    echo "Run: make build-toolchain" >&2
    exit 1
fi

# IDEs/rust-analyzer expect rust-src at the conventional sysroot location:
#   <sysroot>/lib/rustlib/src/rust/library
# A custom `rustup toolchain link` cannot install the rust-src component, so
# expose the exact source tree used to build this compiler through the sysroot.
RUST_SRC_LINK="$SYSROOT/lib/rustlib/src/rust"
mkdir -p "$(dirname "$RUST_SRC_LINK")"
if [[ -e "$RUST_SRC_LINK" || -L "$RUST_SRC_LINK" ]]; then
    rm -rf "$RUST_SRC_LINK"
fi
ln -s "$RUST_SRC" "$RUST_SRC_LINK"
echo "rust-src -> $RUST_SRC"

# RustRover works more reliably with a self-contained toolchain directory.
# stage1 only contains rustc, so add a tiny cargo launcher that reuses the
# installed nightly Cargo while forcing it to compile with this stage1 rustc.
REAL_CARGO="$(rustup which --toolchain nightly cargo)"
CARGO_WRAPPER="$SYSROOT/bin/cargo"
cat > "$CARGO_WRAPPER" <<EOF
#!/usr/bin/env bash
set -e
export RUSTC="$SYSROOT/bin/rustc"
exec "$REAL_CARGO" "\$@"
EOF
chmod +x "$CARGO_WRAPPER"
echo "cargo -> $REAL_CARGO (RUSTC=$SYSROOT/bin/rustc)"

# Re-link atomically from the user's point of view: remove stale custom link,
# then point rustup at the freshly built stage1 sysroot.
rustup toolchain remove "$TOOLCHAIN_NAME" >/dev/null 2>&1 || true
rustup toolchain link "$TOOLCHAIN_NAME" "$SYSROOT"

echo
rustc "+$TOOLCHAIN_NAME" -vV

echo
if rustc "+$TOOLCHAIN_NAME" --print target-list | grep -qx "$TARGET_TRIPLE"; then
    echo "$TARGET_TRIPLE is available"
else
    echo "$TARGET_TRIPLE is missing from the linked compiler" >&2
    exit 1
fi

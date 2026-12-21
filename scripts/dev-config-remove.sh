#!/usr/bin/env bash
set -euo pipefail
# shellcheck disable=SC1091
source "$(dirname "$0")/common.sh"

if [[ -z "${FELIX_DIR:-}" ]]; then
    echo "FELIX_DIR is not set in local.env" >&2
    exit 1
fi

CFG="$FELIX_DIR/std-apps/.cargo/config.local.toml"
if [[ -f "$CFG" ]]; then
    rm "$CFG"
    echo "Removed local Cargo overlay: $CFG"
else
    echo "No local Cargo overlay: $CFG"
fi

#!/usr/bin/env bash
# Runs a script with a Python that has numpy: Blender's own, so nothing needs installing.
# Copyright 2026-2027 Cinqic. All rights reserved.
set -euo pipefail
blender="$(readlink -f "${BLENDER:-$HOME/.local/bin/blender}")"
python="$(ls "$(dirname "$blender")"/*/python/bin/python3.* 2>/dev/null | head -1)"
[ -x "$python" ] || { echo "no Python in $(dirname "$blender")" >&2; exit 1; }
exec systemd-run --user --scope -p MemoryMax=16G -p MemorySwapMax=512M --quiet "$python" -I "$@"

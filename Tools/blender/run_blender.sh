#!/usr/bin/env bash
# Copyright 2026-2027 Cinqic. All rights reserved.
# Runs Blender headless with an isolated user profile (Tools/blender/.blender_user, where the MPFB
# add-on is installed), in a memory-capped scope. Never touches ~/.config/blender.
#
#   Tools/blender/run_blender.sh <script.py> [-- script args...]
#
# The same pattern as an earlier project's Blender runner.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
U="$HERE/.blender_user"
BLENDER="${BLENDER:-$HOME/.local/bin/blender}"
export BLENDER_USER_RESOURCES="$U"
export BLENDER_USER_CONFIG="$U/config"
export BLENDER_USER_SCRIPTS="$U/scripts"
export BLENDER_USER_EXTENSIONS="$U/extensions"
export BLENDER_USER_DATAFILES="$U/datafiles"
mkdir -p "$BLENDER_USER_CONFIG" "$BLENDER_USER_SCRIPTS" "$BLENDER_USER_EXTENSIONS" "$BLENDER_USER_DATAFILES"
script="$1"; shift
exec systemd-run --user --scope -p MemoryMax="${MEM_MAX:-6G}" -p MemorySwapMax=512M --quiet \
  "$BLENDER" -b --factory-startup --python-exit-code 1 -P "$script" "$@"

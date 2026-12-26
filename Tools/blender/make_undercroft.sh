#!/usr/bin/env bash
# Builds the Undercroft: shapes it, lights it on the graphics card, then writes its FBX files side by side
# while two checks run: no way to see out of the hall, and no piece that touches nothing.
# Copyright 2026-2027 Cinqic. All rights reserved.
#   Tools/blender/make_undercroft.sh [light samples, default 192]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
MEM_MAX=14G Tools/blender/run_blender.sh Tools/blender/build_undercroft.py -- "${1:-192}" 2>&1 | grep -E "^(light|build_undercroft)|Error|error|Traceback|^  File|^    " || true
pids=()
for i in 0 1 2 3 4 5; do
	MEM_MAX=4G Tools/blender/run_blender.sh Tools/blender/build_undercroft.py -- export $i 6 > /dev/null &
	pids+=($!)
done
MEM_MAX=8G Tools/blender/run_blender.sh Tools/blender/build_undercroft.py -- check 2>&1 | grep -E "^check|Error|^  File" &
pids+=($!)
for p in "${pids[@]}"; do wait "$p"; done
echo "make_undercroft: done"

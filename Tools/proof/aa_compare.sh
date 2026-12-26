#!/usr/bin/env bash
# Copyright 2026-2027 Cinqic. All rights reserved.
# The M0 anti-aliasing test (First Direction section 19): TSR at native resolution against forward
# shading with 4x MSAA, plus no anti-aliasing as a cost baseline, on L_ColorProof, from the editor
# build, rendering offscreen. Each run captures a frame (and checks its colors) and records 20 s of
# frame and GPU times. The frame cap stays on (500 FPS) so the GPU, not the cap, sets the pace.
#
#   Tools/proof/aa_compare.sh [out dir]
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
# shellcheck source=../ue.sh
source "$ROOT/Tools/ue.sh"
OUT="${1:-$GP_STORAGE/evidence/m0/aa}"
mkdir -p "$OUT"
RS='[/Script/Engine.RendererSettings]'
declare -A MODES=(
	[tsr]=""
	[msaa]="-ini:Engine:$RS:r.ForwardShading=True,$RS:r.AntiAliasingMethod=3,$RS:r.MSAACount=4"
	[none]="-ini:Engine:$RS:r.AntiAliasingMethod=0"
)
for res in 1920x1080 3440x1440; do
	for mode in tsr msaa none; do
		name="${mode}_${res}"
		peak="$OUT/$name.gpu_mem.txt"
		( while sleep 2; do nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits; done ) > "$peak" &
		sampler=$!
		extra=()
		[ -n "${MODES[$mode]}" ] && extra=("${MODES[$mode]}")
		GP_MAP=/Game/GunParry/Maps/L_ColorProof GP_OFFSCREEN=1 RESX="${res%x*}" RESY="${res#*x}" timeout 3000 "$ROOT/Tools/ue.sh" run_game \
			-GPMaxFPS=500 -GPShot="$OUT/$name.png" -GPReport="$OUT/$name.report.txt" -GPFrameStats="$OUT/$name.frames.csv" \
			-GPQuitAfter=22 -GPTimeout=2700 "${extra[@]}" > "$OUT/$name.log" 2>&1
		echo "$name exit $?"
		kill "$sampler" 2>/dev/null
		python3 -I "$ROOT/Tools/proof/check_colors.py" "$OUT/$name.png" --json "$OUT/$name.check.json" > "$OUT/$name.check.md" 2>&1
		echo "  colors: $(tail -1 "$OUT/$name.check.md")"
		echo "  GPU memory peak: $(sort -n "$peak" | tail -1) MiB"
		grep -E "r.ForwardShading|look:|frame ms|gpu ms" "$OUT/$name.report.txt" | sed 's/^/  /'
	done
done

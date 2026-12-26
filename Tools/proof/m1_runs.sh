#!/usr/bin/env bash
# Copyright 2026-2027 Cinqic. All rights reserved.
# M1 unattended evidence (editor build, offscreen, L_M1Room): the bot parrying, blocking and doing
# nothing (so it is hit, dies and retries), the parry bot at 30 and 240 FPS, and a capture of the
# room checked against the five colors. Each run writes a report with the run's counts.
#
#   Tools/proof/m1_runs.sh [out dir]
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="${1:-/media/cinqic/Cinqic Storage/GunParry/evidence/m1}"
mkdir -p "$OUT"
run() {
	local name="$1"; shift
	GP_OFFSCREEN=1 timeout 1800 "$ROOT/Tools/ue.sh" run_game -GPReport="$OUT/$name.report.txt" -GPTimeout=1500 "$@" > "$OUT/$name.log" 2>&1
	echo "$name exit $?: $(grep '^run:' "$OUT/$name.report.txt" 2>/dev/null)"
	grep -a -E "Run: retry|Ensure|Assertion failed|Fatal" "$OUT/$name.log" | sed 's/^/  /' | cut -c1-160 | head -5
}
run parry -GPBot=parry -GPQuitAfter=60
run block -GPBot=block -GPQuitAfter=60
run idle -GPBot=idle -GPQuitAfter=60
run parry_30fps -GPBot=parry -GPMaxFPS=30 -GPQuitAfter=60
run parry_240fps -GPBot=parry -GPMaxFPS=240 -GPQuitAfter=60
run room -GPShot="$OUT/room.png" -GPShotDelay=3 -GPQuitAfter=5
python3 -I "$ROOT/Tools/proof/check_colors.py" "$OUT/room.png" --json "$OUT/room.check.json" > "$OUT/room.check.md" 2>&1
echo "room colors: $(tail -1 "$OUT/room.check.md")"

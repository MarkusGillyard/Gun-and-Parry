#!/usr/bin/env bash
# Copyright 2026-2027 Cinqic. All rights reserved.
# Engine commands for Gun & Parry on FLOWBOX (Linux). Run a command, or source the file and call
# the functions:
#
#   Tools/ue.sh build_editor                  build the editor module
#   Tools/ue.sh build_game [Development|Shipping]
#   Tools/ue.sh run_tests [filter]            core tests, then Unreal automation tests (headless)
#   Tools/ue.sh run_game [game args...]       the game from the editor build, in a window
#   Tools/ue.sh editor                        the editor, with the DDC on Cinqic Storage
#   Tools/ue.sh editor_py <script.py> [args]  run an editor Python script headless
#   Tools/ue.sh package_linux [Shipping|Development]
#
# Heavy jobs (builds, shader compiles, cooks, packaging, runs) refuse to start while a language
# model server or training job is running, because FLOWBOX froze twice that way. Each heavy job
# runs in its own memory-capped systemd scope, so an out-of-memory kill takes the job, not the
# desktop. Windows builds: Tools/ue.ps1 on CINQTOP.
#
# Environment:
#   GP_ENGINE   UE 5.8.4 root (default: the FLOWBOX install below)
#   GP_STORAGE  where the DDC, staging and packages go (default: Cinqic Storage/GunParry)
#   GP_FORCE=1  skip the heavy-job check (only when you know what is running)
#   MEM_MAX     memory cap for a heavy job (default 20G), JOBS parallel compile actions (default 8)

GP_REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GP_PROJECT="$GP_REPO/GunParry.uproject"
# The engine moved on 2026-11-02 when it was reinstalled; the October path (UnrealEngine/UE_5.8.4) is gone.
GP_ENGINE="${GP_ENGINE:-/media/cinqic/Cinqic Storage/UE5-Setup-20261102-045949/engine/UE_5.8.4}"
GP_STORAGE="${GP_STORAGE:-/media/cinqic/Cinqic Storage/GunParry}"
GP_STORAGE_UUID="3b337640-5967-4ef8-b7bb-44331c5bbbf4"
# The derived-data cache: a plain filesystem cache on Cinqic Storage. The engine honours the
# -LocalDataCachePath override explicitly; the UE-LocalDataCachePath variable was not picked up.
GP_DDC_ARGS=(-ddc=InstalledNoZenLocalFallback "-LocalDataCachePath=$GP_STORAGE/ddc")

# No Unreal Build Accelerator: since the libc6 update of 2026-12-11 (2.39-0ubuntu8.13) its sandbox
# breaks every link step ("/bin/sh: cannot open rm"). The plain executor is as fast here.
GP_UBT_ARGS=(-NoUBA)

gp_fail() { echo "ue.sh: $*" >&2; return 1; }

gp_check_engine() {
	[ -d "$GP_ENGINE/Engine" ] || gp_fail "no engine at $GP_ENGINE (is Cinqic Storage mounted? udisksctl mount -b /dev/sda1)" || return 1
	local version
	version=$(python3 -c 'import json,sys; v=json.load(open(sys.argv[1])); print("{MajorVersion}.{MinorVersion}.{PatchVersion}".format(**v))' "$GP_ENGINE/Engine/Build/Build.version") || return 1
	[ "$version" = 5.8.4 ] || gp_fail "expected Unreal Engine 5.8.4, found $version" || return 1
}

gp_check_storage() {
	mkdir -p "$GP_STORAGE/ddc" "$GP_STORAGE/builds" "$GP_STORAGE/staging" "$GP_STORAGE/release" "$GP_STORAGE/logs" || return 1
	if [[ "$GP_STORAGE" == "/media/cinqic/Cinqic Storage/"* ]]; then
		[ "$(findmnt -n -o UUID -T "$GP_STORAGE")" = "$GP_STORAGE_UUID" ] || gp_fail "$GP_STORAGE is not on the Cinqic Storage drive" || return 1
	fi
}

# Lists what would make a heavy job unsafe. Engine and model processes are matched by executable
# name (not by command-line text, which would also match the shell that is asking); training jobs
# by their script names.
gp_heavy_jobs() {
	ps -eo pid=,comm= | awk '$2 ~ /^(UnrealEditor|UnrealEditor-Cm|ShaderCompileWo|GunParry-Linux-|llama-server|llama-cli|ollama_llama_se|torchrun)$/' || true
	ps -eo pid=,args= | awk '/[o]llama runner|[g]pt-oss|[d]eepspeed|[a]ccelerate launch|\/[t]rain(_[a-z]+)?\.py/ && !/awk/' || true
}

gp_require_quiet() {
	[ -n "${GP_FORCE:-}" ] && return 0
	local busy
	busy=$(gp_heavy_jobs)
	if [ -n "$busy" ]; then
		echo "ue.sh: refusing to start a heavy job while these run (one heavy job at a time; GP_FORCE=1 overrides):" >&2
		echo "$busy" >&2
		return 1
	fi
}

capped() { systemd-run --user --scope -p MemoryMax="${MEM_MAX:-20G}" -p MemorySwapMax=1G --quiet "$@"; }


# The engine is on a spinning disk: once after each boot, before the editor first starts, read what it is
# about to look for (about a minute and a half, instead of many minutes of seeking).
gp_warm() {
	local done="${XDG_RUNTIME_DIR:-/tmp}/gp-engine-warm" # gone when the computer restarts
	[ -e "$done" ] && return 0
	python3 -I "$GP_REPO/Tools/warm_engine.py" "$GP_ENGINE" >&2 && : > "$done"
}

generate_project_files() {
	gp_check_engine || return 1
	bash "$GP_ENGINE/Engine/Build/BatchFiles/Linux/GenerateProjectFiles.sh" -project="$GP_PROJECT" -game -vscode
}

build_editor() {
	gp_check_engine && gp_check_storage && gp_require_quiet || return 1
	capped bash "$GP_ENGINE/Engine/Build/BatchFiles/Linux/Build.sh" GunParryEditor Linux Development "-Project=$GP_PROJECT" -waitmutex "${GP_UBT_ARGS[@]}" -MaxParallelActions="${JOBS:-8}"
}

build_game() {
	gp_check_engine && gp_check_storage && gp_require_quiet || return 1
	capped bash "$GP_ENGINE/Engine/Build/BatchFiles/Linux/Build.sh" GunParry Linux "${1:-Development}" "-Project=$GP_PROJECT" -waitmutex "${GP_UBT_ARGS[@]}" -MaxParallelActions="${JOBS:-8}"
}

# Runs an editor Python script headless (no GPU), then quits the editor. The engine splits
# -ExecutePythonScript at spaces and the repository path has spaces, so a small bootstrap in a
# space-free temporary folder runs the real script with runpy. Fails unless the script finished.
editor_py() {
	gp_check_engine && gp_check_storage && gp_require_quiet || return 1
	gp_warm
	local script; script=$(realpath -e -- "${1:?usage: editor_py <script.py> [args]}") || return 1
	shift
	local dir; dir=$(mktemp -d /tmp/gp-editor-py.XXXXXX) || return 1
	local log="$GP_STORAGE/logs/editor_py-$(basename "$script" .py)-$(date +%Y%m%d-%H%M%S).log"
	python3 "$GP_REPO/Tools/editor/write_bootstrap.py" "$dir/bootstrap.py" "$script" "$@" || return 1
	capped "$GP_ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$GP_PROJECT" "${GP_DDC_ARGS[@]}" \
		-ExecutePythonScript="$dir/bootstrap.py" -nullrhi -unattended -nosplash -nopause -NoSound -stdout -FullStdOutLogOutput > "$log" 2>&1
	rm -f -- "$dir/bootstrap.py"; rmdir -- "$dir"
	grep -a -E "GP |Error|Traceback" "$log" | grep -av -E "LogTemp: (Error|FError)|UnifiedErrorTest| 0 Error" | cut -c1-400 | tail -40
	echo "log: $log"
	grep -aq "GP editor_py: OK" "$log"
}

# Core tests (no engine), then the Unreal automation tests whose names start with $1 (default GunParry).
# Fails when anything failed or no automation test ran, so `run_tests && git commit` cannot commit a failure.
run_tests() {
	local filter="${1:-GunParry}"
	"$GP_REPO/Tests/Core/run.sh" || return 1
	gp_check_engine && gp_check_storage && gp_require_quiet || return 1
	gp_warm
	local log="$GP_STORAGE/logs/tests-$(date +%Y%m%d-%H%M%S).log"
	capped "$GP_ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$GP_PROJECT" "${GP_DDC_ARGS[@]}" \
		-nullrhi -unattended -nopause -nosplash -NoSound \
		-ExecCmds="Automation RunTests $filter; Quit" -TestExit="Automation Test Queue Empty" -log -stdout > "$log" 2>&1
	local passed failed
	passed=$(grep -c "Result={Success}" "$log")
	failed=$(grep -c "Result={Fail}" "$log")
	echo "automation tests: passed $passed, failed $failed  (log: $log)"
	grep -E "Result=\{Fail" "$log" | sed -E 's/.*Name=\{([^}]*)\}.*/FAIL \1/'
	grep -E "LogAutomationController: Error" "$log" | sed -E 's/.*Error: //' | head -40
	[ "${failed:-0}" -eq 0 ] && [ "${passed:-0}" -gt 0 ]
}

# The game from the editor build. GP_MAP=/Game/GunParry/Maps/<map> picks a map (default: L_M1Room).
# Frame cap: the game always applies one (default 165, -GPMaxFPS=n).
# With no monitor attached a window's Vulkan presentation blocks; GP_OFFSCREEN=1 (or no monitor)
# renders offscreen instead.
# Sound is off unless GP_SOUND=1, which runs the full audio mixer into SDL's silent "dummy" driver:
# the music and every sound play (and log) without reaching the speakers.
run_game() {
	gp_check_engine && gp_check_storage && gp_require_quiet || return 1
	gp_warm
	local sound=(-nosound)
	if [ -n "${GP_SOUND:-}" ]; then
		sound=()
		export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-dummy}" # SDL_AUDIODRIVER=disk records the mix to SDL_DISKAUDIOFILE
	fi
	local offscreen=()
	if [ -n "${GP_OFFSCREEN:-}" ] || [ "$(xrandr --listmonitors 2>/dev/null | head -1 | awk '{print $2}')" = "0" ]; then
		offscreen=(-RenderOffscreen -ForceRes)
	fi
	local map=()
	[ -n "${GP_MAP:-}" ] && map=("$GP_MAP")
	capped "$GP_ENGINE/Engine/Binaries/Linux/UnrealEditor" "$GP_PROJECT" "${map[@]}" "${GP_DDC_ARGS[@]}" -game -windowed \
		-ResX="${RESX:-1920}" -ResY="${RESY:-1080}" -log -NoSplash "${sound[@]}" "${offscreen[@]}" "$@"
}

editor() {
	gp_check_engine && gp_check_storage && gp_require_quiet || return 1
	gp_warm
	capped "$GP_ENGINE/Engine/Binaries/Linux/UnrealEditor" "$GP_PROJECT" "${GP_DDC_ARGS[@]}" "$@"
}

# Build, cook, stage and package for Linux into $GP_STORAGE/builds/<commit>-<configuration>/.
# Builds the editor first (the cook needs it). Refuses a dirty tree unless GP_ALLOW_DIRTY=1, so
# every package names the commit it was built from. Then run Tools/make_release.sh.
package_linux() {
	local cfg="${1:-Shipping}"
	[[ "$cfg" == Shipping || "$cfg" == Development ]] || gp_fail "configuration must be Shipping or Development" || return 1
	gp_check_engine && gp_check_storage && gp_require_quiet || return 1
	if [ -n "$(git -C "$GP_REPO" status --porcelain)" ] && [ -z "${GP_ALLOW_DIRTY:-}" ]; then
		gp_fail "commit first: the package must name its commit (GP_ALLOW_DIRTY=1 overrides)" || return 1
	fi
	local avail; avail=$(df -B1 --output=avail "$GP_STORAGE" | tail -1)
	(( avail > 8 * 1024 * 1024 * 1024 )) || gp_fail "packaging needs 8 GiB free on $GP_STORAGE" || return 1
	local rev; rev=$(git -C "$GP_REPO" rev-parse --short=10 HEAD)
	# A new folder every time: nothing on Cinqic Storage is deleted by the tools. Clear old builds
	# by hand (gio trash) when space runs low.
	local stamp; stamp=$(date +%Y%m%d-%H%M%S)
	local out="$GP_STORAGE/builds/$rev-$cfg-$stamp"
	local staging="$GP_STORAGE/staging/$rev-$cfg-$stamp"
	local extra=()
	[ "$cfg" = Shipping ] && extra+=(-nodebuginfo)
	build_editor || return 1
	mkdir -p "$out"
	capped bash "$GP_ENGINE/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$GP_PROJECT" -platform=Linux \
		-clientconfig="$cfg" -target=GunParry -installed -nop4 -utf8output -nocompileeditor -skipbuildeditor \
		-unrealexe=UnrealEditor-Cmd -build -cook -stage -pak -iostore -compressed -package -archive -unattended \
		"${GP_DDC_ARGS[@]}" -ubtargs="${GP_UBT_ARGS[*]}" -stagingdirectory="$staging" -archivedirectory="$out" "${extra[@]}" \
		2>&1 | tee "$out/package.log"
	local status=${PIPESTATUS[0]}
	[ "$status" -eq 0 ] || gp_fail "packaging failed ($status); see $out/package.log" || return 1
	[ -x "$out/Linux/GunParry.sh" ] || gp_fail "no launcher at $out/Linux/GunParry.sh" || return 1
	printf '%s %s\n' "$(git -C "$GP_REPO" rev-parse HEAD)" "$cfg" > "$out/Linux/REVISION.txt"
	# Tools/make_release.sh wraps the newest package of a configuration.
	printf '%s\n' "$out/Linux" > "$GP_STORAGE/builds/latest-$cfg.txt"
	echo "package: $out/Linux"
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
	set -uo pipefail
	command=${1:-}
	case "$command" in
		build_editor|build_game|run_tests|run_game|editor|editor_py|package_linux|generate_project_files|gp_heavy_jobs)
			shift; "$command" "$@" ;;
		*) sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
	esac
fi

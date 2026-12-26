#!/usr/bin/env bash
# Copyright 2026-2027 Cinqic. All rights reserved.
# Wraps the newest package from `Tools/ue.sh package_linux` as a release folder and archive:
#   VERSION.txt  game version, full source commit, ruleset version, configuration, engine, date
#   SHA256SUMS   checksum of every file in the folder
#   RELEASE_NOTES.md, Licenses/  from Docs/ (what was verified and what was not; every license)
#   <name>.tar.gz and <name>.tar.gz.sha256 beside the folder
#
#   Tools/make_release.sh [Shipping|Development]
#
# Output: $GP_STORAGE/release/<commit>-<time>/GunParry-<version>-linux-x86_64[-Development]/
# A new folder each time: the tools never delete anything on Cinqic Storage.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source=ue.sh
source "$ROOT/Tools/ue.sh"
CFG="${1:-Shipping}"
[[ "$CFG" == Shipping || "$CFG" == Development ]] || { echo "configuration must be Shipping or Development" >&2; exit 2; }

VER="$(sed -n 's/^ProjectVersion=//p' "$ROOT/Config/DefaultGame.ini" | tr -d '\r')"
RULESET="$(sed -n 's/^.*inline constexpr int RulesetVersion = \([0-9]\+\);.*$/\1/p' "$ROOT/Source/GunParry/GPCore/GPVersion.h")"
REV="$(git -C "$ROOT" rev-parse HEAD)"
SHORT="$(git -C "$ROOT" rev-parse --short=10 HEAD)"
SRC="$(cat "$GP_STORAGE/builds/latest-$CFG.txt" 2>/dev/null || true)"
[ -n "$VER" ] && [ -n "$RULESET" ] || { echo "could not read the version or ruleset" >&2; exit 1; }
[ -n "$SRC" ] && [ -x "$SRC/GunParry.sh" ] || { echo "no $CFG package (run Tools/ue.sh package_linux $CFG first)" >&2; exit 1; }
read -r PKG_REV PKG_CFG < "$SRC/REVISION.txt"
[ "$PKG_REV" = "$REV" ] && [ "$PKG_CFG" = "$CFG" ] || { echo "package is $PKG_REV $PKG_CFG, not $REV $CFG" >&2; exit 1; }
DIRTY=""
[ -z "$(git -C "$ROOT" status --porcelain -- Source Config Content Data GunParry.uproject)" ] || DIRTY=" (working tree differed from the commit when released)"

NAME="GunParry-$VER-linux-x86_64"
[ "$CFG" = Shipping ] || NAME="$NAME-$CFG"
DEST="$GP_STORAGE/release/$SHORT-$(date +%Y%m%d-%H%M%S)"
OUT="$DEST/$NAME"
mkdir -p "$OUT"
cp -a "$SRC/." "$OUT/"
rm -f "$OUT"/Manifest_*.txt
mkdir -p "$OUT/Licenses"
cp "$ROOT/LICENSE" "$OUT/Licenses/LICENSE.txt"
cp "$ROOT/Docs/LICENSES.md" "$OUT/Licenses/LICENSES.md"
cp "$ROOT/SourceArt/Fonts/LICENSE-Noto.txt" "$OUT/Licenses/LICENSE-Noto-OFL.txt"
cp "$ROOT/Docs/RELEASE_NOTES.md" "$OUT/RELEASE_NOTES.md"
{
	echo "Gun & Parry $VER"
	echo "commit: $REV$DIRTY"
	echo "ruleset: $RULESET"
	echo "configuration: $CFG"
	echo "platform: Linux x86_64"
	echo "engine: Unreal Engine 5.8.4"
	echo "built: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
	echo "© 2026–2027 Cinqic. All rights reserved."
} > "$OUT/VERSION.txt"
(cd "$OUT" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
tar -C "$DEST" -czf "$OUT.tar.gz" "$NAME"
(cd "$DEST" && sha256sum "$NAME.tar.gz" > "$NAME.tar.gz.sha256")
echo "release: $OUT"
cat "$OUT/VERSION.txt"
du -h "$OUT.tar.gz" | cut -f1
cat "$OUT.tar.gz.sha256"

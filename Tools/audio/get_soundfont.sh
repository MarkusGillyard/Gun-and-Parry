#!/usr/bin/env bash
# Fetches the FluidR3 GM soundfont (Frank Wen, MIT license) that make_music.py renders with, from
# the Ubuntu archive, without root: apt-get download + dpkg-deb -x into a folder of its own.
# Copyright 2026-2027 Cinqic. All rights reserved.
set -euo pipefail
dir="${GP_AUDIO_TOOLS:-$HOME/.local/share/gunparry/audio-tools}"
want=eadee8a07697a15789c16c542b355cdf5bc01f97f7c19d1ac8ae237c7d73fce4  # fluid-soundfont-gm_3.1-5.3_all.deb
mkdir -p "$dir/deb"
cd "$dir/deb"
ls fluid-soundfont-gm_3.1-5.3_all.deb >/dev/null 2>&1 || apt-get download fluid-soundfont-gm=3.1-5.3
echo "$want  fluid-soundfont-gm_3.1-5.3_all.deb" | sha256sum -c -
dpkg-deb -x fluid-soundfont-gm_3.1-5.3_all.deb "$dir/root"
ls -l "$dir/root/usr/share/sounds/sf2/FluidR3_GM.sf2"

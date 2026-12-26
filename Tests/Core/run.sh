#!/usr/bin/env bash
# Copyright 2026-2027 Cinqic. All rights reserved.
# Builds and runs the engine-free core tests (Source/GunParry/GPCore) with the system compiler.
#   Tests/Core/run.sh
set -euo pipefail
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)
binary=$(mktemp)
trap 'rm -f -- "$binary"' EXIT
"${CXX:-c++}" -std=c++20 -Wall -Wextra -Wshadow -Werror -pedantic \
  -I "$repo/Source/GunParry/GPCore" "$repo/Tests/Core/CoreTests.cpp" -o "$binary"
"$binary" "$repo"

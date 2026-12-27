#!/bin/sh
# Builds the rtl51 emulator with GS105Ev2 support into .cache/rtl51-gs105e. Needs git and Go.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
commit=04b7bc602f9831a5d36b8183b51113d813b7411b
src=$root/.cache/rtl51

mkdir -p "$root/.cache"
[ -d "$src/.git" ] || git clone -q https://github.com/brennoo/rtl51.git "$src"
cd "$src"
git cat-file -e "$commit" 2>/dev/null || git fetch -q origin "$commit"
git checkout -q -f "$commit"
git apply "$root/emulator/gs105e.patch"
go build -o "$root/.cache/rtl51-gs105e" ./cmd/rtl51
go build -o "$root/.cache/rtl51-core" "$root/emulator/core/main.go"
echo "built $root/.cache/rtl51-gs105e"

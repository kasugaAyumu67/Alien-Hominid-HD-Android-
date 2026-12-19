#!/bin/sh
# Builds the PC harness from the engine's own sources (no device needed).
# Needs the extracted game files in PAKS (see runner.c). Output: ./pcrun
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ENG="$HERE/../../android/app/src/main/cpp/engine"
cd "$ENG"
gcc -std=gnu11 -w -I.. -I../compat -I. -I"$HERE" -o "$HERE/pcrun" "$HERE/runner.c" \
    as_core.c as_mc.c as_lib.c swf.c strtab.c cc_host.c cc_native.c cc_buttons.c hostfont.c \
    level.c enemy.c player.c msadpcm.c audio.c ah_host.c ah_main.c ah_online.c \
    "$HERE/stubs.c" -lz -lm
echo "built $HERE/pcrun"

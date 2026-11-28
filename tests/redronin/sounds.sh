#!/bin/sh
# Red Ronin's sounds -- the storm's rain and thunder, the post box's chimes
# -- made, checked and written out as WAVs with a spectrogram of each, into
# out/redronin/sounds (tests/sfx-render.c does the making and checking; it
# is the meson test 'sounds' as well). Builds the tool with cc if there is
# no build directory to take it from.
#   sh tests/redronin/sounds.sh [BUILD_DIR]
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="$root/out/redronin/sounds"
mkdir -p "$out"
rm -f "$out"/*.wav "$out"/*.png
tool="${1:-}/sfx-render"
if [ -z "${1:-}" ] || [ ! -x "$tool" ]; then
	tool="$out/.sfx-render"
	cc -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -I"$root/include" \
		"$root/tests/sfx-render.c" "$root/src/sfx.c" -lm -o "$tool"
fi
"$tool" "$out" | tee "$out/checks.txt"
if python3 -c 'import numpy' 2>/dev/null; then
	python3 "$root/tests/redronin/spectrogram.py" "$out"/*.wav | tee "$out/spectrograms.txt"
else
	echo "(no numpy: WAVs only, no spectrograms)"
fi

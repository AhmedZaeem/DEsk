#!/bin/sh
# Red Ronin: `desk-ctl help` names every action a bind or `do` takes --
# each of src/tile.c's ACT_NAMES at the start of a line of its own -- so
# the help cannot fall behind the actions (docs/redronin/TOOLS.md).
set -u
root="${1:-$(dirname "$0")/..}"
help=$(sh "$root/scripts/desk-ctl" help) || { echo "desk-ctl help failed"; exit 1; }
missing=0
for name in $(sed -n '/ACT_NAMES\[TILE_ACT_COUNT\]/,/^};/s/.*= "\([a-z]*\)",.*/\1/p' "$root/src/tile.c"); do
	if ! printf '%s\n' "$help" | grep -q -E "^  $name( |$)|^  [a-z |]*\\b$name\\b"; then
		echo "desk-ctl help does not say what \"$name\" does"
		missing=$((missing + 1))
	fi
done
n=$(sed -n '/ACT_NAMES\[TILE_ACT_COUNT\]/,/^};/p' "$root/src/tile.c" | grep -c '= "')
[ "$n" -gt 30 ] || { echo "found only $n action names in src/tile.c"; exit 1; }
for verb in power keys snip switcher close osd record key type state; do
	printf '%s\n' "$help" | grep -q -E "^  $verb( |$)" || { echo "tool $verb missing"; missing=$((missing + 1)); }
done
[ "$missing" -eq 0 ] && echo "desk-ctl help: all $n actions and the tools described"
exit "$missing"

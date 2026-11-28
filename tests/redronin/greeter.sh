#!/bin/sh
# The dojo login (SDDM theme red-ronin-dojo): its QML parses and lints
# without errors (qmllint, Qt 6; SDDM's context properties -- sddm, config,
# userModel... -- are unknown to it, so unqualified-access warnings are
# expected), it compiles as the QML engine loads it (qml, offscreen: what
# qmllint misses, such as a method named like a JavaScript global, makes
# SDDM fall back to its own theme), and theme.conf has every key Main.qml
# and scripts/redronin-greeter.sh read and write.
#   sh tests/redronin/greeter.sh
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"
theme="$root/packaging/redronin/sddm/red-ronin-dojo"
lint=""
for q in /usr/lib/qt6/bin/qmllint qmllint6 qmllint; do
	if command -v "$q" >/dev/null 2>&1; then lint="$q"; break; fi
done
if [ -z "$lint" ]; then
	echo "greeter: no qmllint here; skipped"
	exit 0
fi
out=$("$lint" "$theme/Main.qml" 2>&1 || true)
if printf '%s\n' "$out" | grep -E '^Error|: error|SyntaxError' >/dev/null; then
	printf '%s\n' "$out" | grep -E '^Error|: error|SyntaxError' >&2
	echo "greeter: Main.qml does not lint" >&2
	exit 1
fi
other=$(printf '%s\n' "$out" | grep -E '^Warning' | grep -cv '\[unqualified\]' || true)
if [ "$other" -ne 0 ]; then
	printf '%s\n' "$out" | grep -E '^Warning' | grep -v '\[unqualified\]' >&2
	echo "greeter: Main.qml has $other warnings besides SDDM's names" >&2
	exit 1
fi
# compiled as SDDM's engine would (its names missing here only fail as the
# file runs, not as it compiles)
run=""
for q in /usr/lib/qt6/bin/qml qml6; do
	if command -v "$q" >/dev/null 2>&1; then run="$q"; break; fi
done
if [ -n "$run" ]; then
	load=$(QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen timeout 10 "$run" "$theme/Main.qml" 2>&1 || true)
	if printf '%s\n' "$load" | grep -E 'failed to load component|Illegal|SyntaxError|is not a type|Expected token|Unexpected token' >/dev/null; then
		printf '%s\n' "$load" | head -5 >&2
		echo "greeter: Main.qml does not compile" >&2
		exit 1
	fi
fi
for k in background slotX slotY slotW slotH leafX leafY leafW leafH wallX slide \
	keyX keyY keyS keyN light paper alert defaultSession startScreen; do
	grep -q "^$k=" "$theme/theme.conf" || { echo "greeter: theme.conf has no $k" >&2; exit 1; }
done
echo "greeter: Main.qml lints and compiles, theme.conf complete"

#!/bin/sh
# The dojo login (SDDM theme red-ronin-dojo): its QML parses and lints
# without errors (qmllint, Qt 6; SDDM's context properties -- sddm, config,
# userModel... -- are unknown to it, so unqualified-access warnings are
# expected), and theme.conf has every key Main.qml and
# scripts/redronin-greeter.sh read and write.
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
for k in background slotX slotY slotW slotH leafX leafY leafW leafH wallX slide \
	keyX keyY keyS keyN light paper alert defaultSession; do
	grep -q "^$k=" "$theme/theme.conf" || { echo "greeter: theme.conf has no $k" >&2; exit 1; }
done
echo "greeter: Main.qml lints, theme.conf complete"

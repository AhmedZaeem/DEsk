#!/bin/sh
# rr/dialogs: the X11 half of the dialog checks in headless.sh, for a machine
# with Xwayland (the Docker test image has none). Runs a headless desk of its
# own -- its own runtime, config, data, state and cache dirs, no session or
# system bus, no sound -- from a build directory, puts up a 640x400 X window
# with a transient, modal 400x160 dialog (rr-x11-dialog-client) and an
# override-redirect menu, and checks the dialog comes up in the middle of its
# window with the keys, goes with the keys back, and the menu is seen at once.
#   sh tests/redronin/x11-dialogs.sh [BUILD_DIR]     (default build-install)
# RR_SCRATCH=DIR puts its files there (default a new dir under /tmp).
set -u
root="$(cd "$(dirname "$0")/../.." && pwd)"
b="${1:-$root/build-install}"
[ -x "$b/desk" ] && [ -x "$b/rr-x11-dialog-client" ] || { echo "no $b/desk or rr-x11-dialog-client"; exit 2; }
command -v Xwayland >/dev/null || { echo "SKIP: no Xwayland"; exit 0; }
s="${RR_SCRATCH:-$(mktemp -d /tmp/rrdlg.XXXXXX)}"
rm -rf "$s/r" "$s/cfg"; mkdir -p "$s/r" "$s/cfg/desk" "$s/data" "$s/state" "$s/cache" "$s/empty"
chmod 700 "$s/r"
fails=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }
fld() { echo "$1" | sed -n "s/.*\"$2\":\([-0-9a-z.]*\).*/\1/p"; }
# none of the session's helpers (polkit, keyring, network ...): a file of the
# same name here stands in for DEsk's own autostart, hidden
mkdir -p "$s/cfg/autostart"
for f in /usr/local/share/desk/autostart/*.desktop /usr/share/desk/autostart/*.desktop; do
	[ -e "$f" ] && printf '[Desktop Entry]\nType=Application\nHidden=true\n' > "$s/cfg/autostart/${f##*/}"
done
cat > "$s/cfg/desk/shell.conf" <<'EOF'
lights_at_login = no
weather = no
tiling = yes
graphics = low
ui_style = redronin
bind_defaults = redronin
EOF
log="$s/desk.log"
env -u WAYLAND_DISPLAY -u DISPLAY -u XDG_SESSION_ID \
	DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent \
	DESK_SOUND=file:/dev/null DESK_TEST_NO_POWER=1 DESK_POWER_DRY=1 XDG_CONFIG_DIRS="$s/empty" \
	XDG_CONFIG_HOME="$s/cfg" XDG_DATA_HOME="$s/data" XDG_STATE_HOME="$s/state" XDG_CACHE_HOME="$s/cache" \
	XDG_RUNTIME_DIR="$s/r" WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 DESK_ALLOW_MULTIPLE=1 \
	DESK_PROFILE_MAPS=1 "$b/desk" > "$log" 2>&1 &
dpid=$!
i=0; while ! ls "$s/r"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
wd=$(ls "$s/r"/desk-*.ctl 2>/dev/null | head -n 1); wd=${wd##*/desk-}; wd=${wd%.ctl}
[ -n "$wd" ] || { echo "FAIL: no desk"; kill $dpid 2>/dev/null; exit 1; }
q() { env -u DISPLAY XDG_RUNTIME_DIR="$s/r" WAYLAND_DISPLAY="$wd" sh "$root/scripts/desk-ctl" query; }
dd() { env -u DISPLAY XDG_RUNTIME_DIR="$s/r" WAYLAND_DISPLAY="$wd" sh "$root/scripts/desk-ctl" do "$@" >/dev/null 2>&1; }
j() { q | grep -o "{\"title\":\"$1\"[^}]*}"; }
up() { i=0; while ! j "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
i=0; while ! grep -q 'the desk is up' "$log" && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
xd=$(grep -o 'DISPLAY=:[0-9]*' "$log" | head -n 1 | cut -d= -f2)
[ -n "$xd" ] || { echo "FAIL: the desk started no Xwayland"; kill $dpid; exit 1; }
( exec env -u WAYLAND_DISPLAY DISPLAY="$xd" "$b/rr-x11-dialog-client" xpar >/dev/null 2>&1 ) &
xp=$!
up xpar; sleep 2
kill -USR1 $xp; up xpardlg; sleep 1.5
p=$(j xpar); c=$(j xpardlg)
px=$(fld "$p" x); py=$(fld "$p" y); pw=$(fld "$p" w); ph=$(fld "$p" h)
cx=$(fld "$c" x); cy=$(fld "$c" y); cw=$(fld "$c" w); ch=$(fld "$c" h)
dx=$(( (cx + cw / 2) - (px + pw / 2) )); dy=$(( (cy + ch / 2) - (py + ph / 2) ))
[ ${dx#-} -le 2 ] && [ ${dy#-} -le 2 ] \
	&& pass "an X11 dialog in the middle of its window ($cx,$cy ${cw}x$ch over $px,$py ${pw}x$ph)" \
	|| fail "X11 dialog placement: $c over $p (off by $dx,$dy)"
[ "$(fld "$c" focused)" = true ] && pass "the X11 dialog has the keys" || fail "X11 dialog keys: $c"
r=$(grep -o 'rr-dialogs: xpardlg ready after [0-9.]* ms, [0-9]* frames' "$log" | head -n 1)
n=$(echo "$r" | sed -n 's/.*ms, \([0-9]*\) frames.*/\1/p')
[ -n "$n" ] && [ "$n" -le 3 ] && pass "${r#rr-dialogs: }" || fail "X11 dialog not ready within 3 frames: [$r]"
# modal (_NET_WM_STATE_MODAL): its window clicked, the dialog keeps the keys
dd pointer $((px + 30)) $((py + 50)); sleep 0.3; dd button left down; dd button left up; sleep 1
c=$(j xpardlg)
[ "$(fld "$c" focused)" = true ] && q | grep -o '"title":"xpar[a-z]*"' | tail -n 1 | grep -q xpardlg \
	&& pass "a modal X11 dialog: its window clicked, the dialog keeps the keys, over it" \
	|| fail "modal X11 dialog after its window was clicked: $c"
kill -USR1 $xp; sleep 1
p=$(j xpar)
! j xpardlg | grep -q . && [ "$(fld "$p" focused)" = true ] \
	&& pass "closed, the keys back to its X11 window" || fail "after the X11 dialog: $p"
g=$(grep -o 'rr-dialogs: xpardlg went in [0-9.]* ms, the keys to [a-z]*' "$log" | head -n 1)
echo "$g" | grep -q 'the keys to xpar$' && pass "${g#rr-dialogs: }" || fail "X11 dialog going: [$g]"
# one dialog window used again, as Java's JDialogs are (Android Studio): mapped
# modal, unmapped, mapped again without _NET_WM_STATE_MODAL -- not modal now
kill -USR2 $xp; up xparre; sleep 1.5
dd pointer $((px + 30)) $((py + 50)); sleep 0.3; dd button left down; dd button left up; sleep 1
[ "$(fld "$(j xparre)" focused)" = true ] && pass "a reused X11 dialog, mapped modal: its window clicked, it keeps the keys" \
	|| fail "reused dialog, modal: $(j xparre)"
kill -USR2 $xp; sleep 1.5
! j xparre | grep -q . && pass "the reused dialog unmapped" || fail "reused dialog still up: $(j xparre)"
kill -USR2 $xp; up xparre; sleep 1.5
dd pointer $((px + 30)) $((py + 50)); sleep 0.3; dd button left down; dd button left up; sleep 1
[ "$(fld "$(j xpar)" focused)" = true ] \
	&& pass "mapped again without the modal atom: its window clicked takes the keys (not modal now)" \
	|| fail "reused dialog remapped without the atom is still modal: $(j xparre) / $(j xpar)"
kill -USR2 $xp; sleep 1
kill -URG $xp; sleep 1
m=$(grep -o 'rr-dialogs: an X11 menu seen after [0-9.]* ms' "$log" | head -n 1)
ms=$(echo "$m" | sed -n 's/.*after \([0-9]*\).*/\1/p')
[ -n "$ms" ] && [ "$ms" -lt 50 ] && pass "${m#rr-dialogs: }" || fail "X11 menu: [$m]"
kill -URG $xp; sleep 0.5
kill $xp 2>/dev/null; wait $xp 2>/dev/null
kill $dpid 2>/dev/null; wait $dpid 2>/dev/null
grep -v CRITICAL "$log" | grep -c -i -E 'assert|segfault|AddressSanitizer' | grep -q '^0$' && pass "no crash in the log" \
	|| fail "crash in $log"
echo "== $fails failed (log: $log)"
exit "$fails"

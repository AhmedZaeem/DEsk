#!/bin/sh
# term-host.sh [OUT] -- rr/term on the host's GPU, with a real kitty: a
# headless desk drawn with GLES from this tree's build (build-install, or
# DESK_BUILD) at 1920x1080, kitty started by scripts/desk-terminal (two tiled,
# one floating), and every theme gone through live -- each picture taken after
# the desk has told the kittys and they have read their colours again.
#   - kitty's own loader reads the desk's files with nothing ignored, and a
#     kitty.conf of one's own goes between them (its font wins, the theme's
#     colours win)
#   - every kitty is in the box (desk-ctl do terminal)
#   - after each theme, the screen of a kitty is that theme's background
#     (the pixel, in the picture), and the log says the kittys were told
#   - terminal_style = plain: a kitty come since is on paper
# Isolated as film-host.sh is: no bus, no sound, private HOME and XDG dirs
# (no kitty.conf of the user's is read), never wayland-0; everything started
# is killed at the end. Pictures and logs go to OUT (out/term).
set -u
root="$(cd "$(dirname "$0")/../.." && pwd)"
build=${DESK_BUILD:-$root/build-install}
out=$(mkdir -p "${1:-$root/out/term}" && cd "${1:-$root/out/term}" && pwd)
fails=0
pass() { echo "PASS: [term] $*"; }
fail() { echo "FAIL: [term] $*"; fails=$((fails + 1)); }
for t in kitty grim python3; do
	command -v "$t" >/dev/null 2>&1 || { echo "term-host: $t is needed" >&2; exit 2; }
done
[ -x "$build/desk" ] || { echo "term-host: no $build/desk" >&2; exit 2; }
rm -f "$out"/*.png "$out"/*.log

mkdir -p /tmp/claude-1000
tmp=$(mktemp -d /tmp/claude-1000/rrt.XXXXXX)
unset WAYLAND_DISPLAY DISPLAY XDG_SESSION_ID DESK_SESSION HYPRLAND_INSTANCE_SIGNATURE SWAYSOCK KITTY_CONFIG_DIRECTORY
export DESK_POWER_DRY=1 DESK_TEST_NO_POWER=1 DESK_ALLOW_MULTIPLE=1 DESK_SOUND=file:/dev/null
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent
export PULSE_SERVER=unix:/nonexistent PIPEWIRE_REMOTE=nonexistent
export WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 XDG_SESSION_TYPE=wayland
export WLR_RENDER_DRM_DEVICE=${WLR_RENDER_DRM_DEVICE:-/dev/dri/renderD128} WLR_RENDERER=gles2
export XDG_CONFIG_DIRS=
export HOME="$tmp/home" XDG_RUNTIME_DIR="$tmp/r" XDG_CONFIG_HOME="$tmp/cfg"
export XDG_CACHE_HOME="${DESK_TERM_CACHE:-$tmp/cache}" XDG_DATA_HOME="$tmp/data" XDG_STATE_HOME="$tmp/state"
export DESK_THEME_PATH="$root/themes/desk"   # (this tree's themes, [Terminal] and all)
export PATH="$build:$root/scripts:$PATH" LANG=${LANG:-C.UTF-8}
mkdir -p "$HOME" "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/desk" "$XDG_CACHE_HOME" "$XDG_STATE_HOME/desk"
chmod 700 "$XDG_RUNTIME_DIR"
printf 'state = done\n' > "$XDG_STATE_HOME/desk/lessons"
pids=""
cleanup() {
	for p in $pids; do kill "$p" 2>/dev/null; done
	pkill -f -- "$tmp" 2>/dev/null
	for p in $pids; do wait "$p" 2>/dev/null; done
	rm -rf "$tmp"
}
trap cleanup EXIT INT TERM

# ---- kitty's own loader on the desk's files ----
kdir="$tmp/k"
DESK_TERM_OUT=$kdir DESK_THEMES_SRC="$root/themes/desk" "$build/term-test" > "$out/term-test.log" 2>&1 \
	&& pass "term-test (contrast, syntax) green" || fail "term-test: $(tail -3 "$out/term-test.log")"
mkdir -p "$tmp/own"
printf 'font_size 14\nbackground #ff0000\n' > "$tmp/own/kitty.conf"
for th in ronin-night dojo-morning sakura yuki sumi desk-classic; do
	r=$(kitty +runpy '
import sys
from kitty.config import load_config
o = load_config(*sys.argv[1:])
b = o.background
print("%.1f #%02x%02x%02x" % (o.font_size, b.red, b.green, b.blue))
' "$kdir/$th/kitty-look.conf" "$tmp/own/kitty.conf" "$kdir/$th/kitty.conf" 2>"$tmp/kerr")
	want=$(sed -n 's/^background \(#[0-9a-f]*\)$/\1/p' "$kdir/$th/kitty.conf")
	[ ! -s "$tmp/kerr" ] && [ "$r" = "14.0 $want" ] \
		&& pass "$th: kitty reads both files cleanly; one's own font wins, the theme's colours win" \
		|| fail "$th: kitty says '$r' (want 14.0 $want): $(cat "$tmp/kerr")"
done

# ---- the desk ----
cat > "$XDG_CONFIG_HOME/desk/shell.conf" <<'EOF'
lights_at_login = no
weather = no
tiling = yes
tiling_gap = 8
ui_style = redronin
bind_defaults = redronin
theme = ronin-night
terminal_style = desk
terminal_theme = yes
rule = title:^scratch$ , float, size 960x600, center
EOF
log="$out/desk.log"
"$build/desk" --headless --size 1920x1080 > "$log" 2>&1 &
desk_pid=$!
pids="$pids $desk_pid"
i=0
while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 600 ]; do sleep 0.5; i=$((i + 1)); done
ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
case "$ctl" in "$tmp"/*) ;; *) fail "no control socket in $tmp: $ctl"; exit 1 ;; esac
d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
i=0; while ! grep -q 'the lamp is up' "$log" && [ $i -lt 240 ]; do sleep 0.5; i=$((i + 1)); done
grep -q 'Creating GLES2 renderer' "$log" && pass "drawn with GLES2" || fail "not GLES: $(grep -m1 -i renderer "$log")"
export DESK_KITTY_CONF="$XDG_CONFIG_HOME/desk/theme/kitty.conf"
[ -r "$DESK_KITTY_CONF" ] && pass "kitty.conf written at $DESK_KITTY_CONF" || fail "no $DESK_KITTY_CONF"

tc() { desk-ctl do terminal 2>/dev/null; }
demo="$root/tests/redronin/term-demo.sh"
desk-terminal -e sh "$demo" "ronin@study: ~/Projects/desk" > "$out/kitty-1.log" 2>&1 &
pids="$pids $!"
sleep 1.5
desk-terminal -e sh "$demo" "btop — 浪人" > "$out/kitty-2.log" 2>&1 &
pids="$pids $!"
sleep 1.5
desk-terminal --class kitty-float --title scratch -e sh "$demo" "scratch" > "$out/kitty-3.log" 2>&1 &
pids="$pids $!"
i=0; while [ "$(tc | grep -c '^window kitty.* boxed$')" -lt 3 ] && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
[ "$(tc | grep -c '^window kitty.* boxed$')" -eq 3 ] && pass "three kittys, each in the box (two tiled, one floating)" \
	|| fail "not boxed: $(tc | tr '\n' ' ')"
desk-ctl query | grep -q '"title":"scratch"[^}]*"floating":true' && pass "the scratch kitty floats (a rule by title)" || fail "the scratch kitty does not float"

# the pixel of a kitty's screen (the first tiled one's, below its text) is bg?
screen_is() {
	python3 - "$1" "$2" <<'PY'
import sys, json, subprocess
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGB')
want = tuple(int(sys.argv[2][i:i + 2], 16) for i in (1, 3, 5))
q = json.loads(subprocess.run(['desk-ctl', 'query'], capture_output=True, text=True).stdout)
w = [w for w in q['windows'] if w['title'].startswith('ronin@study')][0]
x, y = w['x'] + 40, w['y'] + w['h'] - 40
got = im.getpixel((x, y))
ok = all(abs(a - b) <= 4 for a, b in zip(got, want))
print('%s at %d,%d: #%02x%02x%02x' % ('ok' if ok else 'no', x, y, *got))
sys.exit(0 if ok else 1)
PY
}

n=0
for th in ronin-night dojo-morning sakura yuki sumi desk-classic; do
	n=$((n + 1))
	if [ "$th" != ronin-night ]; then
		desk-ctl do theme "$th" >/dev/null 2>&1 || fail "$th: desk-ctl do theme"
	fi
	i=0
	while ! grep -q "kitty's files written for $th; [1-9]" "$log" && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
	[ "$th" = ronin-night ] || { grep -q "kitty's files written for $th; 3 kitty told" "$log" \
		&& pass "$th: the three kittys told" || fail "$th: kittys not told: $(grep "kitty's files" "$log" | tail -1)"; }
	# a new wood is traced in: let the room come and the light settle
	sleep 9
	bg=$(sed -n 's/^background \(#[0-9a-f]*\)$/\1/p' "$DESK_KITTY_CONF")
	shot="$out/$n-$th.png"
	grim "$shot"
	r=$(screen_is "$shot" "$bg") && pass "$th: kitty's screen is the theme's $bg ($r)" || fail "$th: kitty's screen is not $bg ($r)"
done

# plain: a kitty come since lies on paper, as every other window
sed -i 's/^terminal_style = desk/terminal_style = plain/' "$XDG_CONFIG_HOME/desk/shell.conf"
i=0; while ! tc | grep -q '^style plain' && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
desk-terminal -e sh "$demo" "on paper" > "$out/kitty-4.log" 2>&1 &
pids="$pids $!"
i=0; while [ "$(tc | grep -c '^window kitty.* paper$')" -lt 1 ] && [ $i -lt 40 ]; do sleep 0.5; i=$((i + 1)); done
tc | grep -q '^window kitty.* paper$' && pass "terminal_style = plain: a new kitty is on paper" || fail "plain: $(tc | tr '\n' ' ')"
sleep 2; grim "$out/7-plain.png"

grep -c -i -E 'assert|segfault|AddressSanitizer' "$log" | grep -q '^0$' && pass "no crash in the log" || fail "crash in the log"
echo "== $fails failed (pictures in $out)"
exit "$fails"

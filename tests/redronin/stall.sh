#!/bin/sh
# rr/perf2: does the desk stop? On a headless desk of its own on the real GPU
# (its own runtime, config, data, state, cache and HOME, no session or system
# bus, no sound), with the owner's three screens -- 2560x1440, a 1920x1080
# beside it and lower, a 2560x1440 turned a quarter -- at graphics = high, a
# square on the overlay layer (rr-frame-probe) is drawn again every frame and
# the wall clock between its frames is kept. Three scenes, each timed:
#   book      the bookcase, the book of every program, its leaves turned
#             slowly and quickly
#   settings  Settings opened and closed five times
#   stacks    two stacks with windows on them (one a 2548x1340 X window,
#             as Android Studio's) switched back and forth
# For each: the worst wall-clock gap between frames, how many were over
# 50 ms, the pixels handed to the GPU (DESK_PROFILE_FRAMES) per 2 s and
# what a frame cost the desk's thread. A scene fails when its worst gap is
# over its limit (STALL_LIMITS, scene:ms,...; conf 50, focus 50, stacks 60,
# settings 120, book 60; else STALL_MAX_MS, 50) or the book's pixels over
# STALL_BOOK_MB (60 MB per 2 s). Also: focus (the keys between two big
# windows) and conf (shell.conf changed by hand four times).
#   sh tests/redronin/stall.sh [BUILD_DIR] [OUT_DIR]   (default build-install, out/stall)
# RR_STALL_DESK=PATH runs another desk binary (a build to compare with).
set -u
root="$(cd "$(dirname "$0")/../.." && pwd)"
b="${1:-$root/build-install}"
outd="${2:-$root/out/stall}"
dk="${RR_STALL_DESK:-$b/desk}"
[ -x "$dk" ] && [ -x "$b/rr-frame-probe" ] && [ -x "$b/rr-tile-client" ] \
	|| { echo "no $dk, rr-frame-probe or rr-tile-client"; exit 2; }
[ -e /dev/dri/renderD128 ] || { echo "SKIP: no GPU render node"; exit 0; }
max_ms=${STALL_MAX_MS:-50}
book_mb=${STALL_BOOK_MB:-60}
mkdir -p "$outd" /tmp/claude-1000
s="$(mktemp -d /tmp/claude-1000/st.XXXXXX)"
mkdir -p "$s/r" "$s/cfg/desk" "$s/data" "$s/state/desk" "$s/cache" "$s/empty" "$s/home"
chmod 700 "$s/r"
printf 'state = done\n' > "$s/state/desk/lessons"
fails=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }
mkdir -p "$s/cfg/autostart"
for f in /usr/local/share/desk/autostart/*.desktop /usr/share/desk/autostart/*.desktop; do
	[ -e "$f" ] && printf '[Desktop Entry]\nType=Application\nHidden=true\n' > "$s/cfg/autostart/${f##*/}"
done
cat > "$s/cfg/desk/shell.conf" <<EOF
desk_wood = negoro
desk_mat = shitajiki
desk_mat_size = full
ui_style = redronin
tiling = yes
tiling_gap = 6
bind_defaults = redronin
ws_switch = scroll
workspaces_per_screen = yes
motion = swift
graphics = high
storm = ${RR_STALL_STORM:-on}
theme = ronin-night
rain_volume = 60
lights_at_login = no
weather = no
focus_follows_mouse = yes
sleep_plugged = never
screen_off_plugged = never
EOF
cat > "$s/cfg/desk/displays.conf" <<'EOF'

set = HEADLESS-1 + HEADLESS-2 + HEADLESS-3
screen = HEADLESS-1
enabled = yes
mode = 2560x1440@60.000 custom
position = 0,0
transform = normal
screen = HEADLESS-2
enabled = yes
mode = 1920x1080@60.000 custom
position = 2560,360
transform = normal
screen = HEADLESS-3
enabled = yes
mode = 2560x1440@60.000 custom
position = 4480,-1120
transform = 90
EOF
log="$outd/desk.log"
rm -f "$outd"/frames.csv "$outd"/probe.txt "$outd"/marks "$outd"/sample
E="env -u WAYLAND_DISPLAY -u DISPLAY -u XDG_SESSION_ID -u DESK_SESSION HOME=$s/home \
	DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent \
	DESK_SOUND=file:/dev/null DESK_TEST_NO_POWER=1 DESK_POWER_DRY=1 XDG_CONFIG_DIRS=$s/empty \
	XDG_CONFIG_HOME=$s/cfg XDG_DATA_HOME=$s/data XDG_STATE_HOME=$s/state XDG_CACHE_HOME=$s/cache \
	XDG_RUNTIME_DIR=$s/r WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=3 WLR_LIBINPUT_NO_DEVICES=1 \
	WLR_RENDER_DRM_DEVICE=/dev/dri/renderD128 DESK_ALLOW_MULTIPLE=1 \
	DESK_PROFILE=1 DESK_PROFILE_TICKS=1 DESK_PROFILE_FRAMES=$outd/frames.csv"
[ -n "${RR_STALL_SAMPLE:-}" ] && E="$E DESK_PROFILE_SAMPLE=$outd/sample"
# (CLOCK_MONOTONIC less the wall clock, to put the desk's frames by the probe's)
python3 -c 'import time; print(time.time() - time.monotonic())' > "$outd/clock"
# RR_STALL_HOG_CPU=N[,M..]: the desk kept to those CPUs, and during the book
# a busy loop on each, as a machine busy with a build or an emulator is
# (the desk's own lower-priority threads then wait their turn)
pin=; [ -n "${RR_STALL_HOG_CPU:-}" ] && pin="taskset -c $RR_STALL_HOG_CPU"
$E PATH="$b:$PATH" $pin "$dk" > "$log" 2>&1 &
dpid=$!
cleanup() {
	[ -n "${ppid_:-}" ] && kill "$ppid_" 2>/dev/null
	for p in $(cat "$s/pids" 2>/dev/null); do kill "$p" 2>/dev/null; done
	kill "$dpid" 2>/dev/null; wait "$dpid" 2>/dev/null
	rm -rf "$s"
}
trap cleanup EXIT INT TERM
i=0; while ! ls "$s/r"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
wd=$(ls "$s/r"/desk-*.ctl 2>/dev/null | head -n 1); wd=${wd##*/desk-}; wd=${wd%.ctl}
[ -n "$wd" ] || { echo "FAIL: no desk"; exit 1; }
W="env -u DISPLAY XDG_RUNTIME_DIR=$s/r WAYLAND_DISPLAY=$wd"
ctl() { $W sh "$root/scripts/desk-ctl" "$@"; }
dd() { ctl do "$@" >/dev/null 2>&1; }
q() { n=0; while :; do o=$(ctl query 2>/dev/null); [ -n "$o" ] || [ $n -ge 5 ] && break; sleep 0.4; n=$((n + 1)); done; echo "$o"; }
j() { q | grep -o "{\"title\":\"$1\"[^}]*}" | head -n 1; }
up() { i=0; while ! j "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
client() { ( exec $W "$@" >/dev/null 2>&1 ) & echo $! >> "$s/pids"; }
shot() { $W grim -o HEADLESS-1 "$outd/$1.png" 2>/dev/null || echo "     (no picture: $1)"; }
mark() { echo "$1 $(date +%s.%N)" >> "$outd/marks"; : > "$outd/at-$1"; }
# RR_STALL_SCENES: which scenes, of stacks book settings conf (all of them unless told)
scenes=" ${RR_STALL_SCENES:-stacks focus book settings conf} "
want() { case "$scenes" in *" $1 "*) return 0;; esac; return 1; }
i=0; while ! grep -q 'the desk is up' "$log" && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
dd pointer 1280 720; sleep 6
# the square on the first screen, drawn every frame
$W "$b/rr-frame-probe" > "$outd/probe.txt" 2>"$outd/probe.err" &
ppid_=$!
sleep 2

# ---- stacks: windows on stack 1 (an X window 2548x1340 if there is Xwayland) and 2 ----
xd=$(grep -o 'DISPLAY=:[0-9]*' "$log" | head -n 1 | cut -d= -f2)
if want stacks || want conf || want focus; then
mark stacks-open
dd workspace 1; sleep 1
if [ -n "$xd" ] && [ -x "$b/rr-x11-dialog-client" ]; then
	( exec env -u WAYLAND_DISPLAY DISPLAY="$xd" RR_X11_SIZE=2548x1340 RR_WM_CLASS=jetbrains-studio \
		"$b/rr-x11-dialog-client" studio >/dev/null 2>&1 ) & echo $! >> "$s/pids"
	up studio
else
	echo "NOTE: no Xwayland: the big window is a Wayland one"
	client "$b/rr-tile-client" studio ssd
	up studio
fi
client "$b/rr-tile-client" term1 ssd dark; up term1; sleep 2
dd workspace 2; sleep 1.5
client "$b/rr-tile-client" term2 ssd; up term2; sleep 2
mark stacks-open-end
fi
if want stacks; then
shot stacks-2
mark stacks
for i in 1 2 3 4 5 6; do dd workspace 1; sleep 1.5; dd workspace 2; sleep 1.5; done
dd workspace 1; sleep 1.5
mark stacks-end
shot stacks-1
fi

# ---- focus: the keys from one big window to the other, by the pointer
# (focus_follows_mouse) and by keys ----
if want focus; then
dd workspace 1; sleep 1.5
mark focus
for i in 1 2 3 4 5 6; do dd pointer 850 960; sleep 0.5; dd pointer 2500 960; sleep 0.5; done
for i in 1 2 3; do dd focus left; sleep 0.5; dd focus right; sleep 0.5; done
mark focus-end
shot focus
fi

# ---- conf: shell.conf changed by hand (as Settings writes it) four times ----
if want conf; then
dd workspace 1; sleep 1.5
mark conf
for v in 61 60 61 60; do
	sed -i "s/^rain_volume = .*/rain_volume = $v/" "$s/cfg/desk/shell.conf"; sleep 2.5
done
mark conf-end
fi

# ---- book: the bookcase, the book of every program, its leaves turned ----
if want book; then
dd workspace 1; sleep 1.5
mark book-open
dd shelf; sleep 3
shot shelf
sp=${RR_STALL_SPINE:-1987 370}
dd pointer $sp; sleep 0.3
dd click; sleep 4
mark book-open-end
shot book
hog=
if [ -n "$pin" ]; then
	hog=
	for c in $(echo "$RR_STALL_HOG_CPU" | tr ',' ' '); do
		taskset -c "$c" sh -c 'while :; do :; done' & hog="$hog $!"; echo $! >> "$s/pids"
	done
fi
mark book
for i in 1 2 3 4 5 6 7 8; do dd scroll 15; sleep 0.5; done
for i in $(seq 1 20); do dd scroll 15; sleep 0.05; done
for i in $(seq 1 20); do dd scroll -15; sleep 0.05; done
for i in 1 2 3 4 5 6 7 8; do dd scroll -15; sleep 0.5; done
for y in 400 500 600 700 800 900; do dd pointer 900 $y; sleep 0.1; done
sleep 1
mark book-end
[ -n "$hog" ] && kill $hog 2>/dev/null
shot book-after
dd shelf; sleep 2
fi

# ---- settings: opened and closed five times ----
if want settings; then
mark settings
for i in $(seq 1 ${RR_STALL_SETTINGS_N:-5}); do
	dd settings; sleep 3
	[ "$i" = 1 ] && shot settings
	dd close; sleep 2
done
mark settings-end
fi

kill "$ppid_" 2>/dev/null; ppid_=
sleep 0.5
python3 "$root/tests/redronin/stall-report.py" "$outd" "$max_ms" "$book_mb" \
	"${STALL_LIMITS:-conf:50,focus:50,stacks:60,settings:120,book:60}"
rc=$?
grep -E 'profile [0-9.]+s' "$log" > "$outd/profile.txt"
[ $rc -eq 0 ] && pass "no scene stopped the desk past its limit" || fail "a scene stopped the desk (out/stall/report.txt)"
kill -0 "$dpid" 2>/dev/null && pass "the desk came through" || fail "the desk died (desk.log)"
echo "stall: $fails failed"
[ $fails -eq 0 ]

#!/bin/sh
# Tiling, the stacks and desk-ctl, tried on a headless desk with real
# windows (foot), as tests/redronin/run.sh runs it in the Docker image.
# Pictures and the desk's log go to /out; each check prints PASS or FAIL,
# and the script exits non-zero if any failed.
set -u
fails=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }

export XDG_RUNTIME_DIR=/tmp/xdg XDG_CONFIG_HOME=/tmp/cfg XDG_CACHE_HOME=/tmp/desk-cache
# (a desk whose lessons are done: the dojo's scroll has its own block at the end)
export XDG_STATE_HOME=/tmp/state
mkdir -p "$XDG_STATE_HOME/desk" && printf 'state = done\n' > "$XDG_STATE_HOME/desk/lessons"
export WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 XDG_SESSION_TYPE=wayland LANG=C.UTF-8
# never the speakers (a block that wants to hear something says DESK_SOUND=file:... itself)
export DESK_SOUND=file:/dev/null
# never the machine's power: every request only a line in the log (src/power.c)
export DESK_TEST_NO_POWER=1
mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/desk" "$XDG_CACHE_HOME" /out
chmod 700 "$XDG_RUNTIME_DIR"
cat > "$XDG_CONFIG_HOME/desk/shell.conf" <<'EOF'
terminal_style = plain
focus_follows_mouse = yes
lights_at_login = no
weather = no
tiling = yes
tiling_gap = 8
graphics = low
ui_style = redronin
bind_defaults = redronin
bind = SUPER+Y exec true
bind = SUPER+nosuchkey close
sleep_plugged = never
EOF

# rr/shelf-perf (3): the case drawn again only where it changed is checked
# against it drawn whole, and the count of pixels that differ logged
export DESK_CASE_CHECK=1
# (on the mains, as DESK_IDLE_TEST_MAINS says, with sleep_plugged = never: the sleep block is
# only said, never taken -- a test desk holds nothing of logind's)
DESK_IDLE_TEST_MAINS=1 DESK_TEST_NO_POWER=1 desk --headless --size 1600x1000 > /out/desk.log 2>&1 &
desk_pid=$!
i=0
while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 600 ]; do
	sleep 0.5; i=$((i + 1))
done
ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
[ -S "$ctl" ] && pass "control socket at $ctl" || { fail "no control socket"; cat /out/desk.log; exit 1; }
[ "$(stat -c %a "$ctl")" = 600 ] && pass "socket is 0600" || fail "socket mode $(stat -c %a "$ctl")"
d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}

q() { desk-ctl query; }
count() { q | grep -o "$1" | wc -l; }
settle() { sleep "${1:-2}"; }
shot() { grim "/out/$1.png" && echo "     picture: $1.png"; }
wait_windows() {
	i=0
	while [ "$(count '"app_id"')" -lt "$1" ] && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
}

# the room is laid before the desk is up; wait for it to light
sleep 8
grep -q 'bind = SUPER+nosuchkey' /out/desk.log 2>/dev/null; grep -q 'no key called "nosuchkey"' /out/desk.log \
	&& pass "a bad bind is reported in the log" || fail "bad bind not reported"
grep -q "power: would hold logind's sleep block on the mains (DESK_TEST_NO_POWER)" /out/desk.log \
	&& ! grep -q 'sleep blocked (sleep_plugged' /out/desk.log \
	&& pass "sleep_plugged = never on the mains: a test desk only says it would block sleep" \
	|| fail "sleep_plugged: $(grep 'power:' /out/desk.log | head -3)"
q | grep -q '"binds":[1-9]' && pass "binds loaded: $(q | grep -o '"binds":[0-9]*')" || fail "no binds"
q | grep -q '"enso":1,' && pass "an empty stack 1 shows the enso" || fail "enso at start: $(q | grep -o '"enso":[0-9]*')"

for t in one two three; do foot -T "$t" >/dev/null 2>&1 & done
wait_windows 3; settle 3
[ "$(count '"tiled":true')" -eq 3 ] && pass "3 windows tiled (master)" || fail "tiled: $(count '"tiled":true')"
q | grep -q '"enso":0,' && pass "the enso goes when windows open" || fail "enso with windows: $(q | grep -o '"enso":[0-9]*')"
q > /out/q-master.json; shot 01-master

desk-ctl do layout dwindle >/dev/null; settle
q | grep -q '"layout":"dwindle"' && pass "layout dwindle" || fail "layout not dwindle"; shot 02-dwindle
desk-ctl do layout columns >/dev/null; settle; shot 03-columns
desk-ctl do layout master >/dev/null
desk-ctl do ratio 0.65 >/dev/null; settle
q | grep -q '"ratio":0.650' && pass "ratio set" || fail "ratio"; shot 04-ratio

# focus by direction: the master is the first; right goes into the stack
desk-ctl do cycle next >/dev/null; settle 1
desk-ctl do focus left >/dev/null; settle 1
f1=$(q | grep -o '"title":"[a-z]*"[^}]*"focused":true' | grep -o '"title":"[a-z]*"')
desk-ctl do focus right >/dev/null; settle 1
f2=$(q | grep -o '"title":"[a-z]*"[^}]*"focused":true' | grep -o '"title":"[a-z]*"')
[ -n "$f1" ] && [ -n "$f2" ] && [ "$f1" != "$f2" ] && pass "focus left/right: $f1 -> $f2" || fail "focus: [$f1] [$f2]"
desk-ctl do focus left >/dev/null 2>&1; desk-ctl do focus left >/dev/null 2>&1
desk-ctl do focus left > /dev/null 2>&1; rc=$?
[ $rc -ne 0 ] && pass "nothing left of the master (exit $rc)" || fail "focus left of master succeeded"

# Hyprland's keys: resize moves the split; the master grows with it
desk-ctl do resize 60 0 >/dev/null; settle 1
r=$(q | grep -o '"ratio":[0-9.]*' | cut -d: -f2)
awk "BEGIN{exit !($r > 0.65)}" && pass "resize widened the master (ratio $r)" || fail "resize: ratio $r"
desk-ctl do ratio 0.65 >/dev/null
# split: the tiling turned a quarter, the master across the top
desk-ctl do split >/dev/null; settle
q | grep -q '"flip":true' && q | grep -q '"tiled":true[^}]*' \
	&& q | grep -o '"w":[0-9]*,"h":[0-9]*,"tiled":true' | awk -F'[:,]' '$2>1400 && $4<800{f=1} END{exit !f}' \
	&& pass "split: the master lies across the top" || fail "split: $(q | grep -o '"w":[0-9]*,"h":[0-9]*,"tiled":true' | tr '\n' ' ')"
shot 04b-split
desk-ctl do split >/dev/null; settle
q | grep -q '"flip":false' && pass "split back" || fail "split back"
desk-ctl do launcher >/dev/null 2>&1 && pass "launcher action runs (the bookcase, without fuzzel)" || fail "launcher"
settle 2; desk-ctl do shelf >/dev/null 2>&1; settle 2   # and put away again

# swap: the master moved into the stack
master_before=$(q | grep -o '"title":"[a-z]*"[^}]*"x":[0-9]*' | sort -t: -k4 -n | head -1)
desk-ctl do move right >/dev/null; settle
q > /out/q-swapped.json; shot 05-swapped
desk-ctl do promote >/dev/null 2>&1; settle 1

# float one out, and back
desk-ctl do float >/dev/null; settle
[ "$(count '"tiled":true')" -eq 2 ] && [ "$(count '"floating":true')" -eq 1 ] && pass "float: 2 tiled, 1 floating" \
	|| fail "float: tiled $(count '"tiled":true') floating $(count '"floating":true')"
shot 06-floating
desk-ctl do float >/dev/null; settle
[ "$(count '"tiled":true')" -eq 3 ] && pass "back into the tiling" || fail "unfloat"

# the stacks
desk-ctl do workspace 2 >/dev/null; settle
q | grep -q '"workspace":2,' && pass "on stack 2" || fail "not on stack 2"
[ "$(count '"hidden":true')" -eq 3 ] && pass "stack 1's windows hidden" || fail "hidden: $(count '"hidden":true')"
q | grep -q '"enso":2,' && pass "empty stack 2 shows its enso" || fail "enso on 2: $(q | grep -o '"enso":[0-9]*')"
shot 07-ws2-empty
foot -T four >/dev/null 2>&1 &
wait_windows 4; settle 3
q | grep -q '"title":"four"[^}]*"workspace":2' && pass "new window on stack 2" || fail "four not on 2"
q | grep -q '"title":"four"[^}]*"x":[0-9]*,"y":[0-9]*,"w":1[0-9][0-9][0-9]' && pass "alone, tiled full width" || fail "four not full width"
shot 08-ws2-one
desk-ctl do movetoworkspacesilent 1 >/dev/null; settle
[ "$(count '"hidden":true')" -eq 4 ] && pass "sent to stack 1 silently: all hidden here" || fail "silent move: hidden $(count '"hidden":true')"
desk-ctl do workspace previous >/dev/null; settle 3
q | grep -q '"workspace":1,' && pass "back to stack 1" || fail "previous"
[ "$(count '"hidden":true')" -eq 0 ] && [ "$(count '"tiled":true')" -eq 4 ] && pass "4 windows tiled on stack 1" \
	|| fail "stack 1: hidden $(count '"hidden":true') tiled $(count '"tiled":true')"
q > /out/q-ws1.json; shot 09-ws1-four

# tiling off: back where they were
desk-ctl do tiling off >/dev/null; settle
[ "$(count '"tiled":true')" -eq 0 ] && pass "tiling off releases all" || fail "tiling off"
shot 10-tiling-off
desk-ctl do tiling on >/dev/null; settle
[ "$(count '"tiled":true')" -eq 4 ] && pass "tiling on again" || fail "tiling on"

# a program asking for its own window maximised is tiled instead (kitty does)
foot --maximized -T big >/dev/null 2>&1 &
wait_windows 5; settle 3
q | grep -q '"title":"big"[^}]*"tiled":true[^}]*"maximized":false' && pass "a maximised request is tiled" \
	|| fail "maximised request: $(q | grep -o '"title":"big"[^}]*')"
desk-ctl do maximize >/dev/null; settle
q | grep -q '"title":"big"[^}]*"maximized":true' && pass "the maximise key still opens it out" || fail "maximize key"
desk-ctl do close >/dev/null; settle 3

# errors say so
desk-ctl do teleport >/dev/null 2>&1; [ $? -ne 0 ] && pass "unknown action refused" || fail "unknown action accepted"
desk-ctl do workspace 11 >/dev/null 2>&1; [ $? -ne 0 ] && pass "workspace 11 refused" || fail "ws 11 accepted"

# close through the socket, and the rest close up
desk-ctl do close >/dev/null; settle 3
[ "$(count '"tiled":true')" -eq 3 ] && pass "closed one: 3 left tiled" || fail "after close: $(count '"tiled":true')"
shot 11-after-close

# focus follows the pointer: over a window without the keys, it gets them
line=$(q | grep -o '{"title":"[a-z]*"[^}]*"focused":false[^}]*}' | head -1)
t=$(echo "$line" | sed 's/.*"title":"\([a-z]*\)".*/\1/')
px=$(echo "$line" | sed 's/.*"x":\([0-9-]*\).*/\1/'); py=$(echo "$line" | sed 's/.*"y":\([0-9-]*\).*/\1/')
pw=$(echo "$line" | sed 's/.*"w":\([0-9]*\).*/\1/'); ph=$(echo "$line" | sed 's/.*"h":\([0-9]*\).*/\1/')
desk-ctl do pointer $((px + pw / 2)) $((py + ph / 2)) >/dev/null; settle
q | grep -q "\"title\":\"$t\"[^}]*\"focused\":true" && pass "the keys follow the pointer (to $t)" \
	|| fail "focus did not follow the pointer to $t"

# ==== Red Ronin: the study's tools (docs/redronin/TOOLS.md) ==============
st() { desk-ctl tool state; }
gone() { i=0; while ! st | grep -q '"open":"none"' && [ $i -lt 20 ]; do sleep 0.2; i=$((i + 1)); done; }
desk-ctl do power >/dev/null; settle 1
st | grep -q '"open":"power"' && pass "the power tray opens (do power)" || fail "power tray: $(st)"
for k in Right Right Right Return; do desk-ctl tool key $k >/dev/null; done; settle 1
st | grep -q '"armed":"reboot","stamped":""' && pass "restart waits for a second press" \
	|| fail "restart not armed: $(st)"
shot 20-power-armed
desk-ctl tool key Escape >/dev/null; gone
st | grep -q '"open":"none"' && pass "Escape puts the tray away, nothing done" || fail "after Escape: $(st)"
desk-ctl tool keys >/dev/null; settle 1
rows=$(st | sed -n 's/.*"rows":\([0-9]*\).*/\1/p')
st | grep -q '"open":"keys"' && [ "${rows:-0}" -ge 20 ] && st | grep -q '"groups":\["Windows","Tiling","Workspaces"' \
	&& pass "the key scroll lists $rows binds, grouped" || fail "key scroll: $(st)"
desk-ctl tool type workspace >/dev/null; settle 1
m=$(st | sed -n 's/.*"matching":\([0-9]*\).*/\1/p')
[ "${m:-0}" -gt 0 ] && [ "$m" -lt "$rows" ] && pass "typing finds the binds asked for ($m of $rows)" \
	|| fail "search matched ${m:-?} of $rows"
shot 21-keys
desk-ctl tool key Escape >/dev/null; desk-ctl tool key Escape >/dev/null; gone
st | grep -q '"open":"none"' && pass "Escape clears the search, then rolls the scroll up" || fail "keys left: $(st)"
desk-ctl tool switcher >/dev/null; settle 1
n=$(st | sed -n 's/.*"switcher":\([0-9]*\).*/\1/p')
[ "${n:-0}" -ge 2 ] && pass "the switcher spreads $n windows" || fail "switcher: $(st)"
shot 22-switcher
desk-ctl tool close >/dev/null; settle 1
desk-ctl tool osd volume +1 >/dev/null
st | grep -q '"osd":true' && pass "a volume key brings the quiet slip" || fail "no slip: $(st)"
shot 23-osd
sleep 2.5
st | grep -q '"osd":false' && pass "the slip goes by itself" || fail "slip stayed: $(st)"
desk-ctl do snip >/dev/null; settle 1
st | grep -q '"open":"snip","closing":false,"style":"redronin","mode":"picture"' && pass "the snip opens (rr/capture)" \
	|| fail "snip: $(st)"
# Enter takes what is edged (the screen, over no window); what desk-screenshot
# did comes back (tool taken): saved, copied or kept -- or a slip saying why not
desk-ctl tool key Return >/dev/null
i=0; while ! st | grep -q '"taken":"[a-z]\|"notice":"[A-Z]' && [ $i -lt 30 ]; do sleep 0.2; i=$((i + 1)); done
if command -v grim >/dev/null 2>&1; then want='"taken":"\(copied\|kept\)'; else want='"notice":"Nothing was taken: grim is not installed"'; fi
st | grep -q "$want" && pass "the snip reports what was taken ($(st | grep -o '"taken":"[a-z]*\|"notice":"[^"]*"'))" \
	|| fail "snip result: $(st)"
desk-ctl tool taken "$(printf 'failed\tgrim')" >/dev/null
st | grep -q '"notice":"Nothing was taken: the screen could not be read"' && pass "a failed picture is said to have failed" \
	|| fail "failed snip: $(st)"
# the power tray armed by its letter
desk-ctl tool power >/dev/null; settle 1; desk-ctl tool key r >/dev/null; settle 1
st | grep -q '"armed":"reboot"' && pass "R arms restart" || fail "R: $(st)"
desk-ctl tool key Escape >/dev/null; gone
if desk-ctl tool record >/dev/null 2>&1 && settle 1 && st | grep -q '"recording":true'; then
	st | grep -q '"rec_seal":true' && pass "the seal is lit while recording" || fail "recording without the seal: $(st)"
	shot 24-recording
	# the seal is for the screen, not the film: where it sat, in the film's pixels
	at=$(st | sed -n 's/.*"rec_seal_at":\[\([0-9,]*\)\],"rec_box":\[\([0-9,-]*\)\].*/\1,\2/p')
	settle 1
	desk-ctl tool record stop >/dev/null; settle 2
	st | grep -q '"rec_seal":false' && pass "the seal goes when it stops" || fail "seal stayed: $(st)"
	film=$(ls -t "$(xdg-user-dir VIDEOS 2>/dev/null || echo "$HOME/Videos")/Screen Recordings"/*.mp4 "$HOME/Videos/Screen Recordings"/*.mp4 2>/dev/null | head -n 1)
	if [ -n "$film" ] && [ -n "$at" ]; then
		set -- $(echo "$at" | tr , ' ')
		out=$(sh /work/tests/redronin/film-clean.sh "$film" $(($1 - $5)) $(($2 - $6)) "$3" "$4") \
			&& pass "the seal is not in the film ($out)" || fail "the seal was recorded: $out"
	else
		fail "no film to look at (film='$film' seal='$at')"
	fi
else
	echo "NOTE: the screen cannot be recorded here (no ffmpeg/desk-record): the seal is not checked"
fi
# ==== (the study's tools end here) =====================================

# ---- rr/capture: Windows 11's keys -- a picture, a recording ----
# Each key pressed as the binds take it (desk-ctl tool press), every
# command given this desk's WAYLAND_DISPLAY and XDG_RUNTIME_DIR outright
# (never a session's own; a wl-copy there would take the user's clipboard).
cap_wd=$WAYLAND_DISPLAY cap_rd=$XDG_RUNTIME_DIR
cap_ok=1
if [ ! -f /.dockerenv ]; then
	# (a private XDG_RUNTIME_DIR: wayland-0 there is this desk's, not a session's)
	case "$cap_rd" in /run/user/* | "") cap_ok=0 ;; esac
	[ -n "$cap_wd" ] && [ -S "$cap_rd/$cap_wd" ] || cap_ok=0
fi
W() { env WAYLAND_DISPLAY="$cap_wd" XDG_RUNTIME_DIR="$cap_rd" "$@"; }
cst() { W desk-ctl tool state; }
cpics="${XDG_PICTURES_DIR:-$HOME/Pictures}/Screenshots"
cvids="${XDG_VIDEOS_DIR:-$HOME/Videos}/Screen Recordings"
# the newest file there, and how many
cnewest() { ls -t "$1"/*."$2" 2>/dev/null | head -n 1; }
ccount() { ls "$1"/*."$2" 2>/dev/null | wc -l; }
# a picture or a film's width x height
cdims() { ffprobe -v error -select_streams v:0 -show_entries stream=width,height -of csv=s=x:p=0 "$1" 2>/dev/null; }
# a new file there (more than $3), its name as Windows 11 has it
cwait() {
	i=0
	while [ "$(ccount "$1" "$2")" -le "$3" ] && [ $i -lt "${4:-40}" ]; do sleep 0.25; i=$((i + 1)); done
	[ "$(ccount "$1" "$2")" -gt "$3" ]
}
cname_ok() {
	case "${1##*/}" in
	"Screenshot "[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]" "[0-9][0-9][0-9][0-9][0-9][0-9]*.png) return 0 ;;
	"Screen Recording "[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]" "[0-9][0-9][0-9][0-9][0-9][0-9]*.mp4) return 0 ;;
	esac
	return 1
}
cshut() { i=0; while ! cst | grep -q '"open":"none"' && [ $i -lt 20 ]; do sleep 0.1; i=$((i + 1)); done; }
if [ "$cap_ok" = 0 ]; then
	fail "capture: this desk's WAYLAND_DISPLAY/XDG_RUNTIME_DIR are a session's ($cap_wd, $cap_rd): not run"
else
	# the keys, Windows 11's, are the defaults; Super+Shift+R is not reload any more
	binds=$(W desk-ctl binds)
	for want in 'Print +snip$' 'SUPER\+Print +snip screen$' 'ALT\+Print +snip window$' \
		'SUPER\+SHIFT\+S +snip$' 'SUPER\+SHIFT\+R +record$' 'SUPER\+ALT\+R +record screen$' \
		'SUPER\+CTRL\+SHIFT\+R +reload$'; do
		printf '%s\n' "$binds" | grep -Eq "^$want" && pass "capture bind: $want" \
			|| fail "capture bind missing: $want"
	done
	printf '%s\n' "$binds" | grep -Eq '^SUPER\+SHIFT\+R +reload' && fail "Super+Shift+R still reloads" \
		|| pass "Super+Shift+R no longer reloads"
	# a window to take
	# (exec'd, so $! is the window's own program, and the kill at the end closes it)
	if [ -n "${CAP_CLIENT:-}" ]; then
		( exec env WAYLAND_DISPLAY="$cap_wd" XDG_RUNTIME_DIR="$cap_rd" $CAP_CLIENT capwin ssd >/dev/null 2>&1 ) &
	else
		( exec env WAYLAND_DISPLAY="$cap_wd" XDG_RUNTIME_DIR="$cap_rd" foot -T capwin >/dev/null 2>&1 ) &
	fi
	cap_win=$!
	i=0; while ! W desk-ctl query | grep -q '"capwin"' && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
	sleep 2
	n0=$(ccount "$cpics" png)

	# Print: the dim and its words; Escape: nothing taken
	W desk-ctl tool press Print >/dev/null; sleep 0.6
	cst | grep -q '"open":"snip","closing":false,"style":"redronin","mode":"picture"' \
		&& pass "Print opens the snip" || fail "Print: $(cst)"
	W desk-ctl tool key Escape >/dev/null; cshut; sleep 1
	[ "$(ccount "$cpics" png)" -eq "$n0" ] && cst | grep -q '"open":"none"' \
		&& pass "Escape cancels the snip, nothing saved" || fail "Escape: $(cst) $(ccount "$cpics" png)"

	# Super+Shift+S, a drag from 100,120 to 500,420: 400 x 300 saved and copied
	W desk-ctl tool press SUPER+SHIFT+S >/dev/null; sleep 0.5
	W desk-ctl do pointer 100 120 >/dev/null; W desk-ctl do button left down >/dev/null
	for p in "200 200" "350 300" "500 420"; do W desk-ctl do pointer $p >/dev/null; sleep 0.1; done
	cst | grep -q '"target":"region","area":\[100,120,400,300\]' && pass "a drag draws the area" \
		|| fail "drag: $(cst)"
	shot 30-capture-drag
	W desk-ctl do button left up >/dev/null
	if cwait "$cpics" png "$n0"; then
		f=$(cnewest "$cpics" png)
		cname_ok "$f" && pass "Super+Shift+S saved \"${f##*/}\" in Screenshots" || fail "name: $f"
		[ "$(cdims "$f")" = 400x300 ] && pass "the area is 400x300" || fail "area: $(cdims "$f")"
		i=0; while ! cst | grep -q '"taken":"[a-z]' && [ $i -lt 20 ]; do sleep 0.2; i=$((i + 1)); done
		if command -v wl-copy >/dev/null 2>&1; then
			cst | grep -q '"taken":"copied' && pass "and copied (desk-screenshot says so)" \
				|| fail "not copied: $(cst | grep -o '"taken":"[^"]*"')"
		else
			cst | grep -q '"taken":"kept' && pass "no wl-copy here: kept, and said so" \
				|| fail "taken: $(cst | grep -o '"taken":"[^"]*"')"
		fi
		if command -v wl-paste >/dev/null 2>&1; then
			W wl-paste --list-types 2>/dev/null | grep -qx image/png \
				&& pass "the clipboard holds an image/png" || fail "clipboard: $(W wl-paste --list-types 2>&1)"
		else
			echo "NOTE: no wl-paste here: the clipboard's type is not checked"
		fi
	else
		fail "Super+Shift+S saved nothing ($(cst))"
	fi
	cst | grep -q '"flash":false' && pass "a picked area does not flash" || fail "flash after a snip"

	# Print, a click on the window: the window, as edged
	n1=$(ccount "$cpics" png)
	W desk-ctl tool press Print >/dev/null; sleep 0.5
	wbox=""
	for p in "800 500" "820 520"; do W desk-ctl do pointer $p >/dev/null; sleep 0.2; done
	wbox=$(cst | sed -n 's/.*"target":"window","area":\[[0-9-]*,[0-9-]*,\([0-9]*\),\([0-9]*\)\].*/\1x\2/p')
	shot 31-capture-window-hover
	[ -n "$wbox" ] && pass "the window under the pointer is edged ($wbox)" || fail "no window edged: $(cst)"
	W desk-ctl do click >/dev/null
	if cwait "$cpics" png "$n1"; then
		f=$(cnewest "$cpics" png)
		[ "$(cdims "$f")" = "$wbox" ] && pass "a click takes the window ($wbox)" \
			|| fail "window click: $(cdims "$f") not $wbox"
	else
		fail "a click on a window saved nothing"
	fi

	# Super+Print: the whole screen at once, flashed
	n2=$(ccount "$cpics" png)
	fl0=$(cst | sed -n 's/.*"flashes":\([0-9]*\).*/\1/p')
	W desk-ctl tool press SUPER+Print >/dev/null
	if cwait "$cpics" png "$n2"; then
		f=$(cnewest "$cpics" png)
		# the screen's own pixels: its mode as it stands (upright), not scaled
		cnat=$(W desk-ctl query | sed -n 's/.*"screen_px":\[{[^}]*"uw":\([0-9]*\),"uh":\([0-9]*\).*/\1x\2/p')
		[ -n "$cnat" ] && [ "$(cdims "$f")" = "$cnat" ] \
			&& pass "Super+Print: the whole screen at its native size ($(cdims "$f") = the mode's $cnat)" \
			|| fail "Super+Print: $(cdims "$f"), the screen's mode is $cnat"
		c=$(ffprobe -v error -select_streams v:0 -show_entries stream=codec_name -of csv=p=0 "$f")
		[ "$c" = png ] && pass "a lossless PNG" || fail "not a PNG: $c"
		i=0; while [ "$(cst | sed -n 's/.*"flashes":\([0-9]*\).*/\1/p')" = "$fl0" ] && [ $i -lt 20 ]; do
			sleep 0.1; i=$((i + 1))
		done
		[ "$(cst | sed -n 's/.*"flashes":\([0-9]*\).*/\1/p')" -gt "${fl0:-0}" ] \
			&& pass "and the screen flashes, once it is taken" || fail "no flash: $(cst)"
		sleep 0.6
		cst | grep -q '"flash":false' && pass "the flash goes by itself" || fail "flash stayed"
	else
		fail "Super+Print saved nothing"
	fi

	# Alt+Print: the window with the keys
	n3=$(ccount "$cpics" png)
	W desk-ctl tool press ALT+Print >/dev/null
	if cwait "$cpics" png "$n3"; then
		f=$(cnewest "$cpics" png)
		[ "$(cdims "$f")" = "$wbox" ] && pass "Alt+Print: the window ($wbox)" || fail "Alt+Print: $(cdims "$f")"
	else
		fail "Alt+Print saved nothing"
	fi

	# Super+Shift+R: an area recorded at once; the same key stops it
	v0=$(ccount "$cvids" mp4)
	W desk-ctl tool press SUPER+SHIFT+R >/dev/null; sleep 0.5
	cst | grep -q '"mode":"record"' && pass "Super+Shift+R opens the snip, to record" || fail "rec snip: $(cst)"
	shot 32-capture-record-pick
	W desk-ctl tool key Escape >/dev/null; cshut
	cst | grep -q '"recording":false' && pass "Escape: nothing recorded" || fail "Esc recorded: $(cst)"
	W desk-ctl tool press SUPER+SHIFT+R >/dev/null; sleep 0.5
	W desk-ctl do pointer 200 200 >/dev/null; W desk-ctl do button left down >/dev/null
	W desk-ctl do pointer 500 400 >/dev/null; sleep 0.1; W desk-ctl do pointer 840 680 >/dev/null
	W desk-ctl do button left up >/dev/null; sleep 1
	if cst | grep -q '"recording":true'; then
		pass "the drag let go, recording at once"
		cst | grep -q '"rec_box":\[200,200,640,480\]' && pass "the area 640x480 is recorded" \
			|| fail "rec box: $(cst)"
		cst | grep -q '"rec_seal":true' && pass "the seal is lit" || fail "no seal: $(cst)"
		shot 33-capture-recording
		sleep 2
		W desk-ctl tool press SUPER+SHIFT+R >/dev/null; sleep 1
		cst | grep -q '"recording":false' && pass "Super+Shift+R again stops it" || fail "not stopped: $(cst)"
		if cwait "$cvids" mp4 "$v0" 80; then
			f=$(cnewest "$cvids" mp4)
			cname_ok "$f" && pass "saved \"${f##*/}\" in Screen Recordings" || fail "film name: $f"
			d=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$f" 2>/dev/null)
			[ "$(cdims "$f")" = 640x480 ] && awk "BEGIN{exit !(${d:-0} > 1.0)}" \
				&& pass "a playable film, 640x480, ${d}s" || fail "film: $(cdims "$f") ${d}s"
			ffprobe -v error -select_streams a -show_entries stream=codec_type -of csv=p=0 "$f" | grep -q audio \
				&& fail "the film has sound, without capture_audio" || pass "no sound without capture_audio"
		else
			fail "no film after Super+Shift+R"
		fi
	else
		fail "Super+Shift+R's drag did not record: $(cst)"
	fi

	# Super+Alt+R: the screen at once, no snip; a click on the seal stops it
	v1=$(ccount "$cvids" mp4)
	W desk-ctl tool press SUPER+ALT+R >/dev/null; sleep 1
	if cst | grep -q '"open":"none".*"recording":true'; then
		pass "Super+Alt+R records the screen at once"
		at=$(cst | sed -n 's/.*"rec_seal_at":\[\([0-9]*\),\([0-9]*\),\([0-9]*\),\([0-9]*\)\].*/\1 \2 \3 \4/p')
		sleep 2
		set -- $at
		if [ $# -eq 4 ]; then
			W desk-ctl do pointer $(($1 + $3 / 2)) $(($2 + $4 / 2)) >/dev/null; sleep 0.2
			W desk-ctl do click >/dev/null; sleep 1
		fi
		cst | grep -q '"recording":false' && pass "a click on the seal stops it" || fail "seal click: $(cst)"
		if cwait "$cvids" mp4 "$v1" 80; then
			f=$(cnewest "$cvids" mp4)
			# the screen's own pixels too (an odd side cropped by one, never scaled)
			ce=$(echo "$cnat" | awk -Fx '{ printf "%dx%d", $1 - $1 % 2, $2 - $2 % 2 }')
			[ "$(cdims "$f")" = "$ce" ] && pass "the whole screen filmed at its native size ($(cdims "$f"))" \
				|| fail "screen film: $(cdims "$f"), the screen's mode is $cnat"
			r=$(ffprobe -v error -select_streams v:0 -show_entries stream=avg_frame_rate -of csv=p=0 "$f")
			pass "the film's average frame rate: $r (as the screen changes, at most 60)"
			if [ $# -eq 4 ] && [ -f /work/tests/redronin/film-clean.sh ]; then
				out_=$(sh /work/tests/redronin/film-clean.sh "$f" "$1" "$2" "$3" "$4") \
					&& pass "the seal is not in the film ($out_)" || fail "the seal was filmed: $out_"
			elif [ $# -eq 4 ] && [ -n "${CAP_FILM_CLEAN:-}" ]; then
				out_=$(sh "$CAP_FILM_CLEAN" "$f" "$1" "$2" "$3" "$4") \
					&& pass "the seal is not in the film ($out_)" || fail "the seal was filmed: $out_"
			fi
		else
			fail "no film after Super+Alt+R"
		fi
	else
		fail "Super+Alt+R: $(cst)"
	fi
	kill "$cap_win" 2>/dev/null
	i=0; while W desk-ctl query | grep -q '"capwin"' && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
	sleep 1
fi
# ---- end rr/capture ----


# ---- rr/shelf-perf: the bookcase driven from desk-ctl, the apps book browsed ----
desk-ctl do click middle >/dev/null 2>&1; [ $? -ne 0 ] && pass "click is left or right only" \
	|| fail "click middle accepted"
desk-ctl do scroll sideways >/dev/null 2>&1; [ $? -ne 0 ] && pass "scroll wants how far" \
	|| fail "scroll sideways accepted"
desk-ctl do shelf >/dev/null; settle 3
shot 20-shelf
# the book of every program stands at the end of the row
desk-ctl do pointer 1283 278 >/dev/null; settle 1
desk-ctl do click >/dev/null && pass "a click from desk-ctl" || fail "click refused"
settle 3
shot 21-book-open
for i in 1 2 3; do desk-ctl do scroll 15 >/dev/null || fail "scroll refused"; sleep 0.3; done
for y in 360 420 480 540 600; do desk-ctl do pointer 520 $y >/dev/null; sleep 0.1; done
settle 2
shot 22-book-turned
desk-ctl do scroll -15 >/dev/null; settle 1
desk-ctl do shelf >/dev/null; settle 2
kill -0 "$desk_pid" 2>/dev/null && pass "the desk came through the bookcase" \
	|| fail "the desk died in the bookcase"
# ---- end rr/shelf-perf ----

# ---- rr/shelf-perf (2): what is printed ahead is what would have been drawn ----
# With the hand resting on the shelf, the case without what it is on, the
# pictures the book is taken down from and the still of it lying open are
# printed ahead; the book that lands must be the same pixels either way.
desk-ctl do shelf >/dev/null; settle 3
# the binder at 1283 278 again, taken down at once and then after a rest
desk-ctl do pointer 1283 278 >/dev/null; settle 6
desk-ctl do click >/dev/null; settle 3
shot 23-binder-again
desk-ctl do shelf >/dev/null; settle 2
desk-ctl do shelf >/dev/null; settle 3
# the book of every program (its spine at 1335 300 here): opened straight
# away, put back, and opened again after the hand has rested on the shelf
desk-ctl do pointer 1335 300 >/dev/null; sleep 0.05
desk-ctl do click >/dev/null; settle 4
shot 25-book-first
desk-ctl do shelf >/dev/null; settle 2
desk-ctl do shelf >/dev/null; settle 3
desk-ctl do pointer 1335 300 >/dev/null; settle 8
desk-ctl do click >/dev/null; settle 4
shot 23-book-open-again
cmp -s /out/25-book-first.png /out/23-book-open-again.png \
	&& pass "the book opened at once and after a rest (printed ahead) is the same pixels" \
	|| fail "the book opened again differs (25-book-first, 23-book-open-again)"
# turned and back, the stills drawn smaller as the leaf goes are not left up
for i in 1 2 3 4; do desk-ctl do scroll 15 >/dev/null; sleep 0.1; done
settle 2
for i in 1 2 3 4 5 6; do desk-ctl do scroll -15 >/dev/null; sleep 0.1; done
settle 3
shot 24-book-back
cmp -s /out/23-book-open-again.png /out/24-book-back.png \
	&& pass "turned and back, the book is whole again" \
	|| fail "the book turned and back differs (23, 24)"
desk-ctl do shelf >/dev/null; settle 2
kill -0 "$desk_pid" 2>/dev/null && pass "the desk came through the bookcase again" \
	|| fail "the desk died in the bookcase the second time"
# ---- end rr/shelf-perf (2) ----

# ---- rr/shelf-perf (3): the case drawn again only where it changed ----
# Taking a binder or the book off the shelf, and putting it back, copies the
# case up and draws it again only where the thing stood (sh_case_derive);
# with DESK_CASE_CHECK=1 each time is checked against the case drawn whole.
n=$(grep -c 'case check: ' /out/desk.log)
# pixman steps along a row from where it starts, so a patch started part
# way along can round a channel a step differently than the whole did (it
# does in this image, not on the owner's machine): a step or two is let by,
# a pixel more off than that is not
worst=$(grep -o 'by up to [0-9]*' /out/desk.log | awk '{ if ($4 > m) m = $4 } END { print m + 0 }')
[ "$n" -ge 2 ] && pass "the case was drawn again in part $n times" \
	|| fail "the case was not drawn again in part (only $n times)"
[ "$worst" -le 2 ] && pass "and each time it is the case drawn whole, to within $worst/255" \
	|| fail "the case drawn in part differs from it drawn whole by up to $worst/255"
# the book of every program printed on the press's thread (book-press.c)
# opened at once and after a rest above: the same pixels, checked there
# ---- end rr/shelf-perf (3) ----

# ---- rr/glitch: a window comes up at its tile's size; the thumb index stays up as leaves turn ----
# A new window while the sheets are tiled is offered its tile in its first
# configure (tile_size_coming), so its first frame is the size of its sheet:
# the size it came up at is the size it is once the tiling has laid it.
desk-ctl do workspace 9 >/dev/null; settle 2
for t in glitch-a glitch-b glitch-c; do
	foot -T "$t" >/dev/null 2>&1 &
	i=0; while ! q | grep -q "\"title\":\"$t\"" && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
	settle 2
	came=$(grep -o "a window comes onto the desk: $t ([^)]*) at [0-9-]*,[0-9-]*, [0-9]*x[0-9]*" /out/desk.log \
		| tail -1 | grep -o '[0-9]*x[0-9]*$')
	laid=$(q | grep -o "\"title\":\"$t\"[^}]*" | grep -o '"w":[0-9]*,"h":[0-9]*' | tr -d '"wh:' | tr ',' 'x')
	[ -n "$came" ] && [ "$came" = "$laid" ] && pass "$t came up at its tile's size ($came)" \
		|| fail "$t came up at ${came:-?}, its tile is ${laid:-?}"
done
for t in glitch-a glitch-b glitch-c; do desk-ctl do close >/dev/null; settle 1; done
desk-ctl do workspace 1 >/dev/null; settle 2
# The leaf going over was laid on the thumb index, and the index went out
# under paper as each turn set off. Frames taken as the leaves turn: the
# strip of tabs (navy) is never paper (its mean red over 150).
desk-ctl do shelf >/dev/null; settle 3
desk-ctl do pointer 1335 300 >/dev/null; sleep 0.05
desk-ctl do click >/dev/null; settle 4
rm -rf /tmp/gl-frames; mkdir -p /tmp/gl-frames
( n=0; while [ ! -e /tmp/gl-frames/stop ] && [ $n -lt 400 ]; do
	grim -t ppm "/tmp/gl-frames/$(printf %04d $n).ppm" 2>/dev/null; n=$((n + 1)); done ) &
gl_cap=$!
for i in 1 2 3 4 5 6 7 8; do desk-ctl do scroll 15 >/dev/null; sleep 0.35; done
for i in 1 2 3 4 5 6 7 8; do desk-ctl do scroll -15 >/dev/null; sleep 0.35; done
settle 2; touch /tmp/gl-frames/stop; wait "$gl_cap" 2>/dev/null
gl_n=0; gl_bad=0; gl_worst=0
for f in /tmp/gl-frames/*.ppm; do
	r=$(ffmpeg -v error -i "$f" -vf crop=28:360:1372:240,scale=1:1:flags=area -f rawvideo -pix_fmt rgb24 - 2>/dev/null \
		| od -An -tu1 | awk '{print $1 + 0}')
	[ -n "$r" ] || continue
	gl_n=$((gl_n + 1)); [ "$r" -gt "$gl_worst" ] && gl_worst=$r
	[ "$r" -gt 150 ] && { gl_bad=$((gl_bad + 1)); cp "$f" /out/glitch-tabs-covered.ppm; }
done
[ "$gl_n" -ge 10 ] && [ "$gl_bad" -eq 0 ] && pass "the thumb index stays up through $gl_n frames of turning (red up to $gl_worst)" \
	|| fail "the thumb index went under paper in $gl_bad of $gl_n frames (red up to $gl_worst; glitch-tabs-covered.ppm)"
desk-ctl do shelf >/dev/null; settle 2
rm -rf /tmp/gl-frames
# ---- end rr/glitch ----

# ---- themes (rr/themes; docs/THEMES.md) -----------------------------------
# each of DEsk's own through desk-ctl, written into shell.conf and read back;
# a name in another spelling; shell.conf edited by hand; a name nobody has;
# a broken file; and the files written for fuzzel and the session
conf="$XDG_CONFIG_HOME/desk/shell.conf"
th_dir="$XDG_CONFIG_HOME/desk/theme"
for th in dojo-morning sakura yuki sumi desk-classic ronin-night; do
	if desk-ctl do theme "$th" >/dev/null 2>&1 && q | grep -q "\"theme\":\"$th\"" \
		&& grep -q "^theme = $th\$" "$conf"; then
		pass "theme $th: the desk is in it, and shell.conf says so"
	else
		fail "theme $th: $(q | grep -o '"theme":"[^"]*"'), $(grep '^theme' "$conf")"
	fi
	settle 1
done
grep -q "^DESK_THEME='ronin-night'$" "$th_dir/theme.env" && grep -q '^background=' "$th_dir/fuzzel.ini" \
	&& pass "theme files for fuzzel and the session written" || fail "theme files: $(ls "$th_dir" 2>&1)"
desk-ctl do theme "Dojo Morning" >/dev/null 2>&1 && q | grep -q '"theme":"dojo-morning"' \
	&& pass "theme by its name (Dojo Morning)" || fail "theme by name: $(q | grep -o '"theme":"[^"]*"')"
desk-ctl do theme nonesuch >/dev/null 2>&1; [ $? -ne 0 ] && q | grep -q '"theme":"dojo-morning"' \
	&& pass "desk-ctl refuses a theme nobody has" || fail "unknown theme accepted by desk-ctl"
sed -i 's/^theme = .*/theme = sumi/' "$conf"; settle 3
q | grep -q '"theme":"sumi"' && pass "shell.conf edited by hand: the desk follows" \
	|| fail "hand edit: $(q | grep -o '"theme":"[^"]*"')"
# a theme chosen writes its desk into shell.conf once; Shell Settings'
# MATERIAL row (desk_wood) goes on working under it after that
grep -q '^desk_wood = ebony$' "$conf" && pass "a theme chosen writes its wood into shell.conf" \
	|| fail "theme's wood not written: $(grep '^desk_wood' "$conf")"
woods=$(grep -c 'the desk is of another wood now' /out/desk.log)
sed -i 's/^desk_wood = .*/desk_wood = walnut/' "$conf"; settle 3
grep -q '^desk_wood = walnut$' "$conf" && q | grep -q '"theme":"sumi"' \
	&& [ "$(grep -c 'the desk is of another wood now' /out/desk.log)" -gt "$woods" ] \
	&& pass "MATERIAL under a theme: the wood changes, the theme stays" \
	|| fail "MATERIAL under a theme: $(grep '^desk_wood' "$conf"), $(q | grep -o '"theme":"[^"]*"')"
sed -i 's/^theme = .*/theme = nonesuch/' "$conf"; settle 3
q | grep -q '"theme":"ronin-night"' && grep -q 'theme "nonesuch".*Ronin Night' /out/desk.log \
	&& pass "a theme nobody has is Ronin Night, and the log says so" \
	|| fail "unknown theme: $(q | grep -o '"theme":"[^"]*"')"
bad="${XDG_DATA_HOME:-$HOME/.local/share}/desk/themes/broken"
mkdir -p "$bad"
printf '[Theme]\nName=Broken\n[Palette]\npaper = 9 9\nink = #zzzzzz\n=\n[[[\nnonsense\n[Light]\ndarkness = -4\nwindow_strength = lots\n\001\002\377\n' > "$bad/theme.ini"
head -c 3000 /dev/urandom >> "$bad/theme.ini"
sed -i 's/^theme = .*/theme = broken/' "$conf"; settle 3
q | grep -q '"theme":"broken"' && grep -q 'theme broken: ' /out/desk.log \
	&& pass "a broken theme file is read as far as it goes, and said so" \
	|| fail "broken theme: $(q | grep -o '"theme":"[^"]*"')"
desk-ctl do theme ronin-night >/dev/null 2>&1; settle 1
rm -rf "$bad"
shot 12-theme-ronin-night
# ---- end of themes ----------------------------------------------------------

# ---- rr/tanzaku: strips of washi pinned to the desk (docs/TANZAKU.md) -----------------
# On an empty stack, so that the desk itself is under the hand. At 2D (pixman) nothing
# moves: a strip is where it goes at once, and there is no draft.
tz_file="${XDG_DATA_HOME:-$HOME/.local/share}/desk/tanzaku"
note() { desk-ctl do note "$@"; }
desk-ctl do workspace 6 >/dev/null; settle 2
note list | grep -q '^ok 0' && pass "tanzaku: none at first" || fail "tanzaku at first: $(note list | tail -1)"
note new indigo | grep -q '^ok 0' && pass "tanzaku: one out of the box (desk-ctl do note)" || fail "tanzaku: new"
note type '雨の夜は筆を洗い、墨を磨る。' >/dev/null
note done >/dev/null
note list | grep -q '^0 indigo down .*"雨の夜は筆を洗い、墨を磨る。"' && pass "tanzaku: Japanese is written down the strip" \
	|| fail "tanzaku: indigo $(note list | head -1)"
note new persimmon >/dev/null; note type 'Thursday:\ncall the framer' >/dev/null
note key BackSpace >/dev/null; note type 'r' >/dev/null; note done >/dev/null
note list | grep -q '^1 persimmon across .*"Thursday:\\ncall the framer"' && pass "tanzaku: Latin across, two lines, a key taken back" \
	|| fail "tanzaku: persimmon $(note list | sed -n 2p)"
note new green down >/dev/null; note type '灯を細く\nrain, from the window' >/dev/null; note done >/dev/null
note list | grep -q '^2 green down ' && pass "tanzaku: down when asked" || fail "tanzaku: green $(note list | sed -n 3p)"
# a click on the box takes a strip out; typing goes onto it; a click elsewhere leaves it
set -- $(note holder)   # ok X Y W H, and where the top strip in it is: TX TY
desk-ctl do pointer "$6" "$7" >/dev/null; note click >/dev/null
note list | grep -q 'editing' && pass "tanzaku: a click on the box, and it is written on" || fail "tanzaku: click on box: $(note list | tail -2)"
note type 'from the box' >/dev/null
desk-ctl do pointer 300 300 >/dev/null; note click >/dev/null
note list | grep -q 'editing' && fail "tanzaku: still being written on after a click away" || pass "tanzaku: a click away leaves it"
n=$(note list | tail -1 | awk '{print $2}')
[ "$n" = 4 ] && pass "tanzaku: four on the desk" || fail "tanzaku: $n on the desk"
desk-ctl do pointer 900 500 >/dev/null; settle 1; shot 20-tanzaku
sleep 2   # (written to its file a moment after the last change)
[ "$(grep -c '^\[strip\]' "$tz_file" 2>/dev/null)" = 4 ] && pass "tanzaku: kept in $tz_file" || fail "tanzaku: file: $(cat "$tz_file" 2>&1 | head -3)"
note delete 0 >/dev/null; settle 2
[ "$(note list | tail -1 | awk '{print $2}')" = 3 ] && [ "$(grep -c '^\[strip\]' "$tz_file")" = 3 ] \
	&& pass "tanzaku: thrown away, and gone from the file" || fail "tanzaku: delete: $(note list | tail -1)"
note undo >/dev/null
note list | grep -q 'indigo down .*雨の夜' && pass "tanzaku: the last one thrown away brought back" || fail "tanzaku: undo"
note undo >/dev/null 2>&1 && fail "tanzaku: undo twice" || pass "tanzaku: nothing more to bring back"
note bogus >/dev/null 2>&1 && fail "tanzaku: a word it does not know accepted" || pass "tanzaku: a word it does not know refused"
# a blank strip in the hand when its writing ends (Escape) is let go of with it: pressed, Escape,
# then pulled and let go -- nothing left pointing at it (it was a use after free)
note new cream >/dev/null
set -- $(note list | grep ' editing')
desk-ctl do pointer $(($5 + 10)) $(($6 + 60)) >/dev/null
note press >/dev/null; note key Escape >/dev/null
desk-ctl do pointer $(($5 + 40)) $(($6 + 120)) >/dev/null; note release >/dev/null
note new cream >/dev/null
set -- $(note list | grep ' editing')
desk-ctl do pointer $(($5 + 10)) $(($6 + 60)) >/dev/null
note press >/dev/null; note key Escape >/dev/null; note release >/dev/null
note list | tail -1 | grep -q '^ok 4$' && ! note list | grep -q editing \
	&& pass "tanzaku: a blank strip let go of while held, its writing ended" || fail "tanzaku: held blank: $(note list | tail -2)"
# windows over the desk: no strip comes out under them, and the window keeps the keys
desk-ctl do workspace 1 >/dev/null; settle 2
r=$(note new rose 2>&1)
printf '%s\n' "$r" | grep -q 'windows are over the desk' && [ "$(count '"focused":true')" -ge 1 ] \
	&& pass "tanzaku: none taken out under the windows; the window keeps the keys" \
	|| fail "tanzaku: covered desk: $r, focused $(count '"focused":true')"
note list | grep -q editing && fail "tanzaku: written on under the windows" || true
# a click on the box with the windows over every place for a strip: none comes out, and the dye's end
# lifts in the box and drops back (if the box itself is in sight)
set -- $(note holder)
lifts=$9
desk-ctl do pointer "$6" "$7" >/dev/null
if note click | grep -q '^ok$'; then
	set -- $(note holder)
	[ "$9" -gt "$lifts" ] && ! note list | grep -q editing && pass "tanzaku: the box clicked with nowhere for a strip: its end lifts, none out" \
		|| fail "tanzaku: covered box click: lifts $lifts -> $9, $(note list | tail -1)"
else
	pass "tanzaku: (the box is under a window on this workspace)"
fi
desk-ctl do workspace 6 >/dev/null; settle 2
# thrown off an edge however it is held: by its middle (112x320; the hand cannot leave the screen, so
# never three fifths of it past), flung off the left, the right and the front; brought to the edge
# unhurried and let go of there, it is pinned there; pushed on past the edge, thrown
tz_top() { note list | sed -n '$!p' | tail -1; }
tz_hold_mid() {   # a new strip, written on, held by its middle (once it is out of the box)
	note new cream >/dev/null; note type "$1" >/dev/null; note done >/dev/null; sleep 0.5
	set -- $(tz_top)
	desk-ctl do pointer $(($5 + ${7%x*} / 2)) $(($6 + ${7#*x} / 2)) >/dev/null
	note hold "$1" >/dev/null
}
tz_n() { note list | tail -1 | awk '{print $2}'; }
for edge in "left 400 500 0 500" "right 1200 500 1599 500" "front 800 700 800 999"; do
	set -- $edge
	n0=$(tz_n)
	tz_hold_mid "flung $1"
	n1=$(tz_n)
	desk-ctl do pointer "$2" "$3" >/dev/null; desk-ctl do pointer "$4" "$5" >/dev/null
	note drop >/dev/null; sleep 0.5
	[ "$(tz_n)" = "$n0" ] && [ "$n1" = $((n0 + 1)) ] && pass "tanzaku: held by its middle, flung off the $1 edge: thrown" \
		|| fail "tanzaku: fling $1: $n0 -> $n1 -> $(tz_n); $(tz_top)"
done
n0=$(tz_n)
tz_hold_mid "placed"
desk-ctl do pointer 300 500 >/dev/null; sleep 0.4
desk-ctl do pointer 0 500 >/dev/null; sleep 0.4
note drop >/dev/null; sleep 0.5
set -- $(tz_top)
[ "$(tz_n)" = $((n0 + 1)) ] && [ "$5" = 0 ] && pass "tanzaku: brought to the left edge unhurried and let go of: pinned there ($5,$6)" \
	|| fail "tanzaku: slow placement at the edge: $(tz_top), $(tz_n) strips"
tz_hold_mid "placed low"
desk-ctl do pointer 700 800 >/dev/null; sleep 0.4
desk-ctl do pointer 700 999 >/dev/null; sleep 0.4
note drop >/dev/null; sleep 0.5
set -- $(tz_top)
[ "$(tz_n)" = $((n0 + 2)) ] && [ "$(($6 + ${7#*x}))" = 1000 ] \
	&& pass "tanzaku: brought to the front edge unhurried: pinned there ($5,$6)" || fail "tanzaku: slow placement at the front: $(tz_top)"
n0=$(tz_n)
tz_hold_mid "pushed"
desk-ctl do pointer 300 500 >/dev/null; sleep 0.4
desk-ctl do pointer 0 500 >/dev/null; sleep 0.4
a=$(note push -4 0); b=$(note push -30 0)
note drop >/dev/null
[ "$a" = "ok 0" ] && [ "$b" = "ok -1" ] && [ "$(tz_n)" = "$n0" ] \
	&& pass "tanzaku: pushed on past the edge where the hand stops: thrown" || fail "tanzaku: push: '$a' '$b', $(tz_n) (was $n0)"
# let go of over the box, put down beside it: the box is not hidden
set -- $(note holder); bx=$2 by=$3 bw=$4 bh=$5
tz_hold_mid "over the box"
desk-ctl do pointer $((bx + bw / 2)) $((by + bh / 2)) >/dev/null; sleep 0.4
note drop >/dev/null; sleep 0.5
set -- $(tz_top)
w=${7%x*} h=${7#*x}
{ [ $(($5 + w)) -le $((bx + 2)) ] || [ "$5" -ge $((bx + bw - 2)) ] || [ $(($6 + h)) -le $((by + 2)) ] || [ "$6" -ge $((by + bh - 2)) ]; } \
	&& pass "tanzaku: let go of over the box, put down clear of it ($5,$6; the box $bx,$by ${bw}x$bh)" \
	|| fail "tanzaku: over the box: $(tz_top); the box $bx,$by ${bw}x$bh"
note delete >/dev/null; note delete >/dev/null; note delete >/dev/null
settle 2
note list > /out/tanzaku-before.txt
# ---- (rr/tanzaku: more after the desk is started again, below) ----

# (integration: the blocks above leave the desk on another stack; the tiling's
# checks start from stack 1 and its windows, as they did after the base checks)
desk-ctl do workspace 1 >/dev/null; settle 2
# ---- rr/tiling: glides turned on their way, the mouse with Super, rules,
# each stack's layout, the centred master, gaps, pseudotiling, the
# scratchpad and groups ----
jw() { q | grep -o "{\"title\":\"$1\"[^}]*}"; }
fld() { echo "$1" | sed -n "s/.*\"$2\":\([-0-9a-z.]*\).*/\1/p"; }
front() { q | grep -o '"title":"[a-z]*"[^}]*"focused":true' | sed 's/"title":"\([a-z]*\)".*/\1/'; }
title_of() { echo "$1" | sed 's/{"title":"\([a-z]*\)".*/\1/'; }
minx() { q | grep -o '"x":[-0-9]*,"y":[-0-9]*,"w":[0-9]*,"h":[0-9]*,"tiled":true' | cut -d, -f1 | cut -d: -f2 | sort -n | head -1; }
x_before=$(minx)
cat >> "$XDG_CONFIG_HOME/desk/shell.conf" <<'EOF'
rule = title:^ruled$ , float, size 640x400, center
rule = title:^sent$ , workspace 4 silent
rule = app_id:([ , float
tiling_gap_inner = 4
tiling_gap_outer = 20
smart_gaps = yes
EOF
desk-ctl do reload >/dev/null; settle 3
q | grep -q '"rules":2,' && pass "rules read: 2 (the bad one refused)" || fail "rules: $(q | grep -o '"rules":[0-9]*')"
grep -q 'is not a regex' /out/desk.log && pass "a rule with a bad regex is reported" || fail "bad regex not reported"
q | grep -q '"gap":4.0' && q | grep -q '"gap_out":20.0' && pass "inner and outer gaps apart" \
	|| fail "gaps: $(q | grep -o '"gap[_a-z]*":[0-9.]*' | tr '\n' ' ')"
x_after=$(minx)
[ "$x_after" -gt "$x_before" ] && pass "the outer gap moved the sheets in ($x_before -> $x_after)" \
	|| fail "outer gap: $x_before -> $x_after"

# a glide given somewhere new on its way is turned there, and lands
g0=$(q | grep -o '"glide_turns":[0-9]*' | cut -d: -f2)
desk-ctl do layout dwindle >/dev/null; sleep 0.08; desk-ctl do layout columns >/dev/null; settle 2
g1=$(q | grep -o '"glide_turns":[0-9]*' | cut -d: -f2)
spread=$(q | grep -o '"w":[0-9]*,"h":[0-9]*,"tiled":true' | cut -d, -f1 | cut -d: -f2 | sort -n \
	| awk 'NR==1{lo=$1} {hi=$1} END{print hi-lo}')
[ "$g1" -gt "$g0" ] && [ "$spread" -le 24 ] && pass "glides turned on their way ($g0 -> $g1), landing as columns" \
	|| fail "glide turn: $g0 -> $g1, widths spread $spread"

# each stack its own layout; the centred master
desk-ctl do workspace 3 >/dev/null; settle 2
q | grep -q '"layout":"master"' && pass "stack 3 has its own layout (master) while 1 is columns" \
	|| fail "stack 3 layout: $(q | grep -o '"layout":"[a-z]*"')"
desk-ctl do layout monocle >/dev/null
desk-ctl do workspace 1 >/dev/null; settle 2
q | grep -q '"layout":"columns"' && pass "stack 1 kept columns" || fail "stack 1: $(q | grep -o '"layout":"[a-z]*"')"
desk-ctl do layout centered >/dev/null; settle 2
q | grep -o '"x":[-0-9]*,"y":[-0-9]*,"w":[0-9]*,"h":[0-9]*,"tiled":true' | awk -F'[:,]' '{print $2, $6}' \
	| sort -n | awk '{w[NR]=$2} END{exit !(NR==3 && w[2]>w[1] && w[2]>w[3])}' \
	&& pass "centered: the master in the middle, widest" \
	|| fail "centered: $(q | grep -o '"x":[-0-9]*,"y":[-0-9]*,"w":[0-9]*' | tr '\n' ' ')"
shot 12-centered
desk-ctl do layout master >/dev/null; settle 2

# rules: sent to stack 4 silently; floated, sized and centred
foot -T sent >/dev/null 2>&1 &
wait_windows 4; settle 3
jw sent | grep -q '"workspace":4,' && jw sent | grep -q '"hidden":true' && q | grep -q '^{"theme":"[^"]*","workspace":1,' \
	&& pass "rule: sent to stack 4, the desk staying on 1" || fail "rule workspace: $(jw sent)"
desk-ctl do workspace 4 >/dev/null; settle 3
s=$(jw sent)
[ "$(fld "$s" x)" -le 1 ] && [ "$(fld "$s" w)" -ge 1590 ] && pass "smart_gaps: a sheet alone has no gap round it" \
	|| fail "smart gaps: $s"
foot -T ruled >/dev/null 2>&1 &
wait_windows 5; settle 3
r=$(jw ruled); rx=$(fld "$r" x); rw=$(fld "$r" w); rh=$(fld "$r" h)
[ "$(fld "$r" floating)" = true ] && [ $((rw - 640)) -le 16 ] && [ $((640 - rw)) -le 24 ] \
	&& [ $((rh - 400)) -le 24 ] && [ $((400 - rh)) -le 30 ] && [ $((rx + rw / 2 - 800)) -le 24 ] \
	&& [ $((800 - rx - rw / 2)) -le 24 ] && pass "rule: floated, ${rw}x${rh}, centred at $((rx + rw / 2))" \
	|| fail "rule float/size/center: $r"
shot 13-rule
desk-ctl do close >/dev/null; settle 2

# pseudotiling: its own size in the middle of its tile, and back
desk-ctl do pointer 800 600 >/dev/null; settle 1
desk-ctl do pseudo >/dev/null; settle 2
s=$(jw sent); sw=$(fld "$s" w); sx=$(fld "$s" x)
[ "$(fld "$s" pseudo)" = true ] && [ "$sw" -lt 1500 ] && [ $((sx + sw / 2 - 800)) -le 4 ] \
	&& [ $((800 - sx - sw / 2)) -le 4 ] && pass "pseudo: ${sw} wide, in the middle of its tile" || fail "pseudo: $s"
desk-ctl do pseudo >/dev/null; settle 2
[ "$(fld "$(jw sent)" w)" -ge 1590 ] && pass "pseudo off: fills its tile again" || fail "pseudo off: $(jw sent)"

# the scratchpad: let down from the top edge, and drawn up again
desk-ctl do movetoworkspace special >/dev/null; settle 2
s=$(jw sent)
[ "$(fld "$s" workspace)" = 11 ] && [ "$(fld "$s" hidden)" = true ] && pass "into the scratchpad, out of sight" \
	|| fail "movetoworkspace special: $s"
desk-ctl do togglespecialworkspace >/dev/null; y0=$(fld "$(jw sent)" y); settle 2
s=$(jw sent); y1=$(fld "$s" y)
q | grep -q '"special":true' && [ "$(fld "$s" hidden)" = false ] && [ "$y0" -lt 0 ] && [ "$y1" -ge 0 ] \
	&& [ "$(fld "$s" w)" -lt 1600 ] && pass "scratchpad let down from above the top edge (y $y0 -> $y1)" \
	|| fail "scratchpad shown: y0 $y0, $s"
[ "$(front)" = sent ] && pass "the scratchpad has the keys" || fail "keys with $(front)"
shot 14-scratchpad
desk-ctl do togglespecial >/dev/null; settle 2
q | grep -q '"special":false' && [ "$(fld "$(jw sent)" hidden)" = true ] && pass "the same key draws it up" \
	|| fail "scratchpad hide: $(jw sent)"
desk-ctl do togglespecial >/dev/null; settle 2
desk-ctl do movetoworkspace 4 >/dev/null; settle 2
s=$(jw sent)
[ "$(fld "$s" workspace)" = 4 ] && [ "$(fld "$s" tiled)" = true ] && pass "out of the scratchpad onto stack 4, tiled" \
	|| fail "back from the scratchpad: $s"

# Super and the mouse: a tiled sheet lifted and let go over another swaps with it
desk-ctl do workspace 1 >/dev/null; settle 3
a=$(q | grep -o '{"title":"[a-z]*"[^}]*"tiled":true[^}]*}' | head -1); an=$(title_of "$a")
ax=$(( $(fld "$a" x) + $(fld "$a" w) / 2 )); ay=$(( $(fld "$a" y) + $(fld "$a" h) / 2 ))
desk-ctl do pointer $ax $ay >/dev/null; settle 1
desk-ctl do button super+left down >/dev/null
desk-ctl do pointer $((ax + 30)) $((ay + 30)) >/dev/null; settle 1
[ "$(fld "$(jw "$an")" tiled)" = false ] && pass "Super+drag lifts $an out of the tiling" || fail "not lifted: $(jw "$an")"
b=$(q | grep -o '{"title":"[a-z]*"[^}]*"tiled":true[^}]*}' | head -1); bn=$(title_of "$b"); bseq=$(fld "$b" seq)
desk-ctl do pointer $(( $(fld "$b" x) + $(fld "$b" w) / 2 )) $(( $(fld "$b" y) + $(fld "$b" h) / 2 )) >/dev/null
desk-ctl do button super+left up >/dev/null; settle 2
s=$(jw "$an")
[ "$(fld "$s" tiled)" = true ] && [ "$(fld "$s" seq)" = "$bseq" ] && [ "$(count '"floating":true')" -eq 0 ] \
	&& pass "let go over $bn: they change places" || fail "swap: $s (wanted seq $bseq)"
shot 15-swapped
# Super and the right button: a tiled sheet moves its split, a loose one is sized
r0=$(q | grep -o '"ratio":[0-9.]*' | cut -d: -f2)
mline=$(q | grep -o '"x":[0-9]*,"y":[0-9]*,"w":[0-9]*,"h":[0-9]*,"tiled":true' | sort -t: -k2 -n | head -1)
mx=$(echo "$mline" | sed 's/"x":\([0-9]*\).*/\1/'); mw=$(echo "$mline" | sed 's/.*"w":\([0-9]*\).*/\1/')
desk-ctl do pointer $((mx + mw / 2)) 500 >/dev/null
desk-ctl do button super+right down >/dev/null
desk-ctl do pointer $((mx + mw / 2 + 60)) 500 >/dev/null; desk-ctl do pointer $((mx + mw / 2 + 120)) 500 >/dev/null
desk-ctl do button super+right up >/dev/null; settle 2
r1=$(q | grep -o '"ratio":[0-9.]*' | cut -d: -f2)
awk "BEGIN{exit !($r1 > $r0 + 0.03)}" && pass "Super+right-drag moved the split ($r0 -> $r1)" || fail "split drag: $r0 -> $r1"
desk-ctl do float >/dev/null; settle 2
f=$(front); s=$(jw "$f"); fx=$(fld "$s" x); fy=$(fld "$s" y); fw=$(fld "$s" w); fh=$(fld "$s" h)
desk-ctl do pointer $((fx + fw * 3 / 4)) $((fy + fh * 3 / 4)) >/dev/null
desk-ctl do button super+right down >/dev/null
desk-ctl do pointer $((fx + fw * 3 / 4 + 90)) $((fy + fh * 3 / 4 + 60)) >/dev/null
desk-ctl do button super+right up >/dev/null; settle 2
nw=$(fld "$(jw "$f")" w)
[ "$nw" -ge $((fw + 50)) ] && pass "Super+right-drag sized a loose sheet ($fw -> $nw wide)" || fail "loose size: $fw -> $nw"
desk-ctl do float >/dev/null; settle 2

# groups: sheets sharing one tile, a tab each
f=$(front)
desk-ctl do togglegroup >/dev/null; settle 1
g=$(fld "$(jw "$f")" group)
[ "${g:-0}" -gt 0 ] && pass "togglegroup: $f is a group ($g)" || fail "togglegroup: $(jw "$f")"
foot -T joiner >/dev/null 2>&1 &
wait_windows 5; settle 3
j=$(jw joiner)
[ "$(fld "$j" group)" = "$g" ] && [ "$(fld "$j" seen)" = true ] && [ "$(fld "$(jw "$f")" seen)" = false ] \
	&& [ "$(count '"tiled":true')" -eq 3 ] && pass "a new sheet joins the group, sharing its tile" \
	|| fail "group join: $j / $(jw "$f") tiled $(count '"tiled":true')"
shot 16-group
desk-ctl do changegroupactive b >/dev/null; settle 1
[ "$(fld "$(jw "$f")" seen)" = true ] && [ "$(fld "$(jw joiner)" seen)" = false ] && [ "$(front)" = "$f" ] \
	&& pass "changegroupactive b: $f seen again, with the keys" || fail "changegroupactive: $(jw "$f")"
desk-ctl do togglegroup >/dev/null; settle 2
[ "$(count '"tiled":true')" -eq 4 ] && [ "$(count '"group":0,')" -eq "$(count '"app_id"')" ] \
	&& pass "togglegroup again: undone, each tiled on its own" || fail "ungroup: tiled $(count '"tiled":true')"

# groups, the hard ways round (the review of rr/tiling): a sheet under the
# pile, its stack away while tiling is turned off, is seen again with it
f=$(front)
desk-ctl do togglegroup >/dev/null; settle 1
foot -T hider >/dev/null 2>&1 &
wait_windows 6; settle 3
[ "$(fld "$(jw hider)" seen)" = true ] && [ "$(fld "$(jw "$f")" seen)" = false ] \
	|| fail "hider did not join $f's group: $(jw hider)"
desk-ctl do workspace 2 >/dev/null; settle 1
desk-ctl do tiling >/dev/null; settle 1
desk-ctl do workspace 1 >/dev/null; settle 2
u=$(jw "$f")
[ "$(fld "$u" group)" = 0 ] && [ "$(fld "$u" seen)" = true ] && [ "$(fld "$u" hidden)" = false ] \
	&& pass "a sheet that was under a pile is seen again after tiling off on another stack" \
	|| fail "lost sheet: $u"
desk-ctl do tiling >/dev/null; settle 3
[ "$(fld "$(jw "$f")" tiled)" = true ] && [ "$(count '"tiled":true')" -eq 5 ] \
	&& pass "... and is tiled again with the rest" || fail "not retiled: $(jw "$f") tiled $(count '"tiled":true')"
# a window a rule floats does not join the group it came up over, nor move it
f=$(front)
desk-ctl do togglegroup >/dev/null; settle 1
seq0=$(fld "$(jw "$f")" seq)
foot -T ruled >/dev/null 2>&1 &
wait_windows 7; settle 3
r=$(jw ruled); u=$(jw "$f")
[ "$(fld "$r" group)" = 0 ] && [ "$(fld "$r" floating)" = true ] && [ "$(fld "$u" seen)" = true ] \
	&& [ "$(fld "$u" group_front)" = true ] && [ "$(fld "$u" seq)" = "$seq0" ] \
	&& pass "a rule-floated window stays out of the group; $f keeps its place" || fail "ruled joined: $r / $u"
desk-ctl do close >/dev/null; settle 2
desk-ctl do togglegroup >/dev/null; settle 1
tc=/work/build-docker/rr-tile-client
[ -x "$tc" ] || tc=$(command -v rr-tile-client || echo rr-tile-client)
# a dialog (an xdg toplevel with a parent) over a grouped sheet floats over
# it: it neither joins the group nor takes the sheet's tile away
"$tc" holder >/dev/null 2>&1 &
tcpid=$!
wait_windows 7; settle 3
desk-ctl do togglegroup >/dev/null; settle 2
h=$(jw holder)
[ "$(fld "$h" group)" -gt 0 ] && [ "$(fld "$h" tiled)" = true ] && [ "$(fld "$h" tabs)" = true ] \
	|| fail "holder not grouped with tabs: $h"
kill -USR1 "$tcpid"; wait_windows 8; settle 3
dl=$(jw holderdlg); h=$(jw holder)
[ "$(fld "$dl" group)" = 0 ] && [ "$(fld "$h" seen)" = true ] && [ "$(fld "$h" group_front)" = true ] \
	&& [ "$(fld "$h" tiled)" = true ] && [ "$(count '"tiled":true')" -eq 6 ] \
	&& pass "a dialog over a grouped sheet stays out of the group; the sheet keeps its tile" \
	|| fail "dialog joined: $dl / $h tiled $(count '"tiled":true')"
shot 17-group-dialog
# the group's sheet taken off the screen and put back (one xdg_toplevel):
# back in no group, with no tabs or pile left round it
kill -USR2 "$tcpid"; settle 2
i=0; while jw holder | grep -q . && [ $i -lt 20 ]; do sleep 0.3; i=$((i + 1)); done
kill -USR2 "$tcpid"; wait_windows 8; settle 3
h=$(jw holder)
[ -n "$h" ] && [ "$(fld "$h" group)" = 0 ] && [ "$(fld "$h" tabs)" = false ] \
	&& [ "$(fld "$h" seen)" = true ] && pass "unmapped and mapped again: no group, no tabs left on it" \
	|| fail "remap: $h"
kill "$tcpid" 2>/dev/null; wait "$tcpid" 2>/dev/null
# ---- rr/tiling, the second set: a double click on a heading, the drop
# shown, snapping a loose sheet, groups moved into and out of, masters, the
# master's side, ratio presets, the last sheet, minimizing, rules ----
upto() { i=0; while ! jw "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
head_at() { s=$(jw "$1"); echo "$(( $(fld "$s" x) + $(fld "$s" w) / 2 )) $(( $(fld "$s" y) + 22 ))"; }
mid_at() { s=$(jw "$1"); echo "$(( $(fld "$s" x) + $(fld "$s" w) / 2 )) $(( $(fld "$s" y) + $(fld "$s" h) / 2 ))"; }
top() { q | grep -o "\"$1\":[-0-9a-z.\"]*" | head -1 | cut -d: -f2 | tr -d '"'; }
box_of() { s=$(jw "$1"); echo "$(fld "$s" x),$(fld "$s" y),$(fld "$s" w),$(fld "$s" h)"; }
near_box() { echo "$1 $2" | awk -F'[ ,]' '{d=0; for(i=1;i<=4;i++){x=$i-$(i+4); d+=(x<0?-x:x)} exit !(d<=8)}'; }
desk-ctl do workspace 6 >/dev/null; settle 1
dcpids=""
for t in dca dcb dcc; do "$tc" $t ssd >/dev/null 2>&1 & dcpids="$dcpids $!"; upto $t; sleep 0.4; done
settle 3
a=dca; b=dcb; c=dcc
# as DEsk was made (no heading_double_click line): a double click takes the sheet, nothing more
desk-ctl do pointer $(head_at $a) >/dev/null
desk-ctl do button left click 2 >/dev/null; settle 2
[ "$(fld "$(jw $a)" maximized)" = false ] && [ "$(top dc_count)" = 0 ] \
	&& pass "heading_double_click unset: a double click on a heading opens nothing out" \
	|| fail "double click without the key: $(jw $a)"
cat >> "$XDG_CONFIG_HOME/desk/shell.conf" <<'CONF'
heading_double_click = maximize
float_snap = corners
rule = title:^dcmax$ , maximize
rule = title:^dcfull$ , fullscreen
CONF
desk-ctl do reload >/dev/null; settle 2
b0=$(box_of $a)
desk-ctl do pointer $(head_at $a) >/dev/null
desk-ctl do button left click 2 >/dev/null; sleep 0.3; shot 18a-dblclick-opening
settle 2
s=$(jw $a)
[ "$(fld "$s" maximized)" = true ] && [ "$(fld "$s" tiled)" = false ] && [ "$(fld "$s" w)" -ge 1590 ] \
	&& pass "double click on the heading: $a opened out, out of the tiling" || fail "double click maximize: $s"
shot 18b-dblclick-maximized
desk-ctl do pointer $(head_at $a) >/dev/null
desk-ctl do button left click 2 >/dev/null; settle 3
s=$(jw $a)
[ "$(fld "$s" maximized)" = false ] && [ "$(fld "$s" tiled)" = true ] && near_box "$(box_of $a)" "$b0" \
	&& pass "double click again: back into its tile ($b0)" || fail "double click restore: $s (was $b0)"
shot 18c-dblclick-restored
n0=$(top dc_count)
desk-ctl do pointer $(head_at $a) >/dev/null
desk-ctl do button left click >/dev/null; sleep 0.7; desk-ctl do button left click >/dev/null; settle 2
[ "$(fld "$(jw $a)" maximized)" = false ] && [ "$(top dc_count)" = "$n0" ] \
	&& pass "two clicks slower than a double click: nothing" || fail "slow clicks: $(jw $a)"
desk-ctl do button super+left click 2 >/dev/null; settle 2
[ "$(fld "$(jw $a)" maximized)" = false ] && [ "$(fld "$(jw $a)" tiled)" = true ] && [ "$(top dc_count)" = "$n0" ] \
	&& pass "Super held: a double click is Super's, the sheet stays" || fail "super double click: $(jw $a)"
s=$(jw $a)
desk-ctl do pointer $(( $(fld "$s" x) + $(fld "$s" w) - 7 )) $(( $(fld "$s" y) + 7 )) >/dev/null
desk-ctl do button left click 2 >/dev/null; settle 2
[ "$(fld "$(jw $a)" maximized)" = false ] && [ "$(top dc_count)" = "$n0" ] && jw $a | grep -q . \
	&& pass "a double click on the corner opens nothing out" || fail "corner double click: $(jw $a)"
desk-ctl do pointer $(mid_at $a) >/dev/null; settle 1

# Super-dragging a tiled sheet over another: the one it would change places with is shown
bseq=$(fld "$(jw $b)" seq)
set -- $(mid_at $a)
desk-ctl do pointer $1 $2 >/dev/null
desk-ctl do button super+left down >/dev/null
desk-ctl do pointer $(($1 + 30)) $(($2 + 30)) >/dev/null; settle 1
desk-ctl do pointer $(mid_at $b) >/dev/null; settle 1
[ "$(top drop_target)" = "$bseq" ] && [ "$(fld "$(jw $b)" drop_hl)" = true ] && [ "$(fld "$(jw $c)" drop_hl)" = false ] \
	&& pass "the drop shown on $b while $a is carried over it" || fail "drop target: $(top drop_target) / $(jw $b)"
shot 19-drop-target
desk-ctl do button super+left up >/dev/null; settle 2
[ "$(fld "$(jw $a)" seq)" = "$bseq" ] && [ "$(top drop_target)" = 0 ] && [ "$(count '"drop_hl":true')" -eq 0 ] \
	&& pass "let go: they change places, and nothing is shown any more" || fail "after the drop: $(jw $a)"

# a loose sheet carried to a corner: the quarter shown, and laid there
set -- $(head_at $b)
desk-ctl do pointer $1 $2 >/dev/null
desk-ctl do button left down >/dev/null
desk-ctl do pointer $(($1 - 60)) $(($2 + 40)) >/dev/null; desk-ctl do pointer 300 200 >/dev/null
desk-ctl do pointer 3 40 >/dev/null; settle 1
[ "$(top snap_zone)" = 2 ] && pass "carried to the top left corner: the quarter shown" || fail "snap preview: $(top snap_zone)"
shot 20-snap-preview
desk-ctl do button left up >/dev/null; settle 2
s=$(jw $b)
[ "$(fld "$s" snapped)" = 2 ] && [ "$(fld "$s" x)" -le 2 ] && [ "$(fld "$s" w)" -ge 780 ] && [ "$(fld "$s" w)" -le 820 ] \
	&& [ "$(top snap_zone)" = 0 ] && pass "let go there: laid on the quarter" || fail "snap drop: $s"
shot 21-snapped-quarter
desk-ctl do pointer $(mid_at $b) >/dev/null; settle 1
desk-ctl do snap left >/dev/null; settle 1; s1=$(fld "$(jw $b)" snapped)
desk-ctl do snap left >/dev/null; settle 1; s2=$(fld "$(jw $b)" snapped); w2=$(fld "$(jw $b)" w)
desk-ctl do snap left >/dev/null; settle 1; s3=$(fld "$(jw $b)" snapped); w3=$(fld "$(jw $b)" w)
[ "$s1" = -1 ] && [ "$s2" = 6 ] && [ "$s3" = 7 ] && [ "$w2" -lt 560 ] && [ "$w3" -gt 1000 ] \
	&& pass "Super+Ctrl+Left: the half, a third, two thirds" || fail "snap left: $s1 $s2/$w2 $s3/$w3"
desk-ctl do snap up >/dev/null; settle 2
[ "$(fld "$(jw $b)" maximized)" = true ] && pass "snap up opens it out" || fail "snap up: $(jw $b)"
desk-ctl do snap down >/dev/null; settle 2
[ "$(fld "$(jw $b)" maximized)" = false ] && pass "snap down puts it back" || fail "snap down: $(jw $b)"
desk-ctl do float >/dev/null; settle 2
[ "$(fld "$(jw $b)" tiled)" = true ] || fail "$b not tiled again: $(jw $b)"

# groups: into the group that way, locked, and out again
dir_to() { sa=$(jw "$1"); sb=$(jw "$2"); ax=$(fld "$sa" x); bx=$(fld "$sb" x); ay=$(fld "$sa" y); by=$(fld "$sb" y)
	if [ "$bx" -lt "$ax" ]; then echo left; elif [ "$bx" -gt "$ax" ]; then echo right
	elif [ "$by" -lt "$ay" ]; then echo up; else echo down; fi; }
desk-ctl do layout columns >/dev/null; settle 2
cx() { s=$(jw "$1"); echo $(( $(fld "$s" x) + $(fld "$s" w) / 2 )); }
da=$(( $(cx $b) - $(cx $a) )); db=$(( $(cx $c) - $(cx $a) ))
if [ ${da#-} -le ${db#-} ]; then j=$b; o=$c; else j=$c; o=$b; fi
desk-ctl do pointer $(mid_at $a) >/dev/null; settle 1
desk-ctl do togglegroup >/dev/null; settle 1
g=$(fld "$(jw $a)" group)
desk-ctl do pointer $(mid_at $j) >/dev/null; settle 1
d=$(dir_to $j $a)
desk-ctl do moveintogroup $d >/dev/null; sleep 0.15; shot 22a-moveintogroup-gliding
settle 2
[ "$(fld "$(jw $j)" group)" = "$g" ] && [ "$(fld "$(jw $j)" seen)" = true ] && [ "$(fld "$(jw $a)" seen)" = false ] \
	&& [ "$(fld "$(jw $j)" tiled)" = true ] && pass "moveintogroup $d: $j joins $a's group, seen in its tile" \
	|| fail "moveintogroup: $(jw $j) / $(jw $a)"
shot 22b-moveintogroup
corner_ok() { [ "$(q | grep -o '{"title":"[a-z]*"[^}]*}' | grep '"tiled":true' | grep '"seen":true' | grep -c '"corner":false')" -eq 0 ]; }
corner_ok && pass "after moving into the group, every corner at its sheet's top right" \
	|| fail "corners after moveintogroup: $(q | grep -o '{"title":"[a-z]*"[^}]*"corner":false' | cut -c1-16 | tr '\n' ' ')"
desk-ctl do lockactivegroup lock >/dev/null
[ "$(fld "$(jw $a)" group_locked)" = true ] && [ "$(fld "$(jw $j)" group_locked)" = true ] \
	&& pass "lockactivegroup locks the whole group" || fail "lockactivegroup: $(jw $j)"
desk-ctl do pointer $(mid_at $o) >/dev/null; settle 1
desk-ctl do moveintogroup $(dir_to $o $j) >/dev/null 2>&1; rc=$?
[ $rc -ne 0 ] && [ "$(fld "$(jw $o)" group)" = 0 ] && pass "a locked group takes no more (exit $rc)" || fail "locked group joined: $(jw $o)"
desk-ctl do pointer $(mid_at $j) >/dev/null; settle 1
desk-ctl do lockactivegroup unlock >/dev/null
desk-ctl do lockgroups lock >/dev/null
desk-ctl do pointer $(mid_at $o) >/dev/null; settle 1
desk-ctl do moveintogroup $(dir_to $o $j) >/dev/null 2>&1; rc=$?
[ $rc -ne 0 ] && [ "$(top groups_locked)" = true ] && pass "lockgroups: no group takes any (exit $rc)" || fail "lockgroups: $(jw $o)"
desk-ctl do lockgroups unlock >/dev/null
desk-ctl do pointer $(mid_at $j) >/dev/null; settle 1
desk-ctl do moveoutofgroup >/dev/null; sleep 0.15; shot 23a-moveoutofgroup-gliding
settle 2
[ "$(fld "$(jw $j)" group)" = 0 ] && [ "$(fld "$(jw $j)" tiled)" = true ] && [ "$(fld "$(jw $a)" seen)" = true ] \
	&& [ "$(fld "$(jw $a)" tiled)" = true ] && pass "moveoutofgroup: $j a tile of its own, $a seen again" \
	|| fail "moveoutofgroup: $(jw $j) / $(jw $a)"
shot 23b-moveoutofgroup
desk-ctl do pointer $(mid_at $a) >/dev/null; settle 1
desk-ctl do togglegroup >/dev/null; settle 1

# masters, the master's side, ratio presets, balance, rotating
desk-ctl do layout master >/dev/null; desk-ctl do addmaster >/dev/null; settle 2
tx() { q | grep -o '"x":[0-9]*,"y":[0-9]*,"w":[0-9]*,"h":[0-9]*,"tiled":true[^}]*"seq":[0-9]*' \
	| sed 's/"x":\([0-9]*\).*"seq":\([0-9]*\)/\2 \1/' | sort -n | cut -d' ' -f2 | tr '\n' ' '; }
[ "$(top masters)" = 2 ] && tx | awk '{exit !($1 == $2 && $3 != $1)}' \
	&& pass "addmaster: two masters, one over the other" || fail "addmaster: $(top masters)"
shot 24-two-masters
desk-ctl do removemaster >/dev/null; settle 1
desk-ctl do removemaster >/dev/null 2>&1; rc=$?
[ "$(top masters)" = 1 ] && [ $rc -ne 0 ] && pass "removemaster: down to one, and no fewer" || fail "removemaster: $(top masters) rc $rc"
desk-ctl do orientation next >/dev/null; settle 1
[ "$(top orientation)" = top ] && pass "orientation next: the master on top" || fail "orientation: $(top orientation)"
desk-ctl do layoutmsg orientationright >/dev/null; settle 2
tx | awk '{exit !($1 > $2 && $1 > $3)}' && [ "$(top orientation)" = right ] && pass "orientation right: the master on the right" || fail "orientation right"
shot 25-orientation-right
corner_ok && pass "after the master went right, every corner at its sheet's top right" \
	|| fail "corners after orientation: $(q | grep -o '{"title":"[a-z]*"[^}]*"corner":false' | cut -c1-16 | tr '\n' ' ')"
desk-ctl do orientation left >/dev/null
desk-ctl do ratio 0.55 >/dev/null
desk-ctl do ratio cycle >/dev/null; r1=$(top ratio); desk-ctl do ratio cycle >/dev/null; r2=$(top ratio)
desk-ctl do ratio cycle >/dev/null; r3=$(top ratio)
[ "$r1" = 0.667 ] && [ "$r2" = 0.333 ] && [ "$r3" = 0.500 ] && pass "ratio cycle: 2/3, 1/3, 1/2" || fail "ratio cycle: $r1 $r2 $r3"
desk-ctl do ratio 0.7 >/dev/null; desk-ctl do layout dwindle >/dev/null; desk-ctl do balance >/dev/null
[ "$(top ratio)" = 0.500 ] && pass "balance: dwindle's splits halves" || fail "balance: $(top ratio)"
desk-ctl do layout master >/dev/null; settle 2
mt() { q | grep -o '{"title":"[a-z]*"[^}]*"tiled":true[^}]*"seq":[0-9]*' | sed 's/{"title":"\([a-z]*\)".*"seq":\([0-9]*\)/\2 \1/' | sort -n | head -1 | cut -d' ' -f2; }
m0=$(mt); desk-ctl do rotate next >/dev/null; settle 2; m1=$(mt)
desk-ctl do layoutmsg rollprev >/dev/null; settle 2; m2=$(mt)
[ "$m0" != "$m1" ] && [ "$m2" = "$m0" ] && pass "rotate next: $m1 the master; rollprev: $m0 again" || fail "rotate: $m0 $m1 $m2"

# the sheet before; one over the others; told it has the whole screen; fullscreen 1
f1=$(front); desk-ctl do cycle next >/dev/null; settle 1; f2=$(front)
desk-ctl do focuscurrentorlast >/dev/null; settle 1; f3=$(front)
desk-ctl do focuscurrentorlast >/dev/null; settle 1; f4=$(front)
[ "$f1" != "$f2" ] && [ "$f3" = "$f1" ] && [ "$f4" = "$f2" ] && pass "focuscurrentorlast: $f2 -> $f1 -> $f2" \
	|| fail "focuscurrentorlast: $f1 $f2 $f3 $f4"
desk-ctl do bringactivetotop >/dev/null && pass "bringactivetotop" || fail "bringactivetotop"
f=$(front)
desk-ctl do fakefullscreen >/dev/null; settle 1
[ "$(fld "$(jw $f)" fakefull)" = true ] && [ "$(fld "$(jw $f)" tiled)" = true ] && [ "$(fld "$(jw $f)" fullscreen)" = false ] \
	&& pass "fakefullscreen: told so, kept in its tile" || fail "fakefullscreen: $(jw $f)"
desk-ctl do fakefullscreen >/dev/null; settle 1
[ "$(fld "$(jw $f)" fakefull)" = false ] || fail "fakefullscreen off: $(jw $f)"
desk-ctl do fullscreen 1 >/dev/null; settle 2
[ "$(fld "$(jw $f)" maximized)" = true ] && [ "$(fld "$(jw $f)" fullscreen)" = false ] \
	&& pass "fullscreen 1: opened out, the clock still seen" || fail "fullscreen 1: $(jw $f)"
desk-ctl do maximize >/dev/null; settle 2

# minimized into the scratchpad, and the last brought back
f=$(front)
desk-ctl do minimize >/dev/null; settle 2
s=$(jw $f)
[ "$(fld "$s" workspace)" = 11 ] && [ "$(fld "$s" minimized)" = true ] && [ "$(fld "$s" hidden)" = true ] \
	&& pass "minimize: $f put by in the scratchpad" || fail "minimize: $s"
desk-ctl do restorelast >/dev/null; settle 2
s=$(jw $f)
[ "$(fld "$s" workspace)" = 6 ] && [ "$(fld "$s" minimized)" = false ] && [ "$(fld "$s" tiled)" = true ] \
	&& [ "$(front)" = "$f" ] && pass "restorelast: back on stack 6, tiled, with the keys" || fail "restorelast: $s"
desk-ctl do restorelast >/dev/null 2>&1; [ $? -ne 0 ] && pass "nothing more to restore" || fail "restorelast twice"

# (the review of the second set) restorelast brings a sheet back as it was
# put by: opened out on the screen, on the whole screen, pinned
f=$(front)
desk-ctl do pointer $(head_at $f) >/dev/null
desk-ctl do button left click 2 >/dev/null; settle 2
[ "$(fld "$(jw $f)" maximized)" = true ] || fail "$f not opened out by a double click: $(jw $f)"
desk-ctl do minimize >/dev/null; settle 2
[ "$(fld "$(jw $f)" hidden)" = true ] || fail "maximized $f not put by: $(jw $f)"
desk-ctl do restorelast >/dev/null; settle 2
s=$(jw $f)
[ "$(fld "$s" maximized)" = true ] && [ "$(fld "$s" hidden)" = false ] && [ "$(fld "$s" y)" -ge 0 ] \
	&& [ "$(fld "$s" w)" -ge 1590 ] && [ "$(front)" = "$f" ] \
	&& pass "an opened-out sheet put by comes back opened out, on the screen, with the keys" \
	|| fail "restore of an opened-out sheet: $s"
desk-ctl do maximize >/dev/null; settle 2
desk-ctl do fullscreen >/dev/null; settle 1
desk-ctl do minimize >/dev/null; settle 2
desk-ctl do restorelast >/dev/null; settle 2
s=$(jw $f)
[ "$(fld "$s" fullscreen)" = true ] && [ "$(fld "$s" hidden)" = false ] && [ "$(fld "$s" x)" -ge 0 ] \
	&& [ "$(fld "$s" y)" -ge 0 ] && pass "a sheet on the whole screen put by comes back to it" \
	|| fail "restore of a fullscreen sheet: $s"
desk-ctl do fullscreen >/dev/null; settle 2
desk-ctl do pin >/dev/null
desk-ctl do minimize >/dev/null; settle 2
desk-ctl do restorelast >/dev/null; settle 2
[ "$(fld "$(jw $f)" pin)" = true ] && [ "$(fld "$(jw $f)" hidden)" = false ] \
	&& pass "a pinned sheet put by comes back pinned" || fail "restore of a pinned sheet: $(jw $f)"
desk-ctl do pin >/dev/null; settle 1
# put by, then taken out of the scratchpad another way: no longer put by
desk-ctl do minimize >/dev/null; settle 2
desk-ctl do togglespecial >/dev/null; settle 2
desk-ctl do movetoworkspace 6 >/dev/null; settle 2
desk-ctl do togglespecial >/dev/null 2>&1; settle 2
s=$(jw $f)
[ "$(fld "$s" minimized)" = false ] && [ "$(fld "$s" workspace)" = 6 ] \
	&& pass "taken out of the scratchpad by movetoworkspace: no longer minimized" || fail "stale minimize: $s"
desk-ctl do restorelast >/dev/null 2>&1; [ $? -ne 0 ] && pass "... and restorelast has nothing to bring" \
	|| fail "restorelast brought a sheet that was not put by"

# a second snap, and opening out, while the first glide is on its way: turned, not jumped
desk-ctl do layout master >/dev/null; settle 2
f=$(front)
desk-ctl do pointer $(mid_at $f) >/dev/null; settle 1
desk-ctl do float >/dev/null; settle 2
g0=$(top glide_turns)
desk-ctl do snap left >/dev/null; sleep 0.05; desk-ctl do snap left >/dev/null; settle 2
g1=$(top glide_turns); s=$(jw $f)
[ "$g1" -gt "$g0" ] && [ "$(fld "$s" snapped)" = 6 ] && [ "$(fld "$s" w)" -lt 560 ] \
	&& pass "a second snap on its way: the glide turned ($g0 -> $g1), a third wide" \
	|| fail "snap twice quickly: turns $g0 -> $g1, $s"
desk-ctl do snap right >/dev/null; sleep 0.05; desk-ctl do snap up >/dev/null; settle 2
g2=$(top glide_turns); s=$(jw $f)
[ "$g2" -gt "$g1" ] && [ "$(fld "$s" maximized)" = true ] && [ "$(fld "$s" w)" -ge 1590 ] \
	&& pass "opened out on its way to a half: turned there ($g1 -> $g2)" || fail "snap up on the way: $g1 -> $g2, $s"
desk-ctl do snap down >/dev/null; settle 2
desk-ctl do float >/dev/null; settle 2
[ "$(fld "$(jw $f)" tiled)" = true ] || fail "$f not tiled again: $(jw $f)"
# four quick clicks on a heading: opened out, then back into its tile once there
f=$(front); b0=$(box_of $f); n0=$(top dc_count)
desk-ctl do pointer $(head_at $f) >/dev/null
desk-ctl do button left click 4 >/dev/null; settle 4
s=$(jw $f)
[ "$(top dc_count)" = $((n0 + 2)) ] && [ "$(fld "$s" maximized)" = false ] && [ "$(fld "$s" tiled)" = true ] \
	&& near_box "$(box_of $f)" "$b0" && pass "four quick clicks on a heading: out and back into its tile" \
	|| fail "four clicks: dc $n0 -> $(top dc_count), $s (was $b0)"

# while it opens out, a double click in what the program shows is no heading's: it stays open
f=$(front); n0=$(top dc_count)
desk-ctl do pointer $(head_at $f) >/dev/null
desk-ctl do button left click 2 >/dev/null
desk-ctl do pointer $(mid_at $f) >/dev/null
desk-ctl do button left click 2 >/dev/null; settle 3
s=$(jw $f)
[ "$(fld "$s" maximized)" = true ] && [ "$(top dc_count)" = $((n0 + 1)) ] \
	&& pass "a double click inside a sheet still opening out is not its heading's: it stays open" \
	|| fail "content double click mid-unfold: dc $n0 -> $(top dc_count), $s"
desk-ctl do maximize >/dev/null; settle 2
# snapped on its way somewhere, and put back: back where it was going, not where it had got to
desk-ctl do pointer $(mid_at $f) >/dev/null; settle 1
desk-ctl do float >/dev/null; settle 2
desk-ctl do snap up >/dev/null; settle 2; ma=$(box_of $f)
desk-ctl do snap down >/dev/null; settle 2
desk-ctl do resize -80 -40 >/dev/null; settle 2
fw=$(fld "$(jw $f)" w); fh=$(fld "$(jw $f)" h)
want=$(echo "$ma" | awk -F, -v w=$fw -v h=$fh '{printf "%d,%d,%d,%d", $1 + int(($3 - w) / 2), $2 + int(($4 - h) / 2), w, h}')
g0=$(top glide_turns)
desk-ctl do center >/dev/null; sleep 0.03; desk-ctl do snap right >/dev/null; settle 2
g1=$(top glide_turns)
desk-ctl do snap down >/dev/null; settle 2
[ "$g1" -gt "$g0" ] && near_box "$(box_of $f)" "$want" \
	&& pass "snapped on its way to the middle, put back: in the middle ($want)" \
	|| fail "snap mid-glide put back: turns $g0 -> $g1, $(box_of $f), wanted $want"
desk-ctl do float >/dev/null; settle 2
[ "$(fld "$(jw $f)" tiled)" = true ] || fail "$f not tiled again: $(jw $f)"

# layoutmsg swapnext: the sheet in front and the next change places, the rest stay
sq() { q | grep -o '{"title":"[a-z]*"[^}]*"tiled":true[^}]*"seq":[0-9]*' | sed 's/{"title":"\([a-z]*\)".*"seq":\([0-9]*\)/\2 \1/' | sort -n | cut -d' ' -f2 | tr '\n' ' '; }
o0=$(sq)
desk-ctl do pointer $(mid_at $(echo $o0 | cut -d' ' -f1)) >/dev/null; settle 1
desk-ctl do layoutmsg swapnext >/dev/null; settle 2
o1=$(sq)
[ "$(echo $o1 | cut -d' ' -f1)" = "$(echo $o0 | cut -d' ' -f2)" ] && [ "$(echo $o1 | cut -d' ' -f2)" = "$(echo $o0 | cut -d' ' -f1)" ] \
	&& [ "$(echo $o1 | cut -d' ' -f3-)" = "$(echo $o0 | cut -d' ' -f3-)" ] \
	&& pass "layoutmsg swapnext: [$o0] -> [$o1]" || fail "swapnext: [$o0] -> [$o1]"

# rules: maximize, fullscreen
"$tc" dcmax ssd >/dev/null 2>&1 & dcpids="$dcpids $!"; upto dcmax; settle 3
[ "$(fld "$(jw dcmax)" maximized)" = true ] && pass "rule maximize: opened out as it comes up" || fail "rule maximize: $(jw dcmax)"
"$tc" dcfull ssd >/dev/null 2>&1 & dcpids="$dcpids $!"; upto dcfull; settle 3
[ "$(fld "$(jw dcfull)" fullscreen)" = true ] && pass "rule fullscreen: the whole screen" || fail "rule fullscreen: $(jw dcfull)"
desk-ctl binds | grep -q 'SUPER+CTRL+Left *snap left' && desk-ctl binds | grep -q 'SUPER+CTRL+L *workspace next' \
	&& desk-ctl binds | grep -q 'SUPER+CTRL+SHIFT+H *moveintogroup left' && pass "the Red Ronin keys for them" \
	|| fail "binds: $(desk-ctl binds | grep -c .)"
kill $dcpids 2>/dev/null; wait $dcpids 2>/dev/null
# ---- rr/tiling, three screens: a stack each, and a sheet's stack and screen
# kept through dragging, opening out and the whole screen. Three headless
# screens of two sizes, set out by displays.conf as A (the desk's) | B | C,
# B smaller and lower; a second desk, its own runtime dir and config ----
m_rt=/tmp/xdg3; m_cfg=/tmp/cfg3
rm -rf "$m_rt" "$m_cfg"; mkdir -p "$m_rt" "$m_cfg/desk"; chmod 700 "$m_rt"
cat > "$m_cfg/desk/shell.conf" <<'MEOF'
terminal_style = plain
focus_follows_mouse = yes
lights_at_login = no
weather = no
tiling = yes
tiling_gap = 8
graphics = low
ui_style = redronin
bind_defaults = redronin
workspaces_per_screen = yes
heading_double_click = maximize
MEOF
cat > "$m_cfg/desk/displays.conf" <<'MEOF'

set = HEADLESS-1 + HEADLESS-2 + HEADLESS-3
screen = HEADLESS-1
enabled = yes
mode = 1280x720@60.000 custom
position = 0,0
transform = normal
screen = HEADLESS-2
enabled = yes
mode = 960x540@60.000 custom
position = 1280,180
transform = normal
screen = HEADLESS-3
enabled = yes
mode = 1280x720@60.000 custom
position = 2240,0
transform = normal
MEOF
env -u WAYLAND_DISPLAY XDG_RUNTIME_DIR="$m_rt" XDG_CONFIG_HOME="$m_cfg" WLR_BACKENDS=headless \
	WLR_HEADLESS_OUTPUTS=3 DESK_ALLOW_MULTIPLE=1 desk > /out/desk3.log 2>&1 &
m_pid=$!
i=0; while ! ls "$m_rt"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
m_wd=$(ls "$m_rt"/desk-*.ctl 2>/dev/null | head -n 1); m_wd=${m_wd##*/desk-}; m_wd=${m_wd%.ctl}
mc() { XDG_RUNTIME_DIR="$m_rt" WAYLAND_DISPLAY="$m_wd" desk-ctl "$@"; }
md() { mc do "$@" >/dev/null 2>&1; }
mq() { mc query; }
mj() { mq | grep -o "{\"title\":\"$1\"[^}]*}"; }
mbox() { s=$(mj "$1"); echo "$(fld "$s" x),$(fld "$s" y),$(fld "$s" w),$(fld "$s" h)"; }
mscr() { fld "$(mq | grep -o "{\"name\":\"$1\",\"ws\":[0-9]*}")" ws; }
mup() { i=0; while ! mj "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
mtc() { XDG_RUNTIME_DIR="$m_rt" WAYLAND_DISPLAY="$m_wd" "$tc" "$@" >/dev/null 2>&1 & }
on() { mj "$1" | grep -q "\"screen\":\"$2\""; }
# (where on each screen the pointer goes)
pA="640 400"; pB="1760 450"; pC="2880 360"
mgo() { set -- $*; md pointer $1 $2; sleep 0.3; md workspace $3; sleep 1.5; }
# a loose sheet taken by the hand (Super held) and put down dx, dy away
mdrag() { s=$(mj "$1"); x0=$(( $(fld "$s" x) + 60 )); y0=$(( $(fld "$s" y) + 60 ))
	md pointer $x0 $y0; sleep 0.3; md button super+left down
	for k in 1 2 3 4 5 6 7 8; do md pointer $((x0 + k * $2 / 8)) $((y0 + k * $3 / 8)); sleep 0.05; done
	md button super+left up; sleep 1.5; }
sleep 6
[ "$(mq | grep -o '"name":"HEADLESS-[123]","ws":[123]' | wc -l)" -eq 3 ] \
	&& pass "three screens, a stack each: $(mq | grep -o '"screens":[^]]*]')" \
	|| fail "three screens: $(mq | grep -o '"screens":[^]]*]')"

# 1. dragged from B onto A: it is in A's stack now, and B changing stack
# neither hides it nor takes it back (Chromium, "moved to the first workspace")
md pointer $pB; sleep 0.3; mtc mdrag; mup mdrag; sleep 2
md pointer $(( $(fld "$(mj mdrag)" x) + 40 )) $(( $(fld "$(mj mdrag)" y) + 40 )); sleep 0.3
md float; sleep 1.5
s=$(mj mdrag)
[ "$(fld "$s" workspace)" = 2 ] && on mdrag HEADLESS-2 || fail "mdrag did not come up on B, stack 2: $s"
mdrag mdrag -1200 0
s=$(mj mdrag)
on mdrag HEADLESS-1 && [ "$(fld "$s" workspace)" = 1 ] \
	&& pass "dragged from B onto A: in A's stack (1)" || fail "dragged onto A: $s"
b0=$(mbox mdrag)
mgo "$pB" 6; s1=$(mj mdrag); mgo "$pB" 2; s2=$(mj mdrag)
[ "$(fld "$s1" hidden)" = false ] && [ "$(fld "$s2" hidden)" = false ] && on mdrag HEADLESS-1 \
	&& [ "$(mbox mdrag)" = "$b0" ] && [ "$(fld "$s2" workspace)" = 1 ] \
	&& pass "B to stack 6 and back: the sheet dragged to A stays seen, where it was" \
	|| fail "B changed stack: [$s1] then [$s2] (was $b0)"
md pointer $pA; sleep 0.3; md close; sleep 1

# 2. asks to be opened out on B (stack 2), then every screen changes stack:
# still stack 2's, on B, all of B (a client asking again on every configure)
md pointer $pB; sleep 0.3; mtc mmax echo; mup mmax; sleep 2
mpid=$!
md pointer $(( $(fld "$(mj mmax)" x) + 40 )) $(( $(fld "$(mj mmax)" y) + 40 )); sleep 0.3
md float; sleep 1.5
kill -ALRM $mpid; sleep 2
s=$(mj mmax); bmax=$(mbox mmax)
[ "$(fld "$s" maximized)" = true ] && on mmax HEADLESS-2 && [ "$(fld "$s" w)" = 960 ] \
	|| fail "mmax not opened out on B: $s"
ok=1
for st in "$pA 4" "$pA 1" "$pC 5" "$pC 3" "$pB 6" "$pB 2" "$pA 2" "$pC 1"; do
	mgo $st
	s=$(mj mmax)
	if [ "$(fld "$s" workspace)" != 2 ] || ! on mmax HEADLESS-2 || [ "$(mbox mmax)" != "$bmax" ]; then
		ok=0; fail "opened out on stack 2, after workspace ($st): $s screens $(mq | grep -o '"screens":[^]]*]')"
		break
	fi
done
[ $ok = 1 ] && pass "opened out on stack 2 of B: stack 2's on B through every stack change ($bmax)"
kill -ALRM $mpid; sleep 2
kill $mpid 2>/dev/null; wait $mpid 2>/dev/null

# 3. the whole screen and back, asked for by the program, on each screen,
# with the pointer on another: back exactly where it was; a tiled one back
# into its tile
for scr in "A $pA $pB HEADLESS-1 1" "B $pB $pC HEADLESS-2 2" "C $pC $pA HEADLESS-3 3"; do
	set -- $scr
	md pointer $2 $3; sleep 0.3; mtc "mfs$1"; mup "mfs$1"; sleep 2
	fpid=$!
	t0=$(mbox "mfs$1"); tt=$(fld "$(mj "mfs$1")" tiled)
	md pointer $4 $5; sleep 0.3
	kill -HUP $fpid; sleep 2; sf=$(mj "mfs$1")
	kill -HUP $fpid; sleep 2; s=$(mj "mfs$1")
	[ "$(fld "$sf" fullscreen)" = true ] && [ "$(fld "$s" fullscreen)" = false ] && on "mfs$1" "$6" \
		&& [ "$(fld "$s" workspace)" = "$7" ] && [ "$(mbox "mfs$1")" = "$t0" ] && [ "$(fld "$s" tiled)" = "$tt" ] \
		&& pass "whole screen and back on $1, the pointer elsewhere: where it was ($t0, tiled $tt)" \
		|| fail "whole screen on $1: [$sf] -> [$s], was $t0 tiled $tt"
	# and loose
	md pointer $2 $3; sleep 0.3
	md pointer $(( $(fld "$s" x) + 40 )) $(( $(fld "$s" y) + 40 )); sleep 0.3; md float; sleep 1.5
	t0=$(mbox "mfs$1")
	md pointer $4 $5; sleep 0.3
	kill -HUP $fpid; sleep 2; kill -HUP $fpid; sleep 2; s=$(mj "mfs$1")
	on "mfs$1" "$6" && [ "$(fld "$s" workspace)" = "$7" ] && [ "$(mbox "mfs$1")" = "$t0" ] \
		|| fail "loose, whole screen on $1: [$s], was $t0"
	kill $fpid 2>/dev/null; wait $fpid 2>/dev/null; sleep 1
done

# 4. on the whole screen of B, its stack taken to A (bringworkspace 2 on A): it covers A, and back from the whole screen
# it is on A, in stack 2, where it was on B -- not back on B
md pointer $pB; sleep 0.3; mtc mgone; mup mgone; sleep 2
gpid=$!
md pointer $(( $(fld "$(mj mgone)" x) + 40 )) $(( $(fld "$(mj mgone)" y) + 40 )); sleep 0.3; md float; sleep 1.5
s=$(mj mgone); gx=$(( $(fld "$s" x) - 1280 )); gy=$(( $(fld "$s" y) - 180 )); gw=$(fld "$s" w); gh=$(fld "$s" h)
kill -HUP $gpid; sleep 2
md pointer $pA; sleep 0.3; md bringworkspace 2; sleep 1.5
s=$(mj mgone)
[ "$(fld "$s" fullscreen)" = true ] && on mgone HEADLESS-1 && [ "$(mbox mgone)" = "0,0,1280,720" ] \
	&& pass "on the whole screen, its stack taken to A: it covers A" || fail "fullscreen stack to A: $s"
kill -HUP $gpid; sleep 2
s=$(mj mgone); ax=$(fld "$s" x); ay=$(fld "$s" y)
on mgone HEADLESS-1 && [ "$(fld "$s" workspace)" = 2 ] && [ "$(fld "$s" fullscreen)" = false ] \
	&& [ "$(fld "$s" w)" = "$gw" ] && [ "$(fld "$s" h)" = "$gh" ] && [ "$ax" -ge 0 ] && [ "$ay" -ge 0 ] \
	&& [ $((ax + gw)) -le 1280 ] && [ $((ay + gh)) -le 720 ] \
	&& pass "back from the whole screen: on A with its stack, its own size ($ax,$ay ${gw}x$gh)" \
	|| fail "back from the whole screen after the stack moved: $s (was ${gw}x$gh at $gx,$gy on B)"
# opened out, then its stack taken back to B: all of B, and closed up there
kill -ALRM $gpid; sleep 2
md pointer $pB; sleep 0.3; md bringworkspace 2; sleep 1.5
s=$(mj mgone)
[ "$(fld "$s" maximized)" = true ] && on mgone HEADLESS-2 && [ "$(fld "$s" w)" = 960 ] && [ "$(fld "$s" h)" = 540 ] \
	&& pass "opened out, its stack taken to B: all of B" || fail "maximized stack to B: $s"
kill -ALRM $gpid; sleep 2
s=$(mj mgone)
on mgone HEADLESS-2 && [ "$(fld "$s" workspace)" = 2 ] && [ "$(fld "$s" maximized)" = false ] \
	&& [ "$(fld "$s" w)" = "$gw" ] \
	&& pass "closed up again on B, its stack's screen ($(mbox mgone))" || fail "unmaximize after the stack moved: $s"
kill $gpid 2>/dev/null; wait $gpid 2>/dev/null

# 5. a click on a heading, or a drag on the same screen, changes no sheet's
# stack: not one let down from the scratchpad (it stays in the scratchpad),
# not a tiled one, not a loose one
mhead() { s=$(mj "$1"); echo "$(( $(fld "$s" x) + $(fld "$s" w) / 2 )) $(( $(fld "$s" y) + 20 ))"; }
mmid() { s=$(mj "$1"); echo "$(( $(fld "$s" x) + $(fld "$s" w) / 2 )) $(( $(fld "$s" y) + $(fld "$s" h) / 2 ))"; }
md pointer $pB; sleep 0.3; mtc msp ssd; mup msp; sleep 2; sppid=$!
md pointer $(mmid msp); sleep 0.3; md movetoworkspace special; sleep 1.5
md pointer $pB; sleep 0.3; md togglespecial; sleep 2
s0=$(mj msp); b0=$(mbox msp)
md pointer $(mhead msp); sleep 0.3; md button left click; sleep 2
s=$(mj msp)
[ "$(fld "$s0" workspace)" = 11 ] && [ "$(fld "$s" workspace)" = 11 ] && [ "$(fld "$s" hidden)" = false ] \
	&& [ "$(mbox msp)" = "$b0" ] && [ "$(fld "$s" tiled)" = "$(fld "$s0" tiled)" ] \
	&& pass "a click on a scratchpad sheet's heading: still in the scratchpad, where it was ($b0)" \
	|| fail "click on a scratchpad heading: [$s0] -> [$s]"
mdrag msp 60 40
s=$(mj msp)
[ "$(fld "$s" workspace)" = 11 ] && [ "$(fld "$s" hidden)" = false ] \
	&& pass "dragged about in the scratchpad: still in it" || fail "drag in the scratchpad: $s"
md togglespecial; sleep 2
kill $sppid 2>/dev/null; wait $sppid 2>/dev/null; sleep 1
md pointer $pC; sleep 0.3; mtc mstay ssd; mup mstay; sleep 2; stpid=$!
s0=$(mj mstay); b0=$(mbox mstay)
md pointer $(mhead mstay); sleep 0.3; md button left click; sleep 2
s=$(mj mstay)
[ "$(fld "$s0" tiled)" = true ] && [ "$(fld "$s" tiled)" = true ] && [ "$(fld "$s" workspace)" = 3 ] \
	&& [ "$(mbox mstay)" = "$b0" ] && pass "a click on a tiled sheet's heading: its stack and tile kept" \
	|| fail "click on a tiled heading: [$s0] -> [$s]"
md pointer $(mmid mstay); sleep 0.3; md float; sleep 1.5
mdrag mstay 100 50
s=$(mj mstay)
on mstay HEADLESS-3 && [ "$(fld "$s" workspace)" = 3 ] && [ "$(fld "$s" floating)" = true ] \
	&& [ "$(fld "$s" tiled)" = false ] && pass "a loose sheet dragged on its own screen: its stack, still loose" \
	|| fail "drag on the same screen: $s"
kill $stpid 2>/dev/null; wait $stpid 2>/dev/null; sleep 1

# 6. opened out by a double click, and its stack taken to another screen
# while it is still opening out: opened out on the screen it has come to
md pointer $pB; sleep 0.3; mtc mua ssd; mup mua; sleep 2; uapid=$!
md pointer $(mmid mua); sleep 0.3; md float; sleep 1.5
md pointer $(mhead mua); sleep 0.3; md button left click 2
md pointer $pA; md bringworkspace 2; sleep 3
s=$(mj mua)
[ "$(fld "$s" maximized)" = true ] && on mua HEADLESS-1 && [ "$(fld "$s" w)" = 1280 ] && [ "$(fld "$s" workspace)" = 2 ] \
	&& pass "taken to A while opening out: opened out on A" || fail "stack moved mid-unfold: $s"
md pointer $pA; sleep 0.3; md maximize; sleep 2
kill $uapid 2>/dev/null; wait $uapid 2>/dev/null; sleep 1

# 7. a loose sheet bigger than the screen its stack is taken to, on the
# whole screen meanwhile: back from it, it fits that screen
md pointer $pA; sleep 0.3; mtc mbig; mup mbig; sleep 2; bgpid=$!
bws=$(mscr HEADLESS-1)
md pointer $(mmid mbig); sleep 0.3; md float; sleep 1.5
md resize 600 300; sleep 2
s=$(mj mbig); bw=$(fld "$s" w); bh=$(fld "$s" h)
[ "$bw" -gt 960 ] || [ "$bh" -gt 540 ] || fail "mbig not bigger than B: $s"
kill -HUP $bgpid; sleep 2
md pointer $pB; sleep 0.3; md bringworkspace "$bws"; sleep 1.5
kill -HUP $bgpid; sleep 2
s=$(mj mbig); x=$(fld "$s" x); y=$(fld "$s" y); w=$(fld "$s" w); h=$(fld "$s" h)
on mbig HEADLESS-2 && [ "$(fld "$s" workspace)" = "$bws" ] && [ "$x" -ge 1280 ] && [ "$y" -ge 180 ] \
	&& [ $((x + w)) -le 2240 ] && [ $((y + h)) -le 720 ] \
	&& pass "bigger than B, back from the whole screen there: made to fit B ($x,$y ${w}x$h, was ${bw}x$bh)" \
	|| fail "too big for B: $s (was ${bw}x$bh)"
kill $bgpid 2>/dev/null; wait $bgpid 2>/dev/null

# 8. a tiled sheet leaves the tiling only when asked: not by a click with
# a hand's jitter on its heading or its edge, not by the program asking to
# be moved, pulled to a size or opened out; a plain drag of its heading puts
# it back in the tiling (over another: the two change places); and why it
# leaves is said in the log
mgo "$pC" 3
md pointer $pC; sleep 0.3; mtc mt1 ssd; mup mt1; mtc mt2 ssd; mup mt2; sleep 3; t2pid=$!
t1pid=$(pgrep -f "rr-tile-client mt1" | head -n 1)
tiled2() { [ "$(fld "$(mj mt1)" tiled)" = true ] && [ "$(fld "$(mj mt2)" tiled)" = true ]; }
tiled2 || fail "mt1, mt2 not tiled on C: $(mj mt1) $(mj mt2)"
b1=$(mbox mt1); b2=$(mbox mt2)
jit() { md pointer $1 $2; sleep 0.2; md button left down; md pointer $(($1 + 3)) $(($2 + 2)); sleep 0.1
	md pointer $(($1 + 1)) $(($2 + 3)); md button left up; sleep 1.5; }
jit $(mhead mt1)
tiled2 && [ "$(mbox mt1)" = "$b1" ] && pass "a click with 3 px of jitter on a tiled heading: still tiled" \
	|| fail "jitter on a heading: $(mj mt1)"
s=$(mj mt1); jit $(( $(fld "$s" x) + $(fld "$s" w) - 2 )) $(( $(fld "$s" y) + $(fld "$s" h) / 2 ))
tiled2 && [ "$(mbox mt1)" = "$b1" ] && pass "a click with 3 px of jitter on a tiled sheet's edge: still tiled" \
	|| fail "jitter on an edge: $(mj mt1)"
kill -TTOU $t1pid; sleep 0.5; md pointer $(( $(fld "$s" x) + 40 )) $(( $(fld "$s" y) + 40 )); sleep 0.5
md button left click; sleep 1.5
tiled2 && [ "$(mbox mt1)" = "$b1" ] && pass "the program asks to be pulled to a size: still tiled, its tile's size" \
	|| fail "client resize request: $(mj mt1)"
kill -TTIN $t1pid; sleep 0.5; md button left click; sleep 1.5
tiled2 && [ "$(mbox mt1)" = "$b1" ] && pass "the program asks to be moved, and is let go: still tiled" \
	|| fail "client move request: $(mj mt1)"
kill -ALRM $t1pid; sleep 2; sm=$(mj mt1); kill -ALRM $t1pid; sleep 2
[ "$(fld "$sm" tiled)" = true ] && [ "$(fld "$sm" maximized)" = false ] && tiled2 && [ "$(mbox mt1)" = "$b1" ] \
	&& pass "the program asks to be opened out, then closed up: still tiled" \
	|| fail "client maximize on a tiled sheet: [$sm] then [$(mj mt1)]"
# a plain drag of the heading, let go on the bare desk: back in its tile
h=$(mhead mt1); hx=${h% *}; hy=${h#* }
md pointer $hx $hy; sleep 0.2; md button left down
for k in 1 2 3 4 5 6; do md pointer $((hx + k * 15)) $((hy + k * 10)); sleep 0.05; done
md button left up; sleep 2
tiled2 && [ "$(mbox mt1)" = "$b1" ] && pass "a tiled sheet dragged by its heading and let go: back in its tile" \
	|| fail "plain heading drag: $(mj mt1)"
# ... and let go over the other: the two change places
h=$(mhead mt1); hx=${h% *}; hy=${h#* }; m=$(mmid mt2); tx=${m% *}; ty=${m#* }
md pointer $hx $hy; sleep 0.2; md button left down
for k in 1 2 3 4 5 6 7 8; do md pointer $((hx + k * (tx - hx) / 8)) $((hy + k * (ty - hy) / 8)); sleep 0.05; done
md button left up; sleep 2
tiled2 && [ "$(mbox mt1)" = "$b2" ] && [ "$(mbox mt2)" = "$b1" ] \
	&& pass "dragged by its heading over the other tiled sheet: they change places" \
	|| fail "plain heading drop on another: $(mbox mt1) $(mbox mt2) (were $b1 $b2)"
md pointer $(mmid mt1); sleep 0.3; md float; sleep 1.5
grep -q 'mt1 leaves the tiling: floated' /out/desk3.log \
	&& pass "floated on purpose: the log says why ($(grep -o 'mt1 leaves the tiling: [a-z ()]*' /out/desk3.log | tail -n 1))" \
	|| fail "no reason logged for the float"
kill $t1pid $t2pid 2>/dev/null; wait $t2pid 2>/dev/null

# 10. a program's own maximise, pressed by a hand (a press on it asks for
# it): opened out; asked for by itself: refused; closed up, back in its tile.
# A drag of a heading with another button: back in the tiling too. An edge
# pulled past the allowance does not jump by it.
mgo "$pC" 3
md pointer $pC; sleep 0.3; mtc mu1 usermax; mup mu1; mtc mu2 ssd; mup mu2; sleep 3; u2pid=$!
u1pid=$(pgrep -f "rr-tile-client mu1" | head -n 1)
[ "$(fld "$(mj mu1)" tiled)" = true ] || fail "mu1 not tiled: $(mj mu1)"
u0=$(mbox mu1)
kill -ALRM $u1pid; sleep 2
s=$(mj mu1)
[ "$(fld "$s" tiled)" = true ] && [ "$(fld "$s" maximized)" = false ] \
	&& pass "a tiled program asking by itself to be opened out: refused" || fail "spontaneous maximize: $s"
md pointer $(mmid mu1); sleep 0.5; md button left click; sleep 2.5
s=$(mj mu1)
[ "$(fld "$s" maximized)" = true ] && [ "$(fld "$s" w)" = 1280 ] \
	&& pass "its own maximise pressed by a hand: opened out" || fail "user maximize: $s"
md pointer $(mmid mu1); sleep 0.5; md button left click; sleep 2.5
s=$(mj mu1)
[ "$(fld "$s" maximized)" = false ] && [ "$(fld "$s" tiled)" = true ] && [ "$(mbox mu1)" = "$u0" ] \
	&& pass "... and closed up again by a press: back in its tile ($u0)" || fail "user unmaximize: $s (was $u0)"
b2=$(mbox mu2); h=$(mhead mu2); hx=${h% *}; hy=${h#* }
md pointer $hx $hy; sleep 0.2; md button middle down
for k in 1 2 3 4 5 6; do md pointer $((hx - k * 15)) $((hy + k * 10)); sleep 0.05; done
md button middle up; sleep 2
[ "$(fld "$(mj mu2)" tiled)" = true ] && [ "$(mbox mu2)" = "$b2" ] \
	&& pass "a heading dragged with the middle button: back in its tile" || fail "middle-button drag: $(mj mu2)"
s=$(mj mu2); ex=$(( $(fld "$s" x) + 1 )); ey=$(( $(fld "$s" y) + $(fld "$s" h) / 2 )); w0=$(fld "$s" w)
md pointer $ex $ey; sleep 0.2; md button left down
for k in 1 2 3 4 5 6; do md pointer $((ex - k * 10)) $ey; sleep 0.05; done
md button left up; sleep 2
s=$(mj mu2); dw=$(( $(fld "$s" w) - w0 ))
[ "$(fld "$s" floating)" = true ] && [ $dw -gt 0 ] && [ $dw -lt 60 ] \
	&& pass "an edge pulled 60 px: floats, grown by what is past the allowance ($dw px)" \
	|| fail "edge pull: grew $dw, $s"
kill $u1pid $u2pid 2>/dev/null; wait $u2pid 2>/dev/null; sleep 1

# 9. a stack's home screen: Super+N shows a stack with sheets in it on the
# screen it lives on, not on the one the pointer is on; an empty one opens
# where you are; bringworkspace takes one here, and makes it at home here;
# its home unplugged, it opens where you are
mfront() { mq | grep -o '{"title":"[a-z0-9]*"[^}]*"focused":true' | sed 's/{"title":"\([a-z0-9]*\)".*/\1/'; }
mgo "$pA" 4
md pointer $pA; sleep 0.3; mtc mh4; mup mh4; sleep 2; h4pid=$!
mgo "$pA" 8
a0=$(mscr HEADLESS-1); c0=$(mscr HEADLESS-3)
[ "$(fld "$(mj mh4)" hidden)" = true ] || fail "stack 4 not put out of sight: $(mj mh4)"
mgo "$pC" 4
[ "$(mscr HEADLESS-1)" = 4 ] && [ "$(mscr HEADLESS-3)" = "$c0" ] && on mh4 HEADLESS-1 \
	&& [ "$(fld "$(mj mh4)" hidden)" = false ] && [ "$(mfront)" = mh4 ] \
	&& pass "workspace 4 from C: shown on A, its home (C still shows $c0), the keys on A" \
	|| fail "home screen: A $(mscr HEADLESS-1) C $(mscr HEADLESS-3) (was $a0 / $c0), front [$(mfront)], $(mj mh4)"
mgo "$pC" 7
[ "$(mscr HEADLESS-3)" = 7 ] && [ "$(mscr HEADLESS-1)" = 4 ] \
	&& pass "an empty stack (7) from C: opens on C" || fail "empty stack 7: $(mq | grep -o '"screens":[^]]*]')"
md pointer $pC; sleep 0.3; md bringworkspace 4; sleep 2
[ "$(mscr HEADLESS-3)" = 4 ] && on mh4 HEADLESS-3 && [ "$(mfront)" = mh4 ] \
	&& pass "bringworkspace 4 on C: stack 4 here, with the keys" \
	|| fail "bringworkspace: $(mq | grep -o '"screens":[^]]*]') $(mj mh4)"
mgo "$pC" 9; mgo "$pA" 4
[ "$(mscr HEADLESS-3)" = 4 ] && on mh4 HEADLESS-3 \
	&& pass "... and at home on C now: workspace 4 from A shows it on C" \
	|| fail "home after bringworkspace: $(mq | grep -o '"screens":[^]]*]') $(mj mh4)"
mgo "$pC" 9
# (desk --ctl unplug: a headless screen only, for this)
XDG_RUNTIME_DIR="$m_rt" WAYLAND_DISPLAY="$m_wd" desk --ctl unplug HEADLESS-3 >/dev/null 2>&1; sleep 3
mq | grep -q '"name":"HEADLESS-3"' && fail "HEADLESS-3 not unplugged"
mgo "$pA" 4
[ "$(mscr HEADLESS-1)" = 4 ] && on mh4 HEADLESS-1 && [ "$(fld "$(mj mh4)" hidden)" = false ] \
	&& pass "its home screen unplugged: workspace 4 opens where you are (A)" \
	|| fail "home unplugged: $(mq | grep -o '"screens":[^]]*]') $(mj mh4)"
kill $h4pid 2>/dev/null; wait $h4pid 2>/dev/null

kill "$m_pid" 2>/dev/null; wait "$m_pid" 2>/dev/null
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk3.log | grep -q '^0$' \
	&& pass "three screens: no crash in the log" || fail "three screens: crash in desk3.log"
# ---- end three screens ----
# ---- rr/fsfix: the whole screen and back keeps a window on its screen ----
# The owner's three screens: the desk's 2560x1440 at 0,0, the laptop's
# 1920x1080 at 2560,360, and one stood up (transform 90) at 4480,-1120. A
# window in the right half of a screen, back from the whole screen, is still
# the whole screen's size until it draws itself again: its middle was on the
# next screen right, and the tiling laid it out there ("full screen then
# quitting it still moves the app to the other screen", 2026-11-29). Each
# screen, tiled and loose, asked by the program (a Wayland one; an X11 one
# under Xwayland) and by DEsk's key: back on its screen, in its stack, where it was.
f_rt=/tmp/xdgfs; f_cfg=/tmp/cfgfs
rm -rf "$f_rt" "$f_cfg"; mkdir -p "$f_rt" "$f_cfg/desk"; chmod 700 "$f_rt"
cat > "$f_cfg/desk/shell.conf" <<'FEOF'
terminal_style = plain
focus_follows_mouse = yes
lights_at_login = no
weather = no
tiling = yes
tiling_layout = master
tiling_ratio = 0.55
tiling_gap = 6
graphics = low
ui_style = redronin
bind_defaults = redronin
workspaces_per_screen = yes
workspace_screen = 1 HEADLESS-1
workspace_screen = 2 HEADLESS-2
workspace_screen = 3 HEADLESS-3
sleep_plugged = never
FEOF
cat > "$f_cfg/desk/displays.conf" <<'FEOF'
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
FEOF
env -u WAYLAND_DISPLAY -u DISPLAY -u DESK_SESSION XDG_RUNTIME_DIR="$f_rt" XDG_CONFIG_HOME="$f_cfg" \
	WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=3 DESK_ALLOW_MULTIPLE=1 DESK_NO_GPU=1 \
	desk > /out/desk-fs.log 2>&1 &
f_pid=$!
i=0; while ! grep -q 'the desk is up' /out/desk-fs.log 2>/dev/null && [ $i -lt 240 ]; do sleep 0.5; i=$((i + 1)); done
sleep 3
f_wd=$(ls "$f_rt"/desk-*.ctl 2>/dev/null | head -n 1); f_wd=${f_wd##*/desk-}; f_wd=${f_wd%.ctl}
fc() { env -u DISPLAY XDG_RUNTIME_DIR="$f_rt" WAYLAND_DISPLAY="$f_wd" desk-ctl "$@"; }
fd() { fc do "$@" >/dev/null 2>&1; }
fj() { fc query | grep -o "{\"title\":\"$1\"[^}]*}"; }
fbox() { s=$(fj "$1"); echo "$(fld "$s" x),$(fld "$s" y),$(fld "$s" w),$(fld "$s" h)"; }
fscr() { fj "$1" | sed -n 's/.*"screen":"\([^"]*\)".*/\1/p'; }
fup() { i=0; while ! fj "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
f_xc=/work/build-docker/rr-x11-dialog-client
[ -x "$f_xc" ] || f_xc=$(command -v rr-x11-dialog-client || echo rr-x11-dialog-client)
f_xd=$(grep -o 'DISPLAY=:[0-9]*' /out/desk-fs.log | head -n 1 | cut -d= -f2)
# a window titled $2 of kind $1 (wl, x11): its pid in f_cpid
fspawn() {
	if [ "$1" = x11 ]; then
		( exec env -u WAYLAND_DISPLAY DISPLAY="$f_xd" "$f_xc" "$2" >/dev/null 2>&1 ) &
	else
		( exec env XDG_RUNTIME_DIR="$f_rt" WAYLAND_DISPLAY="$f_wd" "$tc" "$2" >/dev/null 2>&1 ) &
	fi
	f_cpid=$!
}
f_kinds=wl
if [ -n "$f_xd" ] && [ -x "$f_xc" ]; then f_kinds="wl x11"; else echo "     (rr/fsfix: no Xwayland here: the X11 window not tried)"; fi
[ -n "$f_wd" ] || fail "rr/fsfix: the desk of three screens did not come up"
for kind in $f_kinds; do
	# A, its pointer; the one it is put on meanwhile; the screen's name
	for scr in "A 1280 720 3520 900 HEADLESS-1" "B 3520 900 5200 100 HEADLESS-2" "C 5200 100 1280 720 HEADLESS-3"; do
		set -- $scr
		n="fs$kind$1"
		fd pointer $2 $3; sleep 0.4
		fspawn $kind "${n}o"; o_pid=$f_cpid; fup "${n}o"; sleep 1
		fspawn $kind "$n"; w_pid=$f_cpid; fup "$n"; sleep 2
		for mode in tiled loose; do
			if [ $mode = loose ]; then
				s=$(fj "$n"); fd pointer $(( $(fld "$s" x) + 40 )) $(( $(fld "$s" y) + 40 )); sleep 0.3
				fd float; sleep 1.5
			fi
			for how in program key; do
				s=$(fj "$n"); b0=$(fbox "$n"); s0=$(fscr "$n"); w0=$(fld "$s" workspace); t0=$(fld "$s" tiled)
				if [ $how = program ]; then
					fd pointer $4 $5; sleep 0.3
					kill -HUP $w_pid; sleep 2; sf=$(fj "$n"); kill -HUP $w_pid; sleep 2
				else
					fd pointer $(( $(fld "$s" x) + 40 )) $(( $(fld "$s" y) + 60 )); sleep 0.4
					fd fullscreen; sleep 2; sf=$(fj "$n"); fd fullscreen; sleep 2
				fi
				s=$(fj "$n")
				[ "$(fld "$sf" fullscreen)" = true ] && [ "$(fld "$s" fullscreen)" = false ] \
					&& [ "$s0" = "$6" ] && [ "$(fscr "$n")" = "$6" ] && [ "$(fbox "$n")" = "$b0" ] \
					&& [ "$(fld "$s" workspace)" = "$w0" ] && [ "$(fld "$s" tiled)" = "$t0" ] \
					&& pass "rr/fsfix: $kind on $1, $mode, the whole screen asked by the $how and back: on $6 where it was ($b0)" \
					|| fail "rr/fsfix: $kind on $1, $mode, by the $how: was $s0 $b0 stack $w0 tiled $t0; whole screen $(fld "$sf" fullscreen); back on $(fscr "$n") $(fbox "$n") stack $(fld "$s" workspace) tiled $(fld "$s" tiled)"
			done
		done
		kill $w_pid $o_pid 2>/dev/null; wait $w_pid $o_pid 2>/dev/null; sleep 1
	done
done
kill "$f_pid" 2>/dev/null; wait "$f_pid" 2>/dev/null
# ---- end rr/fsfix ----
# ---- rr/tile2: a window moved every way a hand moves one, and the tiling
# still whole after each: every tiled sheet in a tile, none over another, no
# holes, nothing floating that was not floated, the order where it was put.
# Three screens, A (1280x720) | B (960x540, lower) | C (1280x720 turned a
# quarter: 720 wide, 1280 tall); a desk of its own ----
t_rt=/tmp/xdgt2; t_cfg=/tmp/cfgt2
rm -rf "$t_rt" "$t_cfg"; mkdir -p "$t_rt" "$t_cfg/desk"; chmod 700 "$t_rt"
cat > "$t_cfg/desk/shell.conf" <<'TEOF'
focus_follows_mouse = yes
lights_at_login = no
weather = no
tiling = yes
tiling_gap = 8
graphics = low
ui_style = redronin
bind_defaults = redronin
workspaces_per_screen = yes
heading_double_click = maximize
float_snap = corners
sleep_plugged = never
rule = app_id:^kitty-float$ , float, size 960x600, center
TEOF
cat > "$t_cfg/desk/displays.conf" <<'TEOF'

set = HEADLESS-1 + HEADLESS-2 + HEADLESS-3
screen = HEADLESS-1
enabled = yes
mode = 1280x720@60.000 custom
position = 0,0
transform = normal
screen = HEADLESS-2
enabled = yes
mode = 960x540@60.000 custom
position = 1280,180
transform = normal
screen = HEADLESS-3
enabled = yes
mode = 1280x720@60.000 custom
position = 2240,0
transform = 90
TEOF
env -u WAYLAND_DISPLAY XDG_RUNTIME_DIR="$t_rt" XDG_CONFIG_HOME="$t_cfg" WLR_BACKENDS=headless \
	WLR_HEADLESS_OUTPUTS=3 DESK_ALLOW_MULTIPLE=1 desk > /out/desk-tile2.log 2>&1 &
t_pid=$!
i=0; while ! ls "$t_rt"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
t_wd=$(ls "$t_rt"/desk-*.ctl 2>/dev/null | head -n 1); t_wd=${t_wd##*/desk-}; t_wd=${t_wd%.ctl}
tq() { XDG_RUNTIME_DIR="$t_rt" WAYLAND_DISPLAY="$t_wd" desk-ctl query; }
td() { XDG_RUNTIME_DIR="$t_rt" WAYLAND_DISPLAY="$t_wd" desk-ctl do "$@" >/dev/null 2>&1; }
tj() { tq | grep -o "{\"title\":\"$1\"[^}]*}"; }
tup() { i=0; while ! tj "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
t_pids=""
topen() { td pointer $1 $2; sleep 0.3; shift 2; for t in "$@"; do
	XDG_RUNTIME_DIR="$t_rt" WAYLAND_DISPLAY="$t_wd" "$tc" "$t" ssd >/dev/null 2>&1 &
	t_pids="$t_pids $!"; tup "$t"; sleep 0.5; done; sleep 1.5; }
thead() { s=$(tj "$1"); echo "$(( $(fld "$s" x) + $(fld "$s" w) / 2 )) $(( $(fld "$s" y) + 20 ))"; }
tmid() { s=$(tj "$1"); echo "$(( $(fld "$s" x) + $(fld "$s" w) / 2 )) $(( $(fld "$s" y) + $(fld "$s" h) / 2 ))"; }
# tdrag BUTTON X0 Y0 X1 Y1: pressed, carried there in ten steps, let go
tdrag() { td pointer $2 $3; sleep 0.3; td button $1 down
	for k in 1 2 3 4 5 6 7 8 9 10; do td pointer $(( $2 + k * ($4 - $2) / 10 )) $(( $3 + k * ($5 - $3) / 10 )); sleep 0.05; done
	sleep 0.2; td button $1 up; sleep 1.8; }
# the tiled sheets on a screen, in the tiling's order
tord() { tq | grep -o '{"title":"[a-z0-9]*"[^}]*}' | grep "\"screen\":\"$1\"" | grep '"tiled":true' \
	| grep '"seen":true' | sed 's/{"title":"\([a-z0-9]*\)".*"seq":\([0-9]*\).*/\2 \1/' | sort -n \
	| cut -d' ' -f2 | tr '\n' ' ' | sed 's/ $//'; }
tfocus() { td pointer $(tmid "$1"); sleep 0.5; }
# whole: no tiled sheet off its screen or over another, the tiles covering
# their box (93%) and that box most of the screen (80%), and nothing seen
# loose but the sheets named (FLOATING, a comma list)
twhole() { tq | grep -o '{"title":"[a-z0-9]*"[^}]*}' | grep '"seen":true' | grep '"hidden":false' \
	| sed 's/{"title":"\([a-z0-9]*\)".*"screen":"\([A-Z0-9-]*\)".*"x":\([-0-9]*\),"y":\([-0-9]*\),"w":\([0-9]*\),"h":\([0-9]*\),"tiled":\([a-z]*\).*"fullscreen":\([a-z]*\),"maximized":\([a-z]*\).*/\1 \2 \3 \4 \5 \6 \7 \8 \9/' \
	| awk -v fl=",$1," '
	BEGIN { sx["HEADLESS-1"]=0; sy["HEADLESS-1"]=0; sw["HEADLESS-1"]=1280; sh["HEADLESS-1"]=720
		sx["HEADLESS-2"]=1280; sy["HEADLESS-2"]=180; sw["HEADLESS-2"]=960; sh["HEADLESS-2"]=540
		sx["HEADLESS-3"]=2240; sy["HEADLESS-3"]=0; sw["HEADLESS-3"]=720; sh["HEADLESS-3"]=1280 }
	{ if ($7 != "true") { if (index(fl, "," $1 ",") == 0 && $8 != "true" && $9 != "true") bad = bad " " $1 "-loose"; next }
	  n++; t[n]=$1; s[n]=$2; x[n]=$3; y[n]=$4; w[n]=$5; h[n]=$6 }
	END { for (i = 1; i <= n; i++) {
		if (x[i] < sx[s[i]] - 1 || y[i] < sy[s[i]] - 1 || x[i] + w[i] > sx[s[i]] + sw[s[i]] + 1 \
			|| y[i] + h[i] > sy[s[i]] + sh[s[i]] + 1) bad = bad " " t[i] "-off-its-screen"
		for (j = i + 1; j <= n; j++) if (s[i] == s[j]) {
			ox = (x[i]+w[i] < x[j]+w[j] ? x[i]+w[i] : x[j]+w[j]) - (x[i] > x[j] ? x[i] : x[j])
			oy = (y[i]+h[i] < y[j]+h[j] ? y[i]+h[i] : y[j]+h[j]) - (y[i] > y[j] ? y[i] : y[j])
			if (ox > 2 && oy > 2) bad = bad " " t[i] "-over-" t[j] }
		k = s[i]; a[k] += w[i] * h[i]
		if (!(k in x0) || x[i] < x0[k]) x0[k] = x[i]; if (!(k in y0) || y[i] < y0[k]) y0[k] = y[i]
		if (x[i] + w[i] > x1[k]) x1[k] = x[i] + w[i]; if (y[i] + h[i] > y1[k]) y1[k] = y[i] + h[i] }
	  for (k in a) { bb = (x1[k] - x0[k]) * (y1[k] - y0[k])
		if (a[k] < 0.93 * bb || bb < 0.8 * sw[k] * sh[k]) bad = bad " " k "-has-holes" }
	  if (bad != "") { print "not whole:" bad; exit 1 } }'; }
# tok NAME [FLOATING]: the check after each move, whole and said so
tok() { why=$(twhole "$2"); [ -z "$why" ] && pass "tile2: $1: whole (A: $(tord HEADLESS-1) | B: $(tord HEADLESS-2) | C: $(tord HEADLESS-3))" \
	|| fail "tile2: $1: $why (A: $(tord HEADLESS-1) | B: $(tord HEADLESS-2) | C: $(tord HEADLESS-3))"; }
sleep 5
topen 640 400 a1 a2 a3; topen 1760 450 b1 b2; topen 2600 640 c1 c2 c3
[ "$(tord HEADLESS-1)" = "a1 a2 a3" ] && [ "$(tord HEADLESS-2)" = "b1 b2" ] && [ "$(tord HEADLESS-3)" = "c1 c2 c3" ] \
	&& pass "tile2: three screens, one turned, three, two and three sheets" \
	|| fail "tile2: set out: A $(tord HEADLESS-1) | B $(tord HEADLESS-2) | C $(tord HEADLESS-3)"
tok "laid out"
# the preset's rule for kitty --class kitty-float: matched by the window's own
# app_id (it has no desktop file; rules matched the desktop id alone)
td pointer 640 400; sleep 0.3
XDG_RUNTIME_DIR="$t_rt" WAYLAND_DISPLAY="$t_wd" "$tc" kf ssd app=kitty-float >/dev/null 2>&1 &
kf_pid=$!; tup kf; sleep 2
s=$(tj kf)
[ "$(fld "$s" floating)" = true ] && [ "$(fld "$s" tiled)" = false ] && [ "$(tord HEADLESS-1)" = "a1 a2 a3" ] \
	&& pass "tile2: rule app_id:^kitty-float\$ floats a window whose app_id is kitty-float" \
	|| fail "tile2: kitty-float rule: $s"
tok "a kitty-float window up" kf
kill $kf_pid 2>/dev/null; wait $kf_pid 2>/dev/null; sleep 1.5
# 1. by the heading, on its own screen: let go over another, the two change places
tdrag left $(thead a1) $(tmid a3)
[ "$(tord HEADLESS-1)" = "a3 a2 a1" ] && pass "tile2: heading (left) onto another: they change places" \
	|| fail "tile2: heading onto another: A $(tord HEADLESS-1)"
tok "heading drag (left button)"
tdrag middle $(thead a2) $(tmid a3)
[ "$(tord HEADLESS-1)" = "a2 a3 a1" ] && pass "tile2: heading (middle button) onto another: they change places" \
	|| fail "tile2: middle button: A $(tord HEADLESS-1)"
tok "heading drag (middle button)"
tdrag right $(thead a3) $(tmid a2)
[ "$(tord HEADLESS-1)" = "a3 a2 a1" ] && pass "tile2: heading (right button) onto another: they change places" \
	|| fail "tile2: right button: A $(tord HEADLESS-1)"
tok "heading drag (right button)"
s=$(tj a1); tdrag left $(thead a1) $(( $(fld "$s" x) + 40 )) $(( $(fld "$s" y) + 120 ))
[ "$(tord HEADLESS-1)" = "a3 a2 a1" ] && pass "tile2: let go in its own tile: back in it" || fail "tile2: own tile: A $(tord HEADLESS-1)"
tok "dropped in its own tile"
s=$(tj a2); tdrag left $(thead a1) $(( $(fld "$s" x) - 4 )) $(( $(fld "$s" y) + 100 ))
[ "$(tord HEADLESS-1)" = "a3 a2 a1" ] && pass "tile2: let go in the gap between tiles: back in its tile" || fail "tile2: gap: A $(tord HEADLESS-1)"
tok "dropped in a gap"
tdrag left $(thead a2) 20 300
tok "dropped at the left edge, over a tile"
# 2. by the heading onto another screen: into the place of the one let go on, which moves one on
tdrag left $(thead b1) $(tmid a2)
case " $(tord HEADLESS-1) " in *" b1 a2 "*) [ "$(tord HEADLESS-2)" = b2 ] \
	&& pass "tile2: heading drag from B onto a2 on A: b1 in a2's place ($(tord HEADLESS-1)), B closed up" \
	|| fail "tile2: B after: $(tord HEADLESS-2)";; *) fail "tile2: b1 onto a2: A $(tord HEADLESS-1)";; esac
[ "$(fld "$(tj b1)" workspace)" = 1 ] && pass "tile2: ... and in A's stack" || fail "tile2: b1 stack: $(tj b1)"
tok "heading drag B -> A"
tdrag left $(thead c1) $(tmid b2)
[ "$(tord HEADLESS-2)" = "c1 b2" ] && [ "$(tord HEADLESS-3)" = "c2 c3" ] \
	&& pass "tile2: from the turned screen C onto b2 on B: in its place, C closed up" \
	|| fail "tile2: c1 onto b2: B $(tord HEADLESS-2) C $(tord HEADLESS-3)"
tok "heading drag C (turned) -> B"
# 3. Super and the left button: onto another's tile, the same; on its own screen, they change places
tdrag super+left $(tmid a3) $(tmid c2)
[ "$(tord HEADLESS-3)" = "a3 c2 c3" ] && pass "tile2: Super drag from A onto c2 on C: in c2's place" \
	|| fail "tile2: Super drag onto c2: C $(tord HEADLESS-3)"
tok "Super drag A -> C"
tdrag super+left $(tmid b2) $(tmid c1)
[ "$(tord HEADLESS-2)" = "b2 c1" ] && pass "tile2: Super drag on its own screen: they change places" \
	|| fail "tile2: Super drag swap: B $(tord HEADLESS-2)"
tok "Super drag on B"
tdrag left $(thead c3) $(tmid a3)
[ "$(tord HEADLESS-3)" = "c3 c2 a3" ] && pass "tile2: heading drag on the turned screen: they change places" \
	|| fail "tile2: turned screen swap: C $(tord HEADLESS-3)"
tok "heading drag on C (turned)"
# 4. while another glides: a layout given and a sheet dragged at once
td layout dwindle; tdrag left $(thead a1) $(tmid b1)
tok "dragged while the others glide"
td layout master; sleep 1.5
# 5. by the keys: across a screen, into the tiling beside the one that way
A0=$(tord HEADLESS-1)
tfocus a1; td move left; td move left; sleep 1.5
tok "move left twice on A"
tfocus c2; td move right; sleep 0.2
[ "$(fld "$(tj c2)" kb_mark)" = true ] && pass "tile2: moved by the keys: its tile ringed" || fail "tile2: no ring: $(tj c2)"
sleep 1.5; tok "move right at the right of C (no screen there)"
[ "$(fld "$(tj c2)" kb_mark)" = false ] && pass "tile2: ... and the ring gone a moment after (no Super held)" || fail "tile2: ring stays: $(tj c2)"
s=$(tord HEADLESS-1); last=${s##* }
tfocus "$last"; td move right; sleep 1.8
[ "$(tord HEADLESS-2 | cut -d' ' -f1)" = "$last" ] && [ "$(fld "$(tj "$last")" workspace)" = 2 ] \
	&& pass "tile2: move right from A's right column: first on B, in B's stack" \
	|| fail "tile2: move right A->B: A $(tord HEADLESS-1) B $(tord HEADLESS-2) $(tj "$last")"
tok "move right A -> B"
td move left; sleep 1.8
[ "$(tord HEADLESS-1 | grep -c "$last")" = 1 ] && pass "tile2: move left from B's master: back on A" \
	|| fail "tile2: move left B->A: A $(tord HEADLESS-1) B $(tord HEADLESS-2)"
s=$(tj "$last"); [ $(( $(fld "$s" x) + $(fld "$s" w) )) -ge 1260 ] \
	&& pass "tile2: ... at A's right edge, the side it came in by" || fail "tile2: arrived on A away from its right edge: $s"
tok "move left B -> A"
td movetoscreen right; sleep 1.8
case " $(tord HEADLESS-2) " in *" $last "*) [ "$(fld "$(tj "$last")" workspace)" = 2 ] \
	&& pass "tile2: movetoscreen right: tiled on B, in B's stack (it was laid back on A)" \
	|| fail "tile2: movetoscreen stack: $(tj "$last")";; *) fail "tile2: movetoscreen right: A $(tord HEADLESS-1) B $(tord HEADLESS-2)";; esac
tok "movetoscreen right"
s=$(tord HEADLESS-2); tfocus "${s##* }"; td move right; sleep 1.8
case " $(tord HEADLESS-3) " in *" ${s##* } "*) pass "tile2: move right from B's right: onto the turned screen C";;
	*) fail "tile2: move right B->C: B $(tord HEADLESS-2) C $(tord HEADLESS-3)";; esac
s2=$(tj "${s##* }"); [ "$(fld "$s2" x)" -le 2260 ] \
	&& pass "tile2: ... at C's left edge, the side it came in by" || fail "tile2: arrived on C away from its left edge: $s2"
tok "move right B -> C (turned)"
td movetoscreen down; sleep 1; tok "movetoscreen down (no screen there)"
tfocus c3; td movetoworkspace 5; sleep 1.8; tok "movetoworkspace 5"
td workspace 3; sleep 1.8; tok "back to stack 3"
# 6. floating by the keys: stepped, a little, snapped, and back into the tiling with one key
tfocus a1; td float; sleep 1.5
s0=$(tj a1); td move right; sleep 0.3; s1=$(tj a1); td move down 8; sleep 0.3; s2=$(tj a1)
dx=$(( $(fld "$s1" x) - $(fld "$s0" x) )); dy=$(( $(fld "$s2" y) - $(fld "$s1" y) ))
[ "$dx" -ge 30 ] && [ "$dx" -le 50 ] && [ "$dy" -ge 5 ] && [ "$dy" -le 10 ] && [ "$(fld "$s2" tiled)" = false ] \
	&& pass "tile2: floating, move right goes 40 pt ($dx px), move down 8 a little ($dy px)" \
	|| fail "tile2: floating steps: dx $dx dy $dy $s2"
tok "floating a1 moved by steps" a1
td snap left; sleep 1.5; [ "$(fld "$(tj a1)" snapped)" = -1 ] && pass "tile2: floating: snap left lays it on the half" || fail "tile2: snap left: $(tj a1)"
td snap up; sleep 1.5; [ "$(fld "$(tj a1)" maximized)" = true ] && pass "tile2: snap up opens it out" || fail "tile2: snap up: $(tj a1)"
td float; sleep 1.8
[ "$(fld "$(tj a1)" tiled)" = true ] && [ "$(fld "$(tj a1)" maximized)" = false ] \
	&& pass "tile2: float again, opened out: back in the tiling with the one key" || fail "tile2: retile: $(tj a1)"
tok "float toggled back"
# 6b. opened out from the tiling by a double click on its heading (not floating): the float
# key puts it back into its tile in one press, not floating and opened out
A0=$(tord HEADLESS-1); s=$(tord HEADLESS-1); mx=${s%% *}
td pointer $(thead "$mx"); sleep 0.3; td button left click 2; sleep 1.8
[ "$(fld "$(tj "$mx")" maximized)" = true ] || fail "tile2: double click did not open $mx out: $(tj "$mx")"
td float; sleep 1.8
s=$(tj "$mx")
[ "$(fld "$s" tiled)" = true ] && [ "$(fld "$s" maximized)" = false ] && [ "$(fld "$s" floating)" = false ] \
	&& [ "$(tord HEADLESS-1)" = "$A0" ] \
	&& pass "tile2: opened out by a double click, the float key: back in its own tile ($A0)" \
	|| fail "tile2: float key on an opened-out tiled sheet: A $(tord HEADLESS-1) (was $A0) $s"
tok "opened out, then the float key"
# 7. sized by the keys: a tiled sheet's Super+Ctrl+arrows size its split, and it stays tiled
tfocus a1; r0=$(tq | grep -o '"ratio":[0-9.]*' | cut -d: -f2); w0=$(fld "$(tj a1)" w)
td snap right; sleep 1.5; w1=$(fld "$(tj a1)" w)
[ "$(fld "$(tj a1)" tiled)" = true ] && [ "$w1" != "$w0" ] \
	&& pass "tile2: snap right on a tiled sheet sizes its split ($w0 -> $w1 px wide), tiled still" \
	|| fail "tile2: tiled snap right: $w0 -> $w1, $(tj a1)"
tok "tiled sheet sized by the keys"
XDG_RUNTIME_DIR="$t_rt" WAYLAND_DISPLAY="$t_wd" desk-ctl binds > /out/tile2-binds.txt 2>/dev/null
[ "$(awk '{print $1}' /out/tile2-binds.txt | sort | uniq -d | wc -l)" = 0 ] && pass "tile2: no key bound twice ($(wc -l < /out/tile2-binds.txt) binds)" \
	|| fail "tile2: keys bound twice: $(awk '{print $1}' /out/tile2-binds.txt | sort | uniq -d | tr '\n' ' ')"
tfocus a2; td move right; sleep 0.6; XDG_RUNTIME_DIR="$t_rt" WAYLAND_DISPLAY="$t_wd" grim /out/tile2-ring.png 2>/dev/null && echo "     picture: tile2-ring.png"
for p in $t_pids; do kill $p 2>/dev/null; done
kill "$t_pid" 2>/dev/null; wait "$t_pid" 2>/dev/null
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk-tile2.log | grep -q '^0$' \
	&& pass "tile2: no crash in the log" || fail "tile2: crash in desk-tile2.log"
# ---- end rr/tile2 ----
# ---- end rr/tiling ----
# ---- rr/dialogs: a dialog comes up at once, in the middle of its window on
# its window's screen, with the keys; closed, the keys go straight back; a
# menu is seen on the frame after it commits. Two screens, A (the desk's) and
# B beside it; the window on B, the pointer on A when the dialog comes. A
# desk of its own (DESK_PROFILE_MAPS logs when each was seen and ready) ----
d_rt=/tmp/xdgd; d_cfg=/tmp/cfgd
rm -rf "$d_rt" "$d_cfg"; mkdir -p "$d_rt" "$d_cfg/desk"; chmod 700 "$d_rt"
cat > "$d_cfg/desk/shell.conf" <<'DEOF'
terminal_style = plain
lights_at_login = no
weather = no
tiling = yes
graphics = low
ui_style = redronin
bind_defaults = redronin
motion = swift
focus_follows_mouse = yes
rule = title:^tqdlg$ , tile
DEOF
cat > "$d_cfg/desk/displays.conf" <<'DEOF'

set = HEADLESS-1 + HEADLESS-2
screen = HEADLESS-1
enabled = yes
mode = 1280x720@60.000 custom
position = 0,0
transform = normal
screen = HEADLESS-2
enabled = yes
mode = 1280x720@60.000 custom
position = 1280,0
transform = normal
DEOF
env -u WAYLAND_DISPLAY XDG_RUNTIME_DIR="$d_rt" XDG_CONFIG_HOME="$d_cfg" WLR_BACKENDS=headless \
	WLR_HEADLESS_OUTPUTS=2 DESK_ALLOW_MULTIPLE=1 DESK_PROFILE_MAPS=1 desk > /out/desk-dialogs.log 2>&1 &
d_pid=$!
i=0; while ! ls "$d_rt"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
d_wd=$(ls "$d_rt"/desk-*.ctl 2>/dev/null | head -n 1); d_wd=${d_wd##*/desk-}; d_wd=${d_wd%.ctl}
dq() { XDG_RUNTIME_DIR="$d_rt" WAYLAND_DISPLAY="$d_wd" desk-ctl query; }
dd() { XDG_RUNTIME_DIR="$d_rt" WAYLAND_DISPLAY="$d_wd" desk-ctl do "$@" >/dev/null 2>&1; }
dj() { dq | grep -o "{\"title\":\"$1\"[^}]*}"; }
dup() { i=0; while ! dj "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
dclick() { dd pointer $1 $2; sleep 0.3; dd button left down; dd button left up; sleep 1; }
ddrag() { dd pointer $1 $2; sleep 0.3; dd button super+left down
	for k in 1 2 3 4 5 6 7 8; do dd pointer $(($1 + k * $3 / 8)) $(($2 + k * $4 / 8)); sleep 0.05; done
	dd button super+left up; sleep 1.5; }
dbox() { s=$(dj "$1"); echo "$(fld "$s" x),$(fld "$s" y)"; }
dtop() { dq | grep -o '"title":"[a-z]*"' | tail -n 1 | sed 's/"title":"\(.*\)"/\1/'; }
dkeys() { dq | grep -o '"title":"[a-z]*"[^}]*"focused":true' | sed 's/"title":"\([a-z]*\)".*/\1/'; }
dink() { grep "rr-dialogs: paper for $1," /out/desk-dialogs.log | tail -n 1 | sed 's/.*, //'; }
i=0; while ! grep -q 'the desk is up' /out/desk-dialogs.log && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
dd pointer 1900 360; sleep 0.5
XDG_RUNTIME_DIR="$d_rt" WAYLAND_DISPLAY="$d_wd" "$tc" dpar ssd >/dev/null 2>&1 &
d_tc=$!
dup dpar; sleep 2
dd togglefloating; sleep 1.5   # (a loose sheet, to be dragged below)
dd pointer 300 300; sleep 0.5
kill -USR1 $d_tc; dup dpardlg; sleep 1.5
p=$(dj dpar); c=$(dj dpardlg)
px=$(fld "$p" x); py=$(fld "$p" y); pw=$(fld "$p" w); ph=$(fld "$p" h)
cx=$(fld "$c" x); cy=$(fld "$c" y); cw=$(fld "$c" w); ch=$(fld "$c" h)
dx=$(( (cx + cw / 2) - (px + pw / 2) )); dy=$(( (cy + ch / 2) - (py + ph / 2) ))
echo "$c" | grep -q '"screen":"HEADLESS-2"' && echo "$p" | grep -q '"screen":"HEADLESS-2"' \
	&& [ ${dx#-} -le 2 ] && [ ${dy#-} -le 2 ] \
	&& pass "a dialog in the middle of its window, on its window's screen ($cx,$cy ${cw}x$ch over $px,$py ${pw}x$ph)" \
	|| fail "dialog placement: dialog $c over $p (off by $dx,$dy)"
[ "$cw" -lt 500 ] && [ "$ch" -lt 280 ] && pass "the dialog is its own size, not offered one (${cw}x$ch)" \
	|| fail "dialog offered a size: ${cw}x$ch"
[ "$(fld "$c" focused)" = true ] && pass "the dialog has the keys" || fail "dialog keys: $c"
r=$(grep -o 'rr-dialogs: dpardlg ready after [0-9.]* ms, [0-9]* frames, has the keys' /out/desk-dialogs.log | head -n 1)
n=$(echo "$r" | sed -n 's/.*ms, \([0-9]*\) frames.*/\1/p')
[ -n "$n" ] && [ "$n" -le 3 ] && pass "seen and ready with the keys within 3 frames: ${r#rr-dialogs: }" \
	|| fail "dialog not ready within 3 frames: [$r]"
grep 'rr-dialogs: dpardlg' /out/desk-dialogs.log | head -n 2 | sed 's/^/     /'
# its window taken by the hand (Super) and moved: the dialog goes with it,
# and stays over it
ax=$(( px + 30 )); ay=$(( py + 30 ))
dd pointer $ax $ay; sleep 0.3; dd button super+left down
for k in 1 2 3 4 5 6 7 8; do dd pointer $((ax - k * 15)) $((ay + k * 8)); sleep 0.05; done
dd button super+left up; sleep 1.5
p1=$(dj dpar); c1=$(dj dpardlg)
mx=$(( $(fld "$p1" x) - px )); my=$(( $(fld "$p1" y) - py ))
kx=$(( $(fld "$c1" x) - cx )); ky=$(( $(fld "$c1" y) - cy ))
[ "$mx" -ne 0 ] && [ "$mx" = "$kx" ] && [ "$my" = "$ky" ] \
	&& pass "its window moved $mx,$my: the dialog with it ($kx,$ky)" \
	|| fail "dialog left behind: window moved $mx,$my, dialog $kx,$ky"
dq | grep -o '"title":"dpar[a-z]*"' | tail -n 1 | grep -q dpardlg \
	&& pass "the dialog stays over its window" || fail "dialog under its window: $(dq | grep -o '"title":"dpar[a-z]*"' | tr '\n' ' ')"
# not modal: the pointer going into its window (focus_follows_mouse) moves
# the keys there, as into any window
dd pointer 300 300; sleep 0.5
c=$(dj dpardlg); dclick $(( $(fld "$c" x) + 60 )) $(( $(fld "$c" y) + 60 ))
p=$(dj dpar); dd pointer $(( $(fld "$p" x) + 30 )) $(( $(fld "$p" y) + 50 )); sleep 1
[ "$(dkeys)" = dpar ] && pass "a dialog that is not modal: the pointer into its window takes the keys there" \
	|| fail "focus_follows_mouse into the window of a dialog that is not modal: keys $(dkeys)"
# moved by the hand itself, it goes its own way: its window moved again, it stays
c1=$(dj dpardlg); ddrag $(( $(fld "$c1" x) + 20 )) $(( $(fld "$c1" y) + 12 )) 40 30
c2=$(dbox dpardlg); p1=$(dj dpar)
ddrag $(( $(fld "$p1" x) + 30 )) $(( $(fld "$p1" y) + 30 )) -60 20
c3=$(dbox dpardlg); p2=$(dbox dpar)
[ "$c2" = "$c3" ] && [ "$p2" != "$(fld "$p1" x),$(fld "$p1" y)" ] && pass "a dialog moved by hand stays put as its window moves ($c3)" \
	|| fail "a dialog moved by hand followed its window: $c2 -> $c3 (window to $p2)"
# the dialog with the keys, then another window takes them: the dialog's
# window loses its ink too
c=$(dj dpardlg); dclick $(( $(fld "$c" x) + 60 )) $(( $(fld "$c" y) + 60 ))
[ "$(dink dpar)" = inked ] && pass "a dialog with the keys: its window keeps its heading inked" \
	|| fail "dialog's window not inked: $(dink dpar)"
XDG_RUNTIME_DIR="$d_rt" WAYLAND_DISPLAY="$d_wd" "$tc" dother ssd >/dev/null 2>&1 &
d_oc=$!; dup dother; sleep 1.5
[ "$(dkeys)" = dother ] && [ "$(dink dpar)" = plain ] && pass "keys to another window: the dialog's window is not left inked" \
	|| fail "ink: keys $(dkeys), dpar's paper $(dink dpar)"
kill $d_oc 2>/dev/null; wait $d_oc 2>/dev/null; sleep 1
# a dialog of a dialog; its window clicked: the window has the keys, and
# its dialogs come up over it, the deepest on top
c=$(dj dpardlg); dclick $(( $(fld "$c" x) + 60 )) $(( $(fld "$c" y) + 60 ))
kill -WINCH $d_tc; dup dparsub; sleep 1
[ "$(dkeys)" = dparsub ] && pass "a dialog's dialog has the keys" || fail "sub dialog keys: $(dkeys)"
p=$(dj dpar); dclick $(( $(fld "$p" x) + 30 )) $(( $(fld "$p" y) + 50 ))
[ "$(dtop)" = dparsub ] && [ "$(dkeys)" = dpar ] \
	&& pass "not modal, its window clicked: the window has the keys, the dialogs stay over it" \
	|| fail "clicked window: top $(dtop), keys $(dkeys); $(dq | grep -o '"title":"[a-z]*"' | tr '\n' ' ')"
dq | grep -o '"title":"dpar[a-z]*"' | tr '\n' ' ' | grep -q '"dpar" "title":"dpardlg" "title":"dparsub"' \
	&& pass "stacked window, dialog, dialog's dialog" || fail "stacking: $(dq | grep -o '"title":"dpar[a-z]*"' | tr '\n' ' ')"
s=$(dj dparsub); dclick $(( $(fld "$s" x) + 60 )) $(( $(fld "$s" y) + 60 ))
kill -WINCH $d_tc; sleep 1
[ "$(dkeys)" = dpardlg ] && pass "the dialog's dialog gone: the keys back to the dialog" || fail "after sub: $(dkeys)"
# closed: the keys back to its window at once, and no paper thrown
kill -USR1 $d_tc; sleep 1
p=$(dj dpar)
! dj dpardlg | grep -q . && [ "$(fld "$p" focused)" = true ] \
	&& pass "closed, the keys back to its window" || fail "after the dialog: $p"
g=$(grep -o 'rr-dialogs: dpardlg went in [0-9.]* ms, the keys to [a-z]*' /out/desk-dialogs.log | head -n 1)
echo "$g" | grep -q 'the keys to dpar$' && pass "${g#rr-dialogs: }" || fail "dialog going: [$g]"
# a menu (xdg_popup): seen on the frame after its first buffer
kill -URG $d_tc; sleep 1
m=$(grep -o 'rr-dialogs: a menu seen after [0-9.]* ms' /out/desk-dialogs.log | head -n 1)
ms=$(echo "$m" | sed -n 's/.*after \([0-9]*\).*/\1/p')
[ -n "$ms" ] && [ "$ms" -lt 50 ] && pass "a menu seen at once: ${m#rr-dialogs: }" || fail "menu: [$m]"
kill -URG $d_tc; sleep 0.5
kill $d_tc 2>/dev/null; wait $d_tc 2>/dev/null; sleep 1
# a modal dialog (xdg-dialog-v1): its window clicked, or the pointer going
# into it, leaves the keys with the dialog
dd pointer 300 300; sleep 0.3
XDG_RUNTIME_DIR="$d_rt" WAYLAND_DISPLAY="$d_wd" "$tc" dmod ssd modal >/dev/null 2>&1 &
d_md=$!; dup dmod; sleep 1.5
kill -USR1 $d_md; dup dmoddlg; sleep 1.5
p=$(dj dmod); dclick $(( $(fld "$p" x) + 30 )) $(( $(fld "$p" y) + 50 ))
[ "$(dkeys)" = dmoddlg ] && [ "$(dtop)" = dmoddlg ] \
	&& pass "a modal dialog (xdg-dialog-v1): its window clicked, the dialog keeps the keys" \
	|| fail "modal: keys $(dkeys), top $(dtop)"
dd pointer 1900 360; sleep 0.5; dd pointer $(( $(fld "$p" x) + 40 )) $(( $(fld "$p" y) + 60 )); sleep 1
[ "$(dkeys)" = dmoddlg ] && pass "the pointer into a modal dialog's window leaves it the keys" \
	|| fail "focus_follows_mouse took the keys from a modal dialog: $(dkeys)"
kill $d_md 2>/dev/null; wait $d_md 2>/dev/null; sleep 1
# a transient tiled by a rule is the tiling's: not moved by its window's delta
dd pointer 300 300; sleep 0.3
XDG_RUNTIME_DIR="$d_rt" WAYLAND_DISPLAY="$d_wd" "$tc" tq >/dev/null 2>&1 &
d_tq=$!; dup tq; sleep 1.5
kill -USR1 $d_tq; dup tqdlg; sleep 2
dd promote; sleep 2.5
t=$(dj tqdlg); p=$(dj tq)
tx=$(fld "$t" x); tw=$(fld "$t" w); qx=$(fld "$p" x); qw=$(fld "$p" w)
[ "$(fld "$t" tiled)" = true ] && [ "$tx" -ge 0 ] \
	&& { [ $((tx + tw)) -le "$qx" ] || [ $((qx + qw)) -le "$tx" ]; } \
	&& pass "a tiled transient stays in its tile as its window's tile moves ($tx+$tw beside $qx+$qw)" \
	|| fail "tiled transient: $t / $p"
kill $d_tq 2>/dev/null; wait $d_tq 2>/dev/null
kill "$d_pid" 2>/dev/null; wait "$d_pid" 2>/dev/null
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk-dialogs.log | grep -q '^0$' \
	&& pass "dialogs: no crash in the log" || fail "dialogs: crash in desk-dialogs.log"
# ---- end rr/dialogs ----

kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
[ ! -e "$ctl" ] && pass "socket removed at exit" || fail "socket left behind"
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk.log | grep -q '^0$' && pass "no crash in the log" || fail "crash in log"

# --- ISO: it ships only the system (packaging/redronin/iso) ---
isod=$(dirname "$0")/../../packaging/redronin/iso
b=$isod/build-iso.sh
after=$isod/calamares/modules/shellprocess_after.conf
grep -q 'configs/baseline "' "$b" && ! grep -q 'cp -r .*configs/releng ' "$b" \
	&& pass "ISO profile is archiso's baseline, not releng" || fail "ISO profile is not baseline"
pk=$(sed -n "/> \"\$p\/packages.x86_64\" <<'EOF'/,/^EOF$/p" "$b" | grep -v -e '^#' -e EOF)
bad=$(echo "$pk" | grep -x -E 'firefox|thunar|mousepad|blueman|network-manager-applet|mesa-utils|os-prober|nmap|testdisk|irssi|lynx|mc|clonezilla|open-vm-tools|reflector|zsh|grml-zsh-config')
[ -n "$pk" ] && [ -z "$bad" ] && pass "ISO package list ($(echo "$pk" | wc -l) names) has no apps or rescue tools" \
	|| fail "ISO package list: '${bad:-empty}'"
live=$(sed -n "/^# --- the live medium only/,/^EOF$/p" "$b" | grep -v -e '^#' -e EOF)
miss=""
for x in $live; do grep -q "pacman -Rns --noconfirm.* $x\\b" "$after" || miss="$miss $x"; done
[ -n "$live" ] && [ -z "$miss" ] && pass "the installer removes every live-only package ($(echo $live))" \
	|| fail "live-only packages left on the installed system:${miss:- (none listed)}"
grep -q 'userdel -r ronin' "$after" && grep -q 'rm -rf /etc/calamares' "$after" \
	&& grep -q "sed -i .*redronin.* /etc/pacman.conf" "$after" && grep -q 'pacman-key --init' "$after" \
	&& pass "the installer removes the live user, Calamares' settings, the local repo; makes the keyring" \
	|| fail "shellprocess_after misses a live-only piece"
u=$isod/calamares/modules/users.conf
grep -q '^doReusePassword: false' "$u" && grep -q '^  minLength: 8' "$u" \
	&& grep -q '^allowWeakPasswordsDefault: false' "$u" \
	&& pass "the installer: root's password not the user's, 8 characters at least, weak ones not by default" \
	|| fail "users.conf: $(grep -E 'doReuse|minLength|allowWeak' "$u" | tr '\n' ' ')"
! grep -q '^  - "-.*\(userdel -r ronin\|10-redronin-live\|20-redronin-live\)' "$after" \
	&& grep -q "! id ronin" "$after" && grep -q 'NOPASSWD' "$after" && grep -q 'Autologin' "$after" \
	&& pass "the live user, its sudo and its autologin go fatally, and are checked gone" \
	|| fail "shellprocess_after: the live user's removal is not fatal and checked"
grep -q 'policy drop' "$isod/airootfs/etc/nftables.conf" && echo "$pk" | grep -qx nftables \
	&& echo "$pk" | grep -qx zram-generator && [ -f "$isod/airootfs/etc/systemd/zram-generator.conf" ] \
	&& grep -q 'name: nftables' "$isod/calamares/modules/services-systemd.conf" \
	&& grep -q 'name: fstrim.timer' "$isod/calamares/modules/services-systemd.conf" \
	&& grep -q 'Storage=persistent' "$after" && grep -q 'SystemMaxUse=' "$after" \
	&& pass "firewall (default deny in), zram, fstrim and a kept, capped journal" \
	|| fail "ISO hardening: nftables / zram / fstrim / journal missing"
sk=$isod/airootfs/etc/skel/.config/desk
# (and its Super+Shift+M fold, which was there because btop had Super+M: Super+M folds again)
cmp -s "$sk/fuzzel.ini" "$isod/../fuzzel.ini" && ! grep -qE 'dolphin|chromium|btop|android-studio|SUPER\+SHIFT\+M' "$sk/shell.conf" \
	&& [ "$(grep -v '^#' "$sk/shell.conf" | grep -c .)" -eq "$(grep -v '^#' "$isod/../shell.conf" | grep -vcE 'dolphin|chromium|btop|android-studio|SUPER\+SHIFT\+M fold|^$')" ] \
	&& pass "the ISO's shell.conf is the workstation's, less the programs it does not ship" \
	|| fail "ISO skel shell.conf or fuzzel.ini drifted from packaging/redronin"
# --- end ISO ---
# ---- a session ended while the room is still being made (base bug: SIGFPE in
# room_build_now dividing by the films' size on pixman, where there are none) ----
for t in 3 8; do
	XDG_CACHE_HOME=/tmp/desk-cache-cold-$t; rm -rf "$XDG_CACHE_HOME"; mkdir -p "$XDG_CACHE_HOME"
	XDG_CACHE_HOME=$XDG_CACHE_HOME DESK_TEST_NO_POWER=1 desk --headless --size 1600x1000 \
		> /out/desk-cold-$t.log 2>&1 &
	cold=$!
	sleep "$t"; kill -TERM "$cold" 2>/dev/null; wait "$cold"; rc=$?
	[ "$rc" -lt 128 ] || [ "$rc" -eq 143 ] && ! grep -q -i 'arithmetic\|segfault' /out/desk-cold-$t.log \
		&& pass "ended $t s into a first room's making: out cleanly (exit $rc)" \
		|| fail "ended $t s into the room's making: exit $rc"
	rm -rf "$XDG_CACHE_HOME"
done
XDG_CACHE_HOME=/tmp/desk-cache
# ---- a desktop session ignores the test hooks for power, idle and the lock (testenv.h):
# a stray DESK_IDLE_TEST_MAINS=1 would hold the sleep block on the battery ----
mkdir -p /tmp/fake-sys
DESK_SESSION=1 DESK_IDLE_TEST_MAINS=1 DESK_IDLE_TEST_S=2 DESK_SYSFS=/tmp/fake-sys DESK_LOCK_NAME=nobody \
	desk --headless --size 1280x800 > /out/desk-hooks.log 2>&1 &
hk=$!
sleep 6; kill "$hk" 2>/dev/null; wait "$hk" 2>/dev/null
miss=""
for v in DESK_IDLE_TEST_MAINS DESK_IDLE_TEST_S DESK_SYSFS DESK_LOCK_NAME; do
	grep -q "WARNING: $v is set in a desktop session" /out/desk-hooks.log || miss="$miss $v"
done
[ -z "$miss" ] && ! grep -q "sleep block\|sleep blocked" /out/desk-hooks.log \
	&& pass "a desktop session ignores the power, idle and lock test hooks, and says so" \
	|| fail "session test hooks: not warned:${miss:- none}; $(grep -i 'sleep block' /out/desk-hooks.log | head -1)"
ds=$(dirname "$0")/../../session/desk-session
for v in DESK_POWER_DRY DESK_IDLE_TEST_MAINS DESK_IDLE_TEST_S DESK_SYSFS DESK_LOCK_NAME DESK_LOCK_PAM_DIR; do
	grep -q "^for v in .*\b$v\b" "$ds" || miss="$miss $v"
done
[ -z "$miss" ] && pass "desk-session unsets them before the desk starts" || fail "desk-session keeps:$miss"
# ---- Red Ronin sound: the chimes and the rain's options, on a desk of their
# own with a session bus for the post box (sound-post.sh) ----
if command -v dbus-run-session >/dev/null 2>&1 && command -v busctl >/dev/null 2>&1; then
	dbus-run-session -- sh "$(dirname "$0")/sound-post.sh"
	fails=$((fails + $?))
else
	fail "sound: no dbus-run-session or busctl to try the post box with"
fi
# ---- (end Red Ronin sound) ----
# ---- rr/console: the Control Panel's Wi-Fi and Bluetooth drawers ------------------------------
# A desk of its own at 1920x1080, with a stand-in NetworkManager and BlueZ (desk-mock-netbt, built
# beside the desk and not installed) on a private bus that DESK_SYSTEM_BUS_ADDRESS points it at.
# What the drawers list is read from desk-ctl query; what they asked for, from the mock's log.
mock=${DESK_MOCK_NETBT:-/work/build-docker/desk-mock-netbt}
mlog=/out/mock-netbt.log
if [ ! -x "$mock" ]; then
	fail "rr/console: no $mock to stand in for NetworkManager and BlueZ"
else
	rm -f /tmp/rr-mockbus "$mlog"
	dbus-daemon --config-file=/work/tests/redronin/mock-bus.conf --address=unix:path=/tmp/rr-mockbus \
		--fork --print-pid > /tmp/rr-mockbus.pid
	export DESK_SYSTEM_BUS_ADDRESS=unix:path=/tmp/rr-mockbus
	"$mock" "$mlog" > /out/mock-netbt.out 2>&1 &
	mock_pid=$!
	i=0; while ! grep -q 'MOCK ready' "$mlog" 2>/dev/null && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
	grep -q 'MOCK ready' "$mlog" && pass "rr/console: stand-in NM and BlueZ on a private bus" \
		|| fail "rr/console: the mock did not start: $(cat /out/mock-netbt.out)"
	# rr/console2: a VPN profile remembered from before (seen up once: its uuid, kind and name),
	# and a stand-in for nm-connection-editor, so the "open settings" way can be seen taken
	vstate="$XDG_STATE_HOME/desk/vpn-profiles"
	mkdir -p "$XDG_STATE_HOME/desk"
	# (twice, as a file edited by hand might have it: it is one profile)
	printf 'dd862e7a-7e57-4000-8000-000000000002\twireguard\tKanazawa Lab\n%s\n' \
		'dd862e7a-7e57-4000-8000-000000000002	wireguard	Kanazawa Lab' > "$vstate"
	# and a trap: a stale .part that is a link elsewhere must not be written through
	rm -f /tmp/rr-vpn-victim; ln -sf /tmp/rr-vpn-victim "$vstate.part"
	vapps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
	mkdir -p "$vapps"
	printf '#!/bin/sh\necho "nm-connection-editor $*" >> /out/nmce-stub.log\n' > /tmp/rr-nmce-stub
	chmod +x /tmp/rr-nmce-stub
	printf '[Desktop Entry]\nType=Application\nName=Network Connections\nExec=/tmp/rr-nmce-stub\n' \
		> "$vapps/nm-connection-editor.desktop"
	DESK_TEST_NO_POWER=1 DESK_PROFILE=1 desk --headless --size 1920x1080 > /out/desk-console.log 2>&1 &
	desk_pid=$!
	i=0
	while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 600 ]; do
		sleep 0.5; i=$((i + 1))
	done
	ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
	d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
	sleep 8
	saw() { grep -q "$1" "$mlog"; }
	cab() { q | sed 's/.*"cabinet"://'; }
	row() { cab | grep -o "{\"name\":\"$1\"[^}]*}"; }
	rowv() { row "$1" | sed -n "s/.*\"$2\":\([-0-9a-z]*\).*/\1/p"; }
	click() { desk-ctl do "cabinet click $1 $2${3:+ $3}" >/dev/null; }
	! saw 'BZ RegisterAgent' && pass "rr/console: no pairing agent held while the drawer is shut" \
		|| fail "rr/console: an agent registered with the drawer shut"
	shot 20-console-closed-1080
	# (on llvmpipe the console's view takes a while to trace: it comes up when it is ready)
	# (asked again until it comes: turning to it is refused until its view has been traced, and
	# a drawer's fronts are there as soon as the room is, before that)
	i=0; while ! q | grep -q '"console":{"up":true' && [ $i -lt 240 ]; do
		[ $((i % 10)) -eq 0 ] && q | grep -q '"console":{"up":false' && desk-ctl do console >/dev/null
		sleep 0.5; i=$((i + 1))
	done
	cab | grep -q '"fronts":\[{' && pass "rr/console: the Control Panel comes up, with its two drawer fronts" \
		|| fail "rr/console: the console did not come up"
	settle 3
	shot 21-console-open-1080
	# rr/console2: no VPN profile on this NetworkManager (the remembered one is not there): no tag
	vq() { q | grep -o '"vpn":{[^}]*}'; }
	vq | grep -q '"shown":false,"on":false,"n":0' && ! q | grep -q '"controls":{[^}]*"vpn":\[' \
		&& ! desk-ctl do cabinet vpn >/dev/null 2>&1 \
		&& pass "rr/console2: no VPN profile: no VPN tag on the rail, no VPN drawer" \
		|| fail "rr/console2: VPN with none: $(vq)"

	desk-ctl do cabinet wifi >/dev/null && pass "rr/console: the Wi-Fi drawer pulls out" \
		|| fail "rr/console: cabinet wifi refused"
	settle 2
	[ "$(cab | grep -o '"name":"[^"]*"' | wc -l)" -eq 4 ] && row Hanami | grep -q '"saved":true' \
		&& row 'Edo Teahouse' | grep -q '"secured":false' && [ "$(rowv Kurosawa-5G bars)" -eq 4 ] \
		&& pass "rr/console: the Wi-Fi drawer lists the 4 networks, Hanami saved, Edo open" \
		|| fail "rr/console: wifi rows: $(cab | head -c 600)"
	saw 'NM RequestScan' && pass "rr/console: pulling it out asks for a scan" || fail "rr/console: no RequestScan"
	shot 22-wifi-drawer-1080
	click "$(rowv Kurosawa-5G x)" "$(rowv Kurosawa-5G y)"; settle 1
	cab | grep -q '"slip":true' && pass "rr/console: a secured network brings out the key slip" \
		|| fail "rr/console: no slip for a secured network"
	desk-ctl do "cabinet type kagerou-77" >/dev/null; settle 1
	cab | grep -q '"dots":10' && pass "rr/console: the slip shows 10 dots for 10 keys" \
		|| fail "rr/console: slip dots $(cab | grep -o '"dots":[0-9]*')"
	shot 23-wifi-slip-1080
	desk-ctl do cabinet enter >/dev/null; settle 2
	saw 'NM AddAndActivateConnection ssid=Kurosawa-5G key-mgmt=wpa-psk psk_len=10' \
		&& pass "rr/console: the key goes to AddAndActivateConnection" || fail "rr/console: no AddAndActivate: $(cat "$mlog")"
	! grep -q 'kagerou-77' /out/desk-console.log "$mlog" && pass "rr/console: the key itself is in no log" \
		|| fail "rr/console: the key was logged"
	row Kurosawa-5G | grep -q '"on":true' && pass "rr/console: the joined network is marked" \
		|| fail "rr/console: joined row: $(row Kurosawa-5G)"
	shot 24-wifi-joined-1080
	click "$(rowv Hanami x)" "$(rowv Hanami y)"; settle 2
	saw 'NM ActivateConnection ssid=Hanami' && pass "rr/console: a saved network joins with ActivateConnection" \
		|| fail "rr/console: no ActivateConnection"
	tx=$(rowv Hanami tab_x)
	[ "${tx:--1}" -gt 0 ] && click "$tx" "$(rowv Hanami y)"; settle 2
	saw 'NM Delete ssid=Hanami' && pass "rr/console: 忘 forgets a saved network" || fail "rr/console: no Delete"
	desk-ctl do cabinet bt >/dev/null; settle 2
	[ "$(cab | grep -o '"name":"[^"]*"' | wc -l)" -eq 3 ] && [ "$(rowv 'Kiseru Earbuds' battery)" = 74 ] \
		&& row 'Kiseru Earbuds' | grep -q '"on":true' \
		&& pass "rr/console: the Bluetooth drawer lists 3 devices, the earbuds on at 74%" \
		|| fail "rr/console: bt rows: $(cab | head -c 600)"
	saw 'BZ StartDiscovery' && pass "rr/console: the Bluetooth drawer looks round while it is out" \
		|| fail "rr/console: no StartDiscovery"
	saw 'BZ RegisterAgent capability=DisplayYesNo' && saw 'BZ RequestDefaultAgent' \
		&& pass "rr/console: the drawer out registers its pairing agent, as the default" \
		|| fail "rr/console: no agent registered with the drawer out"
	shot 25-bt-drawer-1080
	# numeric comparison: the pairing waits for the hand; 違 refuses it, 合 lets it go on
	click "$(rowv 'Shamisen Speaker' x)" "$(rowv 'Shamisen Speaker' y)"; settle 2
	cab | grep -q '"slip_kind":"same","code":"482 913"' && ! saw 'BZ Pair name=Shamisen Speaker agent-' \
		&& pass "rr/console: a pairing's number waits on the slip, not answered unasked" \
		|| fail "rr/console: compare slip: $(cab | head -c 300) / $(grep 'BZ Pair' "$mlog")"
	shot 27-bt-compare-1080
	desk-ctl do cabinet escape >/dev/null; settle 2
	saw 'BZ Pair name=Shamisen Speaker agent-refused' && ! saw 'BZ Connect name=Shamisen Speaker' \
		&& pass "rr/console: 違 refuses a pairing whose numbers differ" \
		|| fail "rr/console: refuse: $(grep 'BZ Pair' "$mlog")"
	click "$(rowv 'Shamisen Speaker' x)" "$(rowv 'Shamisen Speaker' y)"; settle 2
	desk-ctl do cabinet enter >/dev/null; settle 3
	saw 'BZ Pair name=Shamisen Speaker agent-confirmed' && saw 'BZ Connect name=Shamisen Speaker' \
		&& pass "rr/console: 合 pairs a new device through the agent, and connects it" \
		|| fail "rr/console: pair: $(cat "$mlog")"
	click "$(rowv 'Kiseru Earbuds' x)" "$(rowv 'Kiseru Earbuds' y)"; settle 2
	saw 'BZ Disconnect name=Kiseru Earbuds' && pass "rr/console: a connected device is let go" \
		|| fail "rr/console: no Disconnect"
	tx=$(rowv 'Tanto Keyboard' tab_x)
	[ "${tx:--1}" -gt 0 ] && click "$tx" "$(rowv 'Tanto Keyboard' y)"; settle 2
	saw 'BZ RemoveDevice name=Tanto Keyboard' && pass "rr/console: 除 removes a device" \
		|| fail "rr/console: no RemoveDevice"
	shot 26-bt-after-1080
	desk-ctl do cabinet shut >/dev/null; settle 2
	saw 'BZ StopDiscovery' && pass "rr/console: putting the drawer back stops looking" || fail "rr/console: no StopDiscovery"
	saw 'BZ UnregisterAgent' && pass "rr/console: putting it back hands the default agent back" \
		|| fail "rr/console: the agent was kept with the drawer shut"
	# BlueZ restarted under the desk, so it has a new unique name: the agent must answer the
	# new one (not the name it first looked up), and the drawer must look round again
	kill "$mock_pid" 2>/dev/null; wait "$mock_pid" 2>/dev/null; settle 1
	mlog2=/out/mock-netbt-2.log
	# (rr/console2: this NetworkManager has one VPN profile, up)
	MOCK_VPNS='Kurosawa Office:vpn:up' "$mock" "$mlog2" > /out/mock-netbt-2.out 2>&1 &
	mock_pid=$!
	i=0; while ! grep -q 'MOCK ready' "$mlog2" 2>/dev/null && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
	settle 2
	desk-ctl do cabinet bt >/dev/null; settle 4
	click "$(rowv 'Shamisen Speaker' x)" "$(rowv 'Shamisen Speaker' y)"; settle 2
	desk-ctl do cabinet enter >/dev/null; settle 3
	grep -q 'BZ StartDiscovery' "$mlog2" && grep -q 'BZ Pair name=Shamisen Speaker agent-confirmed' "$mlog2" \
		&& pass "rr/console: after BlueZ restarts, the drawer looks round and its agent answers the new BlueZ" \
		|| fail "rr/console: after a BlueZ restart: $(cat "$mlog2")"
	desk-ctl do cabinet shut >/dev/null; settle 2

	# ---- rr/console2: the VPN tag (隧道), against the stand-in NetworkManager's VPN profiles ----
	vpt() { q | grep -o '"vpn":\[[0-9]*,[0-9]*\]' | head -n 1 | sed 's/.*\[\(.*\),\(.*\)\]/\1 \2/'; }
	i=0; while ! vq | grep -q '"shown":true' && [ $i -lt 40 ]; do sleep 0.5; i=$((i + 1)); done
	vq | grep -q '"shown":true,"on":true,"n":1' && vpt | grep -q '^[0-9]* [0-9]*$' \
		&& pass "rr/console2: one VPN profile, up: the 隧道 tag hangs on the rail, red side out" \
		|| fail "rr/console2: VPN tag with one up: $(vq)"
	grep -q 'Kurosawa Office' "$vstate" && grep -q '^d36a0436-7e57-4000-8000-000000000001	vpn	' "$vstate" \
		&& pass "rr/console2: a VPN seen up is remembered by uuid, kind and name" \
		|| fail "rr/console2: remembered: $(cat "$vstate")"
	[ ! -e /tmp/rr-vpn-victim ] && [ -f "$vstate" ] && [ ! -L "$vstate" ] && [ ! -e "$vstate.part" ] \
		&& [ "$(stat -c %a "$vstate")" = 600 ] && [ "$(grep -c Kanazawa "$vstate")" -eq 1 ] \
		&& pass "rr/console2: the profiles file written safely: 0600, not through a linked .part, one line a uuid" \
		|| fail "rr/console2: vpn-profiles write: $(ls -l "$vstate"* /tmp/rr-vpn-victim 2>&1 | tr '\n' ' ')"
	shot 29-vpn-tag-1080
	desk-ctl do "cabinet click $(vpt)" >/dev/null; settle 2
	grep -q 'NM DeactivateConnection vpn=Kurosawa Office' "$mlog2" && vq | grep -q '"on":false' \
		&& vq | grep -q '"tag":0.00' && pass "rr/console2: one VPN: the tag turned to the wood takes it down (DeactivateConnection)" \
		|| fail "rr/console2: VPN down: $(vq) / $(grep 'NM .*vpn=' "$mlog2")"
	desk-ctl do "cabinet click $(vpt)" >/dev/null; settle 2
	grep -q 'NM ActivateConnection vpn=Kurosawa Office device=/' "$mlog2" && vq | grep -q '"on":true' \
		&& pass "rr/console2: and turned back brings it up (ActivateConnection on the saved profile)" \
		|| fail "rr/console2: VPN up: $(vq) / $(grep 'NM .*vpn=' "$mlog2")"
	cab | grep -q '"drawer":""' && pass "rr/console2: one VPN: no drawer, the tag is the switch" \
		|| fail "rr/console2: a drawer came out for one VPN: $(cab | head -c 80)"
	# two profiles (the remembered WireGuard one now there too): the tag pulls out a drawer of them
	kill "$mock_pid" 2>/dev/null; wait "$mock_pid" 2>/dev/null; settle 1
	mlog3=/out/mock-netbt-3.log
	MOCK_VPNS='Kurosawa Office:vpn,Kanazawa Lab:wireguard' "$mock" "$mlog3" > /out/mock-netbt-3.out 2>&1 &
	mock_pid=$!
	i=0; while ! vq | grep -q '"n":2' && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
	vq | grep -q '"shown":true,"on":false,"n":2' \
		&& pass "rr/console2: two VPN profiles, both down: the tag hangs, bare wood out" \
		|| fail "rr/console2: two VPNs: $(vq)"
	desk-ctl do "cabinet click $(vpt)" >/dev/null; settle 2
	[ "$(cab | grep -o '"name":"[^"]*"' | wc -l)" -eq 2 ] && cab | grep -q '"drawer":"vpn"' \
		&& row 'Kanazawa Lab' | grep -q '"note":"WireGuard"' && row 'Kurosawa Office' | grep -q '"on":false' \
		&& pass "rr/console2: two VPNs: the tag pulls out the VPN drawer, both by name" \
		|| fail "rr/console2: VPN drawer: $(cab | head -c 500)"
	shot 30-vpn-drawer-1080
	click "$(rowv 'Kanazawa Lab' x)" "$(rowv 'Kanazawa Lab' y)"; settle 2
	grep -q 'NM ActivateConnection vpn=Kanazawa Lab' "$mlog3" && row 'Kanazawa Lab' | grep -q '"on":true' \
		&& vq | grep -q '"on":true' \
		&& pass "rr/console2: a row pressed brings that VPN up, and the tag turns red" \
		|| fail "rr/console2: VPN row up: $(row 'Kanazawa Lab') / $(grep 'NM ' "$mlog3" | grep -v GetSettings)"
	click "$(rowv 'Kanazawa Lab' x)" "$(rowv 'Kanazawa Lab' y)"; settle 2
	grep -q 'NM DeactivateConnection vpn=Kanazawa Lab' "$mlog3" && vq | grep -q '"on":false' \
		&& pass "rr/console2: pressed again, it goes down (DeactivateConnection)" \
		|| fail "rr/console2: VPN row down: $(row 'Kanazawa Lab')"
	click "$(rowv 'Kurosawa Office' x)" "$(rowv 'Kurosawa Office' y)" right; settle 2
	grep -q 'console: nm-connection-editor.desktop, for the VPN' /out/desk-console.log \
		&& vq | grep -q '"settings":1' \
		&& pass "rr/console2: the right button on the VPN drawer opens nm-connection-editor" \
		|| fail "rr/console2: VPN settings: $(vq) / $(grep 'console: .*settings\|nothing installed' /out/desk-console.log | tail -n 2)"
	# (that turned back to the desk: round to the cabinet again for what follows)
	i=0; while ! q | grep -q '"console":{"up":true' && [ $i -lt 120 ]; do
		[ $((i % 10)) -eq 0 ] && desk-ctl do console >/dev/null; sleep 0.5; i=$((i + 1)); done
	settle 2
	! grep -q 'GetSettings type=vpn\|GetSettings type=wireguard\|GetSecrets' "$mlog" "$mlog2" "$mlog3" \
		&& pass "rr/console2: no VPN profile's settings or secrets were ever asked for" \
		|| fail "rr/console2: a VPN's settings were read: $(grep -h 'GetSettings type=v\|GetSettings type=w\|GetSecrets' "$mlog" "$mlog2" "$mlog3")"
	! grep -q 'Kurosawa Office\|Kanazawa Lab' /out/desk-console.log \
		&& pass "rr/console2: no VPN's name in the desk's log" || fail "rr/console2: a VPN's name was logged"
	desk-ctl do cabinet shut >/dev/null; settle 1
	mlog2=$mlog3   # (the stand-in the rest of the block talks to)

	# ---- the tansu's face (2026-11-27): every control, pressed where the hit map puts it ----
	# desk-ctl query's "console" has each control's point and state; a press is the cabinet's
	# click there, as a hand would. Nothing here may touch a real machine: no logind in here.
	cq() { q | sed 's/.*"console":{/{/; s/,"cabinet".*//'; }
	cv() { cq | grep -o "\"$1\":[^,}]*" | head -n 1 | sed 's/^[^:]*://'; }
	pt() { cq | grep -o "\"$1\":\[[0-9]*,[0-9]*\]" | head -n 1 | sed 's/.*\[\(.*\),\(.*\)\]/\1 \2/'; }
	press() { set -- $(pt "$1"); [ $# -eq 2 ] && desk-ctl do "cabinet click $1 $2" >/dev/null; }
	at() { cq | grep -o "\"$1\":\[[-0-9.]*,[-0-9.]*,[-0-9.]*,[-0-9.]*\]" | head -n 1 \
		| sed 's/.*\[\(.*\)\]/\1/' | awk -F, -v v="$2" '{ printf "%d %d", $1 + ($3 - $1) * v, $2 + ($4 - $2) * v }'; }
	near() { awk -v a="$1" -v b="$2" 'BEGIN { d = a - b; exit !(d < 0.06 && d > -0.06) }'; }
	saw_log() { grep -q "$1" /out/desk-console.log; }
	missing=""
	for c in wifi bt vol bright soroban net key screen lock sleep air save night display mute lid vpn; do
		pt "$c" | grep -q '^[0-9]* [0-9]*$' || missing="$missing $c"
	done
	[ -z "$missing" ] && pass "rr/console: every control on the tansu's face is on the hit map" \
		|| fail "rr/console: not on the hit map:$missing ($(cq | grep -o '"controls":{[^}]*}'))"
	# the radio tags turn over, and back
	press wifi; settle 1
	[ "$(cv wifi)" = false ] && cq | grep -q '"tags":\[0.00,' \
		&& pass "rr/console: the 無線 tag turns to its bare wood: Wi-Fi off" || fail "rr/console: wifi tag: $(cv wifi) $(cv tags)"
	press wifi; settle 1
	press bt; settle 1
	b1=$(cv bt); press bt; settle 1
	[ "$(cv wifi)" = true ] && [ "$b1" != "$(cv bt)" ] \
		&& pass "rr/console: the tags turn back (Wi-Fi on) and 青歯 turns Bluetooth over" || fail "rr/console: tags: $(cv wifi) $b1 $(cv bt)"
	# the bridge along the string
	set -- $(at vol 0.25); desk-ctl do "cabinet click $1 $2" >/dev/null; settle 1
	v1=$(cv vol)
	set -- $(at vol 0.85); desk-ctl do "cabinet click $1 $2" >/dev/null; settle 1
	near "$v1" 0.25 && near "$(cv vol)" 0.85 \
		&& pass "rr/console: the koto bridge put at a quarter and at 0.85 sets the volume there" \
		|| fail "rr/console: volume $v1 / $(cv vol)"
	# (what the mixer says, not what was wished: with no mixer the block stays off the string)
	m0=$(cv muted); press mute; settle 1
	m1=$(cv muted); press mute; settle 1
	if [ "$(cv mixer)" = true ]; then
		[ "$m1" != "$m0" ] && [ "$(cv muted)" = "$m0" ] \
			&& pass "rr/console: the block laid on the string mutes the mixer, taken off unmutes it" \
			|| fail "rr/console: mute $m0 $m1 $(cv muted)"
	else
		[ "$m0" = false ] && [ "$m1" = false ] && cq | grep -q '"mute":0.00' \
			&& saw_log 'console: the block: no mixer here to mute' \
			&& pass "rr/console: no mixer here: the block stays off the string and says so" \
			|| fail "rr/console: mute with no mixer: $m0 $m1 $(cq | grep -o '"mute":[0-9.]*')"
	fi
	# the andon's screen and the blind
	set -- $(at bright 0.30); desk-ctl do "cabinet click $1 $2" >/dev/null; settle 1
	near "$(cv bright)" 0.30 && pass "rr/console: the andon's screen drawn down to 0.30 dims the lamp" \
		|| fail "rr/console: lamp $(cv bright)"
	set -- $(at bright 1.0); desk-ctl do "cabinet click $1 $2" >/dev/null; settle 1
	s0=$(cv screen)
	set -- $(at screen 0.40); desk-ctl do "cabinet click $1 $2" >/dev/null; settle 1
	if [ "$(cv screen_ok)" = true ]; then
		near "$(cv screen)" 0.40 && pass "rr/console: the blind let down to 0.40 sets the screen's light" \
			|| fail "rr/console: screen $(cv screen)"
	else
		[ "$(cv screen)" = "$s0" ] && pass "rr/console: no backlight here: the blind stays rolled up" \
			|| fail "rr/console: screen moved with no backlight: $s0 -> $(cv screen)"
	fi
	# the shoji (NIGHT)
	n0=$(cv night); press night; settle 1
	if [ "$(cv night_ok)" = true ]; then
		[ "$(cv night)" != "$n0" ] && pass "rr/console: the shoji drawn across puts the night's warm screen on" \
			|| fail "rr/console: night $n0 -> $(cv night)"
		press night; settle 1
	else
		saw_log 'no screen here has colours to warm' && [ "$(cv night)" = "$n0" ] \
			&& pass "rr/console: the shoji answers, and says no screen here can be warmed" \
			|| fail "rr/console: night with no gamma: $(cv night)"
	fi
	# the seals in the open tray
	press air; settle 1
	[ "$(cv air)" = true ] && [ "$(cv wifi)" = false ] && [ "$(cv bt)" = false ] \
		&& cq | grep -q '"air":1.00' \
		&& pass "rr/console: 空 seated in its pad: airplane mode, both tags turned to the wood" \
		|| fail "rr/console: airplane: $(cv air) $(cv wifi) $(cv bt)"
	press air; settle 1
	[ "$(cv air)" = false ] && [ "$(cv wifi)" = true ] \
		&& pass "rr/console: 空 lifted again: the radios back" || fail "rr/console: airplane off: $(cv air) $(cv wifi)"
	press save; settle 1
	if [ "$(cv save_ok)" = true ]; then
		[ "$(cv save)" = true ] && pass "rr/console: 省 seated: power saving" || fail "rr/console: save $(cv save)"
		press save; settle 1
	else
		saw_log 'no power-profiles daemon' && pass "rr/console: 省 answers, and says there is no power-profiles daemon" \
			|| fail "rr/console: save with no daemon"
	fi
	press display; settle 1
	saw_log 'screens: ' && pass "rr/console: 映 stamps the next way of using the screens ($(cv mode))" \
		|| fail "rr/console: display"
	# the cord: the wired line, and the Wi-Fi drawer behind it
	press net; settle 2
	cab | grep -q '"drawer":"wifi"' && pass "rr/console: the cord's knot pulls out the Wi-Fi drawer" \
		|| fail "rr/console: knot: $(cab | head -c 80)"
	desk-ctl do cabinet shut >/dev/null; settle 2
	cq | grep -q '"beads":\[[0-9]*,[0-9]*,[0-9]*\]' && cq | grep -q '"knot":[01].00' \
		&& pass "rr/console: the soroban sets battery, CPU and memory on its rods ($(cq | grep -o '"beads":\[[0-9,]*\]'))" \
		|| fail "rr/console: soroban/knot: $(cq | head -c 300)"
	# the seal box: the key, the lid, and one of the four under it
	press lid; settle 1
	saw_log 'the lid is locked' && [ "$(cv lid)" = 0.00 ] \
		&& pass "rr/console: the lid stays shut with the key out" || fail "rr/console: lid unlocked: $(cv lid)"
	press key; settle 2
	i=0; while [ "$(cv lid)" != 1.00 ] && [ $i -lt 30 ]; do press lid; settle 2; i=$((i + 1)); done
	[ "$(cv key)" = 1.00 ] && [ "$(cv lid)" = 1.00 ] \
		&& pass "rr/console: the key turned, the lid lifts off the four seals" \
		|| fail "rr/console: key $(cv key) lid $(cv lid)"
	missing=""
	for c in off boot out suspend; do pt "$c" | grep -q '^[0-9]* [0-9]*$' || missing="$missing $c"; done
	[ -z "$missing" ] && pass "rr/console: 終 再 退 眠 are on the hit map under the lid" \
		|| fail "rr/console: not reachable under the lid:$missing"
	press suspend; settle 2
	grep -q 'LOGIN1 Suspend' "$mlog2" && saw_log 'SUSPEND: asked logind' \
		&& pass "rr/console: 眠 stamps and asks logind -- the stand-in on the test bus -- to suspend" \
		|| fail "rr/console: suspend: $(grep LOGIN1 "$mlog2")"
	grep -q 'LOGIN1 PowerOff\|LOGIN1 Reboot' "$mlog2" && fail "rr/console: a power-off or reboot was asked for" \
		|| pass "rr/console: nothing asked to power off or reboot"
	settle 3
	[ "$(cv key)" = 0.00 ] && [ "$(cv lid)" = 0.00 ] \
		&& pass "rr/console: after the suspend the box is put back: key out, lid shut" \
		|| fail "rr/console: key out: $(cv key) $(cv lid)"
	# nothing ticks per frame while it stands still. Measured: 4 a window (the desk's own
	# once-a-second round, two frames a time); the console adds none standing still. With
	# several suites at once (load ~8) the soroban's CPU row moves -- each slide is up to 13
	# frames, and two slides spread over two windows read as 19 19 or 10 22 -- and that is the
	# machine, not a regression. So the soroban's readings are held (desk-ctl cabinet
	# hold-meters on: nothing else changes) while five 2 s windows are counted, and the median
	# of the five is held to 6: a console that drew every frame would be 120 in every window
	desk-ctl do cabinet hold-meters on >/dev/null
	settle 12
	fr=$(grep 'profile 2' /out/desk-console.log | tail -n 5 | sed -n 's/.*: \([0-9]*\) frames.*/\1/p' \
		| sort -n | sed -n 3p)
	[ -n "$fr" ] && [ "$fr" -le 6 ] && pass "rr/console: standing still, $fr frames in 2 s (median of 5, soroban held)" \
		|| fail "rr/console: idle frames: $(grep 'profile 2' /out/desk-console.log | tail -n 5 | sed -n 's/.*: \([0-9]*\) frames.*/\1/p' | tr '\n' ' ')"
	desk-ctl do cabinet hold-meters off >/dev/null
	shot 28-console-after-1080
	# and last, SLEEP and LOCK, one straight after the other: each locks the desk (SLEEP locks
	# the door before the screens go dark), and SLEEP's darkness comes a moment after its stamp
	press sleep; press lock; settle 2
	[ "$(cv sleeps)" = 1 ] && saw_log 'SLEEP: the screens to sleep' \
		&& pass "rr/console: 画 stamps the screens dark" || fail "rr/console: sleep $(cv sleeps)"
	[ "$(cv locks)" = 1 ] && saw_log 'LOCK: the seal stamped' \
		&& pass "rr/console: 錠 stamps and locks the screen" || fail "rr/console: lock $(cv locks)"

	kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
	kill "$mock_pid" "$(cat /tmp/rr-mockbus.pid)" 2>/dev/null
	rm -f "$vapps/nm-connection-editor.desktop" "$vstate" /tmp/rr-nmce-stub
	grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk-console.log | grep -q '^0$' \
		&& pass "rr/console: no crash in the log" || fail "rr/console: crash in log"
fi
unset DESK_SYSTEM_BUS_ADDRESS   # (integration: the next blocks start desks of their own)
# ---- end rr/console ----

# the study's tools again in 2D graphics, where the motion clock runs fast:
# the arming and the slips' holds are reading time (tools-2d.sh)
sh /work/tests/redronin/tools-2d.sh /out
fails=$((fails + $?))

# ---- rr/tanzaku: across a restart, and from a damaged file ---------------------------
tz_start() {
	desk --headless --size 1600x1000 > "/out/$1" 2>&1 &
	desk_pid=$!
	i=0
	while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
	ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
	d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
	i=0
	while ! note list >/dev/null 2>&1 && [ $i -lt 40 ]; do sleep 0.5; i=$((i + 1)); done
	sleep 2
}
tz_stop() { kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null; }
tz_start desk-tanzaku.log
note list > /out/tanzaku-after.txt
cmp -s /out/tanzaku-before.txt /out/tanzaku-after.txt && pass "tanzaku: the same strips, places and writing after a restart" \
	|| { fail "tanzaku: restart"; diff /out/tanzaku-before.txt /out/tanzaku-after.txt; }
shot 21-tanzaku-restart
tz_stop
printf '%s\n' '[strip' 'text = ' '[strip]' 'colour = plaid' 'x = banana' 'y = 1e999' 'screen = GONE-9' \
	'writing = sideways' 'text = 壊れた札 \' '[strip]' 'x = 3' '' '[strip]' '\001\002' > "$tz_file"
head -c 3000 /dev/urandom >> "$tz_file"
tz_start desk-tanzaku-damaged.log
line=$(note list | head -1)
note list | tail -1 | grep -q '^ok 1' && printf '%s\n' "$line" | grep -q '^0 cream down .*"壊れた札 \\\\"' \
	&& pass "tanzaku: a damaged file read as far as it makes sense ($line)" || fail "tanzaku: damaged file: $(note list)"
x=$(printf '%s\n' "$line" | awk '{print $5}'); y=$(printf '%s\n' "$line" | awk '{print $6}')
[ "$x" -ge 0 ] && [ "$x" -le 1488 ] && [ "$y" -ge 0 ] && [ "$y" -le 680 ] \
	&& pass "tanzaku: a strip from a screen not here lies on the desk's ($x,$y)" || fail "tanzaku: placed at $x,$y"
tz_stop
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk-tanzaku.log /out/desk-tanzaku-damaged.log | grep -q ':[1-9]' \
	&& fail "tanzaku: crash in a log" || pass "tanzaku: no crash across the restarts"
# ---- (end rr/tanzaku) ----
# ==== rr/dojo-lessons: the dojo's lessons, the first-run guide (src/lessons.c) ====
# A first login (a state directory holding only what desk-session and the
# installer write before desk starts): the scroll unrolls once the room is up;
# a real terminal opening seals lesson 1; skip-all puts it away and says so in
# $XDG_STATE_HOME/desk/lessons; the next login shows nothing; desk-ctl replays it,
# from lesson 1, without counting a terminal opened before the replay.
export XDG_STATE_HOME=/tmp/state-lessons
rm -rf "$XDG_STATE_HOME"; mkdir -p "$XDG_STATE_HOME/desk"
: > "$XDG_STATE_HOME/desk/session.log"; : > "$XDG_STATE_HOME/desk/install.log"
echo yes > "$XDG_STATE_HOME/desk/look-given"
lessons_up() {
	desk --headless --size 1600x1000 >> "${LESSONS_LOG:-/out/desk-lessons.log}" 2>&1 &
	desk_pid=$!
	i=0
	while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 600 ]; do
		sleep 0.5; i=$((i + 1))
	done
	ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
	d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
}
ls_st() { desk-ctl do lessons status 2>/dev/null; }
ls_wait() {   # ls_wait PATTERN [tries of 0.5 s]
	i=0
	while ! ls_st | grep -q "$1" && [ $i -lt "${2:-240}" ]; do sleep 0.5; i=$((i + 1)); done
	ls_st | grep -q "$1"
}
# A first login cut short before the scroll comes (the room still being made):
# that it is a first login is kept at once, so what the desk writes in its state
# directory meanwhile (the CPU's letter at the lamp, a memo, the calculator) does
# not make the next login look like a desk already in use.
export LESSONS_LOG=/out/desk-lessons-cut.log; rm -f "$LESSONS_LOG"
lessons_up
i=0
while ! grep -q '^state = open' "$XDG_STATE_HOME/desk/lessons" 2>/dev/null && [ $i -lt 120 ]; do
	sleep 0.25; i=$((i + 1))
done
kept=$(cat "$XDG_STATE_HOME/desk/lessons" 2>/dev/null)
kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
cut_early=yes; grep -q 'the scroll unrolls' "$LESSONS_LOG" && cut_early=no
printf 'CPU\n' > "$XDG_STATE_HOME/desk/cpu-letter"   # (as the desk's cpu_letter leaves it)
lessons_up
if ls_wait '"lessons":"open".*"moving":false' && [ "$cut_early" = yes ] \
	&& echo "$kept" | grep -q '^state = open' && ! grep -q 'a desk already in use' "$LESSONS_LOG"; then
	pass "lessons: a first login quit before the scroll came still shows them at the next (cpu-letter written meanwhile)"
else
	fail "lessons: a first login cut short lost them (early=$cut_early kept=[$kept]): $(ls_st)"
fi
kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
unset LESSONS_LOG
rm -rf "$XDG_STATE_HOME"; mkdir -p "$XDG_STATE_HOME/desk"
: > "$XDG_STATE_HOME/desk/session.log"; : > "$XDG_STATE_HOME/desk/install.log"
echo yes > "$XDG_STATE_HOME/desk/look-given"
lessons_up
ls_wait '"lessons":"open".*"moving":false' && pass "lessons: a first login (session.log already there) unrolls the scroll at lesson 1" \
	|| fail "lessons: not shown on a first login: $(ls_st)"
desk-ctl binds 2>/dev/null | grep -q '^SUPER+F1  lessons keys' && pass "lessons: desk-ctl binds lists their Super+F1" \
	|| fail "lessons: Super+F1 not in desk-ctl binds"
ls_st | grep -q '"keys":true' && desk-ctl do drawer >/dev/null && sleep 1.5 \
	&& ls_st | grep -q '"keys":false' && desk-ctl do drawer >/dev/null && sleep 1.5 \
	&& ls_st | grep -q '"keys":true' && pass "lessons: the scroll leaves Escape and Enter to the drawer while it is out" \
	|| fail "lessons: the scroll kept the keys over the drawer: $(ls_st)"
grim /out/lessons-1-first.png 2>/dev/null
foot -T lesson >/dev/null 2>&1 &
ls_wait '"lesson":2,.*"marks":"S' 60 && pass "lessons: a real terminal sealed lesson 1 and the scroll rolled on" \
	|| fail "lessons: the terminal lesson did not advance: $(ls_st)"
grim /out/lessons-2-sealed.png 2>/dev/null
ls_wait '"lesson":2,.*"moving":false' 20   # (the wind on to it over: skip waits for a still scroll)
desk-ctl do lessons skip >/dev/null; ls_wait '"lesson":3,.*"moving":false' 20 \
	&& ls_st | grep -q '"marks":"SK' && pass "lessons: skip marks the lesson and moves on" \
	|| fail "lessons: skip: $(ls_st)"
desk-ctl do lessons pause >/dev/null; ls_wait '"lessons":"paused".*"moving":false' 20 \
	&& pass "lessons: Later rolls it up at the corner" || fail "lessons: pause: $(ls_st)"
grim /out/lessons-3-paused.png 2>/dev/null
desk-ctl do lessons resume >/dev/null; ls_wait '"lessons":"open".*"lesson":3,.*"moving":false' 20 \
	&& pass "lessons: the rolled scroll opens again where it was" || fail "lessons: resume: $(ls_st)"
desk-ctl do lessons skip-all >/dev/null; ls_wait '"lessons":"off".*"moving":false' 20 \
	&& grep -q '^state = done' "$XDG_STATE_HOME/desk/lessons" \
	&& pass "lessons: skip all puts it away and keeps it so" \
	|| fail "lessons: skip-all: $(ls_st); $(cat "$XDG_STATE_HOME/desk/lessons" 2>/dev/null)"
kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
unrolled=$(grep -c 'the scroll unrolls' /out/desk-lessons.log)
lessons_up
sleep 12
ls_st | grep -q '"lessons":"off"' && [ "$(grep -c 'the scroll unrolls' /out/desk-lessons.log)" = "$unrolled" ] \
	&& pass "lessons: the next login does not show them" || fail "lessons: shown again: $(ls_st)"
desk-ctl binds 2>/dev/null | grep -q 'lessons keys' && fail "lessons: Super+F1 listed while they are put away" \
	|| pass "lessons: Super+F1 is not theirs while they are put away"
foot -T before-replay >/dev/null 2>&1 &
sleep 3
desk-ctl do lessons >/dev/null; ls_wait '"lessons":"open".*"lesson":1,.*"moving":false' 20 \
	&& pass "lessons: desk-ctl do lessons replays them" || fail "lessons: replay: $(ls_st)"
sleep 2.5
ls_st | grep -q '"lesson":1,.*"marks":"\.\.\.\.\.\.\.\.\.\."' \
	&& pass "lessons: a replay waits for a terminal opened now (not one from before)" \
	|| fail "lessons: the replay sealed lesson 1 by itself: $(ls_st)"
desk-ctl do lessons finish >/dev/null; ls_wait '"lessons":"certificate".*"moving":false' 30 \
	&& grep -q '^menkyo = ' "$XDG_STATE_HOME/desk/lessons" && pass "lessons: all done gives the menkyo" \
	|| fail "lessons: certificate: $(ls_st)"
ls_st | grep -q '"marks":"KKKKKKKKKK"' && pass "lessons: finish marks what was not done as skipped, not sealed" \
	|| fail "lessons: finish faked seals: $(ls_st)"
grim /out/lessons-4-menkyo.png 2>/dev/null
kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
# A decision is kept as it is made, not when its movement is over: the desk
# ended 0.1 s into the roll after skip all (or Later) still keeps it.
lessons_up
desk-ctl do lessons >/dev/null; ls_wait '"lessons":"open".*"lesson":1,.*"moving":false' 20
desk-ctl do lessons skip-all >/dev/null; sleep 0.1
kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
grep -q '^state = done' "$XDG_STATE_HOME/desk/lessons" && grep -q '^marks = KKKKKKKKKK' "$XDG_STATE_HOME/desk/lessons" \
	&& pass "lessons: skip all is kept though the desk ends in the roll" \
	|| fail "lessons: skip all lost in the roll: $(cat "$XDG_STATE_HOME/desk/lessons" 2>/dev/null)"
lessons_up
desk-ctl do lessons >/dev/null; ls_wait '"lessons":"open".*"lesson":1,.*"moving":false' 20
desk-ctl do lessons pause >/dev/null; sleep 0.1
kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
grep -q '^state = paused' "$XDG_STATE_HOME/desk/lessons" && pass "lessons: Later is kept though the desk ends in the roll" \
	|| fail "lessons: Later lost in the roll: $(cat "$XDG_STATE_HOME/desk/lessons" 2>/dev/null)"
# A new account (no ~/.local/state at all) and a desk not started by
# desk-session: the first login is still kept, the whole path made for it.
newhome=/tmp/home-lessons-new; rm -rf "$newhome"; mkdir -p "$newhome"; rm -f /out/desk-lessons-home.log
HOME=$newhome env -u XDG_STATE_HOME desk --headless --size 1600x1000 >> /out/desk-lessons-home.log 2>&1 &
desk_pid=$!
i=0
while ! grep -q '^state = open' "$newhome/.local/state/desk/lessons" 2>/dev/null && [ $i -lt 120 ]; do
	sleep 0.25; i=$((i + 1))
done
grep -q '^state = open' "$newhome/.local/state/desk/lessons" 2>/dev/null \
	&& ! grep -q 'cannot keep where they got to' /out/desk-lessons-home.log \
	&& pass "lessons: a new account with no ~/.local/state keeps its first login" \
	|| fail "lessons: first login not kept on a new account: $(grep 'lessons:' /out/desk-lessons-home.log | tail -3)"
kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk-lessons.log | grep -q '^0$' \
	&& pass "lessons: no crash in the log" || fail "lessons: crash in log"
export XDG_STATE_HOME=/tmp/state   # (integration: back to the desk whose lessons are done)
# ==== (rr/dojo-lessons) ====

# ==== rr/term: a terminal in its lacquered box, and kitty's files for the theme ====
term_cfg=/tmp/cfg-term; rm -rf "$term_cfg"; mkdir -p "$term_cfg/desk"
cat > "$term_cfg/desk/shell.conf" <<'TERMCONF'
focus_follows_mouse = yes
lights_at_login = no
weather = no
tiling = yes
tiling_gap = 8
graphics = low
ui_style = redronin
terminal_style = desk
terminal_theme = yes
rule = title:^floatme$ , float, size 700x400, center
sleep_plugged = never
TERMCONF
XDG_CONFIG_HOME=$term_cfg desk --headless --size 1600x1000 > /out/desk-term.log 2>&1 &
desk_pid=$!
tc() { XDG_CONFIG_HOME=$term_cfg desk-ctl do terminal 2>/dev/null; }
i=0; while [ $i -lt 240 ] && ! tc | grep -q '^ok'; do sleep 0.5; i=$((i + 1)); done
tk=$term_cfg/desk/theme/kitty.conf
[ -r "$tk" ] && grep -q '^color15 #' "$tk" && grep -q '^background #131114' "$tk" \
	&& [ -r "$term_cfg/desk/theme/kitty-look.conf" ] \
	&& pass "term: kitty.conf and kitty-look.conf written for the theme" \
	|| fail "term: no kitty files: $(ls "$term_cfg/desk/theme" 2>&1)"
XDG_CONFIG_HOME=$term_cfg foot -T tiled-one >/dev/null 2>&1 &
XDG_CONFIG_HOME=$term_cfg foot -T floatme >/dev/null 2>&1 &
i=0; while [ "$(tc | grep -c '^window foot')" -lt 2 ] && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
settle 2
[ "$(tc | grep -c '^window foot .* boxed$')" -eq 2 ] && tc | grep -q '^kitty /.*kitty.conf$' \
	&& pass "term: foot tiled and floating, both in the box" || fail "term: not boxed: $(tc | tr '\n' ' ')"
XDG_CONFIG_HOME=$term_cfg desk-ctl query | grep -q '"title":"floatme"[^}]*"floating":true' \
	&& pass "term: the floating one floats" || fail "term: floatme not floating"
grim /out/term-boxed.png && echo "     picture: term-boxed.png"
# another theme: kitty's colours written again (Yuki: the same wood, nothing traced)
XDG_CONFIG_HOME=$term_cfg desk-ctl do theme yuki >/dev/null; i=0
while ! grep -q '^background #0f1219' "$tk" && [ $i -lt 40 ]; do sleep 0.5; i=$((i + 1)); done
grep -q '^background #0f1219' "$tk" && grep -q "kitty's files written for yuki" /out/desk-term.log \
	&& pass "term: the theme changed, kitty.conf with it" || fail "term: kitty.conf not Yuki's: $(grep '^background' "$tk")"
settle 2; grim /out/term-yuki.png
# plain: a terminal come since is on paper; terminal_theme = no: no file named
sed -i 's/^terminal_style = desk/terminal_style = plain/; s/^terminal_theme = yes/terminal_theme = no/' "$term_cfg/desk/shell.conf"
i=0; while ! tc | grep -q '^style plain' && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
XDG_CONFIG_HOME=$term_cfg foot -T on-paper >/dev/null 2>&1 &
i=0; while [ "$(tc | grep -c '^window foot')" -lt 3 ] && [ $i -lt 60 ]; do sleep 0.5; i=$((i + 1)); done
settle 1
tc | grep -q '^style plain' && tc | grep -q '^theme no' && tc | grep -q '^kitty none' \
	&& [ "$(tc | grep -c '^window foot .* paper$')" -ge 1 ] \
	&& pass "term: terminal_style = plain and terminal_theme = no are heard" || fail "term: plain/no: $(tc | tr '\n' ' ')"
kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk-term.log | grep -q '^0$' \
	&& pass "term: no crash in the log" || fail "term: crash in log"
# ==== (rr/term) ====

# ==== rr/settings: Settings, everything in one place ====
# The same checks as on the host (tests/redronin/settings-host.sh: its own desk, the stand-in
# NetworkManager and BlueZ on a private bus, a stand-in wpctl), on the processor at 1366x768.
st_out=$(DESK_BIN=/usr/bin DESK_MOCK=${DESK_MOCK_NETBT:-/work/build-docker/desk-mock-netbt} \
	SETTINGS_DESKTOP=/usr/share/applications/desk-settings.desktop SETTINGS_OUT=/out/settings \
	SETTINGS_RENDERER=pixman SIZES=1366x768 sh /work/tests/redronin/settings-host.sh 2>&1)
echo "$st_out" | sed -n 's/^\(PASS\|FAIL\): /\1: settings: /p'
fails=$((fails + $(echo "$st_out" | grep -c '^FAIL')))
# ==== (rr/settings) ====

# ==== rr/perf2: does the desk stop? wall-clock gaps between frames ====
# tests/redronin/stall.sh: three screens on the GPU (2560x1440, 1920x1080 and
# a 2560x1440 turned), graphics = high, a square on the overlay drawn every
# frame (rr-frame-probe) and the wall clock between its frames kept while the
# stacks change, focus goes between a 2548x1340 X window and a terminal,
# shell.conf changes, Settings opens and closes and the book's leaves turn.
# Each scene has its limit (STALL_LIMITS); the build before rr/perf2 went
# over them (shell.conf 69 ms, Settings 155-223 ms, the book 116 MB per 2 s).
# Only where there is a GPU and a build with the probe: not in the Docker
# image (pixman).
pf_build=${RR_BUILD:-/work/build-docker}
if [ -e /dev/dri/renderD128 ] && [ -x "$pf_build/rr-frame-probe" ] && [ -x "$pf_build/desk" ]; then
	pf_out=$(sh /work/tests/redronin/stall.sh "$pf_build" /out/stall 2>&1)
	echo "$pf_out" | sed -n 's/^\(PASS\|FAIL\): /\1: stall: /p'
	echo "$pf_out" | grep -E '^ *(stacks|focus|book|settings|conf) ' | sed 's/^/     /'
	fails=$((fails + $(echo "$pf_out" | grep -c '^FAIL')))
else
	echo "NOTE: no GPU render node or no rr-frame-probe here: the stall check is the host's (sh tests/redronin/stall.sh)"
fi
# ==== (rr/perf2) ====

echo "== $fails failed"
exit "$fails"

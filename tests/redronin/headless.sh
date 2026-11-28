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
# never the machine's power: every request only a line in the log (src/power.c)
export DESK_TEST_NO_POWER=1
mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/desk" "$XDG_CACHE_HOME" /out
chmod 700 "$XDG_RUNTIME_DIR"
cat > "$XDG_CONFIG_HOME/desk/shell.conf" <<'EOF'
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
EOF

# rr/shelf-perf (3): the case drawn again only where it changed is checked
# against it drawn whole, and the count of pixels that differ logged
export DESK_CASE_CHECK=1
DESK_TEST_NO_POWER=1 desk --headless --size 1600x1000 > /out/desk.log 2>&1 &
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
st | grep -q '"open":"snip","closing":false,"style":"redronin","mode":"region"' && pass "the snip opens on its washi frame" \
	|| fail "snip: $(st)"
# the slip after Take says what desk-screenshot did, not what it was asked
desk-ctl do snip >/dev/null; settle 1; desk-ctl tool key s >/dev/null; settle 1; desk-ctl tool key Return >/dev/null
i=0; while ! st | grep -q '"notice":"[A-Z]' && [ $i -lt 30 ]; do sleep 0.2; i=$((i + 1)); done
if command -v grim >/dev/null 2>&1; then want='"notice":"Saved to ~/'; else want='"notice":"Nothing was taken: grim is not installed"'; fi
st | grep -q "$want" && pass "the snip's slip reports what was taken ($(st | grep -o '"notice":"[^"]*"'))" \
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
	film=$(ls -t "$(xdg-user-dir VIDEOS 2>/dev/null || echo "$HOME/Videos")"/Screencasts/*.mp4 "$HOME"/Videos/Screencasts/*.mp4 2>/dev/null | head -n 1)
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
# --- end ISO ---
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
	"$mock" "$mlog2" > /out/mock-netbt-2.out 2>&1 &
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
	for c in wifi bt vol bright soroban net key screen lock sleep air save night display mute lid; do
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
	# nothing ticks per frame while it stands still: three 2 s windows after it has settled.
	# Measured: 4 a window (the desk's own once-a-second round, two frames a time); the console
	# adds none standing still. A soroban slide (a reading held 2 s, then at most 13 frames)
	# can land in one window and push it well over 6 -- taking the median of the three is what
	# tolerates that one slide; 6 is the limit for the two quiet windows
	settle 8
	fr=$(grep 'profile 2' /out/desk-console.log | tail -n 3 | sed -n 's/.*: \([0-9]*\) frames.*/\1/p' \
		| sort -n | sed -n 2p)
	[ -n "$fr" ] && [ "$fr" -le 6 ] && pass "rr/console: standing still, $fr frames in 2 s (median of 3)" \
		|| fail "rr/console: idle frames: $(grep 'profile 2' /out/desk-console.log | tail -n 3 | sed -n 's/.*: \([0-9]*\) frames.*/\1/p' | tr '\n' ' ')"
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

echo "== $fails failed"
exit "$fails"

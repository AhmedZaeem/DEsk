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
export WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 XDG_SESSION_TYPE=wayland LANG=C.UTF-8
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

desk --headless --size 1600x1000 > /out/desk.log 2>&1 &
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
echo "== $fails failed"
exit "$fails"

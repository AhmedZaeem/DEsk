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

kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
[ ! -e "$ctl" ] && pass "socket removed at exit" || fail "socket left behind"
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk.log | grep -q '^0$' && pass "no crash in the log" || fail "crash in log"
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
# ==== (rr/dojo-lessons) ====

echo "== $fails failed"
exit "$fails"

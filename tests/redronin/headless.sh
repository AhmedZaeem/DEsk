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
jw sent | grep -q '"workspace":4,' && jw sent | grep -q '"hidden":true' && q | grep -q '^{"workspace":1,' \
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
# ---- end rr/tiling ----

kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
[ ! -e "$ctl" ] && pass "socket removed at exit" || fail "socket left behind"
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk.log | grep -q '^0$' && pass "no crash in the log" || fail "crash in log"
echo "== $fails failed"
exit "$fails"

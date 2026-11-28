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
# ---- end rr/tiling ----
# ---- rr/dialogs: a dialog comes up at once, in the middle of its window on
# its window's screen, with the keys; closed, the keys go straight back; a
# menu is seen on the frame after it commits. Two screens, A (the desk's) and
# B beside it; the window on B, the pointer on A when the dialog comes. A
# desk of its own (DESK_PROFILE_MAPS logs when each was seen and ready) ----
d_rt=/tmp/xdgd; d_cfg=/tmp/cfgd
rm -rf "$d_rt" "$d_cfg"; mkdir -p "$d_rt" "$d_cfg/desk"; chmod 700 "$d_rt"
cat > "$d_cfg/desk/shell.conf" <<'DEOF'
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
echo "== $fails failed"
exit "$fails"

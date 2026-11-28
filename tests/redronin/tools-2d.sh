#!/bin/sh
# tools-2d.sh [OUT] -- the study's tools on a headless desk in 2D graphics
# (graphics = 2d), where the desk's motion clock runs a hundred times fast.
# The arming, the slips' holds and the two-press rule are reading time, on
# the wall's clock (docs/redronin/TOOLS.md), so they must last as long here
# as anywhere. headless.sh runs it in the Docker image (pixman); film-host.sh
# runs it on the host's GPU (GLES). Pictures go to OUT (default /out), with
# the renderer's name in theirs. Prints PASS/FAIL; exits with the failures.
#
# It never reaches the machine's power: DESK_TEST_NO_POWER=1 makes every
# power request a line in the log (src/power.c), and the caller may add more.
set -u
out=${1:-/out}
fails=0
pass() { echo "PASS: [2d] $*"; }
fail() { echo "FAIL: [2d] $*"; fails=$((fails + 1)); }
tag=${WLR_RENDERER:-gles2}

tmp=$(mktemp -d)
export DESK_TEST_NO_POWER=1 DESK_ALLOW_MULTIPLE=1
# never the speakers: with no Pulse or PipeWire to find, the desk would try ALSA
export DESK_SOUND=file:/dev/null
export XDG_RUNTIME_DIR="$tmp/xdg" XDG_CONFIG_HOME="$tmp/cfg" XDG_CACHE_HOME="$tmp/cache"
export XDG_DATA_HOME="$tmp/data" XDG_STATE_HOME="$tmp/state" HOME="$tmp/home"
# (a desk whose dojo lessons are done: their scroll is not what is tried here)
mkdir -p "$XDG_STATE_HOME/desk" && printf 'state = done\n' > "$XDG_STATE_HOME/desk/lessons"
export WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 XDG_SESSION_TYPE=wayland
export LANG=${LANG:-C.UTF-8}
unset WAYLAND_DISPLAY DISPLAY
mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/desk" "$XDG_CACHE_HOME" "$HOME" "$out"
chmod 700 "$XDG_RUNTIME_DIR"
cat > "$XDG_CONFIG_HOME/desk/shell.conf" <<'EOF'
lights_at_login = no
weather = no
graphics = 2d
ui_style = redronin
bind_defaults = redronin
EOF

log="$out/desk-2d-$tag.log"
desk --headless --size "${DESK_2D_SIZE:-1366x768}" > "$log" 2>&1 &
desk_pid=$!
i=0
while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 600 ]; do
	sleep 0.5; i=$((i + 1))
done
ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
if [ ! -S "$ctl" ]; then
	fail "no control socket"; kill "$desk_pid" 2>/dev/null; rm -rf "$tmp"; exit 1
fi
d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
# up: the room traced and the lamp lit (until then a frame can take seconds)
i=0
while ! grep -q 'the lamp is up' "$log" && [ $i -lt 240 ]; do sleep 0.5; i=$((i + 1)); done
sleep 2

st() { desk-ctl tool state; }
key() { desk-ctl tool key "$1" >/dev/null; }
shot() { grim "$out/$1-$tag.png" && echo "     picture: $1-$tag.png"; }
now() { date +%s.%N; }
# sleep until T seconds after the mark M
till() { sleep "$(awk -v m="$1" -v t="$2" -v n="$(now)" 'BEGIN { d = m + t - n; print (d > 0 ? d : 0) }')"; }
gone() { i=0; while ! st | grep -q '"open":"none"' && [ $i -lt 20 ]; do sleep 0.2; i=$((i + 1)); done; }
powered() { grep -c 'power: would ask logind' "$log"; }

grep -q 'room: the desk, .* at 2D' "$log" && pass "the desk is in 2D graphics ($(grep -m1 -o 'the desk, [0-9x]* at 2D' "$log"))" \
	|| fail "not in 2D graphics: $(grep -m1 'room: the desk' "$log")"

# ---- the arming lasts TOOLS_ARM_S (4 s) of the wall's clock ----
desk-ctl tool power >/dev/null; sleep 1
key End; key Return; m=$(now)
st | grep -q '"armed":"poweroff","stamped":""' && pass "power off armed" || fail "not armed: $(st)"
till "$m" 0.4; shot 30-2d-power-armed
till "$m" 3.0
st | grep -q '"armed":"poweroff"' && pass "still armed 3.0 s on (TOOLS_ARM_S is 4 s)" \
	|| fail "the arming lapsed before 3 s in 2D: $(st)"
till "$m" 4.8
st | grep -q '"armed":""' && pass "the arming lapses after 4 s" || fail "armed for ever: $(st)"
# ---- a double press is one press ----
# (both presses through one desk-ctl call, well under 80 ms apart: two
# calls cannot promise a gap, as each starts a process; tests/tools-test.c
# holds the 80 ms and 0.4 s edges exactly)
p0=$(powered)
desk-ctl tool type pp >/dev/null; sleep 0.6
st | grep -q '"armed":"poweroff","stamped":""' && [ "$(powered)" = "$p0" ] \
	&& pass "P pressed twice at once (a double press) arms, and does not fire" \
	|| fail "a double press fired: $(st)"
key Escape; gone
# ---- the quiet slip holds 1.4 s, a result slip 3.2 s, in 2D too ----
desk-ctl tool osd volume >/dev/null; m=$(now)
till "$m" 0.9
st | grep -q '"osd":true' && pass "the slip is up 0.9 s on (holds 1.4 s)" || fail "the slip went at once: $(st)"
till "$m" 2.4
st | grep -q '"osd":false' && pass "and gone by 2.4 s" || fail "slip stayed: $(st)"
desk-ctl tool taken "$(printf 'failed\tgrim')" >/dev/null; m=$(now)
till "$m" 0.4; shot 31-2d-notice
till "$m" 2.6
st | grep -q '"osd":true,.*"notice":"Nothing was taken' && pass "a result slip is up 2.6 s on (holds 3.2 s)" \
	|| fail "the result slip went early: $(st)"
till "$m" 4.4
st | grep -q '"osd":false,.*"notice":""' && pass "and gone by 4.4 s, the notice with it" \
	|| fail "result slip or notice stayed: $(st)"

# ---- the key scroll lists Super+/ itself ----
desk-ctl tool keys >/dev/null; sleep 1
desk-ctl tool type "every key" >/dev/null; sleep 0.3
st | grep -q '"matching":1,' && pass "the scroll lists its own key (Super + /)" || fail "no Super+/ row: $(st)"
key Escape; key Escape; gone

# ---- Suspend waits for its second press, and fires 0.6 s on (dry; after
# the slips: a desk that has asked to sleep may stop drawing for a while) ----
desk-ctl tool power >/dev/null; sleep 1
key s; m=$(now); sleep 0.2
st | grep -q '"armed":"suspend"' && [ "$(powered)" = "$p0" ] \
	&& pass "S arms suspend; nothing asked of logind yet" || fail "suspend at once: $(st)"
till "$m" 0.6; key s; sleep 1
grep -q 'power: would ask logind to Suspend (DESK_' "$log" \
	&& pass "S again 0.6 s on suspends (dry: $(grep -o 'would ask logind to Suspend ([A-Z_]*)' "$log" | tail -n 1))" \
	|| fail "suspend did not fire"
if [ -z "${DESK_POWER_DRY:-}" ]; then
	grep -q 'would ask logind to Suspend (DESK_TEST_NO_POWER)' "$log" \
		&& pass "DESK_TEST_NO_POWER alone keeps the power dry" || fail "DESK_TEST_NO_POWER not honoured"
fi
gone

# ---- last: Power off, two presses 0.6 s apart, fires (dry) ----
desk-ctl tool power >/dev/null; sleep 1
key End; key Return; m=$(now); till "$m" 0.6; key Return; sleep 2
grep -q 'power: would ask logind to PowerOff (DESK_' "$log" \
	&& pass "power off fires on a second press 0.6 s on (dry)" || fail "power off did not fire"

kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
grep -c -i -E 'assert|segfault|AddressSanitizer' "$log" | grep -q '^0$' && pass "no crash in the log" \
	|| fail "crash in the log"
rm -rf "$tmp"
echo "== [2d] $fails failed"
exit "$fails"

#!/bin/sh
# Red Ronin sound, tried on a headless desk of its own on a session bus of
# its own (run by headless.sh as: dbus-run-session -- sh sound-post.sh), so
# that the post box takes the notifications sent to it: notification_sound
# and rain_sound read from shell.conf and shown by desk-ctl query, read
# again when the file changes, a wrong value refused and said so, letters
# arriving and their chime rung without the desk falling over, and
# desk-ctl do sound. What would have been heard is written to
# /out/sound-heard.wav (DESK_SOUND=file:). Prints PASS/FAIL lines like
# headless.sh; exits with how many failed.
set -u
fails=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }
conf="$XDG_CONFIG_HOME/desk/shell.conf"
cp "$conf" "$conf.before-sound"
printf 'notification_sound = koto\nrain_sound = mixed\n' >> "$conf"
rm -f /out/sound-heard.wav
DESK_ALLOW_MULTIPLE=1 DESK_SOUND=file:/out/sound-heard.wav desk --headless --size 1280x800 \
	> /out/desk-sound.log 2>&1 &
pid=$!
i=0
while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 600 ]; do sleep 0.5; i=$((i + 1)); done
ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
[ -S "$ctl" ] || { fail "sound: no control socket"; cat /out/desk-sound.log; exit 1; }
d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
sleep 6
q() { desk-ctl query | grep -o '"sound":{[^}]*}'; }
notify() {
	busctl --user call org.freedesktop.Notifications /org/freedesktop/Notifications \
		org.freedesktop.Notifications Notify 'susssasa{sv}i' test 0 '' "$1" 'from the road' 0 0 5000
}

q | grep -q '"notification":"koto","rain":"mixed"' && pass "sound: shell.conf's chime and rain in the query: $(q)" \
	|| fail "sound: query $(q)"
notify 'A letter' >/dev/null 2>&1; sleep 2
grep -q 'post: a letter, and the koto rung' /out/desk-sound.log && kill -0 "$pid" 2>/dev/null \
	&& pass "sound: a notification rings the koto, and the desk is still up" \
	|| fail "sound: koto not rung for a letter ($(grep 'post:' /out/desk-sound.log | tail -n 2 | tr '\n' ' '))"
desk-ctl do sound furin >/dev/null 2>&1 && pass "sound: desk-ctl do sound furin" || fail "sound: do sound furin"
desk-ctl do sound rain-roof >/dev/null 2>&1 && pass "sound: desk-ctl do sound rain-roof (a loop, heard for a while)" \
	|| fail "sound: do sound rain-roof"
desk-ctl do sound gong >/dev/null 2>&1; [ $? -ne 0 ] && pass "sound: an unknown sound refused" \
	|| fail "sound: do sound gong accepted"
# the options changed in the file are read again on their own
sed -i 's/^notification_sound = .*/notification_sound = kane/; s/^rain_sound = .*/rain_sound = bamboo/' "$conf"
sleep 3
q | grep -q '"notification":"kane","rain":"bamboo"' && pass "sound: changed in shell.conf, read again: $(q)" \
	|| fail "sound: after the change $(q)"
sed -i 's/^notification_sound = .*/notification_sound = gong/' "$conf"
sleep 3
# (the file is read afresh from the defaults, as for every key: none since rr/integrate)
grep -q 'notification_sound is furin, rin' /out/desk-sound.log && q | grep -q '"notification":"none"' \
	&& pass "sound: a chime that is not one is reported, and the default (none) kept instead" \
	|| fail "sound: bad notification_sound: $(q)"
sed -i 's/^notification_sound = .*/notification_sound = none/' "$conf"
sleep 3
notify 'Quiet' >/dev/null 2>&1; sleep 2
q | grep -q '"notification":"none"' && ! grep -q 'post: a letter, and the none' /out/desk-sound.log \
	&& grep -q 'post: 2 letters' /out/desk-sound.log \
	&& pass "sound: notification_sound = none: the letter comes, nothing rung" \
	|| fail "sound: none: $(q)"
for c in furin rin shishi koto mokugyo kane shakuhachi; do
	sed -i "s/^notification_sound = .*/notification_sound = $c/" "$conf"
	sleep 2.2
	notify "$c" >/dev/null 2>&1; sleep 0.8
done
n=$(grep -c 'post: a letter, and the .* rung' /out/desk-sound.log)
[ "$n" -ge 8 ] && kill -0 "$pid" 2>/dev/null && pass "sound: every chime rung for a letter ($n rung)" \
	|| fail "sound: chimes rung $n"
# a chime by the other names shell.conf takes for it, in any case
desk-ctl do sound shishi-odoshi >/dev/null 2>&1 && desk-ctl do sound Koto >/dev/null 2>&1 \
	&& pass "sound: desk-ctl do sound shishi-odoshi / Koto (shell.conf's names, any case)" \
	|| fail "sound: do sound shishi-odoshi or Koto refused"
# a sender that rings its own bell (suppress-sound) is not rung for
n0=$(grep -c 'post: a letter, and the .* rung' /out/desk-sound.log)
busctl --user call org.freedesktop.Notifications /org/freedesktop/Notifications \
	org.freedesktop.Notifications Notify 'susssasa{sv}i' test 0 '' 'Own bell' 'rings itself' 0 \
	1 suppress-sound b true 5000 >/dev/null 2>&1; sleep 1.5
n1=$(grep -c 'post: a letter, and the .* rung' /out/desk-sound.log)
[ "$n1" -eq "$n0" ] && grep -q 'rings its own bell (suppress-sound): not rung' /out/desk-sound.log \
	&& pass "sound: suppress-sound honoured: the letter comes, no chime" \
	|| fail "sound: suppress-sound: chimes $n0 -> $n1"
# letter_sound = no is the switch for the chime as well
printf 'letter_sound = no\n' >> "$conf"
sleep 2.5
notify 'Silent desk' >/dev/null 2>&1; sleep 1.5
n2=$(grep -c 'post: a letter, and the .* rung' /out/desk-sound.log)
[ "$n2" -eq "$n1" ] && kill -0 "$pid" 2>/dev/null \
	&& pass "sound: letter_sound = no: no chime either (notification_sound left set)" \
	|| fail "sound: letter_sound = no still rang a chime ($n1 -> $n2)"
kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
# something was heard: the file is not all silence
bytes=$(tail -c +45 /out/sound-heard.wav 2>/dev/null | tr -d '\000' | wc -c)
[ "$bytes" -gt 1000 ] && pass "sound: what was heard is in sound-heard.wav" || fail "sound: silence written ($bytes)"
grep -c -i -E 'assert|segfault|AddressSanitizer' /out/desk-sound.log | grep -q '^0$' \
	&& pass "sound: no crash in its log" || fail "sound: crash in desk-sound.log"
mv "$conf.before-sound" "$conf"

# ---- sound = few (the default) against sound = all (rr/integrate) ----
# The same scripted session twice, on desks of their own: the drawer, the
# bookcase, the power tray, the shoji, a letter with a chime. DESK_SOUND_LOG
# says each sound asked for; under few only those that tell something play.
TELLS=' key-in lock-clunk beep tick tock shutter rec-start rec-stop rain thunder thunder-near thunder-far rain-drizzle rain-downpour rain-roof rain-engawa rain-bamboo rain-drip rain-drip-hard rain-leaf furin rin shishi koto mokugyo kane shakuhachi '
session() {   # session few|all
	cp "$conf" "$conf.before-few"
	printf 'sound = %s\nnotification_sound = koto\n' "$1" >> "$conf"
	rm -f "/out/sound-$1.log"
	DESK_ALLOW_MULTIPLE=1 DESK_SOUND=file:/dev/null DESK_SOUND_LOG="/out/sound-$1.log" \
		desk --headless --size 1280x800 > "/out/desk-sound-$1.log" 2>&1 &
	spid=$!
	i=0
	while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 600 ]; do sleep 0.5; i=$((i + 1)); done
	ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
	d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
	sleep 6
	for a in drawer drawer shelf shelf window window; do desk-ctl do $a >/dev/null 2>&1; sleep 1.5; done
	desk-ctl tool power >/dev/null 2>&1; sleep 1; desk-ctl tool key Escape >/dev/null 2>&1; sleep 1
	notify 'Counted' >/dev/null 2>&1; sleep 2
	kill "$spid" 2>/dev/null; wait "$spid" 2>/dev/null
	mv "$conf.before-few" "$conf"
}
session few
session all
pf=$(grep -c '^play ' /out/sound-few.log 2>/dev/null); pa=$(grep -c '^play ' /out/sound-all.log 2>/dev/null)
hf=$(grep -c '^held ' /out/sound-few.log 2>/dev/null); ha=$(grep -c '^held ' /out/sound-all.log 2>/dev/null)
bad=""
for n in $(sed -n 's/^play //p' /out/sound-few.log 2>/dev/null | sort -u); do
	case "$TELLS" in *" $n "*) ;; *) bad="$bad $n" ;; esac
done
echo "     sound few: ${pf:-0} played, ${hf:-0} held; all: ${pa:-0} played, ${ha:-0} held"
[ "${pa:-0}" -gt "${pf:-0}" ] && [ "${ha:-1}" -eq 0 ] && [ "${hf:-0}" -gt 0 ] && [ -z "$bad" ] \
	&& pass "sound: few plays only what tells (${pf} of ${pa} in the same session; the rest held)" \
	|| fail "sound: few against all: few ${pf}/${hf} all ${pa}/${ha}, incidental played under few:${bad:- none}"
grep -q '^play koto' /out/sound-few.log && pass "sound: under few the chosen chime still rings" \
	|| fail "sound: few held the chime: $(grep koto /out/sound-few.log)"
exit "$fails"

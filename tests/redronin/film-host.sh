#!/bin/sh
# film-host.sh [OUT] -- the checks the Docker suite cannot make, on the
# host's GPU: a headless desk drawn with GLES (WLR_RENDER_DRM_DEVICE, by
# default /dev/dri/renderD128) from this tree's build (build-install, or
# DESK_BUILD), with ffmpeg and desk-record from scripts/ to make a film.
#   - the recording seal is lit on the screen and not in the film
#     (film-clean.sh), at 1920x1080 and 1368x768
#   - pictures of the armed power tray and of the switcher, in GLES
#   - tools-2d.sh again, on GLES (2D graphics, the arming and holds on the
#     wall's clock)
# Nothing of it reaches the machine or the user's session: the power is dry
# twice over (DESK_POWER_DRY, DESK_TEST_NO_POWER), no system or session bus
# is reachable, systemctl/loginctl/notify-send are stubs that only write a
# line to a log (the power ones must stay empty), there is no sound
# server, HOME and every XDG directory are private, no autostart is read,
# and wayland-0 is never touched. Everything started is killed at the end.
# Prints PASS/FAIL, exits with the failures. Pictures and logs go to OUT
# (default out/redronin-host); film-host.sh OUT 2d runs tools-2d.sh alone.
set -u
root="$(cd "$(dirname "$0")/../.." && pwd)"
build=${DESK_BUILD:-$root/build-install}
out=$(mkdir -p "${1:-$root/out/redronin-host}" && cd "${1:-$root/out/redronin-host}" && pwd)
fails=0
pass() { echo "PASS: [host] $*"; }
fail() { echo "FAIL: [host] $*"; fails=$((fails + 1)); }
for t in ffmpeg grim; do
	command -v "$t" >/dev/null 2>&1 || { echo "film-host: $t is needed" >&2; exit 2; }
done
[ -x "$build/desk" ] || { echo "film-host: no $build/desk (ninja -C build-install)" >&2; exit 2; }

rm -f "$out"/*.png "$out"/*.mp4 "$out"/*.log   # (nothing of a run before taken for this one's)
tmp=$(mktemp -d)
stub="$tmp/stub"
mkdir -p "$stub" "$tmp/empty"
: > "$out/stub-power.log"
: > "$out/stub-notify.log"
for s in systemctl loginctl shutdown reboot poweroff notify-send; do
	l="$out/stub-power.log"
	[ "$s" = notify-send ] && l="$out/stub-notify.log"
	printf '#!/bin/sh\necho "%s $*" >> "%s"\n' "$s" "$l" > "$stub/$s"
	chmod +x "$stub/$s"
done

# ---- nothing reaches the machine, the session, or the user's things ----
unset WAYLAND_DISPLAY DISPLAY DESK_SESSION HYPRLAND_INSTANCE_SIGNATURE SWAYSOCK
export DESK_POWER_DRY=1 DESK_TEST_NO_POWER=1 DESK_ALLOW_MULTIPLE=1
# never the speakers: Pulse and PipeWire pointed nowhere would leave ALSA (rr/integrate)
export DESK_SOUND=file:/dev/null
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent/system_bus
export DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent/session_bus
export PULSE_SERVER=unix:/nonexistent PIPEWIRE_REMOTE=nonexistent DESK_RECORD_SOUND=off
export WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 XDG_SESSION_TYPE=wayland
export WLR_RENDER_DRM_DEVICE=${WLR_RENDER_DRM_DEVICE:-/dev/dri/renderD128}
export WLR_RENDERER=gles2   # (a headless desk takes pixman unless told)
export XDG_CONFIG_DIRS="$tmp/empty"
export PATH="$stub:$build:$root/scripts:$PATH"
export LANG=${LANG:-C.UTF-8}

pids=""
cleanup() {
	for p in $pids; do kill "$p" 2>/dev/null; done
	for p in $pids; do wait "$p" 2>/dev/null; done
	pkill -f "$tmp" 2>/dev/null
	rm -rf "$tmp"
}
trap cleanup EXIT INT TERM

# one desk, in its own world under $tmp/$1, at size $2
start_desk() {
	w="$tmp/$1"
	export HOME="$w/home" XDG_RUNTIME_DIR="$w/xdg" XDG_CONFIG_HOME="$w/cfg"
	export XDG_CACHE_HOME="$w/cache" XDG_DATA_HOME="$w/data" XDG_STATE_HOME="$w/state"
	export DESK_RECORD_DIR="$w/films"
	mkdir -p "$XDG_STATE_HOME/desk" && printf 'state = done\n' > "$XDG_STATE_HOME/desk/lessons"
	unset WAYLAND_DISPLAY
	mkdir -p "$HOME" "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/desk" "$XDG_CACHE_HOME" "$DESK_RECORD_DIR"
	chmod 700 "$XDG_RUNTIME_DIR"
	cat > "$XDG_CONFIG_HOME/desk/shell.conf" <<-'EOF'
	lights_at_login = no
	weather = no
	tiling = yes
	ui_style = redronin
	bind_defaults = redronin
	EOF
	log="$out/desk-$1.log"
	"$build/desk" --headless --size "$2" > "$log" 2>&1 &
	desk_pid=$!
	pids="$pids $desk_pid"
	i=0
	while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 600 ]; do
		sleep 0.5; i=$((i + 1))
	done
	ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
	[ -S "$ctl" ] || { fail "$1: no control socket"; return 1; }
	d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
	# (its socket is in the private runtime dir, never the session's)
	case "$ctl" in "$tmp"/*) ;; *) fail "$1: a socket outside $tmp: $ctl"; return 1 ;; esac
	i=0
	while ! grep -q 'the lamp is up' "$log" && [ $i -lt 240 ]; do sleep 0.5; i=$((i + 1)); done
	sleep 2
	grep -q 'Creating GLES2 renderer' "$log" && pass "$1: drawn with GLES2 on $WLR_RENDER_DRM_DEVICE" \
		|| { fail "$1: not drawn with GLES: $(grep -m1 -i 'renderer' "$log")"; return 1; }
}
stop_desk() {
	kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
}
st() { desk-ctl tool state; }
key() { desk-ctl tool key "$1" >/dev/null; }
gone() { i=0; while ! st | grep -q '"open":"none"' && [ $i -lt 20 ]; do sleep 0.2; i=$((i + 1)); done; }
# vermilion pixels (the seal's ground) in a box of a picture or film's last frame
red_in() {
	ffmpeg -loglevel error -i "$1" -frames:v 1 -vf "crop=$2,format=rgb24" \
		-f rawvideo - | od -An -v -tu1 -w3 | awk '$1 > 140 && $2 < 70 && $3 < 70 { n++ } END { print n + 0 }'
}

film_check() {
	name=$1
	if ! desk-ctl tool record >/dev/null 2>&1; then
		fail "$name: the recording could not be started"; return
	fi
	i=0
	while ! st | grep -q '"recording":true,"rec_seal":true' && [ $i -lt 25 ]; do
		sleep 0.2; i=$((i + 1))
	done
	sleep 1.5
	st | grep -q '"recording":true,"rec_seal":true' && pass "$name: the seal is lit while recording" \
		|| { fail "$name: no seal: $(st)"; return; }
	at=$(st | sed -n 's/.*"rec_seal_at":\[\([0-9,]*\)\],"rec_box":\[\([0-9,-]*\)\].*/\1,\2/p')
	# (grim cannot read a GLES screen 1366 wide: its 3-byte rows are not
	# whole words to pixman, so there is no picture to count in)
	grim "$out/$name-recording.png" 2>/dev/null || rm -f "$out/$name-recording.png"
	sleep 1
	desk-ctl tool record stop >/dev/null; sleep 4
	film=$(ls -t "$DESK_RECORD_DIR"/*.mp4 2>/dev/null | head -n 1)
	[ -n "$film" ] || { fail "$name: no film made ($(ls -a "$DESK_RECORD_DIR"))"; return; }
	cp "$film" "$out/$name-film.mp4"
	set -- $(echo "$at" | tr , ' ')
	if [ -f "$out/$name-recording.png" ]; then
		on=$(red_in "$out/$name-recording.png" "$3:$4:$1:$2")
		[ "$on" -ge 200 ] && pass "$name: the seal is on the screen ($on vermilion pixels)" \
			|| fail "$name: the seal is not on the screen ($on)"
	else
		echo "NOTE: [host] $name: grim could not read the screen; the seal on it is not counted"
	fi
	r=$(sh "$root/tests/redronin/film-clean.sh" "$film" $(($1 - $5)) $(($2 - $6)) "$3" "$4") \
		&& pass "$name: the seal is not in the film ($r)" || fail "$name: the seal was recorded: $r"
}

# ---- GLES at 1920x1080: the tray, the switcher, the film ----
[ "${2:-}" = 2d ] && skip=1 || skip=0
if [ $skip = 0 ] && start_desk gles-1920 1920x1080; then
	if command -v kitty >/dev/null 2>&1; then
		for t in one two three; do
			kitty -T "$t" >/dev/null 2>&1 &
			pids="$pids $!"
		done
	fi
	sleep 4
	desk-ctl tool power >/dev/null; sleep 1
	key End; key Return; sleep 0.5
	st | grep -q '"armed":"poweroff"' && pass "gles-1920: power off armed" || fail "not armed: $(st)"
	grim "$out/40-gles-power-armed.png" && echo "     picture: 40-gles-power-armed.png"
	key Escape; gone
	desk-ctl tool switcher >/dev/null; sleep 1.5
	n=$(st | sed -n 's/.*"switcher":\([0-9]*\).*/\1/p')
	[ "${n:-0}" -ge 2 ] && pass "gles-1920: the switcher spreads $n windows" \
		|| echo "NOTE: [host] the switcher has ${n:-0} windows (kitty did not open here)"
	grim "$out/41-gles-switcher.png" && echo "     picture: 41-gles-switcher.png"
	desk-ctl tool close >/dev/null; sleep 1
	film_check gles-1920
	stop_desk
fi
# ---- GLES at 1368x768: the film, and the hint size there ----
if [ $skip = 0 ] && start_desk gles-1368 1368x768; then
	film_check gles-1368
	stop_desk
fi

# ---- 2D graphics, on GLES (1368 wide: grim reads a GLES screen of it) ----
DESK_2D_SIZE=1368x768 sh "$root/tests/redronin/tools-2d.sh" "$out"
fails=$((fails + $?))

# ---- the stubs: nothing asked of the machine ----
if [ -s "$out/stub-power.log" ]; then
	fail "something called the power stubs:"; cat "$out/stub-power.log"
else
	pass "the systemctl/loginctl/shutdown stubs were never called"
fi
# (desk-record's letter saying where the film went: a stub, never the session's bus)
[ -s "$out/stub-notify.log" ] && echo "     notify-send (stub): $(wc -l < "$out/stub-notify.log") letter(s)"
grep -h 'power: would' "$out"/desk-*.log | sort | uniq -c | sed 's/^/     dry: /'
echo "== [host] $fails failed"
exit "$fails"

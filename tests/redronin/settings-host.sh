#!/bin/sh
# Settings (rr/settings), on the host: a headless desk of its own on the GPU, with the
# stand-in NetworkManager and BlueZ (desk-mock-netbt) on a private bus and a stand-in wpctl
# (tests/redronin/fake-bin) -- never the machine's own NetworkManager, BlueZ or PipeWire.
# Settings is opened by its key's action, every leaf is pictured at 1920x1080 and 1366x768
# into out/settings/, and a few settings are taken hold of with the pointer and read back
# from shell.conf, and the VPN switched on and off by name.
#
#   tests/redronin/settings-host.sh [BUILD_DIR]
#
# The Docker image runs it too (headless.sh), with what is installed there:
#   DESK_BIN=/usr/bin DESK_MOCK=... SETTINGS_DESKTOP=... SETTINGS_OUT=/out/settings
#   SETTINGS_RENDERER=pixman SIZES=1366x768
#
# Run it outside a desktop session's variables (it clears them itself) -- nothing here
# talks to the session's display, bus or sound.
set -u
root=$(cd "$(dirname "$0")/../.." && pwd)
b=${DESK_BIN:-${1:-$root/build-install}}
mock=${DESK_MOCK:-$b/desk-mock-netbt}
desktop=${SETTINGS_DESKTOP:-$b/applications/desk-settings.desktop}
out=${SETTINGS_OUT:-$root/out/settings}
mkdir -p "$out" /tmp/claude-1000
t=$(mktemp -d /tmp/claude-1000/dks.XXXX)
fails=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }

# ---- the isolation: none of the session's, none of the machine's ----
unset WAYLAND_DISPLAY DISPLAY XDG_SESSION_ID DESK_SESSION DBUS_SYSTEM_BUS_ADDRESS
export DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent
export DESK_SOUND=file:/dev/null DESK_TEST_NO_POWER=1 DESK_POWER_DRY=1 DESK_ALLOW_MULTIPLE=1
export XDG_CONFIG_DIRS= XDG_RUNTIME_DIR="$t/r" XDG_CONFIG_HOME="$t/c" XDG_CACHE_HOME="$t/k"
export XDG_STATE_HOME="$t/s" XDG_DATA_HOME="$t/d"
export WLR_BACKENDS=headless WLR_RENDER_DRM_DEVICE=/dev/dri/renderD128 WLR_RENDERER=gles2
export WLR_LIBINPUT_NO_DEVICES=1 LANG=C.UTF-8
export WPCTL_STATE="$t/wpctl.state" WPCTL_LOG="$t/wpctl.log"
export DESK_SETTINGS_MAP="$t/map"
export PATH="$root/tests/redronin/fake-bin:$b:$root/scripts:/usr/bin:/bin"
# the programs' entries: this build's Settings, not an installed one (/usr/local/share is left
# out; the desk's own data still comes from where it was built for)
mkdir -p "$t/share/applications"
cp "$desktop" "$t/share/applications/"
export XDG_DATA_DIRS="$t/share:/usr/share"
mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/desk" "$XDG_CACHE_HOME" "$XDG_STATE_HOME/desk"
chmod 700 "$XDG_RUNTIME_DIR"
printf 'state = done\n' > "$XDG_STATE_HOME/desk/lessons"
[ "$(command -v wpctl)" = "$root/tests/redronin/fake-bin/wpctl" ] || { echo "no stand-in wpctl"; exit 1; }

pids=""
# this test's Settings only: those running with its own runtime dir, never somebody's own
settings_pids() {
	for p in $(pgrep -U "$(id -u)" -x desk-settings 2>/dev/null); do
		tr '\0' '\n' < "/proc/$p/environ" 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$t/r" && echo "$p"
	done
}
cleanup() {
	for p in $pids; do kill "$p" 2>/dev/null; done
	[ -f "$t/bus.pid" ] && kill "$(cat "$t/bus.pid")" 2>/dev/null
	for p in $(settings_pids); do kill "$p" 2>/dev/null; done
	sleep 0.3
	rm -rf "$t"
}
trap cleanup EXIT INT TERM

# ---- the stand-in system bus ----
dbus-daemon --config-file="$root/tests/redronin/mock-bus.conf" --address="unix:path=$t/bus" \
	--fork --print-pid > "$t/bus.pid" || { echo "no private bus"; exit 1; }
export DESK_SYSTEM_BUS_ADDRESS="unix:path=$t/bus"
MOCK_VPNS="Kaisha VPN:vpn,Dojo WireGuard:wireguard" "$mock" "$t/mock.log" > "$t/mock.out" 2>&1 &
pids="$pids $!"
i=0; while ! grep -q 'MOCK ready' "$t/mock.log" 2>/dev/null && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
grep -q 'MOCK ready' "$t/mock.log" && pass "stand-in NetworkManager and BlueZ on a private bus" \
	|| { fail "the mock did not start"; exit 1; }

# every leaf drawn without a window (desk-settings --render): each one there, none empty
rm -rf "$out/render"
n=$("$b/desk-settings" --render "$out/render" --size 1366x768 2>"$t/render.err" | grep -c '^rendered ')
[ "$n" = 14 ] && [ "$(find "$out/render" -name '*.png' -size +20k | wc -l)" = 14 ] \
	&& pass "every leaf renders (14 pictures, --render)" \
	|| fail "--render: $n leaves; $(head -c 300 "$t/render.err")"

desk_up() {   # WxH
	cat > "$XDG_CONFIG_HOME/desk/shell.conf" <<'EOF'
theme = ronin-night
lights_at_login = no
weather = no
tiling = yes
ui_style = redronin
bind_defaults = redronin
sleep_plugged = never
screen_off = never
screen_off_plugged = never
EOF
	# (a display name set, though nothing is there: the desk then names its socket desk-N,
	# never wayland-0, and the headless backend opens nothing)
	# (on the GPU; but a screen 1366 wide on the processor: what NVIDIA's GLES gives grim of
	# it is 3 bytes a pixel, 4098 a row, which pixman cannot take -- no picture at all)
	r=gles2; [ "${1%x*}" = 1366 ] && r=pixman
	r=${SETTINGS_RENDERER:-$r}
	env WLR_RENDERER=$r WAYLAND_DISPLAY=dks-nothing-here XDG_RUNTIME_DIR="$XDG_RUNTIME_DIR" \
		DESK_SYSTEM_BUS_ADDRESS="$DESK_SYSTEM_BUS_ADDRESS" "$b/desk" --headless --size "$1" > "$out/desk-$1.log" 2>&1 &
	desk_pid=$!
	pids="$pids $desk_pid"
	i=0
	while ! ls "$XDG_RUNTIME_DIR"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
	ctl=$(ls "$XDG_RUNTIME_DIR"/desk-*.ctl 2>/dev/null | head -n 1)
	d=${ctl##*/desk-}; export WAYLAND_DISPLAY=${d%.ctl}
	case "$WAYLAND_DISPLAY" in wayland-0 | "") echo "refusing display '$WAYLAND_DISPLAY'"; exit 1 ;; esac
	# the room traced and the lamp up (till then the desk is dark, and counts on its clock)
	i=0; while ! grep -q 'the lamp is up' "$out/desk-$1.log" && [ $i -lt 240 ]; do sleep 0.5; i=$((i + 1)); done
	sleep 2
}
desk_down() {
	for p in $(settings_pids); do kill "$p" 2>/dev/null; done
	kill "$desk_pid" 2>/dev/null; wait "$desk_pid" 2>/dev/null
	rm -f "$XDG_RUNTIME_DIR"/desk-* "$XDG_RUNTIME_DIR"/wayland-* "$t/map"
	unset WAYLAND_DISPLAY
}
# Every word to the desk, and every picture, with this test's own display, runtime and bus on
# its command line -- and never while those are not the test's own (no stray dctl ever
# reaches a session's desk).
dctl() {
	case "${WAYLAND_DISPLAY:-}" in desk-[0-9]*) ;; *) echo "dctl: no test display" >&2; return 1 ;; esac
	case "$XDG_RUNTIME_DIR" in "$t"/*) ;; *) echo "dctl: not the test's runtime dir" >&2; return 1 ;; esac
	env XDG_RUNTIME_DIR="$XDG_RUNTIME_DIR" WAYLAND_DISPLAY="$WAYLAND_DISPLAY" \
		DESK_SYSTEM_BUS_ADDRESS="$DESK_SYSTEM_BUS_ADDRESS" "$root/scripts/desk-ctl" "$@"
}
tgrim() {
	case "${WAYLAND_DISPLAY:-}" in desk-[0-9]*) ;; *) return 1 ;; esac
	env XDG_RUNTIME_DIR="$XDG_RUNTIME_DIR" WAYLAND_DISPLAY="$WAYLAND_DISPLAY" grim "$@"
}
win() { dctl query | grep -o '{"title":"Settings"[^}]*}' | head -1; }
fld() { echo "$1" | sed -n "s/.*\"$2\":\([-0-9.]*\).*/\1/p"; }
settings_box() {
	w=$(win); [ -n "$w" ] || return 1
	wx=$(fld "$w" x); wy=$(fld "$w" y); ww=$(fld "$w" w); wh=$(fld "$w" h)
	[ -n "$wx" ] && [ -n "$ww" ] || return 1
	# where the program's own surface is in the window the desk reports: the frame's
	# margin round it, the same each side, and the heading over it
	sw=$(sed -n 's/^size \([0-9]*\) [0-9]*$/\1/p' "$t/map" 2>/dev/null)
	sh_=$(sed -n 's/^size [0-9]* \([0-9]*\)$/\1/p' "$t/map" 2>/dev/null)
	if [ -n "$sw" ] && [ -n "$sh_" ]; then
		sx=$((wx + (ww - sw) / 2)); sy=$((wy + wh - sh_ - (ww - sw) / 2))
	else
		sx=$wx; sy=$wy
	fi
}
# a picture of the window, kept on the screen
shoot() {
	settings_box || return 1
	gx=$((wx - 12)); gy=$((wy - 12)); [ $gx -lt 0 ] && gx=0; [ $gy -lt 0 ] && gy=0
	gw=$((ww + 24)); gh=$((wh + 24))
	[ $((gx + gw)) -gt "$scr_w" ] && gw=$((scr_w - gx)); [ $((gy + gh)) -gt "$scr_h" ] && gh=$((scr_h - gy))
	gw=$((gw / 2 * 2)); gh=$((gh / 2 * 2))   # (grim refuses an odd size here)
	tgrim -g "$gx,$gy ${gw}x$gh" "$1" 2>"$t/grim.err" && return 0
	# (a screen 1366 wide: pixman will not take grim's rows of it -- the whole screen as
	# grim can, cut to the window afterwards)
	for fmt in ppm png jpeg; do
		if tgrim -t "$fmt" "$t/full.$fmt" 2>>"$t/grim.err"; then
			magick "$t/full.$fmt" -crop "${gw}x${gh}+${gx}+${gy}" +repage "$1" && return 0
		fi
	done
	echo "grim: $(tail -3 "$t/grim.err")"
	return 1
}
page_is() { i=0; while ! grep -q "^page [0-9]* $1\$" "$t/map" 2>/dev/null && [ $i -lt 30 ]; do sleep 0.2; i=$((i + 1)); done
	grep -q "^page [0-9]* $1\$" "$t/map"; }
# take hold of something on the map (row/opt/tab/card ... the rest of its line), in the window
click_map() {
	line=$(grep "$1" "$t/map" | head -1)
	[ -n "$line" ] || return 1
	set -- $line
	shift $(($# - 2))
	settings_box || return 1
	dctl do pointer $((sx + ${1%.*})) $((sy + ${2%.*})) >/dev/null
	sleep 0.3
	dctl do button left click >/dev/null
	sleep 0.8
}
# the form slid with the wheel until what is wanted is in sight
scroll_to() {
	settings_box || return 1
	n=0
	while ! grep -q "$1" "$t/map" && [ $n -lt 30 ]; do
		dctl do pointer $((sx + sw * 3 / 4)) $((sy + sh_ / 2)) >/dev/null
		dctl do scroll 15 >/dev/null; sleep 0.3; n=$((n + 1))
	done
	sleep 0.4
	grep -q "$1" "$t/map"
}
conf_has() { grep -q "^$1 = $2\$" "$XDG_CONFIG_HOME/desk/shell.conf"; }

sizes=${SIZES:-1920x1080 1366x768}
first_size=${sizes%% *}
for size in $sizes; do
	scr_w=${size%x*}; scr_h=${size#*x}
	desk_up "$size"
	dctl binds 2>/dev/null | grep -q '^SUPER+I  *settings$' && pass "$size: Super+I is bound to settings" \
		|| fail "$size: Super+I: $(dctl binds | grep -i 'SUPER+I ' | tr '\n' ' ')"
	dctl binds 2>/dev/null | grep -q '^SUPER+CTRL+I  *addmaster$' && pass "$size: a master more on Super+Ctrl+I" \
		|| fail "$size: addmaster moved: $(dctl binds | grep addmaster | tr '\n' ' ')"
	dctl do settings >/dev/null
	i=0; while ! settings_box && [ $i -lt 40 ]; do sleep 0.25; i=$((i + 1)); done
	settings_box || echo "windows: $(dctl query | grep -o '"windows":\[[^]]*' | head -c 600)"
	sleep 2; settings_box   # (its size once it has come down onto the desk)
	settings_box && pass "$size: Settings opens (dctl do settings, as Super+I does): ${ww}x${wh} at $wx,$wy" \
		|| { fail "$size: no Settings window"; desk_down; continue; }
	page_is network && pass "$size: it opens at Network" || fail "$size: opened at $(grep ^page "$t/map")"
	sleep 2
	# every leaf, turned to as a second Settings asked for it would (one at a time)
	for leaf in network bluetooth sound displays appearance keyboard windows power notifications \
		users language lessons programs about; do
		dctl do settings "$leaf" >/dev/null
		if page_is "$leaf"; then
			sleep 1.2
			shoot "$out/$size-$leaf.png" \
				&& pass "$size: $leaf pictured" || fail "$size: $leaf: grim"
		else
			fail "$size: did not turn to $leaf"
		fi
	done
	[ -n "${TURNS_ONLY:-}" ] && { desk_down; continue; }
	[ "$(settings_pids | wc -w)" = 1 ] && pass "$size: still one Settings" \
		|| fail "$size: $(settings_pids | wc -w) Settings running"
	tgrim "$out/$size-whole-desk.png" 2>/dev/null
	if [ "$size" = "$first_size" ]; then
		# a tab, taken hold of with the pointer: the leaf turns
		click_map "^tab [0-9]* keyboard " && page_is keyboard && pass "a tab turns the book to its leaf" \
			|| fail "clicking the Keys tab: $(grep ^page "$t/map")"
		# a choice and a box, round through shell.conf
		scroll_to "^opt [0-9]* tiling_layout 1 "; click_map "^opt [0-9]* tiling_layout 1 " && sleep 0.5 && conf_has tiling_layout dwindle \
			&& pass "Keys: Layout Dwindle written as tiling_layout = dwindle" \
			|| fail "tiling_layout: $(grep tiling_layout "$XDG_CONFIG_HOME/desk/shell.conf")"
		dctl query | grep -q '"layout":"dwindle"' && pass "and the desk took it" \
			|| fail "the desk's layout: $(dctl query | grep -o '"layout":"[a-z]*"' | head -1)"
		dctl do settings windows >/dev/null; page_is windows
		click_map "^row [0-9]* throw_closed_windows " && conf_has throw_closed_windows no \
			&& pass "Windows: a box unticked written as no" \
			|| fail "throw_closed_windows: $(grep throw "$XDG_CONFIG_HOME/desk/shell.conf")"
		# written by hand: Settings reads it again
		sed -i 's/^throw_closed_windows = no$/throw_closed_windows = yes/' "$XDG_CONFIG_HOME/desk/shell.conf"
		sleep 2.5
		grep -q "^row .* throw_closed_windows " "$t/map" && click_map "^row [0-9]* throw_closed_windows " \
			&& conf_has throw_closed_windows no && pass "an edit by hand is read again (and the box goes on from it)" \
			|| fail "re-read: $(grep throw "$XDG_CONFIG_HOME/desk/shell.conf")"
		grep -q '^# ' "$XDG_CONFIG_HOME/desk/shell.conf" || true
		# a theme, from its card
		dctl do settings appearance >/dev/null; page_is appearance; sleep 1
		click_map "^card [0-9]* sakura " && sleep 0.5 && conf_has theme sakura \
			&& pass "Appearance: the Sakura card writes theme = sakura" \
			|| fail "theme card: $(grep '^theme' "$XDG_CONFIG_HOME/desk/shell.conf")"
		sleep 3
		shoot "$out/$size-appearance-sakura.png"
		# back to Ronin Night, and the room traced again in its wood before anything else
		# is taken hold of (while the new wood comes in the desk holds the old room)
		views=$(grep -c 'room: the views' "$out/desk-$size.log")
		click_map "^card [0-9]* ronin-night "
		i=0; while [ "$(grep -c 'room: the views' "$out/desk-$size.log")" -le "$views" ] && [ $i -lt 180 ]; do
			sleep 0.5; i=$((i + 1)); done
		sleep 3
		# Network: no tunnel listed till one has been seen on; then by name, on and off --
		# with the WireGuard device it makes while on -- and never its settings
		dctl do settings network >/dev/null; page_is network; sleep 1.5
		! grep -q '^row .* vpn ' "$t/map" && pass "Network: no profile taken for a VPN before one is seen on" \
			|| fail "VPN rows before any tunnel was on: $(grep '^row .* vpn ' "$t/map" | tr '\n' ';')"
		# (turned on elsewhere, as in Network connections: on the test bus, never the machine's)
		busctl --address="$DESK_SYSTEM_BUS_ADDRESS" call org.freedesktop.NetworkManager \
			/org/freedesktop/NetworkManager org.freedesktop.NetworkManager ActivateConnection ooo \
			/org/freedesktop/NetworkManager/Settings/101 / / >/dev/null
		i=0; while ! grep -q '^row .* vpn ' "$t/map" && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
		[ "$(grep -c '^row .* vpn ' "$t/map")" = 1 ] \
			&& pass "Network: the WireGuard tunnel, seen on, is listed (and its own device does not hide it)" \
			|| fail "VPN rows with the tunnel on: $(grep '^row' "$t/map" | tr '\n' ';')"
		vf="$XDG_STATE_HOME/desk/vpn-profiles"
		[ "$(stat -c %a "$vf" 2>/dev/null)" = 600 ] && grep -q "	wireguard	Dojo WireGuard" "$vf" \
			&& pass "Network: it is kept in vpn-profiles (0600): uuid, kind, name" \
			|| fail "vpn-profiles: $(stat -c %a "$vf" 2>/dev/null) $(grep -v '^#' "$vf" 2>/dev/null)"
		shoot "$out/$size-network-vpn-on.png"
		click_map "^row [0-9]* vpn " && grep -q 'NM DeactivateConnection vpn=Dojo WireGuard' "$t/mock.log" \
			&& pass "Network: a running WireGuard tunnel turned off (DeactivateConnection)" \
			|| fail "VPN off: $(grep 'NM Deactivate' "$t/mock.log" | tr '\n' ';') [$(win)] [$(grep -E '^(size|page|row .* vpn)' "$t/map" | tr '\n' ';')] [$sx,$sy]"
		sleep 1.5
		click_map "^row [0-9]* vpn " && grep -q 'NM ActivateConnection vpn=Dojo WireGuard device=/' "$t/mock.log" \
			&& pass "Network: and on again by its profile alone, though off it has no device" \
			|| fail "VPN on again: $(grep 'NM Activate' "$t/mock.log" | tail -2 | tr '\n' ';')"
		sleep 1
		! grep -q 'Kaisha VPN' "$vf" && ! grep -q 'Get\(Settings\|Secrets\) type=\(vpn\|wireguard\)' "$t/mock.log" \
			&& pass "nothing asked for a VPN profile's settings or secrets (Settings or the desk)" \
			|| fail "a VPN's settings were asked for: $(grep 'Get\(Settings\|Secrets\) type=\(vpn\|wireguard\)' "$t/mock.log" | head -2)"
		click_map "^row [0-9]* @wifi " && grep -q 'NM WirelessEnabled 0' "$t/mock.log" \
			&& pass "Network: the Wi-Fi radio off" || fail "wifi radio: $(tail -3 "$t/mock.log")"
		sleep 1.5
		[ "$(grep -c '^row .* vpn ' "$t/map")" = 1 ] \
			&& pass "Network: with Wi-Fi off, no saved Wi-Fi network shows up as a VPN" \
			|| fail "VPN rows with Wi-Fi off: $(grep -c '^row .* vpn ' "$t/map")"
		click_map "^row [0-9]* @wifi "
		# Bluetooth: a paired device connected
		dctl do settings bluetooth >/dev/null; page_is bluetooth; sleep 1.5
		click_map "^row [0-9]* bt " && grep -q 'BZ Disconnect name=Kiseru Earbuds' "$t/mock.log" \
			&& pass "Bluetooth: the connected earbuds let go" || fail "bt: $(grep '^BZ' "$t/mock.log" | tail -2)"
		# Sound: through the stand-in wpctl only
		dctl do settings sound >/dev/null; page_is sound; sleep 1.5
		click_map "^opt [0-9]* @sink 1 " && grep -q 'wpctl set-default 48' "$WPCTL_LOG" \
			&& pass "Sound: the earbuds made the speakers (wpctl set-default)" \
			|| fail "sink: $(grep -v get-volume "$WPCTL_LOG" | tail -3) map: $(grep -E '^(page|opt [0-9]* @sink)' "$t/map" | tr '\n' ';')"
		click_map "^opt [0-9]* @volume 3 " && grep -q 'wpctl set-volume @DEFAULT_AUDIO_SINK@ 0.75' "$WPCTL_LOG" \
			&& pass "Sound: volume 75%" || fail "volume: $(tail -3 "$WPCTL_LOG")"
		scroll_to "^opt [0-9]* sound 3 "; click_map "^opt [0-9]* sound 3 " && conf_has sound all && pass "Sound: Sounds All written as sound = all" \
			|| fail "sound level: $(grep '^sound' "$XDG_CONFIG_HOME/desk/shell.conf")"
		# Super+I with Settings put by out of sight: it is brought back with the keys
		dctl do minimize >/dev/null; sleep 1.5
		win | grep -q '"minimized":true\|"hidden":true' && pass "Settings put by (minimised)" \
			|| fail "minimise: $(win)"
		dctl do settings >/dev/null; sleep 2
		win | grep -q '"hidden":false' && win | grep -q '"focused":true' && win | grep -q '"minimized":false' \
			&& [ "$(settings_pids | wc -w)" = 1 ] \
			&& pass "Super+I brings the open Settings back, focused, and starts no other" \
			|| fail "raise: $(win) ($(settings_pids | wc -w) running)"
		# shell.conf held by another writer: the desk does not wait for it, keeps its line,
		# writes it once the lock is let go -- but never over a newer word written meanwhile
		sc="$XDG_CONFIG_HOME/desk/shell.conf"
		flock "$sc.lock" sleep 3 & hold=$!
		sleep 0.3
		t0=$(date +%s%N); dctl do theme yuki >/dev/null; t1=$(date +%s%N)
		[ $(( (t1 - t0) / 1000000 )) -lt 1500 ] && conf_has theme ronin-night \
			&& pass "shell.conf locked elsewhere: the desk answers at once and writes nothing yet" \
			|| fail "locked: $(( (t1 - t0) / 1000000 )) ms, $(grep '^theme' "$sc")"
		wait "$hold"
		i=0; while ! conf_has theme yuki && [ $i -lt 20 ]; do sleep 0.25; i=$((i + 1)); done
		conf_has theme yuki && pass "and once it is let go, the desk's line is written" \
			|| fail "queued line: $(grep '^theme' "$sc")"
		flock "$sc.lock" sleep 3 & hold=$!
		sleep 0.3
		dctl do theme sumi >/dev/null
		sed -i 's/^theme = .*/theme = sakura/' "$sc"   # (Settings' newer word, meanwhile)
		wait "$hold"; sleep 2.5
		conf_has theme sakura && pass "a newer word written meanwhile is not written over by the desk's queued one" \
			|| fail "newer word lost: $(grep '^theme' "$sc")"
		# and at the end: a line still waiting is written before the desk goes
		flock "$sc.lock" sleep 0.8 & hold=$!
		sleep 0.2
		dctl do theme dojo-morning >/dev/null
		kill "$desk_pid"; wait "$desk_pid" 2>/dev/null; wait "$hold"
		conf_has theme dojo-morning && pass "a line waiting when the desk quits is written as it goes" \
			|| fail "lost at quit: $(grep '^theme' "$sc")"
	fi
	grep -c -i -E 'segfault|AddressSanitizer|assert' "$out/desk-$size.log" | grep -q '^0$' \
		&& pass "$size: no crash in the desk's log" || fail "$size: crash in the log"
	desk_down
done
echo "== $fails failed"
exit "$fails"

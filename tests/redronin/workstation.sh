#!/bin/sh
# rr/workstation: the editor's workstation (docs/redronin/WORKSTATION.md), on a
# headless desk of its own -- its own runtime, config, data, state, cache and
# HOME, no session or system bus, no sound -- with three screens: 1920x1080,
# 2560x1440 and a 1920x1080 turned a quarter (1080x1920). A test window that
# says it is the editor (rr-tile-client, app_id rr-ws-code, titled as VS Code
# titles a project) comes up on each in turn: it is put in its case and laid out
# as a workstation, a terminal (another rr-tile-client, app_id foot) is started
# in the project the title names and lies in the bay, the plate has the
# project's git branch and that it has changes, the tanzaku tagged #work are on
# the tray, the incense holds a letter's sound. Its dialog is no part of it (in
# the middle of it, ready at once); leaving puts the stack back as it was. With
# Xwayland, the same for an X window of class jetbrains-studio, as Android
# Studio's is. Pictures in out/workstation/.
#   sh tests/redronin/workstation.sh [BUILD_DIR]     (default build-install)
set -u
root="$(cd "$(dirname "$0")/../.." && pwd)"
b="${1:-$root/build-install}"
[ -x "$b/desk" ] && [ -x "$b/rr-tile-client" ] || { echo "no $b/desk or rr-tile-client"; exit 2; }
outd="$root/out/workstation"
mkdir -p "$outd"
mkdir -p /tmp/claude-1000
s="${RR_SCRATCH:-$(mktemp -d /tmp/claude-1000/ws.XXXXXX)}"
rm -rf "$s/r" "$s/cfg" "$s/home"; mkdir -p "$s/r" "$s/cfg/desk" "$s/data/desk" "$s/state" "$s/cache" "$s/empty" "$s/home"
chmod 700 "$s/r"
fails=0
pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }
fld() { echo "$1" | sed -n "s/.*\"$2\":\"\{0,1\}\([-0-9a-zA-Z._]*\).*/\1/p"; }
# a project, in git, with a change not committed; and the tanzaku file
H="$s/home"
mkdir -p "$H/Projects/wsdemo"
( cd "$H/Projects/wsdemo" && HOME="$H" GIT_CONFIG_NOSYSTEM=1 git init -q -b trunk . \
	&& echo 'int main(void) { return 0; }' > main.c \
	&& HOME="$H" GIT_CONFIG_NOSYSTEM=1 git -c user.name=t -c user.email=t@t add main.c \
	&& HOME="$H" GIT_CONFIG_NOSYSTEM=1 git -c user.name=t -c user.email=t@t commit -q -m one \
	&& echo '/* changed */' >> main.c )
cat > "$s/data/desk/tanzaku" <<'EOF'
# DEsk: the tanzaku pinned to the desk (docs/TANZAKU.md)

[strip]
id = 11
colour = persimmon
writing = across
screen = HEADLESS-1
x = 40
y = 40
text = Fix the release build #work

[strip]
id = 12
colour = green
writing = across
screen = HEADLESS-1
x = 140
y = 40
text = buy rice

[strip]
id = 13
colour = indigo
writing = across
screen = HEADLESS-1
x = 240
y = 40
text = #work review the dialog patch

[strip]
id = 14
colour = rose
writing = across
screen = HEADLESS-1
x = 340
y = 40
text = work: answer Kenji about the Gradle cache
EOF
# the editor's desktop file, for its Name on the plate (it is never started from here)
mkdir -p "$s/data/applications"
printf '[Desktop Entry]\nType=Application\nName=Visual Studio Code\nExec=true\nNoDisplay=true\n' \
	> "$s/data/applications/rr-ws-code.desktop"
mkdir -p "$s/cfg/autostart"
for f in /usr/local/share/desk/autostart/*.desktop /usr/share/desk/autostart/*.desktop; do
	[ -e "$f" ] && printf '[Desktop Entry]\nType=Application\nHidden=true\n' > "$s/cfg/autostart/${f##*/}"
done
conf() {
cat > "$s/cfg/desk/shell.conf" <<EOF
lights_at_login = no
weather = no
tiling = yes
tiling_gap = 6
graphics = low
ui_style = redronin
bind_defaults = redronin
workspaces_per_screen = yes
editor = $1
workstation_terminal = env RR_APP_ID=foot $b/rr-tile-client wsterm ssd dark
workstation_editor_command = env RR_APP_ID=rr-ws-code $b/rr-tile-client "main.c - wsdemo - Visual Studio Code"
EOF
}
conf rr-ws-code
cat > "$s/cfg/desk/displays.conf" <<'EOF'

set = HEADLESS-1 + HEADLESS-2 + HEADLESS-3
screen = HEADLESS-1
enabled = yes
mode = 1920x1080@60.000 custom
position = 0,0
transform = normal
screen = HEADLESS-2
enabled = yes
mode = 2560x1440@60.000 custom
position = 1920,0
transform = normal
screen = HEADLESS-3
enabled = yes
mode = 1920x1080@60.000 custom
position = 4480,0
transform = 90
EOF
log="$s/desk.log"
E="env -u WAYLAND_DISPLAY -u DISPLAY -u XDG_SESSION_ID HOME=$H GIT_CONFIG_NOSYSTEM=1 \
	DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent \
	DESK_SOUND=file:/dev/null DESK_TEST_NO_POWER=1 DESK_POWER_DRY=1 XDG_CONFIG_DIRS=$s/empty \
	XDG_CONFIG_HOME=$s/cfg XDG_DATA_HOME=$s/data XDG_STATE_HOME=$s/state XDG_CACHE_HOME=$s/cache \
	XDG_RUNTIME_DIR=$s/r WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=3 WLR_LIBINPUT_NO_DEVICES=1 \
	WLR_RENDER_DRM_DEVICE=/dev/dri/renderD128 DESK_ALLOW_MULTIPLE=1 DESK_PROFILE_MAPS=1"
$E "$b/desk" > "$log" 2>&1 &
dpid=$!
i=0; while ! ls "$s/r"/desk-*.ctl >/dev/null 2>&1 && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
wd=$(ls "$s/r"/desk-*.ctl 2>/dev/null | head -n 1); wd=${wd##*/desk-}; wd=${wd%.ctl}
[ -n "$wd" ] || { echo "FAIL: no desk"; kill $dpid 2>/dev/null; exit 1; }
ctl() { env -u DISPLAY XDG_RUNTIME_DIR="$s/r" WAYLAND_DISPLAY="$wd" sh "$root/scripts/desk-ctl" "$@"; }
# (asked again while the desk is too busy to answer: its first minute bakes the room)
q() { n=0; while :; do o=$(ctl query 2>/dev/null); [ -n "$o" ] || [ $n -ge 5 ] && break; sleep 0.4; n=$((n + 1)); done; echo "$o"; }
dd() { ctl do "$@" >/dev/null 2>&1; }
st() { n=0; while :; do o=$(ctl do workstation status 2>/dev/null); [ -n "$o" ] || [ $n -ge 5 ] && break; sleep 0.4; n=$((n + 1)); done; echo "$o"; }
sv() { st | sed -n "s/^$1 //p"; }
j() { q | grep -o "{\"title\":\"$1\"[^}]*}" | head -n 1; }
box() { v=$(j "$1"); echo "$(fld "$v" x) $(fld "$v" y) $(fld "$v" w) $(fld "$v" h)"; }
up() { i=0; while ! j "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
gone() { i=0; while j "$1" | grep -q . && [ $i -lt 40 ]; do sleep 0.3; i=$((i + 1)); done; }
client() { ( exec env -u DISPLAY XDG_RUNTIME_DIR="$s/r" WAYLAND_DISPLAY="$wd" "$@" >/dev/null 2>&1 ) & }
shot() { env -u DISPLAY XDG_RUNTIME_DIR="$s/r" WAYLAND_DISPLAY="$wd" grim -o "$1" "$outd/$2.png" 2>/dev/null \
	&& echo "     picture: out/workstation/$2.png" || echo "     (no picture: $2)"; }
i=0; while ! grep -q 'the desk is up' "$log" && [ $i -lt 120 ]; do sleep 0.5; i=$((i + 1)); done
sleep 3
ED="main.c - wsdemo - Visual Studio Code"
inside() { # box A inside box B, give or take the paper's margin
	set -- $1 $2
	[ "$1" -ge $(( $5 - 2 )) ] && [ "$2" -ge $(( $6 - 2 )) ] \
		&& [ $(( $1 + $3 )) -le $(( $5 + $7 + 2 )) ] && [ $(( $2 + $4 )) -le $(( $6 + $8 + 2 )) ]
}
ctl binds | grep -q 'SUPER+SHIFT+E.*workstation' && pass "Super+Shift+E is the workstation's" \
	|| fail "no Super+Shift+E bind: $(ctl binds | grep -i workstation)"

# ---- each screen: a 1920x1080, a 2560x1440, a turned one ----
phase() { # NAME POINTER_X POINTER_Y STACK
	name=$1; px=$2; py=$3; ws=$4; scr=$5
	dd pointer "$px" "$py"; sleep 0.5
	# nothing running: the bind starts the editor, and goes in as it comes
	dd workstation; up "$ED"; sleep 3
	[ "$(sv active)" = yes ] && [ "$(sv cased)" = yes ] && [ "$(sv stack)" = "$ws" ] \
		&& pass "$name: started by the bind, the editor in its case, stack $ws a workstation" \
		|| fail "$name: not in: $(st | tr '\n' ' ')"
	[ "$(fld "$(j "$ED")" thing)" = workstation ] && pass "$name: the query says so" || fail "$name: $(j "$ED")"
	up wsterm; sleep 2.5
	set -- $(sv side); side="$1 $2 $3 $4"
	set -- $(sv bay); bay="$1 $2 $3 $4"
	set -- $(sv editor_tile); etile="$1 $2 $3 $4"
	eb=$(box "$ED"); tb=$(box wsterm)
	[ "$eb" = "$etile" ] && pass "$name: the editor in its tile ($eb)" || fail "$name: editor $eb, its tile $etile"
	inside "$tb" "$bay" && [ "$(sv terminal)" = wsterm ] \
		&& pass "$name: its terminal ($tb) in the bay ($bay)" || fail "$name: terminal $tb, bay $bay, $(sv terminal)"
	echo "$(sv project)" | grep -q "/Projects/wsdemo$" && [ "$(sv branch)" = trunk ] \
		&& pass "$name: the plate: $(sv project | sed 's|.*/||') on $(sv branch)" || fail "$name: project $(sv project) branch $(sv branch)"
	i=0; while [ "$(sv dirty)" = unknown ] && [ $i -lt 30 ]; do sleep 0.5; i=$((i + 1)); done
	[ "$(sv dirty)" = yes ] && pass "$name: git says it has changes" || fail "$name: dirty $(sv dirty)"
	[ "$(sv strips)" = 3 ] && st | grep -q '^strip Fix the release build$' && ! st | grep -q 'buy rice' \
		&& pass "$name: three #work strips on the tray, not the rice" || fail "$name: strips: $(st | grep strip | tr '\n' ' ')"
	n0=$(grep -c '^\[strip\]' "$s/data/desk/tanzaku"); r=$(ctl do note new 2>&1); sleep 0.5
	echo "$r" | grep -q 'put by' && [ "$(grep -c '^\[strip\]' "$s/data/desk/tanzaku")" = "$n0" ] \
		&& pass "$name: the desk's tanzaku put by: no new strip written where it cannot be seen" \
		|| fail "$name: a strip written while put by: $(sv strips)"
	[ "$(sv cabinet)" = shown ] && pass "$name: the cabinet drawn ($side)" || fail "$name: cabinet $(sv cabinet)"
	shot "$scr" "workstation-$name"
	# the editor's dialog: no part of it, in the middle of it, ready at once
	pkill -USR1 -f "rr-tile-client $ED" ; up "${ED}dlg"; sleep 1.5
	d=$(j "${ED}dlg"); set -- $(box "$ED"); ex=$1; ey=$2; ew=$3; eh=$4
	set -- $(box "${ED}dlg")
	ddx=$(( ($1 + $3 / 2) - (ex + ew / 2) )); ddy=$(( ($2 + $4 / 2) - (ey + eh / 2) ))
	[ "$(fld "$d" thing)" = "" ] && [ "$(fld "$d" tiled)" = false ] && [ ${ddx#-} -le 3 ] && [ ${ddy#-} -le 3 ] \
		&& [ "$(fld "$d" focused)" = true ] \
		&& pass "$name: its dialog plain, floating, in the middle of it, with the keys" \
		|| fail "$name: dialog $d off by $ddx,$ddy"
	r=$(grep -o "rr-dialogs: ${ED}dlg ready after [0-9.]* ms, [0-9]* frames" "$log" | tail -n 1)
	n=$(echo "$r" | sed -n 's/.*ms, \([0-9]*\) frames.*/\1/p')
	[ -n "$n" ] && [ "$n" -le 3 ] && pass "$name: ${r#rr-dialogs: }" || fail "$name: dialog not ready within 3 frames: [$r]"
	[ "$(box "$ED")" = "$eb" ] && pass "$name: the editor stayed where it was" || fail "$name: editor moved to $(box "$ED")"
	shot "$scr" "workstation-$name-dialog"
	pkill -USR1 -f "rr-tile-client $ED"; gone "${ED}dlg"; sleep 1
	# leaving: the stack laid out as before, the editor paper again
	dd workstation leave; sleep 2.5
	lay1=$(grep "\] stack $ws laid out" "$log" | tail -n 1)
	[ "$(sv active)" = no ] && [ "$(fld "$(j "$ED")" thing)" = "" ] && [ "$(sv cabinet)" = hidden ] \
		&& echo "$lay1" | grep -q "laid out master" \
		&& pass "$name: left: the editor paper, the cabinet gone, the stack master again" \
		|| fail "$name: after leaving: $(st | tr '\n' ' ') / $(j "$ED") / [$lay1]"
	[ "$(box "$ED")" != "$eb" ] && pass "$name: the editor tiled as the stack was ($(box "$ED"))" || fail "$name: editor still at $eb"
	# and back in (the editor running: no second one)
	dd workstation; sleep 1.5
	# (in its tile as it is now: the first-run scroll going may have given the screen more room)
	i=0; while { [ "$(sv active)" != yes ] || [ "$(box "$ED")" != "$(sv editor_tile)" ]; } && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
	[ "$(sv active)" = yes ] && [ "$(box "$ED")" = "$(sv editor_tile)" ] && [ "$(q | grep -o "\"title\":\"$ED\"" | wc -l)" -eq 1 ] \
		&& pass "$name: in again, the same editor, in its tile" || fail "$name: back in: $(st | tr '\n' ' ') $(box "$ED")"
	# the editor closed: out, the stack as it was
	pkill -TERM -f "rr-tile-client $ED"; gone "$ED"; sleep 1.5
	[ "$(sv active)" = no ] && grep "\] stack $ws laid out" "$log" | tail -n 1 | grep -q "laid out master" \
		&& pass "$name: the editor closed, the stack master again" || fail "$name: after closing: $(st | tr '\n' ' ')"
	pkill -TERM -f "rr-tile-client wsterm"; gone wsterm; sleep 1
}
phase 1080p 960 540 1 HEADLESS-1
phase 1440p 3200 720 2 HEADLESS-2
phase portrait 5020 960 3 HEADLESS-3

# ---- the incense: a letter held unheard, the box still has it ----
dd pointer 960 540; sleep 0.3
dd workstation; up "$ED"; sleep 3
set -- $(sv incense_at)
dd pointer $(( $1 + $3 / 2 )) $(( $2 + $4 / 2 )); sleep 0.3; dd button left down; dd button left up; sleep 1
[ "$(sv incense | cut -d' ' -f1)" = lit ] && [ "$(sv hushed)" = yes ] && pass "a click on the incense lights it: letters hushed" \
	|| fail "incense: $(sv incense) $(sv hushed)"
dd workstation incense off; sleep 0.5
dd workstation incense on 12; sleep 1.5
[ "$(sv incense | cut -d' ' -f2)" -ge 720 ] 2>/dev/null && pass "lit twelve minutes ago: $(sv incense)" \
	|| fail "incense on 12: $(sv incense)"
shot HEADLESS-1 workstation-1080p-incense
dd workstation incense off; sleep 0.5
[ "$(sv incense | cut -d' ' -f1)" = out ] && pass "snuffed" || fail "incense still $(sv incense)"
# a strip written: on the tray within a few seconds
sed -i 's/^text = buy rice$/text = buy rice #work/' "$s/data/desk/tanzaku"; sleep 5
[ "$(sv strips)" = 4 ] && pass "a strip tagged #work by hand comes onto the tray" || fail "strips $(sv strips)"
# shell.conf: workstation = off takes the case away
sed -i 's/^editor = .*/editor = rr-ws-code\nworkstation = off/' "$s/cfg/desk/shell.conf"; dd reload; sleep 3
[ "$(sv active)" = no ] && [ "$(fld "$(j "$ED")" thing)" = "" ] && pass "workstation = off: paper, the stack as it was" \
	|| fail "off: $(st | tr '\n' ' ')"
pkill -TERM -f "rr-tile-client $ED"; pkill -TERM -f "rr-tile-client wsterm"; sleep 1

# ---- X11: an X window of class jetbrains-studio, as Android Studio's ----
xd=$(grep -o 'DISPLAY=:[0-9]*' "$log" | head -n 1 | cut -d= -f2)
if [ -x "$b/rr-x11-dialog-client" ] && [ -n "$xd" ]; then
	conf android-studio; dd reload; sleep 2.5
	dd pointer 960 540; sleep 0.3
	AS="Ledger"
	( exec env -u WAYLAND_DISPLAY DISPLAY="$xd" RR_WM_CLASS=jetbrains-studio "$b/rr-x11-dialog-client" "$AS" >/dev/null 2>&1 ) &
	xp=$!
	up "$AS"; sleep 3
	[ "$(fld "$(j "$AS")" thing)" = workstation ] && [ "$(sv active)" = yes ] \
		&& pass "X11 jetbrains-studio: its main window in the case, a workstation" || fail "X11: $(j "$AS") $(st | tr '\n' ' ')"
	kill -USR1 $xp; up "${AS}dlg"; sleep 1.5
	p=$(j "$AS"); c=$(j "${AS}dlg")
	dx=$(( ($(fld "$c" x) + $(fld "$c" w) / 2) - ($(fld "$p" x) + $(fld "$p" w) / 2) ))
	dy=$(( ($(fld "$c" y) + $(fld "$c" h) / 2) - ($(fld "$p" y) + $(fld "$p" h) / 2) ))
	[ "$(fld "$c" thing)" = "" ] && [ ${dx#-} -le 3 ] && [ ${dy#-} -le 3 ] && [ "$(fld "$c" focused)" = true ] \
		&& pass "X11: its transient, modal dialog plain, in the middle of it, with the keys" || fail "X11 dialog: $c over $p ($dx,$dy)"
	r=$(grep -o "rr-dialogs: ${AS}dlg ready after [0-9.]* ms, [0-9]* frames" "$log" | tail -n 1)
	n=$(echo "$r" | sed -n 's/.*ms, \([0-9]*\) frames.*/\1/p')
	[ -n "$n" ] && [ "$n" -le 3 ] && pass "X11: ${r#rr-dialogs: }" || fail "X11 dialog not ready within 3 frames: [$r]"
	shot HEADLESS-1 workstation-x11-dialog
	kill -USR1 $xp; sleep 1
	kill -URG $xp; sleep 1
	m=$(grep -o 'rr-dialogs: an X11 menu seen after [0-9.]* ms' "$log" | tail -n 1)
	[ -n "$m" ] && [ "$(sv cased)" = yes ] && pass "X11: a menu over it (${m#rr-dialogs: }), the editor still the one cased" \
		|| fail "X11 menu: [$m] $(sv cased)"
	kill -URG $xp; sleep 0.5
	kill $xp 2>/dev/null; wait $xp 2>/dev/null
	pkill -TERM -f "rr-tile-client wsterm"
else
	echo "SKIP: X11 (no Xwayland here, or no rr-x11-dialog-client)"
fi
sleep 1
kill $dpid 2>/dev/null; wait $dpid 2>/dev/null
grep -v CRITICAL "$log" | grep -c -i -E 'assert|segfault|AddressSanitizer' | grep -q '^0$' && pass "no crash in the log" \
	|| fail "crash in $log"
cp "$log" "$outd/desk.log"
echo "== $fails failed (log: out/workstation/desk.log)"
exit "$fails"

#!/bin/bash
# redronin-greeter.sh -- make the dojo login (SDDM theme red-ronin-dojo) from
# DEsk's own lock screen: the door at rest on a rainy night, rendered by
# desk-preview at the size given, and the parts the login moves itself, at
# the same size, hour and weather (assets/room.png, the room through the
# opening with the door in the wall; leaf.png, the door's leaf with the board
# and its slot; front.png, the noren hanging in front of it; key.png, the key
# going round; weather.png, the rain over all of it); and where the slot, the
# leaf, the wall and the key land, written into the theme's theme.conf as
# fractions of the picture.
#
#   scripts/redronin-greeter.sh [THEME_DIR] [WxH] [DESK_THEME]
#
# THEME_DIR defaults to packaging/redronin/sddm/red-ronin-dojo (a folder with
# no theme.conf is made from that one); WxH to 2560x1440. DESK_THEME is the
# desk's theme to make it in (docs/THEMES.md): the door at its hour and in
# its weather, and the slot's colours from its [Lock] greeter_* -- by default
# the theme the desk is in ($DESK_THEME, as the desk sets it), else Ronin
# Night. /usr/share/sddm/themes is root's, so make it in a folder of your
# own and copy that in:
#   scripts/redronin-greeter.sh ~/.cache/desk/greeter 2560x1440 sakura
#   sudo cp -r ~/.cache/desk/greeter/. /usr/share/sddm/themes/red-ronin-dojo/
# Run it as the user whose name and picture the door's board should show.
set -eu
here="$(cd "$(dirname "$0")/.." && pwd)"
dir="${1:-$here/packaging/redronin/sddm/red-ronin-dojo}"
size="${2:-2560x1440}"
theme="${3:-${DESK_THEME:-}}"
if [ ! -e "$dir/theme.conf" ]; then
	mkdir -p "$dir"
	cp -r "$here/packaging/redronin/sddm/red-ronin-dojo/." "$dir/"
fi
# the theme's file, the first place that has it (as theme.c looks)
ini=""
if [ -n "$theme" ]; then
	id=$(printf '%s' "$theme" | tr 'A-Z _' 'a-z--')
	IFS=:
	for d in ${DESK_THEME_PATH:-} "${XDG_DATA_HOME:-$HOME/.local/share}/desk/themes" \
		${XDG_DATA_DIRS:-/usr/local/share:/usr/share} "$here/themes/desk"; do
		[ -z "$d" ] && continue
		# (a folder of themes, or a data folder with desk/themes in it)
		for f in "$d/$id/theme.ini" "$d/desk/themes/$id/theme.ini"; do
			if [ -r "$f" ]; then ini="$f"; break 2; fi
		done
	done
	unset IFS
	[ -n "$ini" ] || echo "redronin-greeter: no theme called $theme; Ronin Night's colours" >&2
fi
lock_key() {   # [Lock] key in the theme's file, or the default given
	v=""
	[ -n "$ini" ] && v=$(awk -v k="$1" '/^\[/{s=($0=="[Lock]")} s && $1==k {sub(/^[^=]*=[ \t]*/, ""); print; exit}' "$ini")
	case "$v" in \#[0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F]) echo "$v" ;; *) echo "$2" ;; esac
}
light=$(lock_key greeter_light '#FFB04A')
paper=$(lock_key greeter_paper '#EFE6D2')
alert=$(lock_key greeter_alert '#7A0C10')
w="${size%x*}"
h="${size#*x}"
preview="${DESK_PREVIEW:-desk-preview}"
if [ -x "$here/build-install/desk-preview" ] && [ -z "${DESK_PREVIEW:-}" ]; then
	preview="$here/build-install/desk-preview"
fi
mkdir -p "$dir/assets"
# (desk-preview looks for it where it was found)
tdir=""
[ -n "$ini" ] && tdir="$(dirname "$(dirname "$ini")")"
out=$(DESK_THEME="${ini:+$id}" DESK_THEME_PATH="$tdir${DESK_THEME_PATH:+:$DESK_THEME_PATH}" DESK_LOCK_MOODS=1 DESK_LOCK_FRAME=9 \
	DESK_LOCK_LAYERS="$dir/assets" "$preview" --lock -s "$size" -o "$dir/assets/door.png")
slot=$(printf '%s\n' "$out" | awk '/^slot /{print $2, $3, $4, $5}')
if [ -z "$slot" ]; then
	echo "redronin-greeter: desk-preview gave no slot" >&2
	exit 1
fi
set -- $slot
fx=$(awk -v a="$1" -v w="$w" 'BEGIN{printf "%.5f", a / w}')
fy=$(awk -v a="$2" -v h="$h" 'BEGIN{printf "%.5f", a / h}')
fw=$(awk -v a="$3" -v w="$w" 'BEGIN{printf "%.5f", a / w}')
fh=$(awk -v a="$4" -v h="$h" 'BEGIN{printf "%.5f", a / h}')
# the leaf, where it goes into the wall, how far it slides, and the key
layers=$(printf '%s\n' "$out" | awk '/^layers /{print $2, $3, $4, $5, $7, $9, $11, $12, $13, $14}')
if [ -z "$layers" ]; then
	echo "redronin-greeter: desk-preview gave no layers (an older desk-preview?)" >&2
	exit 1
fi
set -- $layers
frac() { awk -v a="$1" -v d="$2" 'BEGIN{printf "%.5f", a / d}'; }
lx=$(frac "$1" "$w"); ly=$(frac "$2" "$h"); lw=$(frac "$3" "$w"); lh=$(frac "$4" "$h")
wx=$(frac "$5" "$w"); sl=$(frac "$6" "$w")
kx=$(frac "$7" "$w"); ky=$(frac "$8" "$h"); ks=$(frac "$9" "$h"); kn="${10}"
conf="$dir/theme.conf"
# (a theme.conf from before the door slid has none of these keys yet)
for k in leafX leafY leafW leafH wallX slide keyX keyY keyS keyN; do
	grep -q "^$k=" "$conf" || printf '%s=\n' "$k" >> "$conf"
done
sed -i -e "s/^slotX=.*/slotX=$fx/" -e "s/^slotY=.*/slotY=$fy/" \
	-e "s/^slotW=.*/slotW=$fw/" -e "s/^slotH=.*/slotH=$fh/" \
	-e "s/^leafX=.*/leafX=$lx/" -e "s/^leafY=.*/leafY=$ly/" -e "s/^leafW=.*/leafW=$lw/" -e "s/^leafH=.*/leafH=$lh/" \
	-e "s/^wallX=.*/wallX=$wx/" -e "s/^slide=.*/slide=$sl/" \
	-e "s/^keyX=.*/keyX=$kx/" -e "s/^keyY=.*/keyY=$ky/" -e "s/^keyS=.*/keyS=$ks/" -e "s/^keyN=.*/keyN=$kn/" \
	-e "s/^light=.*/light=$light/" -e "s/^paper=.*/paper=$paper/" -e "s/^alert=.*/alert=$alert/" "$conf"
named="${ini:+$id}"
echo "redronin-greeter: $dir/assets/door.png (${named:-ronin-night}), slot $fx $fy $fw $fh"

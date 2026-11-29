#!/bin/bash
# build-iso.sh -- the Red Ronin live/install ISO, with archiso.
#
# Run as root in an Arch Linux system or a privileged container:
#   docker run --rm --privileged -v "$PWD":/src -v /path/to/pkgs:/pkgs \
#       -v /path/to/out:/out archlinux:latest /src/packaging/redronin/iso/build-iso.sh
# /pkgs holds the desk-redronin and calamares packages (packaging/redronin/arch
# and the AUR's calamares, built with makepkg); the ISO goes to /out.
#
# It is archiso's baseline profile (the smallest one that boots), not releng
# (Arch's install medium, with its ~120 rescue tools): Calamares copies the
# live system to the disk as it is, so what is on the ISO is what is
# installed. packages.x86_64 is written here, whole:
#   - the system: what the installed machine runs, and nothing else;
#   - the live medium: what only the ISO needs to boot and install, which
#     Calamares takes out of the installed system again
#     (calamares/modules/shellprocess_after.conf).
# On top of it: DEsk · Red Ronin and Calamares from a local repository made
# of /pkgs, SDDM with the dojo's gate logging a live user (ronin) into DEsk,
# and "Install Red Ronin" in the drawer.
set -euo pipefail
src=${SRC:-/src}
pkgs=${PKGS:-/pkgs}
out=${OUT:-/out}
iso=$src/packaging/redronin/iso
work=/tmp/redronin-iso
rm -rf "$work"
mkdir -p "$work/repo"

# grub: mkarchiso makes the ISO's UEFI loader with the builder's own
pacman -Syu --noconfirm --needed archiso grub >/dev/null
cp -r /usr/share/archiso/configs/baseline "$work/profile"
p=$work/profile

# baseline is made for virtual machines and the cloud: out with its guest
# agents, cloud-init, sshd and systemd-networkd (Red Ronin has none of them;
# NetworkManager is the network)
a=$p/airootfs/etc
rm -rf "$a/systemd/system/cloud-init.target.wants" \
	"$a/systemd/system/multi-user.target.wants" \
	"$a/systemd/system/network-online.target.wants" \
	"$a/systemd/system/sockets.target.wants" \
	"$a/systemd/system/systemd-networkd-wait-online.service.d" \
	"$a/systemd/network" "$a/systemd/networkd.conf.d" "$a/systemd/resolved.conf.d" \
	"$a/ssh"
# the mirrors, uncommented while the ISO is made, as Arch's install medium
# does it (its pacman hooks, which take themselves out after): the installed
# system can then update
mkdir -p "$a/pacman.d/hooks"
cp /usr/share/archiso/configs/releng/airootfs/etc/pacman.d/hooks/uncomment-mirrors.hook \
	/usr/share/archiso/configs/releng/airootfs/etc/pacman.d/hooks/zzzz99-remove-custom-hooks-from-airootfs.hook \
	"$a/pacman.d/hooks/"

# the local repository
cp "$pkgs"/*.pkg.tar.zst "$work/repo/"
repo-add -q "$work/repo/redronin.db.tar.gz" "$work/repo/"*.pkg.tar.zst
cat >> "$p/pacman.conf" <<EOF

[redronin]
SigLevel = Optional TrustAll
Server = file://$work/repo
EOF

# what goes on it: all of it, not baseline's list
cat > "$p/packages.x86_64" <<'EOF'
# --- the system: all of this is installed ---
base
linux
linux-firmware
sof-firmware
intel-ucode
amd-ucode
mkinitcpio
e2fsprogs
dosfstools
grub
efibootmgr
sudo
networkmanager
bluez
bluez-utils
pipewire
pipewire-pulse
wireplumber
mesa
vulkan-intel
vulkan-radeon
# the desk, its one terminal and its launcher
desk-redronin
kitty
fuzzel
mate-polkit
gnome-keyring
noto-fonts-cjk
# screenshots and recordings, on Windows 11's keys (rr/capture)
grim
slurp
wl-clipboard
wf-recorder
# a firewall that lets nothing in it was not asked for (/etc/nftables.conf),
# memory squeezed into zram before the disk (/etc/systemd/zram-generator.conf)
nftables
zram-generator
# the dojo's gate (SDDM's greeter runs on X)
sddm
qt6-declarative
qt6-svg
qt6-wayland
xorg-server
# --- the live medium only: shellprocess_after.conf removes these ---
mkinitcpio-archiso
syslinux
edk2-shell
calamares
rsync
btrfs-progs
xfsprogs
EOF

# the live system's files, and Calamares' config
cp -a "$iso/airootfs/." "$p/airootfs/"
mkdir -p "$p/airootfs/etc/calamares"
cp -a "$iso/calamares/." "$p/airootfs/etc/calamares/"

# services: SDDM as the display manager, NetworkManager, and the live user
# made before SDDM starts
s=$p/airootfs/etc/systemd/system
mkdir -p "$s/multi-user.target.wants"
ln -sf /usr/lib/systemd/system/sddm.service "$s/display-manager.service"
ln -sf /usr/lib/systemd/system/NetworkManager.service "$s/multi-user.target.wants/NetworkManager.service"
ln -sf ../redronin-live.service "$s/multi-user.target.wants/redronin-live.service"

# its name, the airootfs as releng packs it (squashfs, xz), and the scripts'
# permissions
sed -i \
	-e 's/^iso_name=.*/iso_name="redronin"/' \
	-e 's/^iso_label=.*/iso_label="REDRONIN_$(date --date="@${SOURCE_DATE_EPOCH:-$(date +%s)}" +%Y%m)"/' \
	-e 's/^iso_publisher=.*/iso_publisher="Red Ronin <https:\/\/github.com\/AhmedZaeem\/DEsk>"/' \
	-e 's/^iso_application=.*/iso_application="Red Ronin live and install medium"/' \
	-e 's/^airootfs_image_type=.*/airootfs_image_type="squashfs"/' \
	-e "s/^airootfs_image_tool_options=.*/airootfs_image_tool_options=('-comp' 'xz' '-Xbcj' 'x86' '-b' '1M' '-Xdict-size' '1M')/" \
	"$p/profiledef.sh"
sed -i 's|^file_permissions=(|file_permissions=(\n  ["/usr/local/bin/redronin-live-setup"]="0:0:755"\n  ["/usr/local/bin/redronin-install"]="0:0:755"|' "$p/profiledef.sh"

# the boot menus (BIOS: syslinux; UEFI: GRUB) say what it is
sed -i 's/Arch Linux (%ARCH%/Red Ronin live and install medium (%ARCH%/' \
	"$p/grub/grub.cfg" "$p/grub/loopback.cfg" "$p/syslinux/syslinux-linux.cfg" \
	"$p/efiboot/loader/entries/01-archiso-linux.conf"
sed -i 's/^MENU TITLE Arch Linux$/MENU TITLE Red Ronin/' "$p/syslinux/syslinux.cfg"
for f in grub/grub.cfg grub/loopback.cfg syslinux/syslinux-linux.cfg; do
	grep -q 'Red Ronin live and install medium' "$p/$f"
done

mkdir -p "$out"
mkarchiso -v -w "$work/work" -o "$out" "$p"
ls -la "$out"

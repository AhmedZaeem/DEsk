# DEsk · Red Ronin

A fork of [DEsk](https://github.com/fyzugx/DEsk) by fyzugx, the skeuomorphic Wayland
desktop. It is reworked into a quiet Japanese study at night: the room of a masterless
samurai (*rōnin*), with Hyprland's keys, tiling and per-screen workspaces. DEsk's own
design and nearly all of its code are fyzugx's. This fork changes and adds to it,
and keeps it under the same MIT license.

![The desk at night, lightning through the shoji window, a pine branch in its shadow](docs/redronin/night-storm.jpg)

## AI disclosure

**This fork was written with AI.** Its changes were made by **Claude** (Anthropic's model,
in Claude Code), directed by the fork's maintainer:
- the maintainer said what was wanted and what was wrong, after using the desk day to day;
- the model wrote the code, tested it, and installed it on the maintainer's machine.

Each round of changes was checked before it was installed:
- reviewed by a separate AI agent that had not written it; the bugs it found were fixed;
- built and tested in Docker, with headless end-to-end checks driven through `desk-ctl` and
  the unit tests;
- where a test DEsk could run, its look was checked from screenshots.

**It is used every day on real hardware.** The maintainer runs DEsk Red Ronin as their desktop
on an Arch Linux laptop with an NVIDIA RTX A5000 and NVIDIA's proprietary driver, on two or three
screens. Everything listed below, including explicit sync, the storm, the 3D workspace changes
and the tiling, works there.

Nothing here has had a human code review line by line. Read it as you would any code an AI
wrote: it is tested and in daily use, but on one kind of machine. It has not been proven on
every GPU and setup.

## What was changed, and why

### Moving and tiling windows like Hyprland
- **Tiling:** master, dwindle, columns and monocle layouts, gaps and ratios (`src/tile.c`).
  *Why:* DEsk only floats windows, and the maintainer comes from Hyprland.
- **Keys:** Hyprland's keys for focus, move, swap, resize, split and workspaces, plus a lone
  Super tap for the launcher. Your own binds go in `shell.conf`. *Why:* to keep the
  maintainer's muscle memory.
- **Per-screen workspaces:** each screen shows its own workspace. Super+N goes to the screen
  already showing N, or brings N to this one; `workspace_screen` binds a workspace to a
  screen. *Why:* switching on one screen used to change every screen.
- **Moving between screens:** Super+Alt+arrows jumps to the next screen, and
  Super+Ctrl+Shift+arrows sends a window there. *Why:* to get around three screens by
  keyboard.
- **Focus follows the mouse** (`focus_follows_mouse`): the window you move into gets the
  keys, without a click and without being raised. Menus and popups are left alone. *Why:*
  as in Hyprland.
- **Layer-shell:** bars and launchers such as fuzzel and waybar. *Why:* so the usual
  Wayland tools work.

### Smoothness and the machine
- **Window glides:** a window's frame and shadow are stretched while it glides, and redrawn
  once where it lands. Over a test run, dropped frames went from 25 to 2. *Why:* the frame was
  repainted on the CPU every frame of every glide.
- **The room's backgrounds:** they are drawn at low GPU priority, and in smaller pieces once
  the desk is up. *Why:* for the first minute after login the desk was dropping frames.
- **Swift motion** (`motion = swift`) and less bounce. *Why:* the animations felt slow.
- **Explicit sync:** `packaging/redronin/wlroots-0.18.3-explicit-sync.patch` makes wlroots 0.18
  wait for a client's finished frame, and release buffers behind a GPU fence; DEsk then
  offers `linux-drm-syncobj-v1`. *Why:* on NVIDIA there is no implicit sync, and Chromium
  flickered and showed stale pages.
- **Plugged in** (`screen_off_plugged`, default never): the screen doesn't dim or lock while on
  the mains.
- **Measuring tools:** a frame profiler you can switch on per login (`~/.config/desk/environment`),
  per-tick timings (`DESK_PROFILE_TICKS`), and `desk-ctl do pointer X Y` for tests. *Why:* to
  measure smoothness rather than guess.

### The Japanese / ronin look
- **The calligrapher's desk:** a *shitajiki* writing mat, washi headings with a brushed rule, a
  red *hanko* seal on the window with the keys, workspaces counted in *daiji* (壱 弐 参), a
  negoro-lacquer desk, and an empty workspace showing an ensō on a practice sheet.
  ![Changing workspace: the old one rolls up as an emakimono](docs/redronin/workspace-scroll.jpg)
- **Workspace changes in 3D** on the GPU (`src/wstrans.c`): the emakimono scroll (the default),
  plus katana, byōbu and shoji. *Why:* switching was an instant cut.
- **The night and the storm** (`src/storm.c`):
  - the desk at night, with a shoji window's light across it;
  - lightning that differs every time: near or far, here or there in the sky, with a pine
    branch and the lattice in its shadows;
  - a cord that opens the window: rain is heard, its streaks run through the light, and drops
    blow in and splash.
  - Rain and thunder are only heard with the window open, and both are made in code, not
    recordings.
  - **The rain in layers** (`src/sfx.c`, `src/storm.c`): drizzle, steady and downpour beds
    crossfaded as the storm eases off and comes down hard on its own; the rain on the kawara
    tiles, on the engawa's boards and on the bamboo over them, each where it is; drops off the
    eave into a puddle, the stone basin and onto the stepping stone, and the bamboo shedding,
    played as they fall rather than looped. The loops are each a different length, so together
    they never come round the same. Thunder is heard as far off as it struck: overhead it
    tears and claps and then rolls; beyond the hills it only rumbles, seconds later.
    `rain_sound` chooses (mixed, drizzle, steady, downpour, roof, bamboo).
  - **Chimes for notifications** (`notification_sound`): furin (Edo glass or Nanbu iron), rin,
    shishi-odoshi, koto, mokugyo, kane or shakuhachi, each made a few ways so it is never quite
    the same twice. `desk-ctl do sound NAME` plays one; Shell Settings plays it as it is chosen.
    `sh tests/redronin/sounds.sh` writes every one out as a WAV with its spectrogram.
- **The lock screen:** a dojo's gate instead of a front door. Plaster and charred cedar, a
  lattice sliding door with shoji (it slides into the wall), a noren with a mitsudomoe, the
  password on black lacquer (合言葉), an andon lantern, and a hinoki name board.
  ![The dojo's gate](docs/redronin/dojo-gate.jpg)
- **The login screen:** the SDDM theme `red-ronin-dojo` is the same gate (`scripts/redronin-greeter.sh`
  draws it with your name), with the password typed into the lacquer board.
- **The clock** shows the keyboard layout (EN / ع …) when you have two.
  ![The clock: EN beside the workspace's 壱](docs/redronin/clock.jpg)
- **The drawer:** a look for Android Studio, a jade netsuke (`art/looks/android_netsuke.py`).
  ![The drawer, Android Studio as a jade netsuke among the desk's things](docs/redronin/drawer-netsuke.jpg)
- **GTK programs at night:** the DEsk GTK theme has a dark variant, *ink* (urushi lacquer,
  washi text, brass, persimmon-stained bars), taken whenever you prefer dark, unfocused windows
  included; your own stylesheet's accent and destructive colours carry through. *Why:* a dark
  preference or stylesheet put pale text on the paper theme's cream (`tests/redronin/gtk_contrast.py`).

### Small things
- **The dojo's lessons:** on the first login a sensei's scroll unrolls on the desk and teaches
  ten things by waiting for you to really do them (a terminal, the launcher, tiling, focus,
  workspaces, screens, the shoji, the panel and bookcase, the lock, the key scroll), each
  shown with the keys in force; a menkyo certificate at the end. Replay from Shell Settings
  or `desk-ctl do lessons` ([docs/redronin/LESSONS.md](docs/redronin/LESSONS.md)).
- **Super+Escape** opens the power tray instead of logging out at once. Log out,
  restart and power off take a second press, which stamps a hanko on the choice.
  Super+Shift+Escape still logs out.
- **The system tools** (the power tray, the snip, the recording seal, the volume,
  brightness and layout slip, the switcher's name slips, the key scroll on Super+/,
  the launcher's dress and `desk-ctl help`) share one look and one way of coming
  and going. [docs/redronin/TOOLS.md](docs/redronin/TOOLS.md) describes it.
- **The login screen's session list** shows the session you chose. *Why:* the old theme always
  said "Hyprland".
- **`desk-session`** reads `~/.config/desk/environment`, and a mistake in that file can't stop
  you from logging in.

## Installing

### The ISO: a whole system

The release has an ISO, `redronin-*.iso`, built from archiso's smallest profile (`baseline`),
not Arch's install medium with its rescue tools:
- It boots into a live DEsk Red Ronin, logged in as `ronin` with no password.
- **Install Red Ronin** in the drawer runs the **Calamares** installer. It asks for your
  language, keyboard and disk, and the user to make. Then it copies the live system to the
  disk, installs GRUB for UEFI, and removes the live-only pieces.

**What gets installed is the system and nothing else.** Calamares copies the live system as it
is, so the ISO carries only what the installed machine runs, plus a few live-medium packages
that the installer takes out again:
- **The system:** `base`, `linux` and its firmware (`linux-firmware`, `sof-firmware`, Intel's
  and AMD's microcode), `mkinitcpio`, GRUB and `efibootmgr`, `sudo`, the ext4 and FAT tools,
  NetworkManager, BlueZ, PipeWire with WirePlumber, Mesa with Vulkan for Intel and AMD.
- **The desk:** `desk-redronin` and what it depends on, `kitty` (the one terminal), `fuzzel`,
  MATE's polkit agent, GNOME Keyring, the Noto fonts with CJK.
- **The dojo's gate:** SDDM with Qt 6's QML, SVG and Wayland modules, and the X server its
  greeter runs on.
- **Removed by the installer:** Calamares and what only it needs, `mkinitcpio-archiso`,
  `syslinux`, `edk2-shell`, `rsync`, and the btrfs and XFS tools unless the disk got one of
  those file systems. With them go the live user, Calamares' settings and archiso's
  settings. The installer then sets up pacman's keyring, and the installed mirror list has
  its HTTPS mirrors enabled.

There is no browser, file manager, text editor besides the desk's own notepad, network or
Bluetooth tray applet, or rescue tools. Install what you want with pacman. In the QEMU test,
the installed system had **463 packages, 32 of them explicitly installed**, and those 463 are
exactly the list above with its dependencies (the old ISO installed about 707). The ISO is
1.5 GiB, down from 1.9 GiB.

![The installer](docs/redronin/installer.jpg)

Write it to a USB stick (`sudo dd if=redronin-*.iso of=/dev/sdX bs=4M status=progress`, or
Ventoy, Balena Etcher, Rufus) and boot from it. It's made by `packaging/redronin/iso/build-iso.sh`
from `packaging/redronin/arch/PKGBUILD` and the AUR's `calamares`.

**Tested in a QEMU virtual machine (UEFI, a blank 30 GB disk):**
1. It boots to the live desk through the ISO's GRUB menu. Under BIOS it boots through syslinux.
2. The installer opens from the drawer.
3. It erases the disk and installs.
4. The installed system boots through GRUB to the dojo's gate, with no automatic login.
5. Logging in reaches the desk. `pacman -Qq` shows none of the removed packages.

The desk itself runs daily on real hardware (see above). **The ISO's own route has not yet been
tried on real hardware:**
- booting the live image from a USB stick, and installing with Calamares onto a physical disk;
- BIOS (non-UEFI) installs, and installs next to another system. The live ISO does boot under
  BIOS in QEMU, but installing from it there was not tried.

The installed system has no `/boot/intel-ucode.img` or `/boot/amd-ucode.img`, because archiso
keeps `/boot` off the live system. The microcode still loads early from the initramfs, through
mkinitcpio's `microcode` hook. `pacman -Qk` reports those two files as missing, and reinstalling
`intel-ucode` and `amd-ucode` restores them.

The ISO also ships the open graphics drivers, not NVIDIA's proprietary one. On an NVIDIA machine
the live session runs on nouveau, which is untested; install the `nvidia` driver afterwards for
the setup that is tested. A virtual machine has no 3D, so DEsk draws in 2D there: no storm,
no 3D workspace changes.

### On an Arch Linux you already have

From the release (or a clone of the `redronin` branch):

```sh
tar xf DEsk-redronin-*.tar.gz && cd DEsk-redronin-*
./scripts/install_redronin.sh          # DEsk, its wlroots, Red Ronin's settings
./scripts/install_redronin.sh --sddm   # ... and the dojo's gate as the login screen
```

Then log out and pick **DEsk**. It installs to `/usr/local`, with wlroots 0.18 in
`/opt/desk-wlroots`. Your own `~/.config/desk` files are never overwritten.

This was tested by unpacking the release tarball on a fresh Arch Linux container and running
`install_redronin.sh --no-apps --yes`. DEsk, the patched wlroots, the power menu, the login entry
and the settings were all installed, and `desk --version` ran.

Other distributions: DEsk's own `scripts/install_session.sh` and the Debian and Nix packaging are
untouched, but the Red Ronin additions are only tested on Arch.

## Known gaps

- Explicit sync needs the patched wlroots built by the installer. With a wlroots 0.18 from the
  AUR or another repository, DEsk simply does not offer it.
- The storm is not drawn on a rotated screen. The 3D workspace changes run sideways on a
  portrait screen.
- Behind the lock screen's door you still walk into DEsk's Western study, not a dojo.
- DEsk's CPU use while apps are redrawing constantly is higher than it should be, and is
  being measured.

## Credits

DEsk: fyzugx and the DEsk authors (MIT). Red Ronin: AhmedZaeem, with Claude (Anthropic).

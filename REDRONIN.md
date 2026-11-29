[README](README.md) | **What changed, and why** | [DEsk upstream](docs/DESK-UPSTREAM.md)

# DEsk · Red Ronin: what changed, and why

This is the detailed record of the fork, for 0.3.0-redronin.1: every change, the reason for it,
how it was tested, the ISO and the known gaps. The front page, with pictures and the keys, is
[README.md](README.md).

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

## New in 0.3, and why

- **Freezes on NVIDIA** (rr/perf2): a frame is finished on the GPU before it is flipped (the
  scanout wait); the desk's own pictures stay on the GPU and only what changed is uploaded; the
  desk's thread no longer waits on threads kept off the CPU; re-reading `shell.conf` and the
  clock's ticks on three screens no longer stall it. *Why:* the desk froze for moments at a time
  on the maintainer's NVIDIA machine.
- **Settings** (rr/settings, Super+I): one app, an orihon with a leaf for each part of the desk,
  and one `shell.conf` writer shared with the desk, so a setting written by hand and one chosen
  in Settings are the same line. One module reads NetworkManager's VPN and WireGuard profiles for
  both Settings and the Control Panel. *Why:* the settings were spread over Shell Settings, the
  Control Panel and hand-edited files.
- **The editor workstation** (rr/workstation, Super+Shift+E): the chōba-dansu,
  [docs/redronin/WORKSTATION.md](docs/redronin/WORKSTATION.md). *Why:* the editor is where the
  maintainer spends the day.
- **The capture tool**: region, window and screen shots, and recordings of a region or a
  screen (Super+Shift+S or Print, Super+Print, Alt+Print, Super+Shift+R, Super+Alt+R), saved to
  `~/Pictures/Screenshots` and `~/Videos/Screen Recordings`. *Why:* the usual keys from other
  desktops, and the usual folders.
- **The themed terminal** (rr/term, `desk-terminal`, [docs/TERMINAL.md](docs/TERMINAL.md)):
  kitty in a frame of the desk's, recoloured when the theme changes. *Why:* the terminal was the
  one window that ignored the theme.
- **Dialogs** (rr/dialogs) come up at once, centred over their window, with the keys. *Why:*
  file choosers opened late, somewhere else, or behind.
- **First frames** (rr/glitch) are drawn at the tile's size; the paper and the lamp are kept
  across a change. *Why:* windows flashed at the wrong size as they opened.
- **Full screen** (rr/fsfix): back from full screen, a tiled window stays on its own screen.
  *Why:* a window on the right half of a screen came back on the next screen.
- **The login screen** (rr/greeter2): every screen a full login, the keys following the pointer,
  and a start screen.
- **Tiling, the second round** (rr/tile2): moves keep the layout whole, Super+Alt nudges a
  floating window, rules match an X11 class, one press re-tiles.

## Everything the fork changes

### Moving and tiling windows like Hyprland
- **Tiling:** master, dwindle, columns and monocle layouts, gaps and ratios (`src/tile.c`).
  *Why:* DEsk only floats windows, and the maintainer comes from Hyprland.
- **Keys:** Hyprland's keys for focus, move, swap, resize, split and workspaces, plus Super+D
  for the launcher (a lone Super tap does nothing by default, `super_tap`). Your own binds go in `shell.conf`. *Why:* to keep the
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
- **More of Hyprland's tiling** ([docs/TILING.md](docs/TILING.md)): glides turned mid-way,
  Super+drag to move or size, window rules, a layout per stack, the centred master, inner and
  outer gaps and smart gaps, pseudotiling, the scratchpad, groups (tabs), snapping, and each
  stack at home on a screen. *Why:* the maintainer's Hyprland habits, one by one.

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
- **No sleep on the mains** (`sleep_plugged = never`, in Red Ronin's shell.conf): DEsk holds
  logind's sleep block while plugged in and lets go on the battery; Sleep from the power tray
  or the Control Panel lets go, sleeps, and takes it again after waking. *Why:* the laptop
  must never suspend at the desk; a test desk once suspended it.
- **Tests never reach the machine:** one gate for power (`src/sysbus.c`): `DESK_POWER_DRY`
  and `DESK_TEST_NO_POWER` make a test desk only say what it would ask, or ask a test bus's
  stand-in logind, and are ignored (with a warning) in a real session; every test harness
  also plays its sounds to `/dev/null`. *Why:* the same incident.
- **The bookcase without stalls:** the book of every program printed on a thread of its own,
  the case redrawn only where it changed, and a sampler (`DESK_PROFILE_SAMPLE`,
  `scripts/desk-sample-report`). *Why:* the bookcase dropped frames while it opened.
- **A crash at window close fixed** in the explicit-sync patch: a waiting commit no longer
  uses a client's syncobj surface after the client has destroyed it. *Why:* DEsk crashed in
  `wlr_surface_unlock_cached` when some windows went away.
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
- **Themes** ([docs/THEMES.md](docs/THEMES.md)): Ronin Night (the default), Dojo Morning,
  Sakura, Yuki, Sumi and DEsk Classic, each a data file. One choice (`theme =`, Shell
  Settings, `desk-ctl do theme`) changes the paper and inks, the light and the night, the
  wood and mat, the lock's hour and weather, fuzzel's colours, the GTK variant (Yuki is ink),
  the Control Panel's lacquer and brass, the system tools, the lessons and the tanzaku. Ronin
  Night is unchanged to the bit. *Why:* one desk for every hour and season, not one look.
- **The Control Panel** is a lacquered tansu: Wi-Fi and Bluetooth drawers that list,
  join, pair and forget, and a stamped seal for each of sleep, lock, suspend and power.
  *Why:* the settings that matter day to day, in the desk's own language.
- **Tanzaku notes** ([docs/TANZAKU.md](docs/TANZAKU.md)): dyed washi strips on iron nails,
  written across or down in a brush hand, moved, thrown away and brought back, stirring in the
  shoji's draft. Super+Shift+N takes one out, Super+Alt+N brings the last back. *Why:* notes
  that belong on this desk.
- **Fewer sounds** (`sound = few`, the new default): only what tells you something plays: a
  chime if you chose one, the lock and its refusal, the shutter and the recorder, the clock's
  buzzer, the storm while the shoji is open. `sound = all` brings back the paper, the drawer
  and the keys. `notification_sound` is `none` until you name one. *Why:* the maintainer
  found the incidental sounds tiring.
- **The lock screen:** a dojo's gate instead of a front door. Plaster and charred cedar, a
  lattice sliding door with shoji (it slides into the wall), a noren with a mitsudomoe, the
  password on black lacquer (合言葉), an andon lantern, and a hinoki name board.
  ![The dojo's gate](docs/redronin/dojo-gate.jpg)
- **The login screen:** the SDDM theme `red-ronin-dojo` is the same gate (`scripts/redronin-greeter.sh`
  draws it with your name, in the theme you are in), with the password typed into the lacquer
  board; on success the key turns and the door slides into the wall.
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
- **A smaller, harder ISO:** archiso's baseline profile with only the system on it; the
  installer takes everything live-only off the disk (fatally for the live user, its sudo and
  its autologin, and checks they are gone), asks for a root password of its own and 8
  characters at least, and installs a default-deny firewall (nftables), zram swap, a weekly
  fstrim and a kept, capped journal. *Why:* the published ISO left sshd and the live user's
  ways in on installed systems.

### Testing
- `sh tests/redronin/run.sh`: builds in Docker (`desk:dev`), runs the unit tests (`meson
  test`), then `tests/redronin/headless.sh` in `desk:baseline-film`: a headless desk driven
  by `desk-ctl` through tiling, the stacks, the tools, the bookcase, themes, tanzaku, the
  Control Panel against a stand-in NetworkManager, BlueZ and logind on a private bus, sound
  (few against all, counted with `DESK_SOUND_LOG`), the lessons, three screens, the ISO's
  config, and ending a desk while its first room is being made. Pictures and logs go to
  `out/redronin/`.
- On the host, only with nothing of the live session in the environment (no
  `WAYLAND_DISPLAY`, `DISPLAY` or session buses, `DESK_SOUND=file:/dev/null`,
  `DESK_TEST_NO_POWER=1`, private XDG directories): `tests/redronin/film-host.sh` (GLES, the
  recorder and its seal at 1920x1080 and 1368x768), `tests/redronin/tools-2d.sh`, and
  `sh tests/redronin/sounds.sh build-install` (every sound written out with its spectrogram).
  `build-install/desk-gputest --room 480 300` compares the room traced on the GPU with the CPU's.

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
- The menkyo certificate is held up at the end of the lessons but is not yet kept rolled on
  the bookcase (the lessons offer the drawing; the bookcase does not take it yet).
- A theme chosen during a session reaches GTK programs at the next login.

## Credits

DEsk: fyzugx and the DEsk authors (MIT). Red Ronin: AhmedZaeem, with Claude (Anthropic).

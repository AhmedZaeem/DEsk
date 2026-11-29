<p align="center">
  <img src="docs/redronin/night-storm.jpg" width="100%" alt="The desk at night: lightning throws the shoji's lattice and a pine branch across the dark lacquer desk; an ensō practice sheet in the middle, two tanzaku notes pinned on the right">
</p>

<h1 align="center">DEsk · Red Ronin</h1>

<p align="center">
  <b>A rōnin's study at night, as a Wayland desktop.</b><br>
  Hyprland's keys and tiling, a screen of its own for every workspace, and a storm outside the shoji.
</p>

<p align="center">
  <b>0.3.0-redronin.1</b> ·
  <a href="https://github.com/AhmedZaeem/DEsk/releases">Releases</a> ·
  <a href="#install">Install</a> ·
  <a href="#keys">Keys</a> ·
  <a href="REDRONIN.md">What changed, and why</a> ·
  <a href="docs/DESK-UPSTREAM.md">DEsk's own README</a> ·
  <a href="README.ja.md">日本語 (DEsk)</a>
</p>

---

## 机 &nbsp;What it is

Red Ronin is a fork of **[DEsk](https://github.com/fyzugx/DEsk)** by fyzugx: a skeuomorphic
Wayland compositor (wlroots 0.18, MIT) in which the desktop is a real desk. Windows are sheets
of paper, programs are books on a bookcase, and the settings are a cabinet with drawers. DEsk's
design and nearly all of its code are fyzugx's and the DEsk authors'.

This fork turns that desk into a quiet Japanese study at night, and gives it the habits of
a tiling window manager:

- **Hyprland's keys and tiling**: master, dwindle, columns, monocle and centred layouts,
  scratchpad, groups (tabs), window rules, Super+drag to move and size.
- **Per-screen workspaces**: each screen shows its own workspace, and Super+N brings N to the
  screen you are on.
- **The room**: a shoji window with lightning and rain, 3D workspace changes drawn on the GPU,
  six themes from Ronin Night to Yuki, and sounds that are made in code, not recorded.
- **Its own tools**: a lacquered Control Panel, a Settings book, tanzaku notes, a first-run
  lesson scroll, an editor workstation, a themed terminal, and a dojo's gate for the lock
  and login screens.

> [!IMPORTANT]
> **This fork was written with AI.** Its changes were made by Claude (Anthropic's model, in
> Claude Code), directed and tested day to day by the fork's maintainer. Each round was
> reviewed by a separate AI agent, built and tested in Docker and on the host's GPU, and
> checked from screenshots; none of it has had a human review line by line. It runs every day
> on one kind of machine (below). Read it as you would any code an AI wrote.
> [How it was made and checked](#ai-disclosure).

---

## 巻 &nbsp;A tour

Every picture below was taken from a headless test desk on an NVIDIA GPU, with a test user and
made-up files, at 2560×1440 unless it says otherwise.

### The study at night

<table>
  <tr>
    <td width="50%"><img src="docs/redronin/workspace-scroll.jpg" alt="Mid-change between workspaces: the old workspace, three terminals, rolls up to the right as an emakimono scroll with a brocade edge, uncovering the next workspace's ensō sheet"></td>
    <td width="50%"><img src="docs/redronin/three-screens.jpg" alt="Three 1920x1080 screens side by side, each showing a different workspace of tiled terminals"></td>
  </tr>
  <tr>
    <td><sub><b>Changing workspace.</b> The old one rolls up as an emakimono, drawn in 3D on the GPU. Katana, byōbu and shoji are the other three (<code>ws_switch</code>).</sub></td>
    <td><sub><b>Per-screen workspaces.</b> Three screens, three workspaces, one stack each. Super+Alt+arrows crosses between them; Super+Ctrl+Shift+arrows carries a window across.</sub></td>
  </tr>
</table>

### Tiling, the Hyprland way

<table>
  <tr>
    <td width="50%"><img src="docs/redronin/tiling-master.jpg" alt="Master layout: a code listing in a terminal on the left, two terminals stacked on the right, each in a dark lacquer frame"></td>
    <td width="50%"><img src="docs/redronin/tiling-dwindle.jpg" alt="Dwindle layout: the same windows and a fourth, a notes file, splitting the corner"></td>
  </tr>
  <tr>
    <td><sub><b>Master.</b> The window with the keys takes the master's share; Super+Ctrl+V steps through the layouts.</sub></td>
    <td><sub><b>Dwindle.</b> Each new window halves the last. Gaps, ratios and smart gaps are in <code>shell.conf</code>; <a href="docs/TILING.md">docs/TILING.md</a> has all of it.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/redronin/switcher.jpg" alt="Alt+Tab: the four windows spread out over the morning desk, each with a paper name slip"></td>
    <td><img src="docs/redronin/key-scroll.jpg" alt="The key scroll: three columns of every key bind in force, grouped as Windows, Tiling and Workspaces, with a search line"></td>
  </tr>
  <tr>
    <td><sub><b>Alt+Tab</b> spreads the windows out, each with its name slip.</sub></td>
    <td><sub><b>Super+/</b> unrolls every key in force, your own binds included. Type to search.</sub></td>
  </tr>
</table>

### The bookcase and the Control Panel

<table>
  <tr>
    <td width="50%"><img src="docs/redronin/bookcase.jpg" alt="The bookcase: binders for each kind of program, the blue ALL APPS book, a memo pad, a desk calendar, a clock and the red post box"></td>
    <td width="50%"><img src="docs/redronin/all-apps.jpg" alt="The ALL APPS book open at A to N: programs listed like an index, with a search line and lettered thumb tabs"></td>
  </tr>
  <tr>
    <td><sub><b>Super+A, the bookcase.</b> A binder for each kind of program, the post box, the calendar and the clock.</sub></td>
    <td><sub><b>ALL APPS</b> is a book: an index, thumb tabs from A to Z, and a line to write in.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/redronin/control-panel.jpg" alt="The Control Panel: a dark lacquered cabinet with abacus meters for battery, CPU and memory, a volume rail, lamp, screen and night switches, red Wi-Fi and Bluetooth tags and a row of stamped seals"></td>
    <td><img src="docs/redronin/control-panel-wifi.jpg" alt="The Control Panel's Wi-Fi drawer pulled out: four test networks with their signal and lock marks, one saved"></td>
  </tr>
  <tr>
    <td><sub><b>Super+C, the Control Panel.</b> Abacus meters, the lamp and the night switch, a key for the power, a seal for each of lock, blank, airplane and low power.</sub></td>
    <td><sub><b>The Wi-Fi drawer</b> lists, joins and forgets; Bluetooth pairs the same way, and a VPN tag appears when NetworkManager has a profile.</sub></td>
  </tr>
</table>

### Settings, in one book

<table>
  <tr>
    <td width="50%"><img src="docs/redronin/settings-appearance.jpg" alt="Settings open at Appearance: the six themes as small pictures on the left page, the theme and the wood samples on the right, black lacquer tabs down the side"></td>
    <td width="50%"><img src="docs/redronin/settings-network.jpg" alt="Settings open at Network: Wi-Fi on, four test networks to connect to, and the VPN section"></td>
  </tr>
  <tr>
    <td colspan="2"><sub><b>Super+I.</b> Settings is an orihon, a folded book with a tab for each leaf: network, Bluetooth, sound, displays, appearance, keys and tiling, windows, power, notifications, users, language, the lessons, programs. Every leaf writes the same <code>shell.conf</code> you can edit by hand, and the desk reads it again at once.</sub></td>
  </tr>
</table>

### Six themes

One choice changes the paper and the inks, the light through the shoji, the wood and the mat,
the lock's hour and weather, the terminal, the GTK variant and the Control Panel's lacquer.
[docs/THEMES.md](docs/THEMES.md) describes each.

<table>
  <tr>
    <td width="33%"><img src="docs/redronin/theme-ronin-night.jpg" alt="Ronin Night: dark negoro lacquer desk, the ensō sheet, three tanzaku"></td>
    <td width="33%"><img src="docs/redronin/theme-dojo-morning.jpg" alt="Dojo Morning: pale hinoki, morning light through the shoji lattice"></td>
    <td width="33%"><img src="docs/redronin/theme-sakura.jpg" alt="Sakura: warm cherry wood, pink light and a few falling petals"></td>
  </tr>
  <tr>
    <td><sub><b>Ronin Night</b>, the default</sub></td>
    <td><sub><b>Dojo Morning</b></sub></td>
    <td><sub><b>Sakura</b></sub></td>
  </tr>
  <tr>
    <td><img src="docs/redronin/theme-yuki.jpg" alt="Yuki: a dark desk under cold light, snow on the lattice's shadow"></td>
    <td><img src="docs/redronin/theme-sumi.jpg" alt="Sumi: grey ash wood and ink-grey notes"></td>
    <td><img src="docs/redronin/theme-desk-classic.jpg" alt="DEsk Classic: DEsk's own warm Western study, plank wood"></td>
  </tr>
  <tr>
    <td><sub><b>Yuki</b>, snow</sub></td>
    <td><sub><b>Sumi</b>, ink</sub></td>
    <td><sub><b>DEsk Classic</b>, fyzugx's original study</sub></td>
  </tr>
</table>

### The terminal and the workstation

<table>
  <tr>
    <td width="50%"><img src="docs/redronin/terminal-dojo-morning.jpg" alt="Dojo Morning: three kitty terminals on cream paper, ink-coloured text, in pale wooden frames"></td>
    <td width="50%"><img src="docs/redronin/workstation.jpg" alt="The editor workstation: a code editor in a brass-cornered case on the left, a terminal in the bay on the right, a plate reading Code Editor, garden, main, and a lit incense stick in its holder"></td>
  </tr>
  <tr>
    <td><sub><b>The terminal follows the theme.</b> <code>desk-terminal</code> is kitty in a frame of the desk's own, recoloured as the theme changes; your own <code>kitty.conf</code> still wins.</sub></td>
    <td><sub><b>Super+Shift+E, the chōba-dansu.</b> Your editor gets a merchant's cabinet: a terminal in the project's folder, the branch on a brass plate, task strips and a focus incense. <a href="docs/redronin/WORKSTATION.md">WORKSTATION.md</a></sub></td>
  </tr>
</table>

### Small things on the desk

<table>
  <tr>
    <td width="34%"><img src="docs/redronin/tanzaku.jpg" alt="Three tanzaku strips, green, persimmon and indigo, pinned to the morning desk; one written downwards in Japanese"></td>
    <td width="66%"><img src="docs/redronin/lessons.jpg" alt="The first-run lesson scroll unrolled across the bottom of the desk: Open a terminal, press Super and T, with Skip, Later and Skip all on the left and the lesson's kanji on the right"></td>
  </tr>
  <tr>
    <td><sub><b>Tanzaku.</b> Super+Shift+N takes a dyed strip out, written across or down; Super+Alt+N brings the last one thrown away back.</sub></td>
    <td><sub><b>The dojo's lessons.</b> On the first login a scroll teaches ten things by waiting for you to do them, with the keys in force. <a href="docs/redronin/LESSONS.md">LESSONS.md</a></sub></td>
  </tr>
  <tr>
    <td colspan="2"><img src="docs/redronin/power-tray.png" width="60%" alt="The power tray: five paper cards, Lock, Log out, Suspend, Restart and Power off, each with its kanji and key"></td>
  </tr>
  <tr>
    <td colspan="2"><sub><b>Super+Escape, the power tray.</b> Log out, restart and power off take a second press, which stamps a hanko on the card.</sub></td>
  </tr>
</table>

### Screenshots and recordings

Red Ronin 0.3 has a capture tool of its own. A region, a window or the whole screen is saved to
`~/Pictures/Screenshots`; recordings go to `~/Videos/Screen Recordings`, with a red seal lit on
the screen (never in the film) while it records.

| Key | What it takes |
|---|---|
| Super+Shift+S, or Print | a region you draw |
| Super+Print | the whole screen |
| Alt+Print | the window under the pointer |
| Super+Shift+R | a recording of a region |
| Super+Alt+R | a recording of the screen |

<!-- TODO(capture-tool): screenshot of the capture tool goes here, once its new version has
     landed. Suggested file: docs/redronin/capture.jpg (about 1600 px wide, < 400 KB).
<p align="center"><img src="docs/redronin/capture.jpg" width="80%" alt="The capture tool: ..."></p>
<p align="center"><sub><b>The capture tool.</b> ...</sub></p>
-->

### The dojo's gate

<p align="center">
  <img src="docs/redronin/dojo-gate.jpg" width="80%" alt="The lock screen at night: a lit lattice door under a navy noren, a hinoki name board, the password slot on black lacquer marked 合言葉, an andon lantern, rain">
</p>
<p align="center"><sub><b>The lock and the login screen are the same gate</b>: plaster and charred cedar, a noren, an andon,
the password typed into a lacquer board. On success the key turns and the door slides into the wall.
The SDDM theme <code>red-ronin-dojo</code> draws it on every screen.</sub></p>

---

## 鍵 &nbsp;Keys

Super is the Windows key. These are the defaults of `bind_defaults = redronin`; your own
`bind = …` lines in `~/.config/desk/shell.conf` win over them, and **Super+/** shows every
key in force.

<table>
<tr><td valign="top" width="50%">

**Programs**

| Key | |
|---|---|
| Super+T, Super+Return | terminal |
| Super+D | launcher (fuzzel) |
| Super+A | the bookcase |
| Super+Shift+D | the drawer |
| Super+E / Super+B | files / browser |
| Super+C | Control Panel |
| Super+I | Settings |
| Super+Shift+E | the editor workstation |
| Super+N | the post box (notifications) |
| Super+Shift+N | a new tanzaku note |
| Super+Alt+V | clipboard history |
| Super+/ | the key scroll |
| Alt+Tab | switcher |

**Windows**

| Key | |
|---|---|
| Super+Q | close |
| Super+F / Super+Shift+F | full screen / open out |
| Super+Shift+V | float, or back into the tiling |
| Super+H J K L, or arrows | focus |
| Super+Shift+H J K L, or arrows | move |
| Super+Alt+H J K L | nudge a floating window |
| Super+Ctrl+arrows | snap to a half or a third |
| Super+M / Super+Z | fold away / put by (Super+Shift+Z back) |
| Super+P | pin to every workspace |
| Super+left drag / right drag | move / size |

</td><td valign="top" width="50%">

**Tiling**

| Key | |
|---|---|
| Super+W | tiling on or off |
| Super+Ctrl+V | next layout |
| Super+V | turn the split |
| Super+Shift+Return | make it the master |
| Super+Ctrl+− / = | master narrower / wider |
| Super+− / = | window narrower / wider |
| Super+S | the scratchpad |
| Super+G | group as tabs (Super+[ ] to switch) |
| Super+Shift+P | pseudotile |
| Super+O | master's side |
| Super+Tab | next window |

**Workspaces and screens**

| Key | |
|---|---|
| Super+1…0 | go to workspace |
| Super+Shift+1…0 | send the window, and follow |
| Super+Alt+1…0 | send the window, stay |
| Super+Ctrl+1…0 | bring the workspace to this screen |
| Super+\` | the workspace before |
| Super+Alt+arrows | the next screen |
| Super+Ctrl+Shift+arrows | send the window to that screen |

**Session and capture**

| Key | |
|---|---|
| Super+Escape | power tray |
| Super+Ctrl+Escape | lock |
| Super+Shift+Escape | log out |
| Super+Shift+S, Print | screenshot of a region |
| Super+Print / Alt+Print | the screen / a window |
| Super+Shift+R / Super+Alt+R | record a region / the screen |

</td></tr>
</table>

---

## 入 &nbsp;Install

### The ISO: a whole system

Each release has an ISO, `redronin-*.iso`, built from archiso's smallest profile. It boots
into a live Red Ronin desk (user `ronin`, no password); **Install Red Ronin** in the drawer runs
the Calamares installer, which copies the system to the disk, installs GRUB for UEFI, and takes
the live-only pieces (the live user, its sudo and autologin, the installer itself) off again.

```sh
sudo dd if=redronin-*.iso of=/dev/sdX bs=4M status=progress   # or Ventoy, Etcher, Rufus
```

What is installed is the system and the desk, nothing else: no browser, file manager or editor
besides the desk's own notepad. A default-deny firewall, zram swap and a weekly fstrim are set
up. The ISO ships the open graphics drivers; on an NVIDIA machine install `nvidia` afterwards
for the setup that is tested. The full list, and what was and was not tested, is in
[REDRONIN.md](REDRONIN.md#the-iso-a-whole-system).

### On an Arch Linux you already have

From the release tarball, or a clone of the `redronin` branch:

```sh
tar xf DEsk-redronin-*.tar.gz && cd DEsk-redronin-*
./scripts/install_redronin.sh          # DEsk, its patched wlroots, Red Ronin's settings
./scripts/install_redronin.sh --sddm   # ... and the dojo's gate as the login screen
```

Then log out and pick **DEsk**. It installs to `/usr/local`, with wlroots 0.18 (patched for
explicit sync) in `/opt/desk-wlroots`. Your own `~/.config/desk` files are never overwritten.
Other distributions: DEsk's own `scripts/install_session.sh` still works, but the Red Ronin
additions are only tested on Arch.

---

## 新 &nbsp;What's new in 0.3

0.3.0-redronin.1 follows 0.2.1-redronin.1 (26 November 2026), which brought the per-screen
workspaces, focus follows the mouse, the storm, the first dojo's gate and explicit sync. Since:

- **No more freezes on NVIDIA.** A frame is finished on the GPU before it is flipped to the
  screen (the scanout wait), the desk's pictures stay on the GPU and only what changed is
  uploaded, and the two biggest stalls (re-reading `shell.conf`, the clock's ticks on three
  screens) are gone.
- **Settings** (Super+I): one book for everything, writing the same `shell.conf` as you would.
- **The editor workstation** (Super+Shift+E): the chōba-dansu for VS Code, Android Studio and
  other editors.
- **The capture tool**: region, window and screen shots and recordings, on the keys above.
- **The themed terminal** (`desk-terminal`): kitty in the desk's frame, following the theme.
- **Six themes**, the **tanzaku**, the **lessons**, the **Control Panel** with Wi-Fi,
  Bluetooth and VPN drawers, the **power tray** and the **key scroll**.
- **More of Hyprland**: the scratchpad, groups, window rules, pseudotiling, the centred master,
  snapping, nudging a floating window by keyboard, rules matching an X11 class.
- **Dialogs** come up at once, centred over their window, and hold the keys while modal.
- **Full screen**: a tiled window back from full screen stays on its own screen.
- **The login screen** is a full login on every screen; the keys follow the pointer.
- **Fewer sounds** by default, made in code; the **ink** GTK variant for dark preferences;
  a **smaller, harder ISO**.

The reasons for each, and how they were checked, are in [REDRONIN.md](REDRONIN.md).

---

## 試 &nbsp;Hardware it runs on

The maintainer runs Red Ronin as their only desktop on an Arch Linux laptop with an
**NVIDIA RTX A5000** on **NVIDIA's proprietary driver**, with **three screens** (one of them
turned to portrait). Everything above, including explicit sync, the storm, the 3D workspace
changes and the tiling, is used there every day.

It has not been tried on AMD or Intel graphics on real hardware. In a virtual machine there is
no 3D, and the desk draws in 2D: no storm, no 3D workspace changes.

### Known gaps

- Explicit sync needs the patched wlroots the installer builds; with another wlroots 0.18 the
  desk simply does not offer it.
- The storm is not drawn on a rotated screen, and the 3D workspace changes run sideways on a
  portrait one.
- A theme chosen during a session reaches GTK programs at the next login.
- The ISO's own route (USB boot, Calamares onto a physical disk, BIOS installs) has only been
  tested in QEMU.
- Behind the lock screen's door is still DEsk's Western study, not a dojo.

The full list is in [REDRONIN.md](REDRONIN.md#known-gaps).

---

## 誠 &nbsp;AI disclosure

**This fork was written with AI.** Its changes were made by **Claude** (Anthropic's model, in
Claude Code), directed by the fork's maintainer: the maintainer said what was wanted and what
was wrong, after using the desk day to day; the model wrote the code, tested it, and installed
it on the maintainer's machine.

Each round of changes was checked before it was installed:

- reviewed by a separate AI agent that had not written it, and the bugs it found fixed;
- built and tested in Docker, with headless end-to-end checks driven through `desk-ctl` and the
  unit tests, and on the host's GPU with test desks that cannot reach the session, the machine's
  power or its sound;
- where a test desk could run, its look checked from screenshots (such as the ones above).

Nothing here has had a human code review line by line. It is tested and in daily use, but on
one kind of machine; it has not been proven on every GPU and setup. This README and its
pictures were made the same way.

---

## 謝 &nbsp;Credits

- **[DEsk](https://github.com/fyzugx/DEsk)** by **fyzugx and the DEsk authors**: the desk, its
  objects, its renderer and nearly all of the code. DEsk's own README is kept at
  [docs/DESK-UPSTREAM.md](docs/DESK-UPSTREAM.md) (and in Japanese, [README.ja.md](README.ja.md)).
- **Red Ronin**: AhmedZaeem, with Claude (Anthropic).
- Built on [wlroots](https://gitlab.freedesktop.org/wlroots/wlroots), with
  [kitty](https://sw.kovidgoyal.net/kitty/), [fuzzel](https://codeberg.org/dnkl/fuzzel),
  SDDM and Calamares.

DEsk and this fork are under the [MIT license](LICENSE).

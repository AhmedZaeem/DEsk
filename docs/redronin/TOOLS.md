# The study's tools

Red Ronin's system tools (the power tray, the snip, the recording seal,
the quiet slip for volume, brightness and keyboard layout, the window
switcher's name slips, the key scroll, the launcher and `desk-ctl help`)
share one visual and motion language. They are things laid on a night
desk for a moment and taken away again. None of them is a generic dialog.

The code is `src/tools.c` (drawing and state, no wlroots) and the block
marked `the study's tools` in `src/wm.c` (scene, keys, pointer,
`desk-ctl tool`). `tests/tools-test.c` checks contrast, the power tray's
two-press rule (with its 0.4 s gap) and the key scroll's search.
`tests/tools-help.sh` checks that `desk-ctl help` describes every action.
`tests/redronin/headless.sh` drives the tools on a running desk, and then
runs `tests/redronin/tools-2d.sh`, which does it again in 2D graphics
(see Motion). `tests/redronin/film-host.sh` makes the checks the Docker
image cannot: a film and pictures on the host's GPU (GLES).

They draw only in Red Ronin's look (`ui_style = redronin`). In DEsk's own
look the camera snip and `desk-power-menu` are unchanged. `desk-ctl tool`
works in either look.

## What they looked like before

| Tool | Before | Now |
| --- | --- | --- |
| Power menu (Super+Esc) | `desk-power-menu`: a fuzzel dmenu list of five words, one keypress from power off | A drawn lacquer tray of five washi slips. Power off, restart and log out are confirmed by stamping a hanko |
| Snip (Print, Super+Shift+S; Super+Shift+R to record) | DEsk's camera: a skeuomorphic camera body at the foot of the screen, region-only until you find its dial | Windows 11's: the screen dims a little; drag an area, or click a window or the screen. Taken as you let go, saved and copied |
| Recording | The camera's film counter, and nothing else on other screens | A lit vermilion seal (録) with the running time and a Stop control, in the lower right of the recorded screen, above every window |
| Volume, brightness, layout | No on-screen answer. Only the clock's readout changed | A quiet washi slip at the foot of the screen with a ruled level, the value as a number and a muted state |
| Switcher (Alt+Tab) | Sheets spread out, each tagged with an icon and the program's name only | The same spread, each sheet with a washi slip: the window's title, the program under it, and a 今 seal on the window you came from |
| Key sheet (Super+/) | `desk-ctl binds` piped raw into a fuzzel list: `SUPER+SHIFT+Return exec kitty --class kitty-float` | A drawn scroll with every bind in force in plain words, grouped (Windows, Tiling, Workspaces, Screens, Programs, System), filtered as you type |
| Launcher (Super+D) | fuzzel on washi with a full vermilion selection bar | fuzzel in the tools' dress: a washi slip in a lacquer rim, the selected row inked through, and vermilion kept for what you typed |
| `desk-ctl` | A usage note naming `do ACTION` and pointing at docs/TILING.md | `desk-ctl help` lists every action and tool with one line each. A test keeps the list complete |

Notifications (the post box letters, `src/post.c`) and the clipboard
(`src/thing-clipboard.c`) are physical objects on the desk already. They
keep their look. See "Not redrawn" below.

## Materials

Each material has one job, so its meaning stays fixed across tools.

- **Washi** (`washi`, `washi_edge`): paper, and the only surface words are
  printed on. It has a faint fibre and a cut edge, never a gradient. Slips,
  the scroll and the snip's bar are washi.
- **Lacquer** (`lacquer`): the black tray that holds a choice of slips. Only
  the power tray uses it, plus the launcher's rim. It marks "choose one".
- **Sumi** (`sumi`, `sumi_soft`): ink. Body text, rules and the crop's edge.
  Secondary text is thinner ink, never grey.
- **Brass** (`brass` on lacquer, `brass_ink` on washi): what a key is, and
  hints. It is never used for content.
- **Vermilion** (`vermilion`): the hanko. Each tool uses it for one thing
  only: an armed or stamped confirmation, the window you were on, a
  recording in progress, or what you typed in a search. A tool never shows
  two vermilion marks that mean different things.
- **Shade** (`shade`): night falling over the screen around a snip.

The colours come from `desk_palette()` (`include/tools.h`), which defaults
to Ronin Night. A theme sets its palette with `desk_palette_set()`, then
the tools redraw. `tests/tools-test.c` holds every text pairing to WCAG AA
(4.5:1):

| Pairing | Ratio |
| --- | --- |
| sumi on washi (body) | 14.9 |
| sumi_soft on washi (secondary) | 6.7 |
| vermilion on washi (armed, muted) | 5.9 |
| washi on vermilion (seal glyph) | 5.9 |
| brass_ink on washi (key names) | 6.2 |
| brass on lacquer (tray hints) | 8.2 |
| washi on sumi (Take, launcher selection) | 14.9 |

## Type and spacing

There is one face: the desk's print mincho (`DESK_FONT_PRINT`, Noto Serif
and Noto Serif CJK JP). The scale steps by 1.25: hint 10.5 pt, body 13,
lead 16.5, title 20.5. The power slips' characters are 30. A hint is never
drawn under 11.5 px: at 1366×768, where a point is about a pixel, 10.5 px of
a mincho's hairlines would break up. Weight carries
the hierarchy and size changes rarely. Spacing sits on a 4-point grid,
groups are tight, and there is more space above a heading than below it.
Every size is in points, so a tool is the same physical size at 1366×768
and on a 4K screen.

## Motion

Each element gets one motion, takes 150–250 ms, and never bounces.

| Element | Comes | Goes |
| --- | --- | --- |
| Tray, scroll, snip bar, slip | opacity 0→1, 180 ms, exponential out | opacity 1→0, 140 ms |
| Hanko | size 118%→100%, 160 ms, at full ink from the first frame | with its tray |
| Recording seal | opacity, 180 ms | opacity, 140 ms |
| Quiet slip | opacity, 180 ms, once | 1.4 s after the last key, by opacity. A repeat key only changes its words |
| Result slip (the snip's *Saved to …*) | the quiet slip's | 3.2 s after it came, by opacity: a folder name is read, not glanced at |

Holding and arming are not motion. A slip's hold (1.4 s, 3.2 s) and the
power tray's arming (4 s, and the 0.4 s gap) are reading time, so they run
on the wall's clock. Only the comings and goings above run on the desk's
motion clock, which in 2D graphics runs a hundred times fast so that every
animation is as good as off. A slip in 2D still stays for 1.4 s, and the
tray in 2D still waits 4 s for the second press. `tools-2d.sh` checks both.
While a slip is held or a choice armed, nothing is drawn: one timer asks for
a frame when the hold or the arming ends.

Nothing moves and fades on the same curve, and no two animations drive one
property. Nothing pulses: the recording seal is lit, not blinking. A
blinking indicator draws the eye for the whole recording and leaves the
user unsure whether it is still recording between blinks.

No tool adds a sound. The only sound is the camera's shutter when a
picture is actually taken, as before.

## Each tool

### Power tray (Super+Esc, `desk-ctl do power`)

Five slips on a lacquer tray: 錠 Lock, 退 Log out, 眠 Suspend, 再
Restart, 終 Power off. Each slip shows its letter (L O S R P) in brass.
←/→ and Tab move between slips, and Home/End jump to the ends. Enter,
Space, a letter or a click chooses a slip. Escape or a click off the tray
cancels.

Lock happens at once. Log out, Restart and Power off are destructive, and
Suspend leaves the work where it lies, so these four wait for a second
press. The first press arms the slip: its border goes vermilion,
"press again" appears under it, and the tray asks for the second press
the way the first was made: *Enter again to restart*, *R or Enter again
to restart* after the letter, *Click again to restart* after a click,
each followed by *· Esc keeps you here*. A second press of the same slip from
0.4 s to 4 s after the first stamps the hanko on it, and the action runs
about 260 ms later, once the stamp has been seen. A press sooner than 0.4 s
is the same press (a double click, or a key that bounced): it does nothing,
and the slip stays armed. Moving away disarms the slip. Once the stamp is
down, nothing can take it back.

### Snip (rr/capture: Windows 11's keys)

| Keys | What happens |
| --- | --- |
| Print, Super+Shift+S (`snip`) | The screen dims a little. Drag an area, or click a window (the one under the pointer is edged) or, over no window, the screen. Taken as you let go. Enter takes what is edged; Esc or a right click cancels |
| Super+Print (`snip screen`) | The whole screen under the pointer, at once; the screen flashes |
| Alt+Print (`snip window`) | The window in front, at once; it flashes |
| Super+Shift+R (`record`) | The same dim, to record: the area, window or screen picked starts recording at once |
| Super+Alt+R (`record screen`) | The whole screen under the pointer starts recording at once |
| the same record key again, or a click on the seal | The recording stops |

A picture is saved as *Screenshot YYYY-MM-DD HHMMSS.png* in
`$XDG_PICTURES_DIR/Screenshots` (else `~/Pictures/Screenshots`) and copied
to the clipboard as image/png (`desk-screenshot`: grim, wl-copy). A
recording is saved as *Screen Recording YYYY-MM-DD HHMMSS.mp4* in
`$XDG_VIDEOS_DIR/Screen Recordings` (else `~/Videos/Screen Recordings`) by
`desk-record` (the desk's own frames, through ffmpeg). Each ends in one
notification, *Screenshot saved · copied* or *Recording saved*, with the
file's name: clicking it (Open) opens the file, Show in folder its folder.
A recording has no sound unless `capture_audio = yes` in shell.conf (then
the desk's sound, the default sink's monitor). Nothing is heard unless
`sound = all` (the shutter). If nothing could be taken, a slip says why:
*grim is not installed / the Screenshots folder could not be made / the
screen could not be read*. These are binds (`bind_defaults = redronin`), so
your own `bind = Print ...` wins. In DEsk's own look (`ui_style = desk`),
Print is still DEsk's camera.

### Recording seal (`desk-ctl tool record`)

While the screen is recorded, a washi slip sits in the lower right of the
recorded screen. It carries a lit vermilion 録 seal, the word Recording,
the running time and **Stop** over the key that stops it (Super+Shift+R).
Clicking anywhere on it stops the recording, and so does the record key
that began it. The seal sits above every window,
fullscreen ones included, so it never disappears during a recording. The
only thing that covers it is the lock screen.

The seal is for you, not for the film. While any tool lies over the
recorded area (the seal, a quiet slip, the tray), each recorded frame is
drawn a second time with the tools layer hidden, into a swapchain of its
own, and read from there (`rec_read_apart` in src/wm.c). wlroots 0.18
tracks damage per buffer, so the screen's next frame is still drawn
correctly. The film never shows the seal, the slip or any other tool. The
cost is one extra render per recorded frame, and only while something of
the tools is over the area. If that render fails, the screen's own frame
is used as before.

`tests/redronin/film-clean.sh FILM X Y W H` checks this: it counts the
seal's vermilion in the seal's box of the film's last frame. `desk-ctl
tool state` gives the box while recording (`rec_seal_at`, `rec_box`).
headless.sh runs it wherever recording works: `tests/redronin/run.sh` adds
ffmpeg to the runtime image in a small image of its own
(`desk:baseline-film`, made once). `film-host.sh` runs it on the host's GPU. Checked live at 1920×1080
and 1366×768: 0 vermilion pixels in the film, 663 on the screen. The
desk's own clock display still shows its red dot and counter in the film,
as it always has; that is part of the room, not a tool.

### Quiet slip (volume, brightness, layout keys)

The slip sits at the foot of the screen under the pointer, 64 pt up: one
place, always clear of windows. It shows the kanji (音 volume, 明
brightness, 鍵 layout), the name and the value as a number (45%). Under
those is a sumi level on a ruled track with quarter ticks. Muted reads
*Muted* in vermilion with the level hollow. With no mixer or backlight it
says so instead of showing a level. It never takes the keyboard or the
pointer.

### Switcher (Alt+Tab)

The sheets spread out as before. Each sheet carries a washi name slip in
the quiet slip's dress: a column at the left, a hairline, then the window's
own title in bold sumi (shortened with an ellipsis), ruled under like a
ledger line, and the program under it in thinner ink. The column holds the
program's letter brushed in sumi, or, on the window you were on, a 今
("now") hanko, and that slip is framed in ink as the tray's chosen slip is. The slips are sized in points, at least the
desk's UI scale, and may grow to about 240 pt (or 30% of the screen) before
the title is shortened, so they stay readable on a crowded screen.

### Key scroll (Super+/, `desk-ctl tool keys`)

A hanging scroll on two dark rollers, laid out in columns. The title reads
*Keys* with a 鍵 seal, and a ruled search line has a count of binds. The
binds come from the same source as `desk-ctl binds`, the binds in force
from shell.conf and the defaults, plus the desk's own keys as they are in
force: Alt+Tab where no bind has it, and Super+/ itself. (In DEsk's own
look the desk takes Print before any bind, so a bind of Print is left out
there: it never runs. In Red Ronin's, Print is an ordinary bind.)
In Red Ronin's look Super+/ opens the scroll wherever no bind has the key.
Each bind is described in words (*Move window right*, *Super + Shift +
L*) under its group's kanji: 窓 Windows, 並 Tiling, 段 Workspaces, 面
Screens, 具 Programs, 系 System. Super+1…0 collapse to one row. Binds
that do the same thing are always one row. Other keys with the same
modifiers are joined by a slash (*Super + H / ←*), and other modifiers by a
dot (*Super + Shift + H / ←  ·  Super + Alt + H*). Typing filters the
binds by words or keys, Backspace edits the search, Escape clears it and
then closes the scroll (with a search typed, the foot says *Esc clear the
search*), ←/→ and PgUp/PgDn move between
columns, and Enter closes the scroll.

### Launcher (Super+D)

Super on its own does nothing in the Red Ronin set (`super_tap = none`);
`super_tap = launcher` in shell.conf brings the tap back.

fuzzel stays, since it is upstream. `packaging/redronin/fuzzel.ini`
dresses it as a tool: washi `F2EDE3`, sumi text, a 6-px lacquer rim, the
mincho at 13 pt, padding on the 4-pt grid. The selected row is inked
through (washi on sumi, with matches in brass), and vermilion marks only
the prompt 浪 and what you typed.

### desk-ctl

`desk-ctl help` lists every action a bind or `do` takes, grouped like the
key scroll, then every `tool` verb, with one line each. `desk-ctl tool …`
opens and drives the tools: `power`, `keys`, `snip`, `switcher`,
`close`, `osd volume|brightness|layout [+1|-1|mute]`, `record [stop]`,
`key NAME`, `type TEXT`, `taken LINE` (desk-screenshot's report, for the
snip's slip) and `state` (JSON: what is open, the power tray's choice and
arming, the key scroll's groups and matches, the snip's area, whether the
slip and the seal are up, and the notice on the slip while it is up).

Closing a tool gives the pointer back to the window under it at once, so a
scroll straight after works there.

A desk under test never reaches the machine's power. `DESK_POWER_DRY=1`, or
`DESK_TEST_NO_POWER=1` (set by the test harnesses), turns every power
request into a line in the log. A real desktop session (`DESK_SESSION=1`)
ignores `DESK_TEST_NO_POWER`.

## Not redrawn

- **Notifications** (`src/post.c`) arrive as letters through the post box
  slot, which is already a physical object of the desk. The letter sound
  belongs to the sound work, so it is not touched here.
- **Clipboard** (`src/thing-clipboard.c`, `src/clips.c`) is a clipboard
  on the desk with its clips. It is a thing, not a system panel.
- **The drawer's search** (`src/index.c`) is part of the drawer.

These could take the slip treatment for their transient parts later (a
letter's first line as a slip, say). They are left as they are rather than
half-converted.

## For the themes work

`desk_palette()` and `desk_palette_set()` (`include/tools.h`) are the hook.
A theme sets a `struct desk_palette` and then calls the wm.c hook
`tools_palette_changed(server)`, which redraws whatever is open. The
fuzzel colours are copied from the same palette, so a theme that changes
the palette should write a matching `fuzzel.ini`.

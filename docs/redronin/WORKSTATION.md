# The editor's workstation (帳場箪笥, chōba-dansu)

Name your code editor in `shell.conf` and its main window gets a place of its
own on the desk: a thin case of black lacquer round it, and beside it a
cabinet that holds a terminal opened in the project, the project's git
branch, the tanzaku you have tagged `#work`, and a stick of incense for
focus. Super+Shift+E takes you in and out of it.

    editor = android-studio        # or code, codium, cursor, zed, kate, gedit ... or none

![The workstation at 1920x1080](../../out/workstation/workstation-1080p.png)

(The pictures come from `tests/redronin/workstation.sh`, written to
`out/workstation/`: 1920x1080, 2560x1440 and a screen turned a quarter.)

## The design

### Three ideas we weighed

1. **The chōba-dansu (chosen).** The chōba-dansu is the merchant's
   counting-desk cabinet, where the shop's real work was done. The editor
   sits in the cabinet's open bay, framed by a hairline of lacquer. A second
   cabinet stands beside it. Its upper bay holds the terminal; its lower
   drawer front holds a brass name plate, the task strips and an incense
   bowl. It is built from the desk's own parts: the urushi of the Control
   Panel tansu, the brass of its plates, and the dyed washi of the tanzaku.
2. **Kotatsu side table.** The editor stands on a raised monitor stand, with
   a keyboard tray drawn under it and a scroll of tasks unrolled along the
   bottom. It is charming, but it spends height on furniture, and height is
   what code needs most. The scroll also competes with the editor for the
   reading line.
3. **Scriptorium.** The editor is the page on a writing slope, with trays on
   both sides: tools on the left, notes on the right (the `centered` layout).
   It is calm and symmetrical. But every column it takes comes out of the
   editor's width on both sides, and a slope means scaling the window, which
   is ruled out.

### Why the chōba-dansu

Readability and screen space come first. The editor is never scaled, rotated
or dimmed. It is laid out at its real pixels, takes 70% of the width (the
stack's ratio, so Super+minus/equal still adjust it) and the whole height.
The case round it is 8 px of lacquer. All the extras live in **one** column,
so the editor gives up only that one column. On a screen taller than wide,
the parts stack downward instead: editor, then terminal, then tray.

The look is calm and cheap to draw:
- Nothing glows, pulses or animates.
- The case is the thing's frame. The desk paints it again only when its size
  or focus changes.
- The cabinet is a single cached picture under the windows. It is redrawn
  only when something on it changes: the plate, the strips, the minute
  shown on the incense, the theme, or the screen.
- Colours come from the theme (lacquer, brass, accent) and the tanzaku's own
  dyes, so every theme gets a matching cabinet.

## How it behaves

- **Which window gets the case.** Only the editor's main window. That means
  the program id matches (`jetbrains-studio` for Android Studio on X, `code`
  or `Code` for VS Code, and so on, or the desktop file's StartupWMClass),
  and the window is none of these:
  - a dialog, transient or fixed-size window (`view_dialog_like`, the same
    test rr/dialogs and the tiling use)
  - a picture-in-picture window
  - JetBrains' "Welcome to …" window
  - a window smaller than 480x320

  A second project window stays paper. The editor's dialogs keep
  rr/dialogs' behaviour: centred over it, ready within 3 frames, holding the
  keys while modal.
- **Going in.** With `workstation_auto = yes` (the default) this happens as
  the editor's window comes up. Super+Shift+E (the `workstation` action)
  also does it, and starts the editor first if it isn't running. Going in:
  - puts the case on the window
  - sets the stack's layout to `workstation` (turning tiling on for the
    stack if it was off)
  - takes you to the editor's stack and gives the editor the keys
  - starts a terminal in the project folder if the bay has none
- **Leaving.** Press Super+Shift+E again, or run `desk-ctl do workstation
  leave`. The stack gets its previous layout and ratio back, tiling goes off
  again if going in turned it on, you return to the stack you came from, and
  the editor is plain paper. Closing the editor's window has the same
  effect.
- **Choosing another layout by hand** (`layout next`) also leaves the
  workstation, and keeps the layout you chose.
- **The layout.** The editor comes first. The terminal it started comes
  next, then other terminals, then everything else. Windows after the
  editor share the bay: one under another, or side by side in a bay more
  than twice as wide as it is tall. It works the same on any screen,
  including a rotated one, because each screen's stack has its own layout.
- **The project.** The project folder comes from the editor's title:
  - a `~/…` or `/…` path in the title, or
  - a part of the title that is a folder in `~`, `~/Projects`,
    `~/AndroidStudioProjects`, `~/src`, `~/code` and the like, or in
    `workstation_projects`, or
  - failing those, the folder the editor was started in.
- **The plate.** It shows the editor's name and the project. On the right
  is the branch, read from `.git/HEAD` without running git. Next to it is a
  shu dot if there are uncommitted changes, or an ink ring if there are
  none. The changes come from `git --no-optional-locks status --porcelain`.
  It runs at most every 5 seconds, only while the cabinet is on screen, one
  run at a time, and is killed after 10 s. It never touches the network.
  Without git or a repository, the plate shows only the name.
- **The strips.** These are the tanzaku whose text carries `#work` (as a
  word of its own) or starts with `work:`, with the tag removed. Each shows
  its first line, on its own dye, pinned with an iron nail. The tanzaku file
  is checked every 3 s, so a strip you write or tag shows up within a few
  seconds. Super+Shift+N writes a new strip.
- **The incense.** Click the bowl to light the stick and click again to put
  it out (or use `desk-ctl do workstation incense on|off`). It burns down
  over `workstation_incense_minutes` (25 by default) and shows the minutes
  that have passed. While it burns, letters still arrive in the post box but
  make no sound, except critical ones. When it goes out, one soft
  letter-arrival sound plays if anything arrived meanwhile. No new sounds.
- **Keys.** It takes none. Only Super+Shift+E is its own.

## shell.conf (for the Settings app)

| key | values | default | what |
| --- | --- | --- | --- |
| `editor` | a desktop file id or app id (`android-studio`, `jetbrains-studio`, `code`, `codium`, `cursor`, `zed`, `kate`, `gedit` …), or `none` | `none` | whose main window gets the workstation |
| `workstation` | `on`, `off` | `on` | the whole feature (inert while `editor = none`) |
| `workstation_auto` | `yes`, `no` | `yes` | go in as the editor's window comes up |
| `workstation_terminal_slot` | `yes`, `no` | `yes` | start a terminal in the bay when there is none |
| `workstation_terminal` | a command, or `auto` | `auto`: `desk-terminal` (rr/term's themed kitty) when installed, else the desk's terminal (`app.terminal`) | what the bay's terminal is, started in the project folder |
| `workstation_editor_command` | a command | the editor's desktop file | how Super+Shift+E starts the editor |
| `workstation_projects` | folders, `:` between | | more places to look for the project the title names |
| `workstation_strips` | `yes`, `no` | `yes` | the task strips |
| `workstation_tag` | one word | `work` | the tag (`#work`, `work:`) that puts a strip on the tray |
| `workstation_incense` | `yes`, `no` | `yes` | the focus incense |
| `workstation_incense_minutes` | 5–120 | 25 | how long one stick burns |
| `workstation_hush` | `yes`, `no` | `yes` | a lit stick silences letter sounds |
| `workstation_status` | `yes`, `no` | `yes` | the project, branch and changes on the plate (else just the editor's name) |

The bind is `bind = SUPER+SHIFT+E workstation`, in its own small block of
`bind_defaults = redronin` (Super+E is the file manager). The action takes
`toggle` (the default), `enter` or `leave`.

`desk-ctl do workstation status` prints everything above, plus where the
cabinet, bay and tray are. `desk-ctl do workstation refresh` reads the
title, git and the strips again right away.

## Code

- `src/thing-workstation.c`: the thing. It holds the case, the cabinet's
  picture, the hand on the incense, the plate's git child process, going in
  and out, and `desk-ctl do workstation`.
- `src/workstation.c`, `include/workstation.h`: plain C for the shell.conf
  keys, matching editors, finding the project from a title, the git branch,
  and the work strips. Tested by `tests/workstation-test.c`
  (`meson test workstation`).
- `src/tile.c`: `TILE_LAYOUT_WORKSTATION` and `tile_station_arrange` (tested
  in `tests/tile-test.c`). `layout next` skips it (`TILE_LAYOUT_CYCLE`).
- `src/wm.c` (blocks marked `rr/workstation`):
  - `desk_thing.tiles`: a thing laid out by the tiling
  - the workstation's sort order and no smart gaps in `tile_tick`
  - the `workstation` action
  - holding letter sounds in `post_changed`
  - the shell.conf hooks
  - the desk calls the thing makes (`view_reconsider`, `desk_station_area`,
    the stack's own layout, kept and given back)
  - `"thing"` in `desk-ctl query`
- `tests/redronin/workstation.sh`: a headless desk with three screens
  (1920x1080, 2560x1440, rotated 1080x1920). On each it starts a stand-in
  editor and terminal, checks the case, the layout, the plate, the strips
  and the dialog, leaves and closes, then runs the X11 `jetbrains-studio`
  check and takes the pictures.

## Not done yet

- The plate has no build/run light. There is no cheap way to tell, short of
  watching Gradle's daemon.
- The words on the cabinet are English with a little Japanese. They are not
  in `src/i18n.c`.
- The cabinet is drawn at layout pixels. On a screen scaled above 1 it would
  be soft (the editor is not affected).
- The Settings app has no rows for these keys yet. They are listed above for
  it.
- With rr/term merged, `desk_station_rank` should ask `desk_term_is_terminal()`
  (include/term.h) instead of its own list of terminal ids.

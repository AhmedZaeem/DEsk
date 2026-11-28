# Tanzaku: notes pinned to the desk

On Red Ronin's desk (`ui_style = redronin`) a note is a *tanzaku*: a tall strip of dyed washi,
hung from a small iron nail. A kiri-wood box of blank strips sits on the right of the desk, with
its lid slid halfway open. The five dyes show as a staircase of ends at the top of the box.

The strips lie on the desk, so they stay under every window. They take the keyboard only while
you are writing on one.

## Using them

| To | Do |
| --- | --- |
| Take a strip out | Click the dye you want in the box, or press **Super+Shift+N** (the last dye used). It comes out of the box and is pinned beside it, ready to write on. Only where it can be seen: with windows over the whole right of the desk, no strip comes out (and `note new` says why); a click on the box then lifts that dye's end a little, and it drops back. It does the same when the desk has forty already. |
| Write | Just type. **Enter** starts a new line. Arrows, Home/End (Ctrl for the start or end of everything), Backspace/Delete (Ctrl+Backspace for a word), Shift to select, **Ctrl+A**, **Ctrl+C / X / V** (the Wayland clipboard). |
| Turn the writing | **Ctrl+T** while writing: down the strip (tategaki, columns from the right) or across. A new strip writes across for Latin text, and down if everything on it is Japanese or Chinese. |
| Stop writing | **Escape**, or click anywhere else. A strip left blank goes back into the box. The writing also stops when the keys go elsewhere: a window, a launcher or a bar taking them. |
| Write on one again | Click it: the caret goes where you clicked. |
| Move one | Drag it. It comes up off its nail, its shadow grows and softens, its free end curls a little, and it follows the hand a moment behind. Let go, and it settles and is nailed down there; let go over the box, it is put down beside it. The one you touch goes on top. |
| Throw one away | Fling it at an edge of the screens with no screen past it (left, right or front) and let go as the hand gets there, however you hold it; or keep pushing the mouse on past the edge until most of the strip (three fifths of it) is past, and let go. While letting go would throw it, its shadow slides off past the edge and fades (nothing under it there) and its free end leans out. A strip brought to the edge unhurried and let go of there is pinned there. Or press **Super+Q** while writing on it. It is screwed up and thrown off the desk, as a closed window is, but silently. |
| Bring it back | **Super+Alt+N** brings back the last strip thrown away. |

With the shoji window behind the desk open (the storm's cord, or `desk-ctl do window`), the free
ends of the strips stir in the draft. They stop when it is shut.

Nothing here makes a sound.

## Keys and shell.conf

They are binds, the `note` action (`note new [DYE]`, `note undo`), so `shell.conf` can move
them. `bind_defaults = redronin` has Super+Shift+N for `note new` and Super+Alt+N for
`note undo`. (Before the integration the strips read Super+Shift+N and Super+Shift+Z
themselves, ahead of every bind; but Super+Shift+Z is the tiling's `restorelast`, the other
half of Super+Z `minimize`, so the strips' undo moved to Super+Alt+N, which nothing else uses.)
A window that has asked for every key (a keyboard-shortcuts inhibitor: a virtual machine, a
remote desktop) gets these as it gets every bind. The dyes follow the theme: a theme whose
sticky notes are greyer (Sumi) has greyer strips, each kept at its lightness.

## Where they are kept

`$XDG_DATA_HOME/desk/tanzaku` (normally `~/.local/share/desk/tanzaku`). It is plain text, one
block per strip:

```ini
[strip]
id = 1795698322
colour = indigo          # indigo, persimmon, green, rose, cream
writing = auto           # auto, down, across
screen = HDMI-A-1        # the screen it is pinned on
x = 1212                 # its top left, from that screen's top left
y = 388
text = first line\nsecond line
```

The file is written 1.2 seconds after the last change, and when the desk quits. It is written to
a temporary file, synced to the disk, and renamed over the old one (and the folder synced), on a
thread of its own so that the desk never waits on the disk; a later save always wins over an
earlier one. The save at quitting is waited for.

When the file is read:
- anything it does not understand is skipped;
- a strip with no text is dropped;
- a strip whose screen is not plugged in lies on the desk's own screen, but keeps its place on
  the other screen for when that screen comes back;
- every strip is kept wholly on its screen.

## desk-ctl

`desk-ctl do note ...`:

| Words | Does |
| --- | --- |
| `note`, `note new [DYE] [down\|across]` | takes a strip out of the box and starts writing on it |
| `note type TEXT` | types onto the strip being written on (`\n` is a new line) |
| `note key NAME` | a key, as if typed: `BackSpace`, `Left`, `shift+End`, `ctrl+a` ... |
| `note done` | stops writing |
| `note edit [N]`, `note delete [N]`, `note turn [N]`, `note dye NAME [N]` | strip N (default: the one being written on, else the top one) |
| `note undo` | brings back the last one thrown away |
| `note list` | one line per strip: number (bottom first), dye, writing, screen, x, y, size, text |
| `note move N X Y` | pins strip N at X, Y on the layout |
| `note hold N`, `note drop` | for tests: take hold of strip N where the pointer is (then `desk-ctl do pointer X Y`), and let go |
| `note push DX DY` | for tests: the hand, stopped at an edge, pushed on past it (as a mouse pushed against the edge is); says `ok -1`, `ok 1` or `ok 2` if letting go now would throw it off the left, right or front, else `ok 0` |
| `note click` | for tests: a left click where the pointer is, as far as the strips go |
| `note press`, `note release` | for tests: the same click in two halves, the button held between |
| `note holder` | `ok X Y W H TX TY lifted N`: the box, the middle of the top strip in it, and how many times a dye's end has lifted in it (no strip could come out) |
| `note draft on\|off\|auto` | for tests: the draft without the window |

Strip numbers change as strips are raised; read `note list` first.

## How it is made

- `src/tanzaku.c` holds the strips, the text editing and the file. It is plain C, tested by
  `tests/tanzaku-test.c` (`meson test tanzaku`).
- `src/tanzaku-paint.c` draws everything:
  - the paper: dye, clouds of uneven dye, short and long kozo fibres, gold leaf on indigo,
    deckled edges;
  - the writing, set with pango (columns from the right for tategaki, CJK upright, Latin
    turned on its side);
  - the nail, the bent free end, the shadow, and the box.
- `src/thing-tanzaku.c` is a thing with no window (`docs/THINGS.md`). It lives in
  `desk_on_desk`, under all the paper. It handles the hand, the keys, motion, the draft and
  `desk-ctl`.

Fonts: Latin is the first installed of EB Garamond, Cormorant Garamond, Libre Caslon Text, Crimson
Pro, Noto Serif and DejaVu Serif. Japanese and Chinese use a brush font if one is installed
(Yuji Syuku, Yuji Boku, Yuji Mai, Kaisei Tokumin, Zen Old Mincho, Shippori Mincho), else Noto
Serif CJK JP (a mincho, whose strokes come from the brush), else Klee One.

Cost:
- Nothing runs per frame unless something is moving.
- A strip's paper body is made once, and the next strip's paper is made ahead, in each dye,
  when the desk is idle.
- A letter typed redraws only the writing: about 0.3 ms at scale 1 and 0.6 ms at scale 2.
- Shadows are small pictures that the compositor scales up.
- The draft shows eight pre-bent pictures per strip, eight times a second, and makes at most
  3 ms of new ones per turn.
- At 2D (pixman), nothing moves and there is no draft.
- The box itself takes about 8 to 15 ms to draw, once, when the desk comes up or the screen
  changes.

The dyes are `tz_palette()` (Ronin Night). Each ink is at least 5.4:1 against its paper
(WCAG AA). A theme can replace them with `tz_palette_set()`.

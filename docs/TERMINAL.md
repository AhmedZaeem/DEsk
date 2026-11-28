# The terminal

A terminal on the desk is not a sheet of paper. It lies in a shallow box of black urushi, the
way a writing box (suzuri-bako) holds its ink stone: a thin line of brass where the box meets the
screen, and on the box's lip the seal 端 (*tan*, from 端末, terminal) pressed in the theme's
vermilion, then the shell's title printed in the brass, and at the far end the cross that closes
it. Inside, kitty is in the theme's own colours, font and padding, and goes over to a new theme
with the rest of the desk.

## In shell.conf

| Key | Values | What it does |
| --- | --- | --- |
| `terminal_style` | `desk` (as made), `plain` | `desk`: kitty, foot, alacritty, wezterm, GNOME Terminal and Console (kgx), ghostty, konsole, xterm (by their app_id or X class, and `kitty-…`/`foot-…` ids such as `kitty-float`) lie in the box. `plain`: on paper, as every other window. |
| `terminal_theme` | `yes` (as made), `no` | `yes`: the theme's terminal is written for kitty (below), named in `DESK_KITTY_CONF`, and kittys started with it are told when the theme changes. `no`: nothing written, nothing told, `DESK_KITTY_CONF` unset: kitty as you have it. |

Both are read again whenever shell.conf changes, as every other key is. `terminal_theme` takes
effect at once (open kittys are told). `terminal_style` takes effect for a terminal that opens
afterwards, or when an open one's title next changes (a shell sets it at every prompt).

**For the Settings app.** Two rows, written into shell.conf as the lines above:

- *Terminal*: **Desk** (the lacquered box) / **Plain** (paper) → `terminal_style = desk|plain`
- *Terminal colours*: **From the theme** / **My own** → `terminal_theme = yes|no`

`desk-ctl do terminal` reports the current state, one fact per line. A settings page can read it:

```
style desk
theme yes
kitty /home/you/.config/desk/theme/kitty.conf
window kitty 1032x986 boxed
window foot 700x400 paper
ok
```

## kitty in the theme

Every time the desk reads shell.conf, it writes two files into `$XDG_CONFIG_HOME/desk/theme/`,
next to `fuzzel.ini` and `theme.env`. It writes them again only when their contents change:

- `kitty-look.conf`: the font (the first installed of JetBrains Mono, JetBrainsMono Nerd Font
  Mono, IBM Plex Mono, Source Code Pro, Noto Sans Mono, DejaVu Sans Mono), Japanese and Chinese
  from Noto Sans Mono CJK JP (`symbol_map`), 112% line height, padding, a block cursor that does
  not blink, no bell, and a tab bar that appears only with two tabs or more.
- `kitty.conf`: the theme's colours. That is the background (urushi or washi), foreground,
  cursor, selection, URL colour, borders, tab bar and the sixteen ANSI colours.

`desk-terminal` (Super+T, Super+Shift+Return, Super+M, and Super+Return's `terminal` action
when kitty is installed) starts kitty with three config files, each over the one before:

```
kitty --config kitty-look.conf --config ~/.config/kitty/kitty.conf --config kitty.conf
```

Your own kitty.conf is never written. It goes in the middle, so its font, size, padding and
keys win over the desk's look, and the theme's colours win over its colours. To keep your own
colours, set `terminal_theme = no`.

"Your own" is the file kitty itself would read: `$KITTY_CONFIG_DIRECTORY/kitty.conf`, else
`~/.config/kitty/kitty.conf`, else the first `$XDG_CONFIG_DIRS/kitty/kitty.conf` (such as
`/etc/xdg/kitty/kitty.conf`). kitty reads no file of its own once it is given `--config`, so
`desk-terminal` looks for that file and puts it in the middle itself.

When the theme changes, the desk sends SIGUSR1 to each kitty of yours whose command line names
the desk's kitty.conf, and kitty reads its config files again. A kitty started some other way,
for example plain `kitty` from a shell, is never signalled. A recent kitty also reloads by
itself when a config file changes (`auto_reload_config`, on by default). The signal is still
sent, for an older kitty and for `auto_reload_config -1`. Reloading twice changes nothing.

Without kitty, `desk-terminal` starts foot, alacritty or xterm, as they are.

## The colours

Each theme has a `[Terminal]` section in its `theme.ini`:

```ini
[Terminal]
dark = yes                  # lacquer under the text (no: paper)
background = #131114
foreground = #e8e0d2
cursor = #e66e55
cursor_text = #131114
selection_background = #522d28
selection_foreground = #e8e0d2
url = #88afff
opacity = 1                 # 0.85 .. 1
color0 = #2f2728
# ... color15
```

Ronin Night, Yuki and DEsk Classic are lacquer (night, cold night, the lamp-lit walnut). Dojo
Morning, Sakura and Sumi are paper. The six hues come from the study: shu vermilion, matcha,
brass, ai indigo, fuji wisteria and asagi. Each colour's lightness is solved in OKLCH against
its theme's background, so every colour text is set in reads at 4.5:1 or more (WCAG AA), and the
foreground at 7:1 or more. On lacquer the normal colours are about 6:1 and the bright ones
about 8.6:1. On paper they are about 4.9:1 and 7:1. Sumi keeps its greys of ink, and its only
strong colour is the seal's vermilion.

The colour that is the background's own (`color0` on lacquer, `color15` on paper) is mostly a
background, but programs print text in it too, so it is held to 3:1. Every other colour is held
to 4.5:1.

A theme of your own may leave any key out, or the whole section. What is missing is made from
its palette. Whatever the file says, the desk adjusts any colour that would read below those
ratios until it reads.

## The box

`src/thing-terminal.c` is a thing (docs/THINGS.md) round a program that knows nothing of it. Its
frame is 30 px of lip and 10 px of side and foot, drawn with cairo in the theme's `lacquer`,
`brass`, `accent` and `paper`. The desk keeps the drawing and draws it again only when the size,
title, focus or theme changes, never for the terminal's own frames. It tiles as paper does (the
`tiles` field of `struct desk_thing`), floats, opens out and goes full screen. It does not fold,
crease, crumple or have a corner to turn. Pull its edges to size it, hold its lip to move it, and
click the cross to close it.

## Tests

- `meson test term`: both files for every theme, of kitty's syntax, and every colour checked
  for contrast and distinctness.
- `tests/redronin/headless.sh`, the *rr/term* block (Docker, foot): the box tiled and floating,
  kitty's files rewritten for a new theme, and `plain` / `no` honoured.
- `tests/redronin/term-host.sh` (host GPU, real kitty, 1920x1080): kitty's own loader reads the
  files cleanly and your own kitty.conf lands between them. It then goes through the six themes
  live, checking that each kitty is signalled and its screen pixel is the theme's background.
  Pictures are written to `out/term/`.

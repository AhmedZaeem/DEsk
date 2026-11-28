# Themes

A theme is the whole desk at one hour, or in one season: the paper every sheet is on and the
inks printed and brushed on it, the vermilion of the seal, the light that comes in through the
shoji and the dark it comes into, the wood the desk is made of and the mat on it, the door at
the lock, and the colours of the launcher. Choosing one changes all of it at once.

DEsk comes with six:

| Theme | `theme =` | What it is |
| --- | --- | --- |
| Ronin Night 浪人の夜 | `ronin-night` | The desk as Red Ronin made it: black urushi worn through to vermilion, indigo felt, moonlight through the shoji, a storm somewhere out there. |
| Dojo Morning 道場の朝 | `dojo-morning` | The same room after the night: bare pale hinoki, the low sun laying the lattice across it. |
| Sakura 桜 | `sakura` | Spring dusk: cherry wood, a pink light through the shoji, a few petals blown in on the desk. |
| Yuki 雪 | `yuki` | Winter night: cold moonlight, brighter for the snow, snow lying white on the lattice and the sill, and falling past the window when it is open. No thunder, no rain to hear. |
| Sumi 墨 | `sumi` | Ink on washi and nothing else: greys of sumi, a grey felt, the door drained of colour; one vermilion seal. |
| DEsk Classic | `desk-classic` | The original DEsk: walnut, lamplight, cream paper, no storm. |

## Choosing one

Any of these; they all come to the same thing, a `theme` line in
`$XDG_CONFIG_HOME/desk/shell.conf`, which the desk reads again whenever it changes:

- **Shell Settings**, *THEME*: the first row on the sheet.
- `desk-ctl do theme sakura` (or `desk-ctl do theme "Dojo Morning"`: the name as printed is
  understood too). `desk-ctl do theme` by itself says which it is in, and which there are.
- `theme = sakura` in shell.conf, by hand.

`theme = none`, or no `theme` line at all, is the desk as `desk_wood`, `desk_stain`, `desk_mat`
and `ui_style` say, in Ronin Night's colours: the desk as it was before there were themes.

A theme also names a wood, a mat and a style. They are written into those four lines of
shell.conf at the moment the theme is chosen, however it is chosen (Shell Settings, desk-ctl,
or the `theme` line edited by hand), and after that they are shell.conf's own: Shell Settings'
*MATERIAL* and *MAT* go on working under a theme, and the colours, the light and the door stay
the theme's. Choosing the theme again puts its own desk back. Which theme last did this is kept
in `$XDG_CONFIG_HOME/desk/theme/chosen`, so a desk started again does not do it twice.

A name no theme has is Ronin Night, and the log says so; so is a file that cannot be read. A
file with lines in it that make no sense is read as far as it makes sense, the rest left as
Ronin Night's, and the log names the first line it could not read.

## What happens when it changes

The light goes over to the new theme's in 1.2 seconds, slowly at both ends, as an hour passing
would: the night's dark, the tint in it, the lamp's pool, the light through the shoji, and the
petals or the snow coming or going with it, all on the one curve. The sheets are drawn again in
the new paper and inks as it begins.

A theme in another wood has the room traced again in it. The room as it was is held over the
desk meanwhile (the desk's sheet, and the drawer's too if the drawer is out), so nothing stands
in for the new one on the screen and the desk works as before; when the new room is there the
old is let go of over it in the same 1.2 seconds, on the same curve. Another theme chosen while
it is going holds it where it had got to, and it goes on from there when that one's room is in. Each wood's room is kept on disk
(`~/.cache/desk`, a few MB each), so a theme gone back to is read back in a second or two and
nothing is said about it. The first time in a wood takes about five seconds on a GPU and
minutes without one, and only then does a letter on the desk say so (the first start's letter).
A theme in the same wood (Ronin Night and Yuki) traces nothing.

Shell Settings follows the theme too: its paper and its sticky-note tabs are drawn in the theme
it shows on its *THEME* row, as soon as shell.conf says so.

Nothing about a theme makes a sound; snow (Yuki) only takes one away, the rain through the open
window.

## A theme of your own

A theme is a folder with one file in it, `<id>/theme.ini`. The folder's name is the id, the
word `theme =` takes. The first of these that has the folder is the one read:

1. `$DESK_THEME_PATH` (folders separated by `:`, for trying one out),
2. `$XDG_DATA_HOME/desk/themes` (`~/.local/share/desk/themes`: yours),
3. `desk/themes` in each of `$XDG_DATA_DIRS`,
4. DEsk's own, `<datadir>/desk/themes` (`/usr/share/desk/themes`).

So a copy of one of DEsk's in `~/.local/share/desk/themes` under the same name is read instead
of DEsk's. Everything in the file may be left out; what is, is Ronin Night's. A colour is
`#rrggbb` or three numbers from 0 to 1 (`0.947 0.933 0.902`).

```ini
[Theme]
Name=Dojo Morning
Name[ja]=道場の朝
Comment=Morning sun through the shoji on pale hinoki.
Night=no          # a scene at night (for anything round the desk that asks)
Gtk=paper         # paper or ink: the GTK theme's light or dark variant (see Hooks)

[Palette]
paper = 0.965 0.953 0.925   # washi: every sheet
ink = 0.17 0.14 0.11        # printed: a sheet's heading
sumi = 0.09 0.08 0.07       # brushed: the rule under a heading, the enso
accent = 0.76 0.10 0.08     # the seal's shu, and the rule of the sheet with the keys
lacquer = 0.06 0.05 0.05    # black urushi (for the Control Panel: see Hooks)
brass = 0.72 0.58 0.36      # plates and fittings (likewise)
glow = 1.0 0.62 0.20        # an ember: the lit letters at the lock
led = 1.0 0.22 0.11         # the clock's lit segments (Sumi's is a white LED)
notes = 1.0                 # how much colour the sticky-note pads have: 1 as bought, 0 grey

[Desk]
wood = hinoki       # walnut, oak, cherry, maple, ebony, negoro or hinoki
stain = natural     # natural, honey, brown, dark or grey
mat = none          # none, or a mat as desk_mat names one (shitajiki, green, #rrggbb ...)
mat_colour = #1c1c1d   # the mat's felt in another colour (Sumi's grey)
style = redronin    # redronin (the seal, the enso, ledger numerals) or desk

[Light]
darkness = 0        # against shell.conf's desk_night: 1 as it is, 0 day, up to 2
shade = 0 0 0       # the tint in the dark
lamp = 0 0 0        # added in the lamp's pool
window = 1.0 0.90 0.74      # the light through the shoji
window_strength = 2.2       # 1 is Ronin Night's moon, up to 4
day = yes           # that light by day too, not only at night (the sun)
petals = no         # a few sakura petals on the desk
snow = no           # snow on the lattice and the sill, falling past the open window
                    # (instead of the rain: none heard, and no lightning)
storm = yes         # no: no storm, no shoji and no cord at all

[Lock]
sun = morning       # real (as it is outside), morning, noon, dusk or night
weather = clear     # real, clear, clouds, overcast, fog, rain, snow or storm
saturation = 1.0    # 1 as traced, 0 grey (Sumi's door)
lamps = 1           # the porch lamp and the lantern: 1 as their sensor has them, 0 out
                    # (below 1 with snow lying under a clear night sky, the moon is the
                    # light the door is seen by, and the porch lamp is down further)
moon = real         # real, or 0 (new) to 1 (full)
snow = no           # snow lying at the door whatever the sky (Yuki: a clear night after it)
greeter_light = #F2C46B   # the login's slot: its lit letters,
greeter_paper = #F5EEDC   # its paper,
greeter_alert = #8A1A12   # and its colour for a wrong password

[Fuzzel]            # RRGGBBAA, as fuzzel has them; left out: made from the palette
background = f7f3eaf5
text = 2b231bff
# prompt, placeholder, input, match, selection, selection-text,
# selection-match, counter, border
```

Text set on paper should read: ink and sumi on the paper at 7:1 or more, the accent at 4.5:1,
and every fuzzel colour that text is set in at 4.5:1 on what it is set on. `meson test theme`
checks DEsk's own six for all of it.

## Round the desk

Whenever the theme changes the desk writes, in `$XDG_CONFIG_HOME/desk/theme/` (and nowhere
else; nobody's own `fuzzel.ini` is touched):

- `fuzzel.ini`: your `desk/fuzzel.ini` (or DEsk's own) included, for its font and shape, and the
  theme's colours after it. The desk starts fuzzel with it, and sets `DESK_FUZZEL_INI` to it
  for the programs it starts, so a launcher line can say
  `launcher = fuzzel --config "${DESK_FUZZEL_INI:-$HOME/.config/desk/fuzzel.ini}"`
  (Red Ronin's shell.conf does).
- `theme.env`: `DESK_THEME`, `DESK_THEME_GTK`, `DESK_THEME_DARK`, `DESK_THEME_NIGHT` and the
  palette as `#rrggbb`, for a shell to source.
- `kitty.conf` and `kitty-look.conf`: the theme's terminal (its `[Terminal]` section: lacquer or
  paper, sixteen colours each readable on it) and the desk's font and padding, for
  `desk-terminal` to give kitty around your own kitty.conf; kittys started so are told when the
  theme changes. `terminal_theme = no` in shell.conf turns it off. [TERMINAL.md](TERMINAL.md).

The programs the desk starts have `DESK_THEME` and `DESK_THEME_GTK` in their environment.

**The login.** SDDM's theme is root's, so it is made, not changed by the desk:
`scripts/redronin-greeter.sh DIR WxH THEME` draws the door at the theme's hour and in its
weather, and writes the slot's colours into DIR's `theme.conf`. Make it in a folder of your own
and copy that in:

```sh
scripts/redronin-greeter.sh ~/.cache/desk/greeter 2560x1440 sakura
sudo cp -r ~/.cache/desk/greeter/. /usr/share/sddm/themes/red-ronin-dojo/
```

With no THEME it is the theme the desk is in (`$DESK_THEME`), else Ronin Night.

## Hooks

For the parts of the desk that are not drawn here:

- **GTK.** `Gtk=` (`paper` or `ink`) is the variant a theme wants; it is in `theme.env` as
  `DESK_THEME_GTK` and `DESK_THEME_DARK=1` for ink, and in the environment of programs the desk
  starts. desk-session maps it to GTK's `gtk-application-prefer-dark-theme` / `GTK_THEME`.
- **The Control Panel.** `desk_theme_now()->lacquer` (and `brass`) in `include/theme.h` is the
  console's black urushi and its fittings, for its drawing to read; `desk_theme_gen()` changes
  when the theme does.

## What a theme does not change

The traced room's own things keep their colours: the red post box, the Control Panel's lamps,
the lacquer of the drawers. They are traced with the room, and following a theme would mean
tracing them again for each; Sumi is the one this shows in. (The clock's lit segments and the
sticky-note pads are drawn over the room, not traced, so they do follow: `led` and `notes`.)

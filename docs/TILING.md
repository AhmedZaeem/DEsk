# Red Ronin: tiling, stacks, key binds and the look

Added for Red Ronin OS. None of it changes the desk until `shell.conf` asks:
with no `tiling`, `bind` or `bind_defaults` line, DEsk behaves as upstream
(the stacks exist, but you only notice them once you change to another one).

The Red Ronin preset is `packaging/redronin/shell.conf`. Copy it to
`~/.config/desk/shell.conf` (and `fuzzel.ini` beside it, which the launcher
binds load), or add its lines to your own.

## Stacks (workspaces)

There are ten stacks of paper. A new window joins the stack the desk is on.
Changing stack hides the other stacks' sheets and their folded packets, and
brings the new stack's back exactly as they were. Sheets put away in the
drawer belong to every stack, and so does a sheet that is **pinned**.

With `workspaces_per_screen = yes` (the default) each screen shows a stack
of its own; with `no`, stacks are global and changing stack changes every
screen together.

Each stack with sheets in it has a **home screen**: the one it was last
shown on (or the one `workspace_screen` gives it). `workspace N` (Super+N)
shows a hidden stack with sheets in it on its home screen, in place of what
that screen showed, and takes the keys and the pointer there; it never
brings it to the screen you are on. An empty stack opens on the screen you
are on, and is at home there. `bringworkspace N` (Super+Ctrl+N; Hyprland's
`focusworkspaceoncurrentmonitor` too) takes stack N to the screen you are
on -- from the screen showing it, which is given yours in its place -- and
makes it at home there. With its home screen unplugged, a stack opens on
the screen you are on, and goes home again once that screen is back (by
its connector's name).

A sheet's stack changes only when you move it: sent to a stack
(`movetoworkspace`), moved to a screen (`movetoscreen`), or dragged onto
another screen, where it joins the stack that screen shows. A stack brought
to another screen takes its sheets with it, and a sheet opened out or on the
whole screen is then all of the screen it has come to; back from the whole
screen, or closed up, it goes where it was on that screen, not back to the
screen it came from.

## Tiling

With `tiling = yes`, the open sheets of the current stack are laid out on
each screen in the order they arrived, and glide into place. Five layouts:

| layout | |
| --- | --- |
| `master` | one large sheet on the left (on top when the screen is portrait), the rest stacked beside it |
| `dwindle` | each sheet takes half of what is left, the split turning as it goes (as Hyprland's dwindle) |
| `columns` | side by side, all the same width |
| `monocle` | every sheet over the whole area, the front one seen |
| `workstation` | the editor in its case and the side cabinet ([redronin/WORKSTATION.md](redronin/WORKSTATION.md)); set by the workstation, not one `layout next` goes to |
| `centered` | the master in the middle (the ratio is its width), the rest in a column either side of it: the next to the right, the one after to the left (Hyprland's master with `orientation center`). With two sheets it is `master`. |

Each stack keeps its own layout and ratio: `layout` and `ratio` (and the
keys for them) change the stack you are on, and the others keep theirs.
`tiling_layout` and `tiling_ratio` in shell.conf are what a stack starts
with; changing either in the file gives it to every stack again.

A sheet already gliding that is given somewhere new on the way (another
layout, another ratio, a sheet opening or closing) is turned there from
where it has got to and as fast as it was going, rather than jumping to the
end of its first glide and starting again. It never overshoots: its speed
toward the new place is held to what the glide would have started with.

**Pseudotiling** (`pseudo`): the sheet keeps its own size (what it was
before it was tiled) in the middle of its tile, as Hyprland's pseudotile;
`pseudo` again and it fills the tile.

**Gaps.** `tiling_gap_inner` is between sheets, `tiling_gap_outer` round the
edge of the screen; `tiling_gap` sets both. With `smart_gaps = yes` a sheet
alone in the tiling (or `monocle`'s) has no gap round it. The paper's own
margin stays: on this desk it is the sheet, not a border.

These stay out of the tiling and float:
- dialogs and fixed-size windows;
- the desk's things (calculator, phone, notebook);
- picture-in-picture windows;
- folded, fullscreen and opened-out (maximised) sheets;
- sheets you float yourself.

A program that asks for its own window maximised (kitty does, when the size it remembers is too big) is tiled instead; the maximise key still opens a sheet out. A tiled sheet floats only when you ask: `float`, a Super drag let go away from the other sheets, or one of its edges really pulled (more than 12 points, two and a half times that with a finger; a click on an edge, or a hand's jitter, leaves it tiled, and the edge does not jump when it goes). Dragged by its heading (the desk's, or the program's own, with any button), it goes back into the tiling where you let it go: over another tiled sheet of the screen it came from, the two change places; over a tiled sheet of another screen, it goes into that sheet's place (which moves one on), in the stack that screen shows, and the screen it left closes up; anywhere else on a screen, back into the tiling of that screen. Laid at an edge where no tiled sheet is, it is laid there. A program asking by itself to be moved, pulled to a size or opened out does not take a tiled sheet out of the tiling; its own maximise button, a double click on its tabs or header bar -- asked for within half a second of a press on it, or a key typed in it -- opens it out as asked; and an X11 program asking for another size is kept to its tile. Dragging the sheet seen of a group takes that sheet out of the group (the group stays in its tile). Whenever a sheet leaves the tiling the log says why ("... leaves the tiling: floated (float)"). In `monocle`, focus left/up and right/down go through the sheets in order. A window that asks for attention (a link opening in the browser) takes the desk to its stack.
`tiling off` puts every sheet back where it was before tiling took it.

## A double click on a heading

With `heading_double_click = maximize` (the Red Ronin preset), a double
click on a sheet's heading opens it out over the work area, and another puts
it back: the same as the maximise key, with the same motion. A tiled sheet
leaves the tiling while it is open, the rest closing up, and goes back into
its tile after. `fold` folds the sheet into a packet instead; `none` (the
desk as made) leaves a second click what it always was, taking the sheet up.

A tap on a touchpad is a click (libinput's tap-to-click), so two taps are a
double click; so are two taps of a finger on a heading on a touchscreen,
which may land a little further apart. The second click counts within
`double_click_ms` of the first (unset, GTK's `gtk-double-click-time` from
`gtk-3.0/settings.ini`, else 400 ms) and within `double_click_distance`
pixels of it (6; 24 points for a finger). Asked again while it is still
opening out or folding back (four quick clicks), it goes the other way once
it is there; asked while it glides somewhere (a tile, a half), it is turned
there on its way, as every glide is. While it opens out or folds back, a
press on it is its own: on its heading (where it was, or where it is going)
it counts toward a double click; anywhere else, Super held or not, nothing is
begun on it until it is there. It must be the left button on the
heading itself: not the corner, an edge, or with Super held (Super and the
mouse move and size the sheet), and a program that draws its own heading
does its own double click.

## The mouse with Super

With `bind_defaults = redronin`, or a `bindm` line:

| | |
| --- | --- |
| Super + left button | takes any sheet wherever the hand is on it. A tiled one is lifted out of the tiling once it moves; let go over another tiled sheet, the two **change places** (on another screen: it goes into that sheet's place, as with the heading); let go anywhere else, it floats there. |
| Super + right button | sizes it. A loose sheet from the corner nearest the hand; a tiled one by its split, which follows the hand (in `centered`, the split on the hand's side). |

While a tiled sheet is carried over another, the one it would change
places with sinks a hair into the felt (its heading shaded, its top edge
darker) and is ringed along its margin by a line of sumi, four brush
strokes, each pressed down where it starts and dry where it ends, laid on a
pale halo of paper -- so it reads over a dark terminal as over a page. It is
there or not: nothing glows, pulses or fades.

`bindm = SUPER, mouse:272, movewindow` and `bindm = SUPER, mouse:273,
resizewindow` (Hyprland's form; `SUPER+left move` works too) choose the
modifiers and buttons; `none` as the action turns one off. Once a `bindm`
line is given, the Red Ronin set leaves the mouse to it.

## A loose sheet at an edge (snapping)

`float_snap = corners` (the Red Ronin preset): a loose sheet carried to the
left or right edge of a screen is laid on that half when let go, near a
corner on that quarter, and at the top edge it is opened out; while the hand
is there the place is drawn under the sheet, over the others: a veil of
washi (lighter over a dark program) ringed by the same brush line on its
pale halo. `halves` is the desk as made (the two halves, nothing
drawn); `none` lays it nowhere. Picking it up again puts it back at the size
it was.

By the keys, `snap left|right|up|down` (Super+Ctrl+arrows) does the same to
a loose sheet in front: Left lays it on the left half, again on the left
third, again on two thirds, then the half again; Right the same on the
right; Up opens it out; Down puts it back as it was before, or into the
middle of the screen. A tiled sheet is not floated by them: the same keys
size it by its split, 40 points a time, Right and Down wider and taller,
Left and Up narrower and shorter (as Hyprland's `resizeactive`). Only the
layout's first split is sized: on a landscape screen Left and Right, on
the turned one Up and Down; the other two do nothing there.

## Moving and sizing by the keys alone

Every move a hand makes with the mouse has a key, and the tiling stays
whole after each (`tests/redronin/headless.sh`, the rr/tile2 block, checks
it on three screens, one turned):

- `move left|right|up|down` (Super+Shift+arrows or H J K L): a tiled sheet
  changes places with the one that way. With none that way on its screen,
  it goes to the next screen that way, into the tiling beside the nearest
  sheet there: just before or just after it in the order, whichever place
  that screen's layout puts nearer the edge it came in by (moving right,
  the left edge; on a screen standing up, in dwindle or columns alike), in
  the stack that screen shows; the screen it left closes up. A floating sheet goes 40 points that way at once (a held key
  repeats); `move left 8` (Super+Alt+H J K L, Super+Alt+Shift+arrows) goes
  8, for the last few pixels. Its heading never goes off the screens.
- `movetoscreen DIR` (Super+Ctrl+Shift+arrows): to the screen that way, the
  newest sheet in its tiling there (or in the middle, floating).
- `float` (Super+Shift+V): a tiled sheet out of the tiling; a sheet out of
  it -- floating, laid on a half, or opened out (a double click on its
  heading) -- back into its tile, with the one key.
- `snap DIR` (Super+Ctrl+arrows): a loose sheet snapped to a half, a third,
  opened out or back; a tiled one sized by its split.
- `resize W H` (Super+minus / equal, with Shift taller / shorter): a
  floating sheet that much bigger, a tiled one by its split.
- `center` (Super+Alt+C), `pin` (Super+P), `fullscreen` (Super+F),
  `maximize` (Super+Shift+F), `movetoworkspace N` (Super+Shift+N; with Alt,
  staying), `pseudo` (Super+Shift+P, Super+U), `togglegroup` (Super+G).

A sheet moved, sent or sized by these keys is ringed along its margin by
four brush strokes in the seal's vermilion -- the drop target's ring, not
sunk -- while Super is held, and 0.9 s after the last key; then it is gone.
`desk-ctl query` gives it as `kb_mark`. Nothing glows, pulses or fades.

Super on its own does nothing in the Red Ronin set (`super_tap = none`):
the launcher is Super+D. `super_tap = launcher` brings the tap back.

## Window rules

    rule = app_id:^kitty-float$ , float, size 900x560, center
    rule = title:^Picture-in-Picture$ , float, pin
    rule = app_id:^org.telegram , workspace 9 silent
    rule = app_id:^(chromium|firefox)$ title:YouTube , screen 2
    rule = app_id:^foot$ title:^scratch$ , workspace special
    windowrulev2 = float, class:^(pavucontrol)$     # Hyprland's order works too

A rule is `MATCH , EFFECT, EFFECT ...`, the fields split at commas. A comma
inside a pattern's `{2,3}` or `[,;]` belongs to the pattern; anywhere else
in a pattern write it `\,` (`title:^Save\, please$`). The match is `app_id:REGEX`
and/or `title:REGEX` (POSIX extended, matching anywhere unless anchored;
Hyprland's `class:` and `initialTitle:` are read as the same). `app_id:`
matches if any of the window's names does: its Wayland app_id (what
`kitty --class NAME` or `foot --app-id NAME` sets), an X11 window's class
and instance, and the id of the desktop file it was found to be
(`org.gnome.Nautilus`, say). So `app_id:^kitty-float$` matches
`kitty --class kitty-float`, which has no desktop file of its own (before
2026-11-28 only the desktop id was tried, and that rule never matched).
A pattern is searched for in each of those names, not matched whole, so
anchor it: `app_id:steam` also hits a game's `steam_app_1234` and the
desktop id `com.valvesoftware.Steam`; `app_id:^steam$` hits Steam alone. Every rule
that matches a window is applied when it comes up, in order, a later one
winning where they disagree. A rule whose regex does not compile is
reported in the log and left out.

| effect | |
| --- | --- |
| `float` / `tile` | kept out of the tiling, or tiled even if it looks like a dialog |
| `workspace N` | on stack N (1–10, or `special` for the scratchpad), and the desk goes there |
| `silent` (or `workspace N silent`) | the desk stays where it is |
| `screen N` | on the Nth screen from the left (or one named by connector, make or model) |
| `size WxH` | that size (`size W H` too), in the layout's pixels; for a floating sheet |
| `center` | in the middle of its screen |
| `pin` | on every stack |
| `pseudo` | pseudotiled (with `size`, at that size) |
| `maximize` | opened out as it comes up |
| `fullscreen` | given the whole screen as it comes up (a later `maximize` or `fullscreen` wins) |

`opacity` is not done on the desk: it is reported and the rest of the rule
kept.

## Masters, the master's side, the ratio

Each stack keeps these of its own, as it keeps its layout:
- `addmaster` / `removemaster` (Super+Ctrl+I, Super+Shift+I; `layoutmsg
  addmaster` too): more masters share the master's side of `master`, and
  the middle of `centered`, one over the other. At least one; with as many
  masters as sheets, they share the whole screen.
- `orientation left|top|right|bottom|center|next|prev` (Super+O,
  Super+Shift+O; `layoutmsg orientationnext`, `orientationright` ...): the
  master's side in `master`; `center` is the `centered` layout, and next
  from it is `left` again.
- `ratio cycle` (Super+Ctrl+R): the ratio 1/3, 1/2, 2/3 in turn.
- `balance` (Super+Shift+B): even again: dwindle's splits halves, the
  master half the screen, the centred master a third (columns are even
  already).
- `rotate next|prev` (Super+comma, Super+Shift+comma; `layoutmsg rollnext`,
  `rollprev`): every tiled sheet one place on, the next one the master.
- `layoutmsg swapnext` / `swapprev`: the sheet in front and the next (or
  the one before) in the order change places, the rest staying.
- `layoutmsg swapwithmaster` (Super+Ctrl+Return): the sheet in front and
  the master change places (`promote`).

## The whole screen, and the last sheet

`fullscreen` gives a sheet the whole screen, over the clock. `fullscreen 1`
opens it out instead (as Hyprland's `fullscreen 1`): the work area, the
clock and any bar still seen. `fakefullscreen` (Super+Ctrl+F) tells the
program it has the whole screen (a browser hides its tabs, a player its
controls) while the sheet keeps its tile; what the program then asks for is
only what it is told (Wayland and X11 programs alike).

`focuscurrentorlast` (Super+backslash) gives the keys back to the sheet that
had them before, going to its stack; again, and they come back.
`focusurgentorlast` (Super+Shift+backslash) goes first to a sheet that asked
for the keys and could not be given them (while a launcher held them).
`bringactivetotop` (Super+Shift+T, or `alterzorder top`) puts the sheet in
front over the others. `cycleprev` is `cycle prev`.

`minimize` (Super+Z) puts the sheet in front by in the scratchpad, out of
sight (the scratchpad, if it is let down, drawn up with it), remembering its
stack; `restorelast` (Super+Shift+Z) brings the last one put by back there,
with the keys, as it was: opened out (gliding down to the work area), on the
whole screen, pinned, tiled, or loose where it lay. A sheet taken out of the
scratchpad another way (`movetoworkspace`) is no longer put by. (`fold` is
the desk's own
way to put a sheet aside, as a packet.)

## The scratchpad

A stack of its own, beside the ten. `movetoworkspace special` (Super+Alt+S)
puts the sheet in front into it; `togglespecial` (Super+S, Hyprland's
`togglespecialworkspace`) lets it down over the screen the keys are on from
that screen's top edge, as a hanging scroll is let down, its sheets laid out
across the upper part of the screen over everything else, with the keys.
The same key draws it up again the way it came. Each is one motion, eased
out, and nothing fades. `movetoworkspace N` from it takes a sheet back to a
stack. The scratchpad keeps its own layout, as a stack does.

## Groups

`togglegroup` (Super+G) makes the tiled sheet in front a group. While a
group's sheet has the keys, a window that comes up joins the group and is
the one seen: the group's sheets share one tile, one on top of the other.
Under the one seen the rest show as a pile, a little down and to the right,
and a small washi index tab for each peeks out over its top edge, the one
seen dyed vermilion and standing a little taller, each with the first
letter of its sheet's title written on it. `changegroupactive f|b`
(Super+] and Super+[) puts the next or the one before on top, in the same
place, with the keys. `togglegroup` again undoes the group. A sheet of a
group that is floated, opened out, folded or sent to another stack leaves
it, as does one that goes off the screen (its tabs go with it; the next
sheet of the group takes its tile).

`moveintogroup left|right|up|down` (Super+Ctrl+Shift+H J K L) takes the
sheet in front into the group whose tile is that way: it glides there over
the group's sheet and is the one seen when it lands. There is nothing to do
when the sheet that way is not a group's. `moveoutofgroup` (Super+Ctrl+G)
takes it out again, to a tile of its own just after the group's
(`moveoutofgroup left` or `up`: just before), the next of the group seen in
the group's tile at once. `lockactivegroup lock|unlock|toggle`
(Super+Shift+G, as in the Hyprland session) stops the group in front taking
any more sheets, by either way; `lockgroups` (Super+Ctrl+Shift+G) stops every
group.

A window joins only once its rules have been read, so one a rule floats or
sends to another stack stays out. Dialogs never join: a file chooser or a
Save As (a window with a parent, an X11 transient or modal, or one of a
fixed size) floats over the group's sheet, which keeps its tile. `desk-ctl
query` gives each window's `group`, `group_front`, `seen` (on screen) and
`tabs` (its tabs and pile drawn).

## Keys

`bind = KEYS ACTION`, one line per bind. A later line for the same keys
replaces an earlier one. Binds are tried before the desk's own keys, so a
bind can take over Super+L, Super+V and so on, and `none` turns a key off.

    bind = SUPER+T exec kitty
    bind = SUPER+SHIFT+H move left
    bind = SUPER SHIFT, H, movewindow, l      # Hyprland's form works too
    bind = SUPER+V none

Modifiers are `SUPER`, `SHIFT`, `CTRL` and `ALT`; a key with no modifier can be bound only if it is a function key, a media key or Print, so ordinary typing is never taken. The key is any xkb name:
`Return`, `grave`, `minus`, `F4`, `1`. Super+Shift+1 is written as `1`, not
`exclam`.

`bind_defaults = redronin` adds the Red Ronin set underneath your own binds;
yours always win. The set matches `~/.config/hypr/ronin-binds.lua`:

| keys | action |
| --- | --- |
| Super+T, Super+Return / Super+E / Super+B | terminal / file manager / browser (the desk's standard programs) |
| Super+D, Super+A, Super+Shift+D | the launcher, the bookcase (apps), the drawer (Super alone: nothing) |
| Super+/ | the key scroll: every key in force, grouped, searchable |
| Super+Q, Super+F, Super+Shift+F | close, fullscreen, maximise |
| Super+H J K L (or the arrows) | focus that way |
| Super+Shift+H J K L (or the arrows) | move that way: swap places when tiled (across a screen, in beside the one there); 40 pt when floating |
| Super+Alt+H J K L, Super+Alt+Shift+arrows | the same, 8 pt at a time when floating |
| Super+Shift+Return | promote to master |
| Super+Shift+V, Super+W, Super+V, Super+Ctrl+V | float / back into the tiling; tiling on / off; turn the split; next layout |
| Super+minus / equal, Super+Shift+minus / equal | narrower / wider, shorter / taller (60 pt; a tiled sheet by its split) |
| Super+Ctrl+minus / equal, Super+Ctrl+Shift+minus / equal | master ratio −/+ 0.05, gaps −/+ 2 pt |
| Super+Alt+arrows, Super+Ctrl+Shift+arrows | to the screen that way; send the sheet there |
| Super+1…0, Super+Shift+1…0, Super+Alt+1…0 | go to a stack (on its home screen); send a sheet there and follow; send it there and stay |
| Super+Ctrl+1…0 | bring a stack to the screen you are on (`bringworkspace N`), its home now |
| Super+grave, Super+Ctrl+H / L | the previous stack; the stack before / after |
| Super+Tab, Super+Shift+Tab | next / previous sheet in tiling order |
| Super+P, Super+Alt+C, Super+M | pin to every stack, centre, fold |
| Super+Alt+V, Super+N, Super+C | clipboard, post box, Control Panel |
| Super+Shift+N, Super+Alt+N | a new note (tanzaku); the last thrown away back |
| Print, Super+Shift+S | screenshot: drag an area, or click a window or the screen (Esc cancels); saved to Pictures/Screenshots and copied |
| Super+Print, Alt+Print | screenshot of the whole screen under the pointer / of the window in front, at once |
| Super+Shift+R, Super+Alt+R | record an area, window or screen picked the same way / the whole screen at once; the same key (or a click on the seal) stops it; saved to Videos/Screen Recordings |
| Super+Ctrl+Escape, Super+Escape | lock, log out |
| Super+Ctrl+Shift+R | read shell.conf again |
| Super+S, Super+Alt+S | let the scratchpad down / draw it up; send a sheet to it |
| Super+G, Super+] / Super+[ | make a group / undo it; the next / previous sheet of the group |
| Super+Shift+P (or Super+U, as in Hyprland), Super+Ctrl+C | pseudotile; the centred master layout |
| Super+Ctrl+Left / Right / Up / Down | snap a loose sheet: left or right half, third, two thirds; opened out; back. A tiled one: narrower, wider, shorter, taller by its split |
| Super+Ctrl+Shift+H J K L | into the group that way |
| Super+Ctrl+G, Super+Shift+G, Super+Ctrl+Shift+G | out of the group; lock the group in front; lock every group |
| Super+Ctrl+Return | swap with the master |
| Super+I | Settings (`settings [LEAF]`: `settings sound` opens it at Sound) |
| Super+Ctrl+I, Super+Shift+I | a master more, fewer |
| Super+O, Super+Shift+O | the master's side: next, previous |
| Super+Ctrl+R, Super+Shift+B | ratio 1/3, 1/2, 2/3 in turn; even the sheets |
| Super+comma, Super+Shift+comma | rotate the tiling: next, previous |
| Super+Ctrl+F | fakefullscreen |
| Super+backslash, Super+Shift+backslash | the sheet before; one that asked first |
| Super+Shift+T | over the others |
| Super+Z, Super+Shift+Z | minimize into the scratchpad; bring the last back |
| Super+Shift+E | the editor's workstation, in or out (rr/workstation: [redronin/WORKSTATION.md](redronin/WORKSTATION.md)) |

Super+Ctrl+Left and Right were the stack before and after; they snap now,
and Super+Ctrl+H and L still go between stacks.

### Actions

`exec CMD`, `none`, `close`, `fullscreen`, `maximize`, `fold`, `float`,
`pin`, `center`, `promote`, `tiling on|off|toggle`,
`layout master|dwindle|columns|monocle|next`, `ratio +0.05|0.6`,
`gap +2|8`, `focus left|right|up|down`, `move left|right|up|down [POINTS]`,
`cycle next|prev`, `workspace 1-10|next|prev|previous|special`,
`movetoworkspace N|special`, `movetoworkspacesilent N|special`, `bringworkspace N`, `terminal`, `browser`,
`files`, `editor`, `drawer`, `shelf`, `console`, `post`, `lock`,
`logout`, `snip [screen|window]`, `record [screen]`, `clipboard`, `switcher`, `reload`, `window` (the shoji
window behind the desk, open or shut), `lightning`, `sound NAME` (a sound
heard by its name: a chime such as `furin` or `kane`, `notification` for the
one chosen, or one of the storm's, such as `rain-roof` or `thunder-near`),
`pseudo`,
`togglespecial`, `togglegroup`, `changegroupactive f|b`,
`layout centered`, `button [super+]left|right|middle [down|up|click|click N]`
(a mouse button, pressed as if those keys were held: for scripts and tests;
`click 2` is a double click, `click 3` and `click 4` more, each 90 ms after
the one before by the events' times),
`moveintogroup DIR`, `moveoutofgroup [DIR]`, `lockgroups|lockactivegroup
lock|unlock|toggle`, `snap DIR`, `addmaster`, `removemaster`,
`orientation left|top|right|bottom|center|next|prev`, `ratio cycle`,
`balance`, `rotate next|prev`, `fakefullscreen`, `fullscreen 1`,
`focuscurrentorlast`, `focusurgentorlast`, `bringactivetotop`, `minimize`,
`restorelast`.

Hyprland's names are accepted where they mean the same thing:
`killactive`, `togglefloating`, `movefocus`, `movewindow`, `swapwindow`,
`togglesplit`, `splitratio`, `exit`, `cyclenext`, `cycleprev`, `swapmaster`,
`togglespecialworkspace`, `pseudotile`, `alterzorder top`, `unminimize`,
and others. `layoutmsg` takes `mfact N`, `mfact exact N`, `mfact cycle`,
`swapwithmaster`, `togglesplit`, `cyclenext`, `cycleprev`, `addmaster`,
`removemaster`, `rollnext`, `rollprev`, `swapnext`, `swapprev`,
`orientationleft|top|right|bottom|center`,
`orientationnext|prev`, or a layout. (`minimize` was an old name for `fold`;
it is the scratchpad's now.)

## desk-ctl

    desk-ctl do workspace 3
    desk-ctl do layout dwindle
    desk-ctl do sound koto    # hear a chime before choosing it
    desk-ctl query            # stack, tiling and every window, as JSON
    desk-ctl binds            # every key bind in force, one a line

The control socket is `$XDG_RUNTIME_DIR/desk-$WAYLAND_DISPLAY.ctl`, mode
0600. `do` exits 0 when the action worked, 3 when it could not be done here
(for example, focus left from the leftmost sheet), and 1 when DEsk is not
running. A bad action prints why on stderr.

## shell.conf keys

| key | values | default |
| --- | --- | --- |
| `tiling` | `yes`, `no` | `no` |
| `tiling_layout` | `master`, `dwindle`, `columns`, `monocle`, `centered` | `master` |
| `tiling_ratio` | `0.1` … `0.9` | `0.55` |
| `tiling_gap` | points, `0` … `64`: both gaps | `6` |
| `tiling_gap_inner` | points between sheets | `6` |
| `tiling_gap_outer` | points round the edge of the screen | `6` |
| `smart_gaps` | `yes`, `no`: no gap round a sheet alone | `no` |
| `rule` (`windowrule`, `windowrulev2`) | `MATCH , EFFECTS` (repeatable, at most 48) | |
| `bindm` | `MODS, mouse:272\|273, movewindow\|resizewindow\|none` | Super+left, Super+right with `bind_defaults = redronin` |
| `workspaces_wrap` | `yes`, `no` (whether next from 10 goes to 1) | `yes` |
| `bind_defaults` | `desk`, `redronin` | `desk` |
| `heading_double_click` | `maximize`, `fold`, `none` | `none` (preset: `maximize`) |
| `double_click_ms` | `100` … `2000`, or `system` | `system` (GTK's, else 400) |
| `double_click_distance` | pixels, `0` … `64` | `6` |
| `float_snap` | `corners`, `halves`, `none` | `halves` (preset: `corners`) |
| `bind` | `KEYS ACTION` (repeatable) | |
| `super_tap` | an action for Super pressed and let go alone, or `none` | `none` |

## The Red Ronin look

`ui_style = redronin` makes the desk a calligrapher's (書道の机):
- **Washi.** The sheets are washi: the kozo fibres show in their headings,
  and the rule under the heading is one stroke of sumi, pressed down at the
  left, lifted at the right, where the brush runs dry.
- **The seal.** The sheet that has the keys is stamped with a vermilion
  hanko at the left of its heading, and its stroke is in the same
  vermilion. The seal is 浪, the *rō* of 浪人 (rōnin), with the character
  cut out so the paper shows through (*hakubun*). Each window's seal is
  pressed a little differently, and the same way every time that window is
  drawn. The other sheets carry no seal: in this look, the seal *is* focus.
- **The stack on the clock.** The clock's TIME page shows which stack you
  are on, in the formal numerals of a ledger (*daiji*):
  壱 弐 参 肆 伍 陸 漆 捌 玖 拾. Its box is drawn whole while the sheets are
  tiled, and dashed while they lie loose.
- **An empty stack.** A stack with nothing open shows a sheet of *hanshi*,
  the practice paper of shodō, in the middle of the desk, with an *ensō*
  brushed on it: the circle drawn in one breath, open where the brush left
  the paper, dry at its end. The stack's numeral is inside it, and 浪人 and
  the seal are at its side. It goes as soon as anything is opened there.

With it, lay the desk with `desk_mat = shitajiki` and `desk_mat_size =
full` (the preset does): the indigo-black felt a calligrapher lays the
paper on, printed with faint guide squares and the corners of a hanshi
sheet.

The clock shows the stack as soon as you use any of these features, even
without `ui_style`.

## Bars, launchers and notices (layer-shell)

DEsk now speaks wlr-layer-shell, so rofi (Wayland), fuzzel, waybar, wlogout
and other layer-shell programs run on it:
- **background** and **bottom** surfaces sit over the traced room, under
  what stands on the desk;
- **top** surfaces sit over the windows, but under a fullscreen one;
- **overlay** surfaces sit over everything except the lock screen.

A bar's exclusive zone is kept clear of windows, and the tiling makes room
for it. Only the top and overlay layers take the pointer, and they get it
before the desk does. A surface that asks for the keys gets them while it
is up; when it goes, the keys return to the window in front. DEsk's post
box remains the notification daemon, so swaync and mako cannot claim the
notification bus beside it.

The preset binds **Super+A** to fuzzel. `packaging/redronin/fuzzel.ini`
themes it as a washi slip laid over the sheets: sumi ink, a vermilion
selection and 浪 as the prompt. **Super+/** shows every key in force (from
`desk-ctl binds`) in the same slip. The bookcase on Super+D stays the
desk's own way to every program.

## Desk wood: negoro

`desk_wood = negoro` is *negoro-nuri* (根来塗): black urushi lacquer over
vermilion, worn through where hands have rubbed it. It is the Red Ronin
palette's ink-black and crimson as a real material. Like ebony, it takes no
brown or dark stain.

## Tests

- `meson test` runs `tile`, which checks the layouts, directional focus,
  action and bind parsing, and the keys.
- `tests/redronin/run.sh` builds this tree in Docker, starts a headless desk
  with real `foot` windows, drives it with `desk-ctl`, checks the JSON and
  takes screenshots into `out/redronin/`. The tiling checks also use
  `rr-tile-client` (tests/redronin/tile-client.c, built, never installed):
  a bare xdg window that opens a parented dialog on SIGUSR1 and goes off
  the screen and back (the same xdg_toplevel) on SIGUSR2; `rr-tile-client
  TITLE ssd` asks for the desk's own frame, so its heading can be double
  clicked. `run.sh layershell` does the
  same with waybar and fuzzel installed from Debian.

## Known limits

- The scratchpad comes down from above its screen's top edge: on a screen
  laid out under another, its sheets pass over the lower edge of the one
  above on the way.
- `smart_gaps` takes away the gap only; the sheet's paper margin stays.
- A double tap on a touchscreen is checked by hand, not by the headless
  tests (they have no fingers); it goes the same way as a click.
- Orientation counts in `master` only; `dwindle` and `columns` have none.
- Stacks are global across screens.
- There is no on-screen stack indicator yet; use `desk-ctl query`.
- The traced room is cached per wood, not per wood colour: after changing a
  wood's colours in `draw.c`, clear `~/.cache/desk/room-*`.

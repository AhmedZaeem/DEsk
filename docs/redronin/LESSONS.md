# The dojo's lessons

Red Ronin's first-run guide (`src/lessons.c`, `include/lessons.h`).

On the first login, once the room has been traced and the lamp is up, a sensei's
handscroll (makimono) unrolls along the front of the desk. It reads from the right,
as a makimono does: each lesson is one section. A lesson asks for one real thing and
waits for the desk to see it happen; then a vermilion seal is stamped on the section
and the paper winds on to the next one.

| | Lesson | What it waits for |
|---|---|---|
| 壱 | Open a terminal | a terminal's window coming onto the desk (any of the usual terminals, or the window that follows the terminal bind) |
| 弐 | Call the launcher | the launcher action (its bind, Super+D; a lone Super tap too with `super_tap = launcher`) |
| 参 | Share the table | two windows sharing the screen, then a `layout` or `split` |
| 四 | Move your eyes | a `focus` / `cyclenext` with two windows open (the note says focus also follows the pointer) |
| 五 | Walk the rooms | another workspace, back home, and a window sent with `movetoworkspace(silent)` |
| 六 | Cross to the next screen | `screen` / `movetoscreen` with two or more screens; with one, it says so and offers Continue |
| 七 | Open the shoji | the storm's window opened, then shut (GPU desks; on others it says why and offers Continue) |
| 八 | Know the room | the Control Panel, the bookcase, and (when the tanzaku strips are on the desk) a note |
| 九 | Lock the door | read, not done: Understood seals it (doing the lock action also counts) |
| 拾 | The scroll of every key | Super+/ unrolling rr/tools' key scroll (or a bind named `keys`); until that scroll is in, Understood seals it, as the lock's |

The keys shown on each lesson are the binds in force (`shell.conf`'s, then
`bind_defaults`), the same table `desk-ctl binds` prints, carved as small key caps.
Someone who rebound a key reads their own key.

## Using it

| | Pointer | Keys |
|---|---|---|
| Skip this lesson | **Skip** | Tab |
| Fold it away for later | **Later** | Esc |
| Skip them all | **Skip all** | Shift+Esc |
| A lesson that is only read | **Continue** / **Understood** | Enter |
| Give the scroll the keys while a window has them | a click on the paper | Super+F1 |
| Open the rolled scroll again | a click on it (front right corner) | Super+F1 |

The scroll reads Tab, Esc and Enter only while no window has the keys and nothing
else the desk draws is reading them: with the drawer out (or its card of looks, or
a pulled card), a view turned to, the switcher or the snip up, those keys are theirs.
Super+F1 is the lessons' only while they are not put away, and only when
`shell.conf` binds nothing to it; `desk-ctl binds` lists it (`SUPER+F1  lessons keys`)
while it is theirs. When `shell.conf` has it, the scroll's hint says a click on the
paper gives it the keys instead.

Later rolls the scroll up and lays it at the desk's front right corner, a slip
reading 稽古 (practice) and "Lessons" pasted on it. While it is unrolled, windows keep
clear of the strip it lies on, so it never covers the window a lesson asks you to use;
rolled up by Later, they keep clear of the narrow corner for the rest of that login.
Left rolled at a later login it lies on the desk without the strip (windows may lie
over it), and Super+F1 still opens it.

After the tenth lesson the scroll rolls up and a *menkyo kaiden* certificate is held
up: washi on indigo silk, 免許皆伝 brushed down its right side, every lesson with its
seal or 略 (left out), the day, and the dojo's seal. It names you only if your account
has a full name set (the one the lock shows); otherwise it says "The bearer". A click,
Enter, Esc or Space rolls it up; `desk-ctl do lessons certificate` holds it up again
(rr/shelf-perf is to keep it rolled on the bookcase, see the hooks in
`include/lessons.h`).

## Bringing it back

- **Shell Settings → DESK → The dojo's lessons → Replay**
- `desk-ctl do lessons` (or `do lessons replay`)

`desk-ctl do lessons status` prints where it is as JSON; `pause`, `resume`, `skip`,
`next`, `skip-all`, `keys`, `finish`, `certificate` and `dismiss` drive it as the
buttons do (`finish` goes straight to the certificate, marking every lesson not yet
done as skipped, 略, so the certificate never claims more than was done).

## Where it is kept

`$XDG_STATE_HOME/desk/lessons` (`~/.local/state/desk/lessons`):

```
state = open | paused | done
lesson = 1..10
marks = SK........     (S sealed, K skipped, O left out for this desk, . not yet)
menkyo = 2026-11-27    (once the certificate has been given)
```

No file means a first login, unless the desk's state directory already held
something of the desk's own when it started: a desk that was in use before the
lessons existed is not taught over (the Replay row is there for it). What the login
wrapper and the installer write there before desk runs (`session.log` and
`session.log.old`, `install.log`, `look-given`, any `*.log`) does not count, so a
brand-new user logging in through the display manager is taught.

## Quiet and cheap

- The only sound is one soft paper press when a lesson is sealed, and only when the
  desk's sounds are on.
- Nothing runs while nothing changes: a picture is made when the state or the hand
  over it changes, and frames are asked for only while the paper or a seal moves
  (unroll 0.70 s, stamp 0.17 s, wind 0.46 s, roll up 0.30 s; certificate 0.62 s).
  Under 2D Fallback nothing moves at all.
- Each part of the scroll (the still parts, each section, the seal at rest and
  coming down, the hovered button, the roller) and of the certificate (shadow, body,
  rods, seal) is a scene buffer of its own, drawn when what it shows changes. While
  the paper moves, a frame only moves and crops those buffers and redraws the small
  roller; the slip on the rolled scroll is a kept picture too.
- What the first frames would otherwise draw cold is made ready ahead, in slices of
  about 2.5 ms of work 40 ms apart: before the first unroll (the faces and glyphs of
  the first section's words, taken down and set a few at a time, the seal, the
  paper, the still parts, the slip, the first section); while each lesson waits to
  be done (its sealed section and its seal); and after the last lesson, during the
  pause, the certificate (its words, paper, the brushed title one character at a
  time, its body in three bands, its parts). Laid-out text is kept (128 layouts), so
  a section drawn again for a new mark or the keys sets no words.
- The log says what each movement cost: `lessons: a movement of N frames, the
  dearest X ms of work`, and any paint over 4 ms of wall time (at most one line a
  second, timed by the wall clock, not the desk's own).
- Colours come from one accessor, `lessons_ink`, holding the Ronin Night palette.

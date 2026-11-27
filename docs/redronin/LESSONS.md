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
| 弐 | Call the launcher | the launcher action (a lone Super tap, or its bind) |
| 参 | Share the table | two windows sharing the screen, then a `layout` or `split` |
| 四 | Move your eyes | a `focus` / `cyclenext` with two windows open (the note says focus also follows the pointer) |
| 五 | Walk the rooms | another workspace, back home, and a window sent with `movetoworkspace(silent)` |
| 六 | Cross to the next screen | `screen` / `movetoscreen` with two or more screens; with one, it says so and offers Continue |
| 七 | Open the shoji | the storm's window opened, then shut (GPU desks; on others it says why and offers Continue) |
| 八 | Know the room | the Control Panel, the bookcase, and (when the tanzaku strips are on the desk) a note |
| 九 | Lock the door | read, not done: Understood seals it (doing the lock action also counts) |
| 拾 | The scroll of every key | Super+/ unrolling rr/tools' key scroll (or a bind named `keys`); Finish closes it |

The keys shown on each lesson are the binds in force (`shell.conf`'s, then
`bind_defaults`), the same table `desk-ctl binds` prints, carved as small key caps.
Someone who rebound a key reads their own key.

## Using it

| | Pointer | Keys |
|---|---|---|
| Skip this lesson | **Skip** | Tab |
| Fold it away for later | **Later** | Esc |
| Skip them all | **Skip all** | Shift+Esc |
| A lesson that is only read | **Continue** / **Understood** / **Finish** | Enter |
| Give the scroll the keys while a window has them | a click on the paper | Super+F1 |
| Open the rolled scroll again | a click on it (front right corner) | Super+F1 |

Later rolls the scroll up and lays it at the desk's front right corner, a slip
reading 稽古 (practice) pasted on it. While it is unrolled, windows keep clear of the
strip it lies on, so it never covers the window a lesson asks you to use; rolled up,
they keep clear of the narrow corner.

After the tenth lesson the scroll rolls up and a *menkyo kaiden* certificate is held
up: washi on indigo silk, 免許皆伝 brushed down its right side, every lesson with its
seal or 略 (left out), the day, and the dojo's seal. It names you only if your account
has a full name set (the one the lock shows); otherwise it says "The bearer". A click,
Enter, Esc or Space rolls it up.

## Bringing it back

- **Shell Settings → DESK → The dojo's lessons → Replay**
- `desk-ctl do lessons` (or `do lessons replay`)

`desk-ctl do lessons status` prints where it is as JSON; `pause`, `resume`, `skip`,
`next`, `skip-all`, `keys`, `finish`, `certificate` and `dismiss` drive it as the
buttons do (`finish` seals every lesson at once, for trying the certificate).

## Where it is kept

`$XDG_STATE_HOME/desk/lessons` (`~/.local/state/desk/lessons`):

```
state = open | paused | done
lesson = 1..10
marks = SK........     (S sealed, K skipped, O left out for this desk, . not yet)
menkyo = 2026-11-27    (once the certificate has been given)
```

No file means a first login, unless the desk's state directory already held
something when it started: a desk that was in use before the lessons existed is not
taught over (the Replay row is there for it).

## Quiet and cheap

- The only sound is one soft paper press when a lesson is sealed, and only when the
  desk's sounds are on.
- Nothing runs while nothing changes: a picture is made when the state or the hand
  over it changes, and frames are asked for only while the paper or a seal moves
  (unroll 0.70 s, stamp 0.17 s, wind 0.46 s, roll up 0.30 s; certificate 0.62 s).
  Each section is drawn once and kept; while the paper moves a frame is a copy of
  the kept pictures. Under 2D Fallback nothing moves at all.
- Colours come from one accessor, `lessons_ink`, holding the Ronin Night palette.

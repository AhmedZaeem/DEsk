/* ================================================================
 * The dojo's lessons (src/lessons.c): Red Ronin's first-run guide.
 *
 * On the first login, once the room is up, a sensei's handscroll (makimono)
 * unrolls along the front of the desk. Each of its ten lessons asks for one
 * real thing -- a terminal opened, a workspace visited, the shoji's cord
 * pulled -- and waits for the desk to see it happen; then a vermilion seal
 * is stamped on it and the scroll rolls on. The keys it shows are the binds
 * in force (shell.conf's, then Red Ronin's defaults), so a user who rebound
 * a key reads their own key.
 *
 * Skip, skip all and "later" are always there, by pointer and by keyboard
 * (Super+F1 gives the scroll the keys; then Esc, Tab, Shift+Esc, Enter).
 * Paused, it lies rolled up at the desk's front right corner. Finished, it
 * hands over a menkyo certificate. $XDG_STATE_HOME/desk/lessons remembers
 * where it got to; Shell Settings' LESSONS row and `desk-ctl do lessons`
 * bring it back.
 *
 * The scroll is a thing (include/thing.h) with no window: it lies in the
 * desk's tree under the paper, and while it is unrolled the windows keep
 * clear of its strip (max_area asks desk_lessons_reserve), so it never
 * covers the window a lesson asks you to use.
 * ================================================================ */
#ifndef DESK_LESSONS_H
#define DESK_LESSONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <wlr/util/box.h>

struct desk_server;
struct tile_action;
struct tile_conf;
struct wlr_scene_tree;

/* ---- what the desk tells the lessons (called from src/wm.c) ---- */

/* An action has been done, from a bind, a lone Super tap or desk-ctl (tile_do), and
 * whether it worked. a is the bind's own action when it came from a bind, so a lesson
 * can tell which bind it was. */
void desk_lessons_saw_action(struct desk_server *server, const struct tile_action *a, bool ok);
/* A window has come onto the desk; app_id may be "" */
void desk_lessons_saw_window(struct desk_server *server, const char *app_id);

/* Something seen elsewhere that a lesson waits for. HOOKS for other parts of the desk:
 * rr/tools calls LESSON_SAW_KEYS_SCROLL when its Super+/ scroll of every key unrolls, and
 * the tanzaku branch calls LESSON_SAW_NOTE when a note is taken by its 'note' action (an
 * action named "note" run through tile_do is seen without this). */
enum desk_lesson_saw {
	LESSON_SAW_KEYS_SCROLL,
	LESSON_SAW_NOTE,
};
void desk_lessons_saw(struct desk_server *server, enum desk_lesson_saw what);

/* `desk-ctl do lessons [replay|pause|resume|skip|skip-all|next|finish|certificate|
 * dismiss|keys|status]`: the answer written to out; false (and why) if it could not be done */
bool desk_lessons_ctl(struct desk_server *server, const char *args, FILE *out);
/* Shell Settings' LESSONS row, or `desk-ctl do lessons`: from the first lesson again */
void desk_lessons_replay(struct desk_server *server);
/* The desk's theme has changed (wm.c theme_applied): drawn again in its inks. */
void desk_lessons_theme_changed(struct desk_server *server);

/* The windows' area on the desk's screen (max_area), in the desk's coordinates: taken in
 * at the bottom while the scroll is unrolled there. */
void desk_lessons_reserve(const struct desk_server *server, struct wlr_box *area);

/* ---- for the bookcase (HOOK for rr/shelf-perf) ----
 * Whether the menkyo has been earned, and the day (as printed on it, "" if not); the
 * rolled certificate drawn lying in a box x, y, w by h (a cylinder of washi tied with a
 * vermilion cord, its long side along w); and the certificate shown again, as when a
 * hand takes it off the shelf. */
bool desk_lessons_certificate_earned(char *day, size_t n);
void desk_lessons_draw_rolled_certificate(void *cairo_cr, double x, double y, double w,
	double h);
void desk_lessons_show_certificate(struct desk_server *server);

/* ---- what the lessons ask of the desk (src/wm.c, "the dojo's lessons: hooks") ---- */

struct desk_lessons_facts {
	bool room_ready;      /* the lamp up and the room all there (not tracing a first time) */
	bool locked;
	bool shelf, console, post;   /* a view turned to */
	bool have_shoji;      /* the night and the storm are drawn (the GPU's) */
	bool shoji_open;
	bool tiling;
	int ws;               /* the stack the keys are on */
	int screens;          /* screens lit */
	int windows_here;     /* windows that take the keys, showing on the keys' screen */
	int layout;           /* enum tile_layout */
	bool flip;
	const void *focused;  /* the window with the keys, or NULL */
	int desk_x, desk_y;   /* the desk's screen on the layout, and its size */
	int desk_w, desk_h;
	double scale;         /* its pixels to a point */
	int top;              /* where the work area starts on it (under the tray) */
};
void desk_lessons_facts(struct desk_server *server, struct desk_lessons_facts *f);
/* the binds in force: shell.conf's and the defaults under them */
const struct tile_conf *desk_lessons_binds(const struct desk_server *server);
/* what desk_lessons_reserve says has changed: the tiling laid out again */
void desk_lessons_area_changed(struct desk_server *server);
/* the tree the certificate is held up in: over the windows and the views, under the lock */
struct wlr_scene_tree *desk_lessons_top(const struct desk_server *server);
/* something else drawn by the desk reads the keys now (the drawer, its cards,
 * a view): the scroll leaves Escape, Tab and Enter to it */
bool desk_lessons_keys_elsewhere(const struct desk_server *server);
/* the line `desk-ctl binds` gives the lessons' own key (Super+F1) while it is
 * theirs, as "SUPER+F1  lessons keys"; false when it is not */
bool desk_lessons_key_line(struct desk_server *server, char *out, size_t n);

#endif

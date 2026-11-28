/* ================================================================
 * Tanzaku on the desk (docs/TANZAKU.md): tall strips of dyed washi, each
 * hung from an iron nail, written on in ink. A thing with no window.
 *
 * A kiri box of blank strips lies on the desk, its lid half drawn. Taking
 * one out (a click on the dye wanted, the note action -- Super+Shift+N -- or desk-ctl do note)
 * brings it out of the box to the desk, pinned, and what is typed then is
 * written on it. Escape, or a click anywhere else, and it is left as it
 * is. A click on one is writing on it again, where the click was.
 *
 * Taken hold of, a strip comes up off its nail -- its shadow grows and
 * softens, its free end curls a little -- and follows the hand a moment
 * behind it, as paper does; let go of, it settles and is nailed down
 * there. Flung off an edge of the desk with no screen past it (or pushed on
 * past one), or Super+Q while writing on it, it is screwed up and thrown
 * away, as a sheet of paper is, and quietly; Super+Alt+N (note undo) brings the last
 * one back. Let go of over the box, it is put down beside it.
 *
 * With the shoji open behind the desk (the storm's window), the free ends
 * stir in the draft: a few pictures of each strip bent a little, made one
 * at a time and shown in turn eight times a second, and all of it gone
 * the moment the window is shut.
 *
 * Nothing here runs by the frame unless something is moving, and nothing
 * here makes a sound.
 * ================================================================ */

#include "thing.h"
#include "desk.h"
#include "tanzaku.h"
#include "tanzaku-paint.h"
#include "lessons.h"
#include "theme.h"   /* the dyes as the theme has them (desk_tanzaku_theme_changed) */   /* a strip taken out is the lessons' "take a note" */

#include <linux/input-event-codes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/util/log.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

extern const struct desk_thing desk_thing_tanzaku;

#define LIFT_S 0.16          /* taken hold of: up off the nail */
#define SETTLE_S 0.22        /* let go of: down onto the desk again */
#define TRAVEL_S 0.28        /* out of the box to where it is pinned */
#define LAG_S 0.055          /* how far behind the hand a strip in it is */
#define DRAG_PX 4.0          /* a press moved this far is taking hold, not writing */
#define FLUTTER_FRAMES 8
#define FLUTTER_MS 125       /* eight pictures a second: a draft, not a gale */
#define FLUTTER_BUDGET_S 0.003   /* and no more than this a turn making new ones */
#define SAVE_MS 1200
#define CRUMPLE_S 0.42       /* screwed up, as a sheet thrown away is (wm.c THROW_CRUMPLE) */
#define FLING_S 0.15         /* how fast the hand went: over this long, up to letting go */
#define FLING_V 900.0        /* thrown, going towards an edge at least this fast (pixels a second, a point 1) */
#define TRAIL_N 48           /* where the hand has been, at most every TRAIL_GAP_S */
#define TRAIL_GAP_S 0.008
#define CUE_S 0.12           /* the strip showing it would be thrown: its shadow going off the desk */
#define LIFTED_MS 170        /* a dye's end in the box lifted, and dropped back */

struct crumple {
	struct desk_crumple *c;
	struct wlr_scene_buffer *node;
	double x0, y0, cx, cy, start, dir, dist, flight, peak, vy, spin, drawn_at;
	bool used;
};

struct strip {
	struct tz_strip m;
	struct wlr_scene_buffer *node, *shade;
	struct desk_buf *pic;            /* what it shows lying still */
	struct desk_buf *shade_pic;      /* its shadow: small, shown large */
	struct desk_buf *frame[FLUTTER_FRAMES];
	cairo_surface_t *face;
	double face_scale;
	int pic_ox, pic_oy, pic_w, pic_h;
	double w, h;                     /* its size, layout pixels */
	double x, y;                     /* its top left as shown */
	double tx, ty;                   /* where it is going */
	double vx;                       /* how fast it goes across, smoothed: for its sway */
	bool pinned, lagging, travel, lifting;
	double x0, y0, travel_at;
	double lift, lift_from, lift_to, lift_at, lift_dur;
	double sway;
	double cue;                      /* 0 to 1: let go of now, it would be thrown (its shadow off the desk) */
	int cue_side;                    /* which way: -1 the left, 1 the right, 2 the front */
	int key;                         /* what its picture was made for: made again when this changes */
	unsigned phase;                  /* its place in the draft's turn */
};

static struct {
	struct desk_server *server;
	struct wlr_scene_tree *tree;
	bool loaded, on;
	struct strip *s[TZ_MAX];         /* bottom first */
	int n;
	struct wlr_scene_buffer *holder;
	struct desk_buf *holder_pic;
	double hx, hy, hk;               /* the box's top left, and the scale it was made at */
	unsigned h_gen;                  /* tz_palette_gen the box was made in */
	int hox, hoy;
	/* writing */
	struct strip *edit;
	int caret, anchor;
	/* the hand */
	struct strip *pressed;
	struct strip *paste_to;   /* the strip Ctrl+V was pressed on, till the paste comes */
	bool carrying;
	double press_x, press_y, grab_dx, grab_dy;
	/* carrying one: where the hand has been lately (to tell a throw), and how far it has pushed
	 * on past an edge of the screens where it is stopped (desk_hand_lost) */
	struct { double t, x, y; } trail[TRAIL_N];
	int trail_n, trail_at;
	double lost_x, lost_y, push_x, push_y;
	/* a dye's end lifted in the box, for a moment: nowhere for a strip to go */
	struct desk_buf *holder_lifted;
	struct wl_event_source *lifted_timer;
	unsigned lifts;
	double last_tick;
	/* the last one thrown away, for note undo (Super+Alt+N) */
	struct tz_strip gone;
	bool have_gone;
	struct crumple throws[4];
	/* the draft */
	int draft_force;                 /* -1 as the window is, 0 never, 1 always (desk-ctl, for tests) */
	bool fluttering;
	unsigned flutter_turn;
	struct wl_event_source *flutter_timer, *save_timer, *repeat_timer, *idle_timer;
	int prepared;                    /* dyes whose paper is made ahead for the next strip */
	/* a key held down, typed again */
	uint32_t rep_keycode, rep_mods;
	xkb_keysym_t rep_sym;
	int last_colour;
	unsigned next_id;
} T = { .draft_force = -1, .last_colour = TZ_CREAM };

/* ---- where things are -------------------------------------------------- */

static double kpt(void)
{
	int w = T.server ? desk_width(T.server) : 0;
	return w >= 8 ? desk_px_per_pt(w) : 1.0;
}

static bool still(void)
{
	return desk_gfx_level() == DESK_GFX_2D;   /* nothing moves at 2D: it is there at once */
}

static struct wlr_output *output_named(const char *name)
{
	struct wlr_output_layout *lay = desk_layout(T.server);
	struct wlr_output_layout_output *lo;
	if (!name || !*name) {
		return NULL;
	}
	wl_list_for_each(lo, &lay->outputs, link) {
		if (lo->output->enabled && !strcmp(lo->output->name, name)) {
			return lo->output;
		}
	}
	return NULL;
}

/* The screen a strip is pinned on, or the desk's own if that is not here now. */
static struct wlr_box strip_screen(const struct strip *st)
{
	struct wlr_output *o = output_named(st->m.screen);
	if (!o) {
		o = first_output(T.server);
	}
	struct wlr_box b = { 0 };
	if (o) {
		wlr_output_layout_get_box(desk_layout(T.server), o, &b);
	}
	if (wlr_box_empty(&b)) {
		b = (struct wlr_box){ 0, 0, desk_width(T.server), desk_height(T.server) };
	}
	return b;
}

static double scale_at(double x, double y)
{
	struct wlr_output *o = wlr_output_layout_output_at(desk_layout(T.server), x, y);
	return o && o->scale > 0.5 ? o->scale : 1.0;
}

/* All of it on its screen. */
static void clamp_to(struct wlr_box b, double w, double h, double *x, double *y)
{
	double mx = b.x + b.width - w, my = b.y + b.height - h;
	*x = *x > mx ? mx : *x;
	*y = *y > my ? my : *y;
	*x = *x < b.x ? b.x : *x;
	*y = *y < b.y ? b.y : *y;
}

/* Where it lies, from where it is pinned. */
static void place_from_model(struct strip *st)
{
	struct wlr_box b = strip_screen(st);
	double x = b.x + st->m.x, y = b.y + st->m.y;
	clamp_to(b, st->w, st->h, &x, &y);
	st->x = st->tx = x;
	st->y = st->ty = y;
}

/* And pinned where it lies now: on the screen its middle is over. */
static void model_from_place(struct strip *st)
{
	struct wlr_box b = desk_screen_box_at(T.server, st->x + st->w * 0.5, st->y + st->h * 0.5);
	struct wlr_output *o = wlr_output_layout_output_at(desk_layout(T.server), b.x + b.width * 0.5,
		b.y + b.height * 0.5);
	clamp_to(b, st->w, st->h, &st->x, &st->y);
	st->tx = st->x;
	st->ty = st->y;
	snprintf(st->m.screen, sizeof st->m.screen, "%s", o ? o->name : "");
	st->m.x = round(st->x - b.x);
	st->m.y = round(st->y - b.y);
}

/* ---- pictures ------------------------------------------------------- */

static struct desk_buf *buf_of(cairo_surface_t *s)
{
	struct desk_buf *b = buf_create(cairo_image_surface_get_width(s), cairo_image_surface_get_height(s));
	cairo_set_operator(b->cr, CAIRO_OPERATOR_SOURCE);
	cairo_set_source_surface(b->cr, s, 0, 0);
	cairo_paint(b->cr);
	cairo_surface_flush(b->surface);
	return b;
}

static void buf_gone(struct desk_buf **b)
{
	if (*b) {
		wlr_buffer_drop(&(*b)->base);
		*b = NULL;
	}
}

/* Show b (which stays ours) on node, its picture's top left at x, y, w by h on the layout. */
static void node_show(struct wlr_scene_buffer **node, struct desk_buf *b, double x, double y, int w, int h)
{
	if (!*node) {
		*node = wlr_scene_buffer_create(T.tree, &b->base);
		if (!*node) {
			return;
		}
		/* only pictures: the hand goes through them to what decides */
		(*node)->point_accepts_input = shadow_accepts;
	} else {
		wlr_scene_buffer_set_buffer(*node, &b->base);
	}
	wlr_scene_buffer_set_dest_size(*node, w, h);
	wlr_scene_node_set_position(&(*node)->node, (int)lround(x), (int)lround(y));
}

static void frames_gone(struct strip *st)
{
	for (int f = 0; f < FLUTTER_FRAMES; f++) {
		buf_gone(&st->frame[f]);
	}
}

static struct tz_look look_of(const struct strip *st)
{
	struct tz_look l = { .lift = st->lift, .curl = 0.55 * st->lift, .sway = st->sway,
		.pinned = st->pinned, .caret = -1 };
	if (st == T.edit) {
		l.caret = T.caret;
		l.sel_a = T.anchor;
		l.sel_b = T.caret;
	}
	return l;
}

/* Its face made again: what is written, or the caret, has changed. */
static void face_stale(struct strip *st)
{
	if (st->face) {
		cairo_surface_destroy(st->face);
		st->face = NULL;
	}
	frames_gone(st);
	st->key = -1;
}

static int key_of(const struct strip *st)
{
	int l = (int)lround(st->lift * 5.0), s = (int)lround(st->sway * 10.0) + 10;
	return (st->pinned ? 1 : 0) | l << 1 | s << 4;
}

/* Its shadow, the picture's top left at x, y: and held where letting go would throw it, going off
 * the desk past that edge, and fainter (nothing there for it to fall on). */
static void shade_place(struct strip *st, int x, int y)
{
	if (!st->shade) {
		return;
	}
	double d = 26.0 * kpt() * st->cue;
	int dx = (int)lround(st->cue_side == -1 ? -d : st->cue_side == 1 ? d : 0.0);
	int dy = (int)lround(st->cue_side == 2 ? d : 0.0);
	wlr_scene_node_set_position(&st->shade->node, x + dx, y + dy);
	wlr_scene_buffer_set_opacity(st->shade, (float)(1.0 - 0.92 * st->cue));
}

/* Its picture as it lies at the moment, made again only if that is not what it was made for. */
static void strip_show(struct strip *st, bool force)
{
	if (!T.tree) {
		return;
	}
	double k = kpt();
	double sc = scale_at(st->x + st->w * 0.5, st->y + st->h * 0.5);
	if (st->face && fabs(sc - st->face_scale) > 0.01) {
		face_stale(st);
	}
	if (!st->face) {
		struct tz_look l = look_of(st);
		tz_size(&st->m, k, &st->w, &st->h);
		st->face = tz_face(&st->m, k, sc, &l);
		st->face_scale = sc;
		force = true;
	}
	int key = key_of(st);
	if (force || key != st->key || !st->pic) {
		struct tz_look l = look_of(st);
		int ox, oy, pw, ph;
		cairo_surface_t *s = tz_picture(&st->m, st->face, k, sc, &l, &ox, &oy, &pw, &ph);
		struct desk_buf *b = buf_of(s);
		cairo_surface_destroy(s);
		s = tz_shadow(&st->m, st->w, st->h, k, &l, &ox, &oy, &pw, &ph);
		struct desk_buf *sb = buf_of(s);
		cairo_surface_destroy(s);
		st->pic_ox = ox;
		st->pic_oy = oy;
		st->pic_w = pw;
		st->pic_h = ph;
		/* (the shadow first, under it) */
		node_show(&st->shade, sb, st->x - ox, st->y - oy, pw, ph);
		node_show(&st->node, b, st->x - ox, st->y - oy, pw, ph);
		shade_place(st, (int)lround(st->x - ox), (int)lround(st->y - oy));
		buf_gone(&st->shade_pic);
		st->shade_pic = sb;
		buf_gone(&st->pic);
		st->pic = b;
		st->key = key;
	} else if (st->node) {
		int x = (int)lround(st->x - st->pic_ox), y = (int)lround(st->y - st->pic_oy);
		wlr_scene_node_set_position(&st->node->node, x, y);
		shade_place(st, x, y);
	}
}

/* Where the box is: on the right of the desk, a little below the middle, out of the way of the
 * paper and within reach of the hand. */
static void holder_place(double *hx, double *hy)
{
	struct wlr_output *o = first_output(T.server);
	struct wlr_box b = { 0 };
	if (o) {
		wlr_output_layout_get_box(desk_layout(T.server), o, &b);
	}
	if (wlr_box_empty(&b)) {
		b = (struct wlr_box){ 0, 0, desk_width(T.server), desk_height(T.server) };
	}
	*hx = b.x + b.width - (TZ_HOLDER_W_PT + 92.0) * kpt();
	*hy = b.y + b.height * 0.56;
}

static void holder_show(void)
{
	if (!T.tree) {
		return;
	}
	struct wlr_output *o = first_output(T.server);
	struct wlr_box b = { 0 };
	if (o) {
		wlr_output_layout_get_box(desk_layout(T.server), o, &b);
	}
	if (wlr_box_empty(&b)) {
		b = (struct wlr_box){ 0, 0, desk_width(T.server), desk_height(T.server) };
	}
	double k = kpt(), hx, hy;
	holder_place(&hx, &hy);
	double sc = o && o->scale > 0.5 ? o->scale : 1.0;
	if (T.holder_pic && fabs(k - T.hk) < 1e-6 && hx == T.hx && hy == T.hy
		&& T.h_gen == tz_palette_gen()) {
		return;
	}
	T.h_gen = tz_palette_gen();   /* (the strips in the box are in the dyes too) */
	int ox, oy, pw, ph;
	cairo_surface_t *s = tz_holder_picture(k, sc, -1, &ox, &oy, &pw, &ph);
	struct desk_buf *nb = buf_of(s);
	cairo_surface_destroy(s);
	T.hx = hx;
	T.hy = hy;
	T.hk = k;
	T.hox = ox;
	T.hoy = oy;
	node_show(&T.holder, nb, hx - ox, hy - oy, pw, ph);
	buf_gone(&T.holder_pic);
	T.holder_pic = nb;
	wlr_scene_node_lower_to_bottom(&T.holder->node);
}

static int lifted_due(void *data)
{
	(void)data;
	if (T.holder && T.holder_pic) {
		wlr_scene_buffer_set_buffer(T.holder, &T.holder_pic->base);
	}
	buf_gone(&T.holder_lifted);
	return 0;
}

/* A strip of this dye asked for, and nowhere in sight for it to go (the windows over the places for
 * it, or the desk has all it can take): its end lifts a little in the box, and drops back. Quietly. */
static void holder_lift(int dye)
{
	if (!T.holder || !T.holder_pic) {
		return;
	}
	struct wlr_output *o = first_output(T.server);
	double sc = o && o->scale > 0.5 ? o->scale : 1.0;
	int ox, oy, pw, ph;
	cairo_surface_t *s = tz_holder_picture(T.hk, sc, dye, &ox, &oy, &pw, &ph);
	buf_gone(&T.holder_lifted);
	T.holder_lifted = buf_of(s);
	T.lifts++;
	cairo_surface_destroy(s);
	wlr_scene_buffer_set_buffer(T.holder, &T.holder_lifted->base);
	if (!T.lifted_timer) {
		T.lifted_timer = wl_event_loop_add_timer(wl_display_get_event_loop(desk_display(T.server)),
			lifted_due, NULL);
	}
	if (T.lifted_timer) {
		wl_event_source_timer_update(T.lifted_timer, LIFTED_MS);
	} else {
		lifted_due(NULL);
	}
}

/* ---- the file -------------------------------------------------------- */

static void save_now(bool wait)
{
	struct tz_strip *all = calloc(TZ_MAX, sizeof *all);
	if (!all) {
		return;
	}
	for (int i = 0; i < T.n; i++) {
		all[i] = T.s[i]->m;
	}
	if (wait) {
		tz_save(all, T.n);
	} else {
		tz_save_later(all, T.n);
	}
	free(all);
}

static int save_due(void *data)
{
	(void)data;
	save_now(false);
	return 0;
}

static void save_soon(void)
{
	if (!T.save_timer) {
		T.save_timer = wl_event_loop_add_timer(wl_display_get_event_loop(desk_display(T.server)), save_due,
			NULL);
	}
	if (T.save_timer) {
		wl_event_source_timer_update(T.save_timer, SAVE_MS);
	} else {
		save_now(false);
	}
}

static struct strip *strip_new(const struct tz_strip *m)
{
	if (T.n >= TZ_MAX) {
		return NULL;
	}
	struct strip *st = calloc(1, sizeof *st);
	if (!st) {
		return NULL;
	}
	st->m = *m;
	st->pinned = true;
	st->key = -1;
	st->phase = (m->id * 2654435761u) >> 28;
	tz_size(&st->m, kpt(), &st->w, &st->h);
	T.s[T.n++] = st;
	return st;
}

static void strip_free(struct strip *st)
{
	if (st->node) {
		wlr_scene_node_destroy(&st->node->node);
	}
	if (st->shade) {
		wlr_scene_node_destroy(&st->shade->node);
	}
	buf_gone(&st->pic);
	buf_gone(&st->shade_pic);
	frames_gone(st);
	if (st->face) {
		cairo_surface_destroy(st->face);
		st->face = NULL;
	}
	/* nothing goes on holding it */
	if (T.pressed == st) {
		T.pressed = NULL;
		T.carrying = false;
	}
	if (T.edit == st) {
		T.edit = NULL;
	}
	if (T.paste_to == st) {
		T.paste_to = NULL;
	}
	free(st);
}

static int index_of(const struct strip *st)
{
	for (int i = 0; i < T.n; i++) {
		if (T.s[i] == st) {
			return i;
		}
	}
	return -1;
}

/* On top of the rest, as the one last touched is. */
static void raise_strip(struct strip *st)
{
	int i = index_of(st);
	if (i < 0) {
		return;
	}
	memmove(&T.s[i], &T.s[i + 1], sizeof T.s[0] * (size_t)(T.n - i - 1));
	T.s[T.n - 1] = st;
	if (st->shade) {
		wlr_scene_node_raise_to_top(&st->shade->node);
	}
	if (st->node) {
		wlr_scene_node_raise_to_top(&st->node->node);
	}
}

static void load(void)
{
	if (T.loaded) {
		return;
	}
	T.loaded = true;
	struct tz_strip *all = calloc(TZ_MAX, sizeof *all);
	if (!all) {
		return;
	}
	int n = tz_load(all, TZ_MAX);
	for (int i = 0; i < n; i++) {
		struct strip *st = strip_new(&all[i]);
		if (st) {
			place_from_model(st);
			if (all[i].id >= T.next_id) {
				T.next_id = all[i].id + 1;
			}
		}
	}
	free(all);
	wlr_log(WLR_INFO, "tanzaku: %d on the desk, written in %s", T.n, tz_fonts());
}

/* What is drawn when nothing else is going on, a piece at a time, so that nothing holds the desk
 * up: the box, each strip as the desk comes up, and the paper of the next strip to be taken out
 * of the box, in each dye. */
static void next_strip(struct tz_strip *m, int colour);

static double desk_scale(void)
{
	struct wlr_output *o = first_output(T.server);
	return o && o->scale > 0.5 ? o->scale : 1.0;
}

static int idle_due(void *data)
{
	(void)data;
	if (!T.tree) {
		return 0;
	}
	bool more = true;
	if (!T.holder) {
		holder_show();
	} else {
		struct strip *st = NULL;
		for (int i = 0; i < T.n && !st; i++) {
			st = T.s[i]->node ? NULL : T.s[i];
		}
		if (st) {
			strip_show(st, true);
			server_schedule_frames(T.server);
		} else if (T.prepared < TZ_COLOURS) {
			struct tz_strip m;
			next_strip(&m, T.prepared++);
			tz_prepare(&m, kpt(), desk_scale());
		} else {
			more = false;
		}
	}
	if (more) {
		wl_event_source_timer_update(T.idle_timer, 20);
	}
	return 0;
}

static void idle_soon(void)
{
	if (!T.idle_timer) {
		T.idle_timer = wl_event_loop_add_timer(wl_display_get_event_loop(desk_display(T.server)), idle_due,
			NULL);
	}
	if (T.idle_timer) {
		wl_event_source_timer_update(T.idle_timer, 20);
	}
}

static bool g_put_by;   /* rr/workstation: put by while the workstation is up */

/* Is it there, and are there pictures to show? (Red Ronin's look only.) */
static bool ready(struct desk_server *server)
{
	T.server = server;
	bool on = desk_ronin_style() && desk_width(server) >= 8;
	if (!T.tree) {
		struct wlr_scene_tree *desk = on ? desk_on_desk(server) : NULL;
		if (!desk) {
			return false;
		}
		T.tree = wlr_scene_tree_create(desk);
		if (!T.tree) {
			return false;
		}
		load();
		idle_soon();
	}
	if (on != T.on) {
		T.on = on;
		wlr_scene_node_set_enabled(&T.tree->node, on && !g_put_by);
	}
	return on;
}

static void edit_end(void);

/* rr/workstation: put by while the workstation's tray shows them (thing.h); one being
 * written on is finished first */
void desk_tanzaku_put_by(bool by)
{
	if (by == g_put_by) {
		return;
	}
	if (by && T.edit) {
		edit_end();
	}
	g_put_by = by;
	if (T.tree) {
		wlr_scene_node_set_enabled(&T.tree->node, T.on && !by);
	}
}

/* ---- writing on one -------------------------------------------------- */

static void repeat_stop(void)
{
	T.rep_sym = 0;
	if (T.repeat_timer) {
		wl_event_source_timer_update(T.repeat_timer, 0);
	}
}

/* Writing on it left as it is; a strip left blank goes back into the box, unless it is in the
 * hand (keep_blank). */
static void edit_finish(bool keep_blank)
{
	struct strip *st = T.edit;
	if (!st) {
		return;
	}
	T.edit = NULL;
	repeat_stop();
	if (!st->m.text[0] && !keep_blank) {
		/* nothing written on it: back in the box, as if never taken */
		int i = index_of(st);
		if (i >= 0) {
			memmove(&T.s[i], &T.s[i + 1], sizeof T.s[0] * (size_t)(T.n - i - 1));
			T.n--;
		}
		strip_free(st);   /* (and let go of, if it is in the hand: T.pressed) */
	} else {
		face_stale(st);
		strip_show(st, true);
	}
	save_soon();
	/* the keys back to the window that had them, if nobody has them */
	if (!desk_seat(T.server)->keyboard_state.focused_surface) {
		focus_next(T.server);
	}
	server_schedule_frames(T.server);
}

static void edit_end(void)
{
	edit_finish(false);
}

static void edit_begin(struct strip *st, int caret)
{
	if (T.edit && T.edit != st) {
		edit_end();
	}
	int len = (int)strlen(st->m.text);
	T.edit = st;
	T.caret = T.anchor = caret < 0 || caret > len ? len : caret;
	raise_strip(st);
	desk_take_keys(T.server);
	face_stale(st);
	strip_show(st, true);
	server_schedule_frames(T.server);
}

/* What is written has changed: its size, perhaps which way it runs, and its picture. */
static void written(struct strip *st)
{
	double oh = st->h;
	tz_size(&st->m, kpt(), &st->w, &st->h);
	if (st->h != oh && !st->lagging && !st->travel) {
		/* (longer or shorter from its nail: still all on its screen) */
		model_from_place(st);
	}
	face_stale(st);
	strip_show(st, true);
	save_soon();
	server_schedule_frames(T.server);
}

static bool has_sel(void)
{
	return T.edit && T.anchor != T.caret;
}

static void sel_cut(void)
{
	T.caret = T.anchor = tz_cut(T.edit->m.text, T.anchor, T.caret);
}

static bool fits_here(const struct tz_strip *s, void *data)
{
	(void)data;
	return tz_fits(s, kpt());
}

/* What is typed or pasted, written where the caret is, over what is chosen. Not if it would run off
 * the longest strip there is. */
static void type_text(const char *in)
{
	struct strip *st = T.edit;
	if (!st || !in || !*in) {
		return;
	}
	char clean[TZ_TEXT];
	size_t o = 0;
	for (size_t i = 0; in[i] && o + 1 < sizeof clean; i++) {
		char c = in[i] == '\t' ? ' ' : in[i] == '\r' ? '\n' : in[i];
		if ((unsigned char)c < 0x20 && c != '\n') {
			continue;
		}
		clean[o++] = c;
	}
	clean[o] = '\0';
	struct tz_strip was = st->m;
	int wc = T.caret, wa = T.anchor;
	if (has_sel()) {
		sel_cut();
	}
	struct tz_strip cut = st->m;   /* (the selection gone) */
	int at = T.caret;
	T.caret = T.anchor = tz_insert(st->m.text, sizeof st->m.text, at, clean);
	if (!tz_fits(&st->m, kpt())) {
		/* too much for it: as many whole characters of it as it has room for */
		st->m = cut;
		size_t lo = tz_fit_prefix(&cut, at, clean, fits_here, NULL);
		if (lo == 0) {
			st->m = was;
			T.caret = wc;
			T.anchor = wa;
			return;
		}
		clean[lo] = '\0';
		T.caret = T.anchor = tz_insert(st->m.text, sizeof st->m.text, at, clean);
		wlr_log(WLR_INFO, "tanzaku: the strip is full; %zu of %zu bytes of it written", lo, o);
	}
	written(st);
}

/* What was pasted goes on the strip it was asked for on, if that is still being written on (not
 * on one begun meanwhile); as much of it as the strip has room for. */
static void pasted(struct desk_server *server, const char *text)
{
	(void)server;
	struct strip *to = T.paste_to;
	T.paste_to = NULL;
	if (to && T.edit == to) {
		type_text(text);
	}
}

/* The caret by an arrow: along the writing, or to the line beside. Down the strip, the
 * arrows up and down go along a column, and left goes to the next column (they run
 * leftwards). */
static void arrow(xkb_keysym_t sym, bool shift, bool ctrl)
{
	struct strip *st = T.edit;
	const char *t = st->m.text;
	bool down = tz_vertical(&st->m);
	int c = T.caret;
	if (has_sel() && !shift && (sym == XKB_KEY_Left || sym == XKB_KEY_Right || sym == XKB_KEY_Up
			|| sym == XKB_KEY_Down)) {
		/* a choice let go of at its own end */
		bool back = down ? (sym == XKB_KEY_Up || sym == XKB_KEY_Right) : (sym == XKB_KEY_Left || sym == XKB_KEY_Up);
		c = back ? (T.anchor < T.caret ? T.anchor : T.caret) : (T.anchor > T.caret ? T.anchor : T.caret);
		T.caret = T.anchor = c;
		return;
	}
	double k = kpt();
	int along = 0, across = 0;
	switch (sym) {
	case XKB_KEY_Left:
		down ? (across = 1) : (along = -1);
		break;
	case XKB_KEY_Right:
		down ? (across = -1) : (along = 1);
		break;
	case XKB_KEY_Up:
		down ? (along = -1) : (across = -1);
		break;
	case XKB_KEY_Down:
		down ? (along = 1) : (across = 1);
		break;
	case XKB_KEY_Home:
		c = ctrl ? 0 : tz_caret_line(&st->m, k, c, -2);
		break;
	case XKB_KEY_End:
		c = ctrl ? (int)strlen(t) : tz_caret_line(&st->m, k, c, 2);
		break;
	default:
		break;
	}
	if (along < 0) {
		c = tz_utf8_prev(t, c);
	} else if (along > 0) {
		c = tz_utf8_next(t, c);
	} else if (across) {
		c = tz_caret_line(&st->m, k, c, across);
	}
	T.caret = c;
	if (!shift) {
		T.anchor = c;
	}
}

static void strip_throw(struct strip *st, int side);
enum took { TOOK, TOOK_NONE_FULL, TOOK_NONE_COVERED, TOOK_NONE };
static enum took strip_take_new(int colour, int writing);
static bool bring_back(void);

static bool repeats(xkb_keysym_t sym)
{
	return sym != XKB_KEY_Escape && sym != XKB_KEY_Tab;
}

/* A key while writing: true if it was ours. */
static bool edit_key(uint32_t keycode, xkb_keysym_t sym, uint32_t mods, bool again)
{
	struct strip *st = T.edit;
	bool ctrl = mods & WLR_MODIFIER_CTRL, shift = mods & WLR_MODIFIER_SHIFT, alt = mods & WLR_MODIFIER_ALT;
	xkb_keysym_t low = xkb_keysym_to_lower(sym);
	if (mods & WLR_MODIFIER_LOGO) {
		if (low == XKB_KEY_q && !shift && !ctrl) {
			strip_throw(st, 0);
			return true;
		}
		/* the rest of Super's keys are the desk's (and the strips' own binds, tz_key): the
		 * writing left as it is, and the key let through */
		edit_end();
		return false;
	}
	bool changed = false;
	if (sym == XKB_KEY_Escape) {
		edit_end();
		return true;
	}
	if (ctrl && !alt) {
		switch (low) {
		case XKB_KEY_a:
			T.anchor = 0;
			T.caret = (int)strlen(st->m.text);
			face_stale(st);
			strip_show(st, true);
			return true;
		case XKB_KEY_c:
		case XKB_KEY_x:
			if (has_sel()) {
				int a = T.anchor < T.caret ? T.anchor : T.caret, b = T.anchor < T.caret ? T.caret : T.anchor;
				char out[TZ_TEXT];
				snprintf(out, sizeof out, "%.*s", b - a, st->m.text + a);
				desk_copy_text(T.server, out);
				if (low == XKB_KEY_x) {
					sel_cut();
					written(st);
				}
			}
			return true;
		case XKB_KEY_v:
			T.paste_to = st;
			desk_paste_text(T.server, pasted);
			return true;
		case XKB_KEY_t:
			/* the writing turned: down the strip, or across it */
			st->m.writing = tz_vertical(&st->m) ? TZ_ACROSS : TZ_DOWN;
			written(st);
			return true;
		default:
			break;
		}
	}
	char utf8[16] = "";
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(desk_seat(T.server));
	if (kb && kb->xkb_state) {
		xkb_state_key_get_utf8(kb->xkb_state, keycode + 8, utf8, sizeof utf8);
	}
	switch (sym) {
	case XKB_KEY_Return:
	case XKB_KEY_KP_Enter:
		type_text("\n");
		break;
	case XKB_KEY_BackSpace:
		if (has_sel()) {
			sel_cut();
		} else if (ctrl) {
			/* the word before */
			int c = T.caret;
			while (c > 0 && st->m.text[c - 1] == ' ') {
				c--;
			}
			while (c > 0 && st->m.text[c - 1] != ' ' && st->m.text[c - 1] != '\n') {
				c = tz_utf8_prev(st->m.text, c);
			}
			T.caret = T.anchor = tz_cut(st->m.text, c, T.caret);
		} else {
			T.caret = T.anchor = tz_cut(st->m.text, tz_utf8_prev(st->m.text, T.caret), T.caret);
		}
		changed = true;
		break;
	case XKB_KEY_Delete:
	case XKB_KEY_KP_Delete:
		if (has_sel()) {
			sel_cut();
		} else {
			T.caret = T.anchor = tz_cut(st->m.text, T.caret, tz_utf8_next(st->m.text, T.caret));
		}
		changed = true;
		break;
	case XKB_KEY_Left:
	case XKB_KEY_Right:
	case XKB_KEY_Up:
	case XKB_KEY_Down:
	case XKB_KEY_Home:
	case XKB_KEY_End:
		arrow(sym, shift, ctrl);
		face_stale(st);
		strip_show(st, true);
		server_schedule_frames(T.server);
		break;
	default:
		if (!ctrl && !alt && (unsigned char)utf8[0] >= 0x20 && utf8[0] != 0x7f) {
			type_text(utf8);
		}
		break;
	}
	if (changed) {
		written(st);
	}
	(void)again;
	return true;
}

static int repeat_due(void *data)
{
	(void)data;
	if (!T.edit || !T.rep_sym) {
		return 0;
	}
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(desk_seat(T.server));
	int rate = kb && kb->repeat_info.rate > 0 ? kb->repeat_info.rate : 25;
	edit_key(T.rep_keycode, T.rep_sym, T.rep_mods, true);
	if (T.edit && T.rep_sym) {
		wl_event_source_timer_update(T.repeat_timer, 1000 / rate);
	}
	return 0;
}

static void repeat_start(uint32_t keycode, xkb_keysym_t sym, uint32_t mods)
{
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(desk_seat(T.server));
	if (kb && kb->repeat_info.rate <= 0) {
		return;
	}
	if (!T.repeat_timer) {
		T.repeat_timer = wl_event_loop_add_timer(wl_display_get_event_loop(desk_display(T.server)),
			repeat_due, NULL);
	}
	if (!T.repeat_timer) {
		return;
	}
	T.rep_keycode = keycode;
	T.rep_sym = sym;
	T.rep_mods = mods;
	wl_event_source_timer_update(T.repeat_timer, kb && kb->repeat_info.delay > 0 ? kb->repeat_info.delay : 600);
}

static bool tz_key(struct desk_server *server, uint32_t keycode, xkb_keysym_t sym, uint32_t mods, bool released)
{
	if (T.edit && (!ready(server) || desk_seat(server)->keyboard_state.focused_surface)) {
		/* the strips put away (another ui_style), or the keys gone to someone else -- a
		 * launcher, a bar, a lock -- without the desk being told (keys_gone is told only when a
		 * window has them): the writing left as it is, and the key theirs */
		edit_end();
		return false;
	}
	if (!T.edit) {
		/* (a new strip and the last one back are binds now, the "note" action: tile.c's
		 * Super+Shift+N and Super+Alt+N, or shell.conf's own -- desk_tanzaku_note) */
		return false;
	}
	if (!released && (mods & WLR_MODIFIER_LOGO)) {
		/* Super+Q while writing throws the strip away; any other Super key goes on to
		 * the binds (asked once: not again below) */
		repeat_stop();
		return edit_key(keycode, sym, mods, false);
	}
	if (released) {
		if (sym == T.rep_sym || keycode == T.rep_keycode) {
			repeat_stop();
		}
		return true;
	}
	repeat_stop();
	bool ours = edit_key(keycode, sym, mods, false);
	if (ours && T.edit && repeats(sym) && !(mods & WLR_MODIFIER_LOGO)) {
		repeat_start(keycode, sym, mods);
	}
	return ours;
}

static void tz_keys_gone(struct desk_server *server)
{
	(void)server;
	if (T.edit) {
		edit_end();
	}
}

/* ---- taking one out of the box --------------------------------------- */

static bool overlaps(double x, double y, double w, double h, const struct strip *besides)
{
	for (int i = 0; i < T.n; i++) {
		const struct strip *o = T.s[i];
		if (o == besides) {
			continue;
		}
		double ix = fmin(x + w, o->tx + o->w) - fmax(x, o->tx), iy = fmin(y + h, o->ty + o->h) - fmax(y, o->ty);
		if (ix > w * 0.25 && iy > h * 0.25) {
			return true;
		}
	}
	return false;
}

/* Where a new strip is pinned: the first place free in a row leftwards of the box, and then in a
 * row above that (and above the box) -- all on the right of the desk, clear of the paper in its
 * middle. */
/* Can all of a strip there be seen: no window over its corners, its middle or its nail? */
static bool in_sight(double x, double y, double w, double h)
{
	const double f[][2] = { { 0.1, 0.04 }, { 0.9, 0.04 }, { 0.5, 0.5 }, { 0.1, 0.96 }, { 0.9, 0.96 } };
	for (size_t i = 0; i < sizeof f / sizeof f[0]; i++) {
		if (desk_window_at(T.server, x + w * f[i][0], y + h * f[i][1])) {
			return false;
		}
	}
	return true;
}

/* (false: nowhere in sight, the windows over all of the places for it) */
static bool spot_for(double sw, double sh, double *x, double *y)
{
	double k = kpt();
	struct wlr_output *o = first_output(T.server);
	struct wlr_box b = { 0, 0, desk_width(T.server), desk_height(T.server) };
	if (o) {
		wlr_output_layout_get_box(desk_layout(T.server), o, &b);
	}
	double gap = 18.0 * k, hx, hy;
	holder_place(&hx, &hy);
	double left = b.x + b.width * 0.62;
	for (int row = 0; row < 2; row++) {
		double rowy = row == 0 ? hy - 34.0 * k : hy - 34.0 * k - sh - 26.0 * k;
		if (rowy < b.y + 70.0 * k) {
			break;   /* (no room above: the clock and the plates are there) */
		}
		for (int i = row == 0 ? 1 : 0; i < 8; i++) {
			/* not in a ruled line: each pinned as the hand put it */
			double cx = hx + (TZ_HOLDER_W_PT * k - sw) * 0.5 - i * (sw + gap)
				+ (double)((i * 5 + row) % 3 - 1) * 4.0 * k;
			double cy = rowy + (double)((i * 7 + row * 3) % 5 - 2) * 6.0 * k;
			if (cx < left) {
				break;
			}
			clamp_to(b, sw, sh, &cx, &cy);
			if (!overlaps(cx, cy, sw, sh, NULL) && in_sight(cx, cy, sw, sh)) {
				*x = cx;
				*y = cy;
				return true;
			}
		}
	}
	/* the desk is full of them: over the others by the box, each a little lower */
	*x = hx - gap - sw - (T.n % 6) * 14.0 * k;
	*y = hy - 34.0 * k + (T.n % 6) * 22.0 * k;
	clamp_to(b, sw, sh, x, y);
	return in_sight(*x, *y, sw, sh);
}

static void lift_to(struct strip *st, double to, double dur)
{
	st->lift_from = st->lift;
	st->lift_to = to;
	st->lift_at = monotonic_sec();
	st->lift_dur = dur;
	st->lifting = true;
	if (still()) {
		st->lift = to;
		st->lifting = false;
		st->pinned = to <= 0.0;
	}
	server_schedule_frames(T.server);
}

/* The strip that would come out of the box next, in this dye. */
static void next_strip(struct tz_strip *m, int colour)
{
	memset(m, 0, sizeof *m);
	T.next_id = T.next_id ? T.next_id : (unsigned)time(NULL);
	m->id = T.next_id;
	m->colour = colour;
	m->writing = TZ_AUTO;
}

/* A new strip out of the box, to be written on: only where it can be seen (written on under a
 * window, what is typed would go nowhere the eye can follow). */
static enum took strip_take_new(int colour, int writing)
{
	if (!T.tree) {
		return TOOK_NONE;
	}
	if (T.edit) {
		edit_end();
	}
	if (T.n >= TZ_MAX) {
		wlr_log(WLR_INFO, "tanzaku: the desk has %d already", T.n);
		return TOOK_NONE_FULL;
	}
	struct tz_strip m;
	next_strip(&m, colour < 0 || colour >= TZ_COLOURS ? T.last_colour : colour);
	m.writing = writing;
	double x, y, w, h;
	tz_size(&m, kpt(), &w, &h);
	if (!spot_for(w, h, &x, &y)) {
		wlr_log(WLR_INFO, "tanzaku: no strip, the windows are over the desk");
		return TOOK_NONE_COVERED;
	}
	T.next_id++;
	T.prepared = 0;   /* (and the one after it made ready, when there is time) */
	idle_soon();
	struct strip *st = strip_new(&m);
	if (!st) {
		return TOOK_NONE;
	}
	T.last_colour = m.colour;
	desk_lessons_saw(T.server, LESSON_SAW_NOTE);   /* (by the box, a bind or desk-ctl) */
	double sx, sy, hx, hy;
	tz_holder_top_strip(kpt(), &sx, &sy);
	holder_place(&hx, &hy);
	/* out of the box: from where its end lies in it, held up, to where it is pinned */
	st->x = st->x0 = hx + sx;
	st->y = st->y0 = hy + sy;
	st->tx = x;
	st->ty = y;
	st->pinned = false;
	st->lift = 1.0;
	if (still()) {
		st->x = x;
		st->y = y;
		st->lift = 0.0;
		st->pinned = true;
	} else {
		st->travel = true;
		st->travel_at = monotonic_sec();
	}
	/* (pinned where it is going, for the file) */
	double kx = st->x, ky = st->y;
	st->x = x;
	st->y = y;
	model_from_place(st);
	st->x = kx;
	st->y = ky;
	wlr_log(WLR_INFO, "tanzaku: a strip out of the box (%s)", tz_colour_name(m.colour));
	edit_begin(st, 0);
	return TOOK;
}

/* ---- thrown away, and back -------------------------------------------- */

static void crumple_free(struct crumple *c)
{
	if (c->node) {
		wlr_scene_node_destroy(&c->node->node);
	}
	desk_crumple_free(c->c);
	memset(c, 0, sizeof *c);
}

/* Screwed up where it lies and thrown off the side of its screen (side -1 left, 1 right, 0 the
 * nearer) -- as wm.c throws a sheet away, without a sound. */
static void strip_throw(struct strip *st, int side)
{
	int i = index_of(st);
	if (i < 0) {
		return;
	}
	if (T.edit == st) {
		T.edit = NULL;
		repeat_stop();
		face_stale(st);
	}
	if (T.pressed == st) {
		T.pressed = NULL;
		T.carrying = false;
	}
	T.gone = st->m;
	T.have_gone = true;
	struct crumple *c = NULL;
	for (int j = 0; j < 4 && !c; j++) {
		c = T.throws[j].used ? NULL : &T.throws[j];
	}
	if (c && !still() && T.tree) {
		struct tz_look l = { .pinned = false, .caret = -1 };
		cairo_surface_t *face = tz_face(&st->m, kpt(), 1.0, &l);
		c->c = desk_crumple_new(face, st->m.id * 2654435761u);
		cairo_surface_destroy(face);
		if (c->c) {
			struct wlr_box b = desk_screen_box_at(T.server, st->x + st->w * 0.5, st->y + st->h * 0.5);
			c->used = true;
			c->x0 = st->x;
			c->y0 = st->y;
			c->cx = st->x + st->w * 0.5;
			c->cy = st->y + st->h * 0.5;
			c->start = monotonic_sec();
			c->dir = side ? side : c->cx < b.x + b.width * 0.5 ? -1.0 : 1.0;
			double R = desk_crumple_radius(c->c);
			c->dist = (c->dir < 0 ? c->cx - b.x : b.x + b.width - c->cx) + R * 1.6 + 80.0;
			c->flight = fmin(fmax(0.34 + c->dist / 2600.0, 0.40), 0.80);
			c->peak = R * 0.9 + 60.0;
			c->vy = -40.0 - 120.0 * (double)(st->m.id % 1000u) / 1000.0;
			c->spin = c->dir * 6.0;
		}
	}
	memmove(&T.s[i], &T.s[i + 1], sizeof T.s[0] * (size_t)(T.n - i - 1));
	T.n--;
	strip_free(st);
	save_soon();
	wlr_log(WLR_INFO, "tanzaku: one thrown away (%d left)", T.n);
	if (!desk_seat(T.server)->keyboard_state.focused_surface) {
		focus_next(T.server);
	}
	server_schedule_frames(T.server);
}

static void crumples_tick(double now)
{
	for (int j = 0; j < 4; j++) {
		struct crumple *c = &T.throws[j];
		if (!c->used) {
			continue;
		}
		double t = now - c->start;
		struct desk_buf *buf;
		int bx, by, dw, dh;
		if (t < CRUMPLE_S) {
			if (c->node && now - c->drawn_at < 0.030) {
				server_schedule_frames(T.server);
				continue;
			}
			c->drawn_at = now;
			double u = t / CRUMPLE_S, ex0, ey0, ex1, ey1;
			desk_crumple_extent(c->c, u, &ex0, &ey0, &ex1, &ey1);
			int w = (int)ceil(ex1 - ex0), h = (int)ceil(ey1 - ey0);
			buf = buf_create(w, h);
			cairo_translate(buf->cr, -ex0, -ey0);
			desk_crumple_draw(buf->cr, c->c, u);
			bx = (int)floor(c->x0 + ex0);
			by = (int)floor(c->y0 + ey0);
			dw = w;
			dh = h;
		} else {
			double p = (t - CRUMPLE_S) / c->flight;
			if (p >= 1.0) {
				crumple_free(c);
				continue;
			}
			double s = (p < 0.2 ? p * p / 0.4 : p - 0.1) / 0.9;
			double z = c->peak * sin(M_PI * p * 0.85);
			double scale = 1.0 + z / 700.0;
			double x = c->cx + c->dir * c->dist * s;
			double y = c->cy + c->vy * (t - CRUMPLE_S);
			double R = desk_crumple_radius(c->c) * scale;
			int m = (int)ceil(R * 1.30 + z * 0.65 + 34.0);
			buf = buf_create(m * 2, m * 2);
			desk_crumple_ball(buf->cr, c->c, m, m, scale, c->spin * (t - CRUMPLE_S), z);
			bx = (int)floor(x) - m;
			by = (int)floor(y) - m;
			dw = dh = m * 2;
		}
		cairo_surface_flush(buf->surface);
		node_show(&c->node, buf, bx, by, dw, dh);
		wlr_buffer_drop(&buf->base);
		if (c->node) {
			wlr_scene_node_raise_to_top(&c->node->node);
		}
		server_schedule_frames(T.server);
	}
}

/* The last one thrown away, pinned again where it was, and settling there. */
static bool bring_back(void)
{
	if (!T.have_gone || !T.tree || T.n >= TZ_MAX) {
		return false;
	}
	struct strip *st = strip_new(&T.gone);
	T.have_gone = false;
	if (!st) {
		return false;
	}
	place_from_model(st);
	st->pinned = false;
	st->lift = 1.0;
	lift_to(st, 0.0, SETTLE_S);
	strip_show(st, true);
	save_soon();
	wlr_log(WLR_INFO, "tanzaku: the last one thrown away is back");
	return true;
}

/* ---- the hand --------------------------------------------------------- */

/* The strip under (x, y), the top one; its own point there in *lx, *ly. */
static struct strip *strip_at(double x, double y, double *lx, double *ly)
{
	for (int i = T.n - 1; i >= 0; i--) {
		struct strip *st = T.s[i];
		double px = x - st->x, py = y - st->y;
		if (px >= -2 && py >= -2 && px <= st->w + 2 && py <= st->h + 2) {
			if (lx) {
				*lx = px;
				*ly = py;
			}
			return st;
		}
	}
	return NULL;
}

static int holder_at(double x, double y)
{
	if (!T.holder) {
		return -1;
	}
	return tz_holder_hit(kpt(), x - T.hx, y - T.hy);
}

static bool buttons_down(struct desk_server *server)
{
	return desk_seat(server)->pointer_state.button_count > 0;
}

static void trail_add(double x, double y);

static void carry_begin(struct strip *st)
{
	struct wlr_cursor *c = desk_cursor(T.server);
	if (T.edit) {
		/* (this one, still blank, is not put back in the box: it is in the hand) */
		edit_finish(T.edit == st);
	}
	T.carrying = true;
	st->lagging = true;
	st->travel = false;
	st->pinned = false;
	st->vx = 0.0;
	T.grab_dx = c->x - st->x;
	T.grab_dy = c->y - st->y;
	T.push_x = T.push_y = 0.0;
	desk_hand_lost(&T.lost_x, &T.lost_y);
	T.trail_n = 0;
	trail_add(c->x, c->y);
	st->cue = 0.0;
	st->cue_side = 0;
	raise_strip(st);
	lift_to(st, 1.0, LIFT_S);
	T.last_tick = monotonic_sec();
}

/* Is there no screen past the edge of b on that side (-1 the left, 1 the right, 2 the front), by
 * the hand at x, y? */
static bool nothing_past(struct wlr_box b, int side, double x, double y)
{
	struct wlr_output_layout *lay = desk_layout(T.server);
	return side == -1 ? !wlr_output_layout_output_at(lay, b.x - 2, y)
		: side == 1 ? !wlr_output_layout_output_at(lay, b.x + b.width + 2, y)
		: !wlr_output_layout_output_at(lay, x, b.y + b.height + 2);
}

/* Pushed on past an edge where the hand is stopped (dx, dy of the hand's movement the edge
 * stopped): the strip goes on, past the edge, as far as it is pushed -- up to all of it. Back
 * from the edge, it is where the hand is again. (Not the top: the desk's own things are there.) */
static void push_by(struct strip *st, double dx, double dy)
{
	struct wlr_cursor *c = desk_cursor(T.server);
	struct wlr_box b = desk_screen_box_at(T.server, c->x, c->y);
	bool at_l = c->x < b.x + 1.5 && nothing_past(b, -1, c->x, c->y);
	bool at_r = c->x > b.x + b.width - 1.5 && nothing_past(b, 1, c->x, c->y);
	bool at_f = c->y > b.y + b.height - 1.5 && nothing_past(b, 2, c->x, c->y);
	T.push_x += (at_l && dx < 0.0) || (at_r && dx > 0.0) ? dx : 0.0;
	T.push_y += at_f && dy > 0.0 ? dy : 0.0;
	if ((T.push_x < 0.0 && !at_l) || (T.push_x > 0.0 && !at_r)) {
		T.push_x = 0.0;
	}
	if (T.push_y > 0.0 && !at_f) {
		T.push_y = 0.0;
	}
	T.push_x = fmax(-st->w, fmin(st->w, T.push_x));
	T.push_y = fmax(0.0, fmin(st->h, T.push_y));
}

/* Where the hand has been, as it carries one: the newest kept at least TRAIL_GAP_S after the one
 * before it (a mouse says where it is a thousand times a second). */
static void trail_add(double x, double y)
{
	double now = monotonic_sec();
	int newest = (T.trail_at + TRAIL_N - 1) % TRAIL_N;
	int before = (T.trail_at + TRAIL_N - 2) % TRAIL_N;
	if (T.trail_n >= 2 && now - T.trail[before].t < TRAIL_GAP_S) {
		T.trail[newest].t = now;   /* (too soon after the one before: it is the newest again) */
		T.trail[newest].x = x;
		T.trail[newest].y = y;
		return;
	}
	T.trail[T.trail_at].t = now;
	T.trail[T.trail_at].x = x;
	T.trail[T.trail_at].y = y;
	T.trail_at = (T.trail_at + 1) % TRAIL_N;
	T.trail_n = T.trail_n < TRAIL_N ? T.trail_n + 1 : TRAIL_N;
}

/* How fast the hand (and what it pushes past the edge) has gone, these last FLING_S: from where it
 * was then to where it is now. A hand that stopped before then has not gone at all. */
static void hand_speed(double *vx, double *vy)
{
	*vx = *vy = 0.0;
	if (T.trail_n < 1) {
		return;
	}
	struct wlr_cursor *c = desk_cursor(T.server);
	double now = monotonic_sec(), since = now - FLING_S;
	double hx = c->x + T.push_x, hy = c->y + T.push_y;
	/* the newest place it was at, at that moment; or the first, if it was taken hold of since */
	int from = -1;
	for (int i = 0; i < T.trail_n; i++) {
		int j = (T.trail_at + TRAIL_N - 1 - i) % TRAIL_N;
		from = j;
		if (T.trail[j].t <= since) {
			break;
		}
	}
	double t0 = fmax(T.trail[from].t, since), dt = fmax(now - t0, 0.03);
	*vx = (hx - T.trail[from].x) / dt;
	*vy = (hy - T.trail[from].y) / dt;
}

/* Let go of now, would it be thrown off an edge of the screens with no screen past it (not the top,
 * where the desk's own things are)? -1 the left, 1 the right, 2 the front; 0 not.
 * - flung: the hand at (or nearly at) the edge, and going towards it fast -- however the strip is
 *   held, by its end or its middle;
 * - or pushed: most of it (three fifths) past the edge, the hand at it.
 * A strip brought to the edge and let go of there unhurried is pinned there. *flung: by the first. */
static int would_throw(const struct strip *st, bool *flung)
{
	struct wlr_cursor *c = desk_cursor(T.server);
	double x = c->x, y = c->y, vx, vy, k = kpt();
	struct wlr_box b = desk_screen_box_at(T.server, x, y);
	const double past = 0.6;
	hand_speed(&vx, &vy);
	/* (a hand going fast is let off nearer: it would have been at the edge a moment later) */
	double v = FLING_V * fmax(k, 0.5), zl = fmin(12.0 + fabs(vx) * 0.04, 120.0), zf = fmin(12.0 + fabs(vy) * 0.04, 120.0);
	if (flung) {
		*flung = false;
	}
	int side = 0;
	bool fl = false;
	if (x < b.x + zl && nothing_past(b, -1, x, y) && (-vx >= v || (x < b.x + 10.0 && st->tx < b.x - st->w * past))) {
		side = -1;
		fl = -vx >= v;
	} else if (x > b.x + b.width - zl && nothing_past(b, 1, x, y)
			&& (vx >= v || (x > b.x + b.width - 10.0 && st->tx + st->w > b.x + b.width + st->w * past))) {
		side = 1;
		fl = vx >= v;
	} else if (y > b.y + b.height - zf && nothing_past(b, 2, x, y)
			&& (vy >= v || (y > b.y + b.height - 10.0 && st->ty + st->h > b.y + b.height + st->h * past))) {
		side = 2;
		fl = vy >= v;
	}
	if (flung) {
		*flung = fl;
	}
	return side;
}

/* Where the one in the hand is going: a moment behind the hand, and past the edge as far as it is
 * pushed there. And whether letting go of it now would throw it. */
static void carry_follow(struct strip *st)
{
	struct wlr_cursor *c = desk_cursor(T.server);
	double lx, ly;
	desk_hand_lost(&lx, &ly);
	push_by(st, lx - T.lost_x, ly - T.lost_y);
	T.lost_x = lx;
	T.lost_y = ly;
	trail_add(c->x + T.push_x, c->y + T.push_y);
	st->tx = c->x - T.grab_dx + T.push_x;
	st->ty = c->y - T.grab_dy + T.push_y;
	int side = would_throw(st, NULL);
	if (side) {
		st->cue_side = side;
	}
	if (still()) {
		/* (nothing moves at 2D: it shows at once) */
		st->cue = side ? 1.0 : 0.0;
	}
}

/* A strip let go of over the box is put down beside it, the nearest place clear of it on its
 * screen: the box is not hidden under the strips. False if it is clear already (or there is no
 * room anywhere round it). */
static bool clear_of_box(const struct strip *st, double *x, double *y)
{
	if (!T.holder) {
		return false;
	}
	double k = kpt(), bw = TZ_HOLDER_W_PT * k, bh = TZ_HOLDER_H_PT * k, gap = 10.0 * k;
	double m = 2.0 * k;   /* (a corner just over its rim is no matter) */
	bool over = st->x < T.hx + bw - m && st->x + st->w > T.hx + m && st->y < T.hy + bh - m && st->y + st->h > T.hy + m;
	if (!over) {
		return false;
	}
	struct wlr_box b = desk_screen_box_at(T.server, T.hx + bw * 0.5, T.hy + bh * 0.5);
	const double to[4][2] = {
		{ T.hx - st->w - gap, st->y }, { T.hx + bw + gap, st->y },
		{ st->x, T.hy - st->h - gap }, { st->x, T.hy + bh + gap },
	};
	double best = -1.0;
	for (int i = 0; i < 4; i++) {
		double cx = to[i][0], cy = to[i][1];
		clamp_to(b, st->w, st->h, &cx, &cy);
		if (cx < T.hx + bw - m && cx + st->w > T.hx + m && cy < T.hy + bh - m && cy + st->h > T.hy + m) {
			continue;   /* (no room that side) */
		}
		double d = hypot(cx - st->x, cy - st->y);
		if (best < 0.0 || d < best) {
			best = d;
			*x = cx;
			*y = cy;
		}
	}
	return best >= 0.0;
}

static void carry_end(void)
{
	struct strip *st = T.pressed;
	T.pressed = NULL;
	T.carrying = false;
	if (!st) {
		return;
	}
	carry_follow(st);
	bool flung;
	int edge = would_throw(st, &flung);
	T.push_x = T.push_y = 0.0;
	if (edge) {
		double vx, vy;
		hand_speed(&vx, &vy);
		wlr_log(WLR_INFO, "tanzaku: let go of at the %s edge, %s (the hand at %.0f px/s across, %.0f down)",
			edge == -1 ? "left" : edge == 1 ? "right" : "front", flung ? "flung" : "pushed past it", vx, vy);
		strip_throw(st, edge == 2 ? 0 : edge);
		return;
	}
	st->lagging = false;
	st->cue = 0.0;
	st->sway = 0.0;
	/* nailed where it is let go of, all of it on its screen, and not over the box */
	double kx = st->x, ky = st->y;
	st->x = st->tx;
	st->y = st->ty;
	model_from_place(st);
	double nx = 0.0, ny = 0.0;
	if (clear_of_box(st, &nx, &ny)) {
		st->x = nx;
		st->y = ny;
		model_from_place(st);
		if (!still()) {
			/* (and seen going there, from where it was let go of) */
			st->x = st->x0 = kx;
			st->y = st->y0 = ky;
			st->travel = true;
			st->travel_at = monotonic_sec();
			strip_show(st, true);
			server_schedule_frames(T.server);
			save_soon();
			return;
		}
	}
	lift_to(st, 0.0, SETTLE_S);
	strip_show(st, false);
	save_soon();
}

static bool tz_hand_down(struct desk_server *server, uint32_t button)
{
	if (!ready(server) || g_put_by) {   /* (rr/workstation: put by, not to be found) */
		if (T.edit) {
			edit_end();
		}
		return false;
	}
	if (desk_busy(server)) {
		if (T.edit) {
			edit_end();
		}
		return false;
	}
	struct wlr_cursor *c = desk_cursor(server);
	bool window = desk_window_under(server);
	double lx = 0, ly = 0;
	struct strip *st = window ? NULL : strip_at(c->x, c->y, &lx, &ly);
	if (T.edit && st != T.edit) {
		/* a click anywhere else: the writing is left as it is */
		edit_end();
	}
	if (window || button != BTN_LEFT) {
		return false;
	}
	if (st) {
		raise_strip(st);
		T.pressed = st;
		T.carrying = false;
		T.press_x = c->x;
		T.press_y = c->y;
		desk_hand_shape(server, "grabbing");
		return true;
	}
	int dye = holder_at(c->x, c->y);
	if (dye >= 0) {
		int colour = dye < TZ_COLOURS ? dye : T.last_colour;
		enum took took = strip_take_new(colour, TZ_AUTO);
		if (took == TOOK_NONE_COVERED || took == TOOK_NONE_FULL) {
			holder_lift(colour);   /* (none out, and it is seen that it would not come) */
		}
		return true;
	}
	return false;
}

static enum desk_thing_hold tz_drag(struct desk_server *server)
{
	if (!T.tree || !T.on) {
		return THING_NOT_HELD;
	}
	struct wlr_cursor *c = desk_cursor(server);
	if (T.pressed) {
		struct strip *st = T.pressed;
		if (!T.carrying && hypot(c->x - T.press_x, c->y - T.press_y) >= DRAG_PX) {
			carry_begin(st);
		}
		if (T.carrying) {
			carry_follow(st);
			if (still()) {
				st->x = st->tx;
				st->y = st->ty;
				strip_show(st, false);
			}
			server_schedule_frames(server);
		}
		desk_hand_shape(server, "grabbing");
		return THING_HELD;
	}
	if (buttons_down(server) || desk_busy(server) || desk_window_under(server)) {
		return THING_NOT_HELD;
	}
	double lx, ly;
	struct strip *st = strip_at(c->x, c->y, &lx, &ly);
	if (st) {
		desk_hand_shape(server, st == T.edit ? "text" : "grab");
		return THING_HELD;
	}
	if (holder_at(c->x, c->y) >= 0) {
		desk_hand_shape(server, "pointer");
		return THING_HELD;
	}
	return THING_NOT_HELD;
}

static bool tz_hand_here(struct desk_server *server)
{
	if (!T.tree || !T.on || g_put_by || desk_busy(server) || desk_window_under(server)) {
		return false;
	}
	struct wlr_cursor *c = desk_cursor(server);
	return strip_at(c->x, c->y, NULL, NULL) || holder_at(c->x, c->y) >= 0;
}

static bool tz_release(struct desk_server *server)
{
	if (!T.pressed) {
		return false;
	}
	if (T.carrying) {
		carry_end();
		return true;
	}
	/* a click: written on, where it was */
	struct strip *st = T.pressed;
	T.pressed = NULL;
	struct wlr_cursor *c = desk_cursor(server);
	double lx, ly;
	if (strip_at(c->x, c->y, &lx, &ly) == st) {
		edit_begin(st, tz_hit(&st->m, kpt(), lx, ly));
	} else {
		edit_begin(st, -1);
	}
	return true;
}

/* ---- every frame, while something moves ---------------------------------- */

static double ease_out(double u)
{
	u = u < 0.0 ? 0.0 : u > 1.0 ? 1.0 : u;
	return 1.0 - (1.0 - u) * (1.0 - u) * (1.0 - u);
}

static void tz_tick(struct desk_server *server)
{
	if (!T.tree) {
		return;
	}
	double now = monotonic_sec();
	double dt = fmin(fmax(now - T.last_tick, 0.0), 0.05);
	T.last_tick = now;
	bool more = false;
	for (int i = 0; i < T.n; i++) {
		struct strip *st = T.s[i];
		bool moved = false;
		if (st->travel) {
			double u = (now - st->travel_at) / TRAVEL_S, e = ease_out(u);
			st->x = st->x0 + (st->tx - st->x0) * e;
			st->y = st->y0 + (st->ty - st->y0) * e;
			moved = true;
			if (u >= 1.0) {
				st->travel = false;
				st->x = st->tx;
				st->y = st->ty;
				lift_to(st, 0.0, SETTLE_S);
			}
		}
		if (st->lagging) {
			double a = 1.0 - exp(-dt / LAG_S);
			double ox = st->x;
			st->x += (st->tx - st->x) * a;
			st->y += (st->ty - st->y) * a;
			double v = dt > 0.0 ? (st->x - ox) / dt : 0.0;
			st->vx += (v - st->vx) * fmin(1.0, dt / 0.12);
			moved = true;
			if (fabs(st->tx - st->x) > 0.3 || fabs(st->ty - st->y) > 0.3 || fabs(st->vx) > 20.0) {
				more = true;
			} else {
				st->vx = 0.0;
			}
			/* let go of now, would it be thrown? its shadow goes off the desk past that edge, and
			 * its free end leans out over it */
			double want = 0.0;
			if (T.carrying && st == T.pressed) {
				bool flung;
				int side = would_throw(st, &flung);
				if (side) {
					st->cue_side = side;
					want = 1.0;
				}
				more = more || flung;   /* (a throw by how fast the hand went is over in FLING_S) */
			}
			double step = dt / CUE_S;
			st->cue = want > st->cue ? fmin(want, st->cue + step) : fmax(want, st->cue - step);
			more = more || st->cue != want;
			double lean = st->cue * (st->cue_side == -1 ? -0.3 : st->cue_side == 1 ? 0.3 : 0.0);
			/* the free end trails the way it is carried, a little */
			st->sway = fmax(-0.3, fmin(0.3, -st->vx / 2600.0 + lean));
		}
		if (st->lifting) {
			double u = (now - st->lift_at) / fmax(st->lift_dur, 0.001);
			st->lift = st->lift_from + (st->lift_to - st->lift_from) * ease_out(u);
			if (st->lift_to <= 0.0) {
				st->sway *= 1.0 - ease_out(u);
			}
			moved = true;
			if (u >= 1.0) {
				st->lifting = false;
				st->lift = st->lift_to;
				if (st->lift_to <= 0.0) {
					/* down, and nailed */
					st->pinned = true;
					st->sway = 0.0;
				}
			}
		}
		if (moved) {
			strip_show(st, false);
			more = more || st->travel || st->lifting;
		}
	}
	crumples_tick(now);
	for (int j = 0; j < 4; j++) {
		more = more || T.throws[j].used;
	}
	if (more) {
		server_schedule_frames(server);
	}
}

/* ---- the draft through the open window ------------------------------------- */

static bool still_now(const struct strip *st)
{
	return !st->lagging && !st->travel && !st->lifting && st->pinned;
}

static int flutter_due(void *data)
{
	(void)data;
	if (!T.fluttering || !T.tree) {
		return 0;
	}
	T.flutter_turn++;
	double began = monotonic_sec();
	double k = kpt();
	bool shown = false;
	for (int i = 0; i < T.n; i++) {
		struct strip *st = T.s[i];
		if (!still_now(st) || !st->face || !st->node) {
			continue;
		}
		int f = (int)((T.flutter_turn + st->phase) % FLUTTER_FRAMES);
		if (!st->frame[f]) {
			if (monotonic_sec() - began > FLUTTER_BUDGET_S) {
				continue;   /* made next time round: the strip waits where it is */
			}
			double th = 2.0 * M_PI * f / FLUTTER_FRAMES;
			double amp = 0.65 + 0.35 * (double)((st->m.id * 40503u) % 1000u) / 1000.0;
			struct tz_look l = look_of(st);
			l.curl = (0.07 + 0.06 * sin(th)) * amp;
			l.sway = 0.20 * sin(th + 0.9) * amp;
			int ox, oy, pw, ph;
			cairo_surface_t *s = tz_picture(&st->m, st->face, k, st->face_scale, &l, &ox, &oy, &pw, &ph);
			st->frame[f] = buf_of(s);
			cairo_surface_destroy(s);
		}
		wlr_scene_buffer_set_buffer(st->node, &st->frame[f]->base);
		shown = true;
	}
	if (shown) {
		server_schedule_frames(T.server);
	}
	wl_event_source_timer_update(T.flutter_timer, FLUTTER_MS);
	return 0;
}

static void flutter_set(bool on)
{
	if (on == T.fluttering) {
		return;
	}
	T.fluttering = on;
	if (on) {
		if (!T.flutter_timer) {
			T.flutter_timer = wl_event_loop_add_timer(wl_display_get_event_loop(desk_display(T.server)),
				flutter_due, NULL);
		}
		if (T.flutter_timer) {
			wl_event_source_timer_update(T.flutter_timer, FLUTTER_MS);
		}
		wlr_log(WLR_INFO, "tanzaku: the window is open, and they stir");
		return;
	}
	if (T.flutter_timer) {
		wl_event_source_timer_update(T.flutter_timer, 0);
	}
	/* still again, and every picture of them stirring let go */
	for (int i = 0; i < T.n; i++) {
		frames_gone(T.s[i]);
		if (T.s[i]->node && T.s[i]->pic) {
			wlr_scene_buffer_set_buffer(T.s[i]->node, &T.s[i]->pic->base);
		}
	}
	server_schedule_frames(T.server);
	wlr_log(WLR_INFO, "tanzaku: the window is shut, and they are still");
}

static void tz_say(struct desk_server *server)
{
	if (T.edit && (!ready(server) || desk_seat(server)->keyboard_state.focused_surface)) {
		edit_end();   /* (as tz_key would at the next key: the caret not left showing) */
	}
	if (!ready(server)) {
		if (T.tree && T.fluttering) {
			flutter_set(false);
		}
		return;
	}
	if (T.holder) {
		holder_show();   /* (made again only if the desk is another size) */
	}
	bool draft = T.draft_force >= 0 ? T.draft_force == 1 : desk_draft(server);
	flutter_set(draft && T.n > 0 && !still() && !desk_covered(server));
}

static void tz_screen_changed(struct desk_server *server)
{
	if (!ready(server)) {
		return;
	}
	if (T.carrying) {
		/* (put down where it is: not thrown by the screens changing under it) */
		T.trail_n = 0;
		T.push_x = T.push_y = 0.0;
		carry_end();
	}
	holder_show();
	for (int i = 0; i < T.n; i++) {
		struct strip *st = T.s[i];
		st->travel = st->lagging = false;
		face_stale(st);
		tz_size(&st->m, kpt(), &st->w, &st->h);
		place_from_model(st);
		strip_show(st, true);
	}
}

static void tz_quitting(struct desk_server *server)
{
	(void)server;
	if (T.save_timer) {
		wl_event_source_remove(T.save_timer);
		T.save_timer = NULL;
	}
	if (T.loaded && T.server) {
		/* a strip being written on is kept as it is (and waited for: the desk is going) */
		save_now(true);
	}
	if (T.flutter_timer) {
		wl_event_source_remove(T.flutter_timer);
		T.flutter_timer = NULL;
	}
	if (T.repeat_timer) {
		wl_event_source_remove(T.repeat_timer);
		T.repeat_timer = NULL;
	}
	if (T.idle_timer) {
		wl_event_source_remove(T.idle_timer);
		T.idle_timer = NULL;
	}
	if (T.lifted_timer) {
		wl_event_source_remove(T.lifted_timer);
		T.lifted_timer = NULL;
	}
}

/* ---- desk-ctl do note ... -------------------------------------------------- */

static struct strip *strip_numbered(const char *s)
{
	char *end = NULL;
	long i = s && *s ? strtol(s, &end, 10) : -1;
	if (!s || !*s) {
		return T.edit ? T.edit : T.n ? T.s[T.n - 1] : NULL;
	}
	return end && !*end && i >= 0 && i < T.n ? T.s[i] : NULL;
}

static void say_text(FILE *out, const char *t)
{
	fputc('"', out);
	for (; *t; t++) {
		if (*t == '\n') {
			fputs("\\n", out);
		} else if (*t == '"' || *t == '\\') {
			fprintf(out, "\\%c", *t);
		} else {
			fputc(*t, out);
		}
	}
	fputc('"', out);
}

/* note [new] [DYE] [down|across] | type TEXT | key NAME | done | edit [N] | delete [N] | undo |
 * turn [N] | dye NAME [N] | move N X Y | hold N | drop | click | holder | list | draft on|off|auto */
bool desk_tanzaku_note(struct desk_server *server, const char *args)
{
	/* (rr/workstation: put by while its tray shows them: no strip is written or brought back
	 * where it cannot be seen) */
	if (!ready(server) || desk_busy(server) || g_put_by) {
		return false;
	}
	while (args && *args == ' ') {
		args++;
	}
	if (args && !strcmp(args, "undo")) {
		return bring_back();
	}
	int dye = -1;
	if (args && !strncmp(args, "new", 3)) {
		const char *d = args + 3;
		while (*d == ' ') {
			d++;
		}
		dye = *d ? tz_colour_parse(d) : -1;
	}
	return strip_take_new(dye >= 0 ? dye : T.last_colour, TZ_AUTO) == TOOK;
}

/* rr/themes: the dyes in the theme the desk is in. Ronin Night's are the dyes as made; a
 * theme with greyer sticky-note pads (its notes, Sumi's 0.12) has the papers as grey, each
 * kept at its own lightness so its ink still reads on it; the ink moves with the theme's. */
static void dye_grey(const double in[3], double k, double out[3])
{
	double l = 0.2126 * in[0] + 0.7152 * in[1] + 0.0722 * in[2];
	for (int i = 0; i < 3; i++) {
		out[i] = l + (in[i] - l) * k;
	}
}

void desk_tanzaku_theme_changed(struct desk_server *server)
{
	const struct desk_theme *th = desk_theme_now();
	tz_palette_set(NULL);
	struct tz_dye d[TZ_COLOURS];
	bool same = th->notes >= 1.0;
	for (int i = 0; i < TZ_COLOURS; i++) {
		d[i] = *tz_palette(i);
		double k = fmin(fmax(th->notes, 0.0), 1.0);
		dye_grey(d[i].paper, k, d[i].paper);
		dye_grey(d[i].fibre, k, d[i].fibre);
		dye_grey(d[i].edge, k, d[i].edge);
		double ink[3];
		desk_theme_shift(DESK_THEME_INK, d[i].ink, ink);
		same = same && !memcmp(ink, d[i].ink, sizeof ink);
		memcpy(d[i].ink, ink, sizeof ink);
		d[i].fleck *= k;
	}
	tz_palette_set(same ? NULL : d);   /* (Ronin Night's own, to the bit) */
	if (!ready(server)) {
		return;
	}
	T.prepared = 0;   /* (the next strip made ahead was in the old dyes) */
	for (int i = 0; i < T.n; i++) {
		face_stale(T.s[i]);
		strip_show(T.s[i], true);
	}
	holder_show();
}

static bool tz_ctl(struct desk_server *server, const char *args, FILE *out)
{
	if (!ready(server)) {
		fprintf(out, "error: the tanzaku are only on Red Ronin's desk (ui_style = redronin), once it is drawn\n");
		return true;
	}
	if (g_put_by && strncmp(args, "list", 4)) {
		fprintf(out, "error: the tanzaku are put by while the workstation's tray has them\n");
		return true;
	}
	char verb[16] = "", rest[TZ_TEXT + 64] = "";
	sscanf(args, "%15s", verb);
	const char *r = args;
	while (*r == ' ') {
		r++;
	}
	r += strlen(verb);
	while (*r == ' ') {
		r++;
	}
	snprintf(rest, sizeof rest, "%s", r);
	if (!verb[0] || !strcmp(verb, "new") || tz_colour_parse(verb) >= 0) {
		int dye = tz_colour_parse(verb);
		int writing = TZ_AUTO;
		char a[16] = "", b[16] = "";
		sscanf(rest, "%15s %15s", a, b);
		dye = dye >= 0 ? dye : tz_colour_parse(a) >= 0 ? tz_colour_parse(a) : T.last_colour;
		writing = !strcmp(a, "down") || !strcmp(b, "down") ? TZ_DOWN
			: !strcmp(a, "across") || !strcmp(b, "across") ? TZ_ACROSS : TZ_AUTO;
		if (desk_busy(server)) {
			fprintf(out, "error: the desk is covered\n");
			return true;
		}
		enum took took = strip_take_new(dye, writing);
		if (took == TOOK) {
			fprintf(out, "ok %d\n", T.n - 1);
		} else {
			fprintf(out, "error: %s\n", took == TOOK_NONE_FULL ? "the desk is full"
				: took == TOOK_NONE_COVERED ? "windows are over the desk: no strip where it could be seen"
				: "no strip");
		}
	} else if (!strcmp(verb, "type")) {
		if (!T.edit) {
			fprintf(out, "error: no strip is being written on\n");
			return true;
		}
		/* \n in what is said is a new line */
		char t[TZ_TEXT];
		size_t o = 0;
		for (size_t i = 0; rest[i] && o + 1 < sizeof t; i++) {
			if (rest[i] == '\\' && rest[i + 1] == 'n') {
				t[o++] = '\n';
				i++;
			} else {
				t[o++] = rest[i];
			}
		}
		t[o] = '\0';
		size_t before = strlen(T.edit->m.text);
		type_text(t);
		fprintf(out, strlen(T.edit->m.text) > before || !t[0] ? "ok\n" : "error: it will not fit on the strip\n");
	} else if (!strcmp(verb, "key")) {
		/* a key as if typed: BackSpace, Left, Return, ctrl+a ... (for tests) */
		if (!T.edit) {
			fprintf(out, "error: no strip is being written on\n");
			return true;
		}
		uint32_t mods = 0;
		const char *name = rest;
		if (!strncmp(name, "ctrl+", 5)) {
			mods |= WLR_MODIFIER_CTRL;
			name += 5;
		}
		if (!strncmp(name, "shift+", 6)) {
			mods |= WLR_MODIFIER_SHIFT;
			name += 6;
		}
		xkb_keysym_t sym = xkb_keysym_from_name(name, XKB_KEYSYM_NO_FLAGS);
		if (sym == XKB_KEY_NoSymbol) {
			fprintf(out, "error: no key called \"%s\"\n", name);
			return true;
		}
		edit_key(0, sym, mods, false);
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "done")) {
		edit_end();
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "edit")) {
		struct strip *st = strip_numbered(rest);
		if (!st) {
			fprintf(out, "error: no such strip\n");
			return true;
		}
		edit_begin(st, -1);
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "delete")) {
		struct strip *st = strip_numbered(rest);
		if (!st) {
			fprintf(out, "error: no such strip\n");
			return true;
		}
		strip_throw(st, 0);
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "undo")) {
		fprintf(out, bring_back() ? "ok\n" : "error: nothing thrown away to bring back\n");
	} else if (!strcmp(verb, "turn")) {
		struct strip *st = strip_numbered(rest);
		if (!st) {
			fprintf(out, "error: no such strip\n");
			return true;
		}
		st->m.writing = tz_vertical(&st->m) ? TZ_ACROSS : TZ_DOWN;
		written(st);
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "dye")) {
		char name[16] = "", which[16] = "";
		sscanf(rest, "%15s %15s", name, which);
		struct strip *st = strip_numbered(which);
		int dye = tz_colour_parse(name);
		if (!st || dye < 0) {
			fprintf(out, "error: say a dye (indigo, persimmon, green, rose, cream) and a strip\n");
			return true;
		}
		st->m.colour = dye;
		written(st);
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "move")) {
		char which[16] = "";
		double x, y;
		if (sscanf(rest, "%15s %lf %lf", which, &x, &y) != 3 || !strip_numbered(which)) {
			fprintf(out, "error: move N X Y (where on the layout)\n");
			return true;
		}
		struct strip *st = strip_numbered(which);
		st->x = x;
		st->y = y;
		model_from_place(st);
		strip_show(st, true);
		save_soon();
		server_schedule_frames(server);
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "hold")) {
		/* taken hold of where the hand is, as a press there and a pull would (for tests) */
		struct strip *st = strip_numbered(rest);
		if (!st) {
			fprintf(out, "error: no such strip\n");
			return true;
		}
		T.pressed = st;
		carry_begin(st);
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "drop")) {
		if (!T.carrying) {
			fprintf(out, "error: nothing is held\n");
			return true;
		}
		carry_end();
		fprintf(out, "ok\n");
	} else if (!strcmp(verb, "push")) {
		/* the hand, stopped at an edge of the screens, pushed on past it by DX DY (for tests: what
		 * a mouse pushed against the edge would do; desk-ctl's pointer cannot leave the screens) */
		double dx, dy;
		if (!T.carrying || !T.pressed || sscanf(rest, "%lf %lf", &dx, &dy) != 2) {
			fprintf(out, "error: push DX DY, with a strip held\n");
			return true;
		}
		push_by(T.pressed, dx, dy);
		carry_follow(T.pressed);
		if (still()) {
			T.pressed->x = T.pressed->tx;
			T.pressed->y = T.pressed->ty;
			strip_show(T.pressed, false);
		}
		server_schedule_frames(server);
		fprintf(out, "ok %d\n", would_throw(T.pressed, NULL));
	} else if (!strcmp(verb, "click")) {
		/* the left button pressed and let go where the hand is, as far as the tanzaku go: on
		 * the box, a strip out of it; on a strip, written on there; elsewhere, writing left
		 * (for tests: desk-ctl has no button of its own) */
		bool took = tz_hand_down(server, BTN_LEFT);
		if (took) {
			tz_release(server);
		}
		fprintf(out, took ? "ok\n" : "ok nothing there\n");
	} else if (!strcmp(verb, "press")) {
		/* the left button pressed where the hand is, and held (for tests: "release" lets go) */
		fprintf(out, tz_hand_down(server, BTN_LEFT) ? "ok\n" : "ok nothing there\n");
	} else if (!strcmp(verb, "release")) {
		fprintf(out, tz_release(server) ? "ok\n" : "ok nothing held\n");
	} else if (!strcmp(verb, "holder")) {
		/* where the box is on the layout, and the middle of the top strip in it; and how many times
		 * a dye's end has lifted in it, nowhere for a strip to go */
		double k = kpt(), tx, ty;
		tz_holder_top_strip(k, &tx, &ty);
		fprintf(out, "ok %.0f %.0f %.0f %.0f %.0f %.0f lifted %u\n", T.hx, T.hy, TZ_HOLDER_W_PT * k, TZ_HOLDER_H_PT * k,
			T.hx + tx + TZ_W_PT * k * 0.5, T.hy + ty + 20.0 * k, T.lifts);
	} else if (!strcmp(verb, "list")) {
		for (int i = 0; i < T.n; i++) {
			struct strip *st = T.s[i];
			fprintf(out, "%d %s %s %s %.0f %.0f %.0fx%.0f%s ", i, tz_colour_name(st->m.colour),
				tz_vertical(&st->m) ? "down" : "across", st->m.screen[0] ? st->m.screen : "-", st->x, st->y,
				st->w, st->h, st == T.edit ? " editing" : "");
			say_text(out, st->m.text);
			fputc('\n', out);
		}
		fprintf(out, "ok %d%s\n", T.n, T.fluttering ? " stirring" : "");
	} else if (!strcmp(verb, "draft")) {
		T.draft_force = !strcmp(rest, "on") ? 1 : !strcmp(rest, "off") ? 0 : -1;
		tz_say(server);
		fprintf(out, "ok\n");
	} else {
		fprintf(out, "error: note [new] [DYE] [down|across], type TEXT, key NAME, done, edit [N], delete [N], "
			"undo, turn [N], dye NAME [N], move N X Y, hold N, push DX DY, drop, click, holder, list, draft on|off|auto\n");
	}
	return true;
}

const struct desk_thing desk_thing_tanzaku = {
	.name = "tanzaku",
	.hand_down = tz_hand_down,
	.hand_here = tz_hand_here,
	.drag = tz_drag,
	.release = tz_release,
	.key = tz_key,
	.keys_gone = tz_keys_gone,
	.tick = tz_tick,
	.say = tz_say,
	.screen_changed = tz_screen_changed,
	.quitting = tz_quitting,
	.ctl_word = "note",
	.ctl = tz_ctl,
};

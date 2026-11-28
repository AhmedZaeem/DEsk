/* Red Ronin: the study's system tools, drawn in one language (src/tools.c).
 *
 * The power tray, the key scroll (Super+/), the quiet slip that answers the
 * volume, brightness and keyboard-layout keys, the lit seal while the screen
 * is being recorded, the switcher's name slips and the snip's washi frame.
 * docs/redronin/TOOLS.md says what each is made of and how it comes and goes.
 *
 * Everything here is cairo and plain state: nothing of wlroots. wm.c puts
 * the pictures on the screen, routes the keys and the pointer here, and does
 * what comes back (tests/tools-test.c drives the same state without a desk).
 * Sizes are in points; pt is pixels to a point on the screen drawn for. */
#ifndef DESK_TOOLS_H
#define DESK_TOOLS_H

#include <cairo.h>
#include <stdbool.h>
#include <stdint.h>

/* ---- the palette -----------------------------------------------------
 *
 * HOOK for the themes work (rr/themes): every colour the tools draw with
 * comes from desk_palette(). It starts as Ronin Night; a theme sets its own
 * with desk_palette_set() and redraws (wm.c: tools_palette_changed()).
 * Each colour is linear 0..1 sRGB components. tests/tools-test.c holds
 * every pairing the tools print text in to WCAG AA (4.5:1). */
struct desk_palette {
	const char *name;
	double washi[3];       /* the paper every word is printed on */
	double washi_edge[3];  /* its fibres, and the cut edge */
	double sumi[3];        /* ink: body text */
	double sumi_soft[3];   /* thinner ink: secondary text (>= 4.5:1 on washi) */
	double vermilion[3];   /* the hanko: confirmation, "this one", recording */
	double lacquer[3];     /* the tray the slips are laid on */
	double brass[3];       /* brass on lacquer: hints printed on the tray */
	double brass_ink[3];   /* brass-dark ink on washi: key names */
	double shade[3];       /* what falls over the screen round a snip */
};
const struct desk_palette *desk_palette(void);
/* NULL puts Ronin Night back. The palette is copied. */
void desk_palette_set(const struct desk_palette *p);
/* WCAG 2 contrast ratio of two sRGB colours, 1..21. */
double desk_contrast(const double a[3], const double b[3]);

/* ---- motion ----------------------------------------------------------
 *
 * One motion an element, never two on one property: a tray or a slip
 * comes by its opacity alone (TOOLS_IN_S, out-expo) and goes the same way,
 * quicker; the hanko lands by its size alone (TOOLS_STAMP_S), at full ink
 * from the first frame. Nothing bounces, nothing pulses. */
#define TOOLS_IN_S 0.18
#define TOOLS_OUT_S 0.14
#define TOOLS_STAMP_S 0.16
#define TOOLS_STAMP_FROM 1.18      /* the seal's size as it is brought down */
#define TOOLS_OSD_HOLD_S 1.40      /* the slip stays this long after the last key */
#define TOOLS_NOTICE_HOLD_S 3.20   /* ... and a result (where a picture went) this long: it is read */
#define TOOLS_ARM_S 4.0            /* a destructive choice waits this long for its second press */
#define TOOLS_ARM_GAP_S 0.4        /* ... but not one sooner: a double click or a bouncing key is one press */
#define TOOLS_FIRE_S 0.26          /* the stamp seen, then it is done */
double tools_ease_out(double t);   /* exponential out, 0..1 -> 0..1 */

/* The power tray, the slips' holds and the arming are timed by the clock
 * on the wall (wm.c: real_sec), not the desk's motion clock, which runs a
 * hundred times fast in 2D: they measure reading time, not motion. */

/* What a key or a press came to. */
enum tools_res {
	TOOLS_KEEP = 0,    /* nothing to show differently */
	TOOLS_REDRAW,      /* draw it again */
	TOOLS_CANCEL,      /* put it away, nothing done */
	TOOLS_CHOSEN,      /* do *chosen */
	TOOLS_STAMPED,     /* the hanko is coming down: do *chosen once it has landed */
};

/* ---- the power tray (Super+Escape, desk-ctl do power) ----------------- */
enum tools_power {
	TOOLS_PW_LOCK, TOOLS_PW_LOGOUT, TOOLS_PW_SUSPEND, TOOLS_PW_REBOOT, TOOLS_PW_POWEROFF,
	TOOLS_PW_N,
};
enum { TOOLS_BY_POINTER, TOOLS_BY_ENTER, TOOLS_BY_LETTER };
struct tools_power_state {
	int sel;              /* the slip chosen, 0..TOOLS_PW_N-1 */
	int armed;            /* a destructive one pressed once: waiting, or -1 */
	double armed_at;
	int armed_by;         /* how: TOOLS_BY_ENTER, _LETTER or _POINTER (its hint) */
	int stamped;          /* the one being stamped, or -1 */
	double stamped_at;
};
bool tools_power_destructive(int choice);
/* whether it waits for a second press: the destructive ones, and Suspend */
bool tools_power_confirmed(int choice);
const char *tools_power_name(int choice);      /* "lock", "logout", ... (desk-ctl) */
void tools_power_init(struct tools_power_state *s);
enum tools_res tools_power_key(struct tools_power_state *s, uint32_t keysym, double now,
	int *chosen);
/* a press on slip idx (tools_power_hit), or -1 off them */
enum tools_res tools_power_press(struct tools_power_state *s, int idx, double now, int *chosen);
enum tools_res tools_power_tick(struct tools_power_state *s, double now);
void tools_power_size(double pt, int *w, int *h);
int tools_power_hit(double pt, double x, double y);
void tools_power_draw(cairo_t *cr, double pt, const struct tools_power_state *s);
/* the seal stamped on a slip: its picture (size x size), and where its
 * middle lies on the tray */
void tools_seal_size(double pt, int *size);
void tools_power_seal_draw(cairo_t *cr, double pt, int choice);
void tools_power_seal_at(double pt, int choice, double *cx, double *cy);

/* ---- the key scroll (Super+/) ----------------------------------------- */
enum tools_group {
	TOOLS_G_WINDOWS, TOOLS_G_TILING, TOOLS_G_WORKSPACES, TOOLS_G_SCREENS, TOOLS_G_PROGRAMS,
	TOOLS_G_SYSTEM, TOOLS_G_N,
};
#define TOOLS_KEYS_MAX 320
struct tools_bind {
	char keys[96];        /* as printed: "Super + Shift + Enter" */
	char what[96];        /* "Move window left" */
	int group;
	int order;            /* as they were bound, within the group */
};
struct tools_keys_state {
	struct tools_bind b[TOOLS_KEYS_MAX];
	int n;
	char query[64];
	int col;              /* the first column shown (the scroll unrolled this far) */
	int cols_total;       /* laid out at the last draw */
	int cols_shown;
};
/* lines as `desk-ctl binds` prints them: "COMBO   action args" */
void tools_keys_load(struct tools_keys_state *s, const char *const *lines, int n);
/* keysym, and the text it types (may be NULL or "") */
enum tools_res tools_keys_key(struct tools_keys_state *s, uint32_t keysym, const char *utf8);
enum tools_res tools_keys_scroll(struct tools_keys_state *s, int cols);
int tools_keys_matching(const struct tools_keys_state *s);
const char *tools_group_name(int g);
void tools_keys_size(double pt, int screen_w, int screen_h, int *w, int *h);
void tools_keys_draw(cairo_t *cr, double pt, int w, int h, struct tools_keys_state *s);

/* ---- the slip for the volume, brightness and layout keys -------------- */
enum tools_osd_kind { TOOLS_OSD_VOLUME, TOOLS_OSD_BRIGHTNESS, TOOLS_OSD_LAYOUT };
struct tools_osd {
	int kind;
	double value;         /* 0..1 */
	bool muted;
	bool none;            /* nothing to turn: no mixer, no backlight */
	char text[64];        /* the layout's name */
};
void tools_osd_size(double pt, int *w, int *h);
void tools_osd_draw(cairo_t *cr, double pt, const struct tools_osd *o);

/* ---- the seal lit while recording ------------------------------------- */
void tools_rec_size(double pt, int *w, int *h);
void tools_rec_draw(cairo_t *cr, double pt, int secs);
/* is (x, y) on its Stop (anywhere on it stops it, but this is the word) */
bool tools_rec_hit(double pt, double x, double y);

/* ---- the switcher's name slip ----------------------------------------- */
void tools_tag_size(const char *title, const char *app, double pt, double max_w, int *w,
	int *h, int *pad);
void tools_tag_draw(cairo_t *cr, const char *title, const char *app, double pt,
	double max_w, bool current);

/* ---- the snip: its choice slip and the crop's corners ------------------ */
enum tools_snip_mode { TOOLS_SNIP_REGION, TOOLS_SNIP_WINDOW, TOOLS_SNIP_SCREEN, TOOLS_SNIP_N };
enum { TOOLS_SNIP_HIT_TAKE = 10, TOOLS_SNIP_HIT_RECORD = 11 };
void tools_snip_bar_size(double pt, int *w, int *h);
/* a mode (0..2), TOOLS_SNIP_HIT_TAKE / _RECORD, or -1 */
int tools_snip_bar_hit(double pt, double x, double y);
void tools_snip_bar_draw(cairo_t *cr, double pt, int mode, bool ready, bool can_record);
/* a corner of the crop: an L of washi edged in ink, corner 0..3 (tl, tr,
 * br, bl); the picture is size x size and its corner point is at (inset, inset)
 * turned for each corner */
void tools_snip_handle_size(double pt, int *size, int *inset);
void tools_snip_handle_draw(cairo_t *cr, double pt, int corner);
/* the size of what is chosen, or a window's title, on a small slip */
void tools_label_size(const char *text, double pt, int *w, int *h);
void tools_label_draw(cairo_t *cr, const char *text, double pt);

#endif

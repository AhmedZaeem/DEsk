/* ================================================================
 * Tanzaku, drawn (src/tanzaku-paint.c): the strip of washi with its fibres
 * and deckled edges, what is written on it set in a brush-like hand, the
 * iron nail it hangs from, and the kiri box the blank strips are kept in.
 *
 * Sizes are in layout pixels; k is pixels to a point (desk_px_per_pt), and
 * scale the screen's own scale, for pictures as sharp as the screen.
 * ================================================================ */

#ifndef DESK_TANZAKU_PAINT_H
#define DESK_TANZAKU_PAINT_H

#include <cairo.h>
#include <stdbool.h>

#include "tanzaku.h"

#define TZ_W_PT 112.0        /* a strip's width */
#define TZ_H_PT 320.0        /* and its length, blank */
#define TZ_H_MAX_PT 600.0    /* the longest one grows to, as it is written on */
#define TZ_PAD_PT 30.0       /* room round it in its picture, for its shadow and its curl */
#define TZ_NAIL_PT 11.0      /* the nail, this far down from its top */

/* How a strip lies at the moment. */
struct tz_look {
	double lift;             /* 0 pinned flat, 1 held up in the hand */
	double curl;             /* its free end curled up off the desk, 0 .. 1 */
	double sway;             /* and blown sideways, -1 .. 1 */
	bool pinned;             /* the nail in it, or only the hole it leaves */
	int caret;               /* where the next letter goes (a byte), or -1: not being written */
	int sel_a, sel_b;        /* what is chosen, a to b; a == b, nothing */
};

/* The strip's size with what is written on it, w by h pixels. */
void tz_size(const struct tz_strip *s, double k, double *w, double *h);
/* Would it hold all of this? (Text that would run off the longest strip does not.) */
bool tz_fits(const struct tz_strip *s, double k);

/* The face of the strip: the paper, its writing and the caret, at w by h
 * (tz_size) times scale. Made again only when one of those changes. */
cairo_surface_t *tz_face(const struct tz_strip *s, double k, double scale, const struct tz_look *look);
/* Its paper made ahead, so that taking it out of the box costs nothing then. */
void tz_prepare(const struct tz_strip *s, double k, double scale);
/* The strip as it lies, made from its face: its free end curled or blown,
 * its nail. The strip's top left is at (*ox, *oy) from the picture's,
 * which is *pw by *ph pixels (times scale). */
cairo_surface_t *tz_picture(const struct tz_strip *s, cairo_surface_t *face, double k, double scale,
	const struct tz_look *look, int *ox, int *oy, int *pw, int *ph);
/* And its shadow on the desk, w by h as tz_size says: a small picture, to be shown *pw by *ph
 * (the same as the strip's picture, in the same place); shown larger, it is soft. */
cairo_surface_t *tz_shadow(const struct tz_strip *s, double w, double h, double k, const struct tz_look *look,
	int *ox, int *oy, int *pw, int *ph);

/* What is written: the byte nearest (lx, ly) from the strip's top left. */
int tz_hit(const struct tz_strip *s, double k, double lx, double ly);
/* The caret a line on (dir 1) or back (-1), as near the same place along the line
 * as there is; or to the start (dir -2) or the end (dir 2) of its own. */
int tz_caret_line(const struct tz_strip *s, double k, int caret, int dir);

/* ---- the holder: a kiri box of blank strips, its lid half drawn ---- */

#define TZ_HOLDER_W_PT 128.0
#define TZ_HOLDER_H_PT 214.0
/* lifted: the dye whose end is lifted a little off the others (as a strip that tried to come out
 * and had nowhere to go), or -1 */
cairo_surface_t *tz_holder_picture(double k, double scale, int lifted, int *ox, int *oy, int *pw, int *ph);
/* What is under (lx, ly) from the box's top left: the dye whose end is
 * there, TZ_COLOURS for the box and its lid, or -1 for neither. */
int tz_holder_hit(double k, double lx, double ly);
/* Where the top strip in it lies, from the box's top left (pixels). */
void tz_holder_top_strip(double k, double *x, double *y);

/* The families the writing is set in, for the log. */
const char *tz_fonts(void);

#endif

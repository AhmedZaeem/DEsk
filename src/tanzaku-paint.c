/* ================================================================
 * Tanzaku, drawn (tanzaku-paint.h).
 *
 * A strip is two pictures. Its face -- the dyed paper, its fibres, its
 * deckled edge and what is written on it -- is made when the writing or
 * the caret changes. The strip as it lies is made from the face when it
 * is moved by the hand or the draft: its shadow, its tilt on its nail, its
 * free end curled up off the desk or blown sideways, the nail. Neither is
 * made again for anything else, and nothing here runs by the frame.
 *
 * The writing is set with pango: across, or down in columns from the
 * right (tategaki), the Japanese upright and anything Latin turned on its
 * side, as a brush would write it.
 * ================================================================ */

#include "tanzaku-paint.h"

#include <math.h>
#include <pango/pangocairo.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* the writing's room on the strip, in points */
#define TOP_PT 32.0          /* under the nail */
#define FOOT_PT 20.0
#define SIDE_PT 12.0
#define ACROSS_PT 15.0       /* the size it is written across in */
#define DOWN_PT 18.0         /* and down */
#define STEP_PT 20.0         /* a strip grows by this as it is written on */

/* ---- chance, the same every time for the same strip ---------------- */

static double unit(uint32_t *r)
{
	*r ^= *r << 13;
	*r ^= *r >> 17;
	*r ^= *r << 5;
	return (double)(*r & 0xffffffu) / 16777216.0;
}

static uint32_t seed_of(unsigned id, uint32_t salt)
{
	uint32_t r = (id + 1u) * 2654435761u ^ salt * 2246822519u;
	return r ? r : 1u;
}

/* ---- the hand it is written in ------------------------------------- */

static bool has_family(PangoFontMap *map, const char *name)
{
	PangoFontFamily **fam = NULL;
	int n = 0;
	pango_font_map_list_families(map, &fam, &n);
	bool there = false;
	for (int i = 0; i < n && !there; i++) {
		there = !g_ascii_strcasecmp(pango_font_family_get_name(fam[i]), name);
	}
	g_free(fam);
	return there;
}

/* The faces: a serif for the Latin alphabet, and for Japanese and Chinese
 * a brush hand if there is one, else a mincho, whose strokes are a brush's
 * (Noto Serif CJK is in the desk's own runtime). */
static const char *g_latin, *g_cjk;
static char g_fonts[160];

static void fonts_find(void)
{
	if (g_latin) {
		return;
	}
	static const char *const LATIN[] = { "EB Garamond", "Cormorant Garamond", "Libre Caslon Text",
		"Crimson Pro", "Noto Serif", "DejaVu Serif", NULL };
	static const char *const CJK[] = { "Yuji Syuku", "Yuji Boku", "Yuji Mai", "Kaisei Tokumin",
		"Zen Old Mincho", "Shippori Mincho", "Noto Serif CJK JP", "Source Han Serif JP",
		"IPAexMincho", "IPAMincho", "Klee One", "Noto Sans CJK JP", NULL };
	PangoFontMap *map = pango_cairo_font_map_get_default();
	g_latin = "serif";
	for (int i = 0; LATIN[i]; i++) {
		if (has_family(map, LATIN[i])) {
			g_latin = LATIN[i];
			break;
		}
	}
	g_cjk = "serif";
	for (int i = 0; CJK[i]; i++) {
		if (has_family(map, CJK[i])) {
			g_cjk = CJK[i];
			break;
		}
	}
	snprintf(g_fonts, sizeof g_fonts, "%s / %s", g_latin, g_cjk);
}

const char *tz_fonts(void)
{
	fonts_find();
	return g_fonts;
}

/* Where the writing goes, and how it is set. */
struct geo {
	double w, h;
	bool down;
	double x0, y0;           /* across: the top left of the writing; down: its top right */
	double room;             /* across: the line's width; down: the column's length */
	double breadth;          /* across: how far down it may go; down: how far left */
};

static void geo_for(const struct tz_strip *s, double k, double h, struct geo *g)
{
	g->w = TZ_W_PT * k;
	g->h = h;
	g->down = tz_vertical(s);
	if (g->down) {
		g->x0 = g->w - SIDE_PT * k;
		g->y0 = TOP_PT * k;
		g->room = h - (TOP_PT + FOOT_PT) * k;
		g->breadth = g->w - 2.0 * SIDE_PT * k;
	} else {
		g->x0 = SIDE_PT * k;
		g->y0 = TOP_PT * k;
		g->room = g->w - 2.0 * SIDE_PT * k;
		g->breadth = h - (TOP_PT + FOOT_PT) * k;
	}
}

/* The writing set on cr as it is now (cr already turned for down). */
static PangoLayout *layout_on(cairo_t *cr, const struct tz_strip *s, double k, const struct geo *g)
{
	fonts_find();
	PangoLayout *l = pango_cairo_create_layout(cr);
	PangoContext *c = pango_layout_get_context(l);
	cairo_font_options_t *fo = cairo_font_options_create();
	cairo_font_options_set_hint_metrics(fo, CAIRO_HINT_METRICS_OFF);
	cairo_font_options_set_hint_style(fo, CAIRO_HINT_STYLE_SLIGHT);
	cairo_font_options_set_antialias(fo, CAIRO_ANTIALIAS_GRAY);
	pango_cairo_context_set_font_options(c, fo);
	cairo_font_options_destroy(fo);
	if (g->down) {
		pango_context_set_base_gravity(c, PANGO_GRAVITY_EAST);
		pango_context_set_gravity_hint(c, PANGO_GRAVITY_HINT_NATURAL);
	}
	pango_cairo_update_context(cr, c);
	pango_layout_context_changed(l);
	/* Japanese first where it is all Japanese, else the Latin face, the
	 * other for what that has not got */
	bool cjk = g->down || tz_cjk_only(s->text);
	char fam[200];
	snprintf(fam, sizeof fam, "%s, %s", cjk ? g_cjk : g_latin, cjk ? g_latin : g_cjk);
	PangoFontDescription *d = pango_font_description_new();
	pango_font_description_set_family(d, fam);
	pango_font_description_set_weight(d, cjk ? PANGO_WEIGHT_MEDIUM : PANGO_WEIGHT_NORMAL);
	pango_font_description_set_absolute_size(d, (g->down ? DOWN_PT : ACROSS_PT) * k * PANGO_SCALE);
	pango_layout_set_font_description(l, d);
	pango_font_description_free(d);
	pango_layout_set_line_spacing(l, g->down ? 1.42f : 1.30f);
	pango_layout_set_width(l, (int)(g->room * PANGO_SCALE));
	pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
	pango_layout_set_text(l, s->text, -1);
	return l;
}

/* A surface to measure on: the layout is the same at any scale (no hinted metrics). */
static cairo_t *measure_cr(void)
{
	static cairo_surface_t *surf;
	static cairo_t *cr;
	if (!cr) {
		surf = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
		cr = cairo_create(surf);
	}
	return cr;
}

/* How far the writing goes across its lines (down: leftwards over its columns). */
static double extent(const struct tz_strip *s, double k, const struct geo *g)
{
	cairo_t *cr = measure_cr();
	cairo_save(cr);
	cairo_identity_matrix(cr);
	if (g->down) {
		cairo_rotate(cr, M_PI / 2.0);
	}
	PangoLayout *l = layout_on(cr, s, k, g);
	PangoRectangle ink, log;
	pango_layout_get_pixel_extents(l, &ink, &log);
	g_object_unref(l);
	cairo_restore(cr);
	return log.height;
}

/* The length it must be for what is written on it: false if even the longest is too short. */
static bool length_for(const struct tz_strip *s, double k, double *h)
{
	struct geo g;
	double hmax = TZ_H_MAX_PT * k;
	if (!s->text[0]) {
		*h = TZ_H_PT * k;
		return true;
	}
	if (!tz_vertical(s)) {
		geo_for(s, k, TZ_H_PT * k, &g);
		double need = extent(s, k, &g) + (TOP_PT + FOOT_PT) * k;
		need = ceil(fmax(need, TZ_H_PT * k) / (STEP_PT * k)) * STEP_PT * k;
		*h = fmin(need, hmax);
		return need <= hmax + 0.5;
	}
	/* down: longer columns until they are few enough to stand side by side */
	for (double pt = TZ_H_PT; pt <= TZ_H_MAX_PT + 0.01; pt += STEP_PT) {
		geo_for(s, k, pt * k, &g);
		if (extent(s, k, &g) <= g.breadth + 0.5) {
			*h = pt * k;
			return true;
		}
	}
	*h = hmax;
	return false;
}

void tz_size(const struct tz_strip *s, double k, double *w, double *h)
{
	*w = TZ_W_PT * k;
	length_for(s, k, h);
}

bool tz_fits(const struct tz_strip *s, double k)
{
	double h;
	return length_for(s, k, &h);
}

/* ---- the paper -------------------------------------------------------- */

/* The strip's edge: cut by hand from a sheet with deckled edges, so never
 * quite straight, and the paper thinner at it. */
static void edge_path(cairo_t *cr, double w, double h, unsigned id)
{
	uint32_t r = seed_of(id, 11);
	double ph[4], amp[4];
	for (int i = 0; i < 4; i++) {
		ph[i] = unit(&r) * 6.28;
		amp[i] = (i & 1) ? 0.9 : 0.55;   /* the long edges a little rougher */
	}
	const double step = 2.5;
	/* top, right, bottom, left; each point pushed in or out a little */
	struct { double x0, y0, x1, y1, nx, ny; } side[4] = {
		{ 0, 0, w, 0, 0, -1 }, { w, 0, w, h, 1, 0 }, { w, h, 0, h, 0, 1 }, { 0, h, 0, 0, -1, 0 },
	};
	bool first = true;
	for (int e = 0; e < 4; e++) {
		double len = hypot(side[e].x1 - side[e].x0, side[e].y1 - side[e].y0);
		int n = (int)fmax(2.0, len / step);
		for (int i = 0; i < n; i++) {
			double t = (double)i / n;
			double wob = amp[e] * (0.55 * sin(t * len / 7.0 + ph[e]) + 0.30 * sin(t * len / 2.3 + ph[e] * 2.0)
				+ 0.45 * (unit(&r) - 0.5));
			/* the corners just rounded off */
			double cornr = fmin(t * len, (1.0 - t) * len);
			wob -= cornr < 1.5 ? (1.5 - cornr) * 0.5 : 0.0;
			double x = side[e].x0 + (side[e].x1 - side[e].x0) * t + side[e].nx * wob;
			double y = side[e].y0 + (side[e].y1 - side[e].y0) * t + side[e].ny * wob;
			if (first) {
				cairo_move_to(cr, x, y);
				first = false;
			} else {
				cairo_line_to(cr, x, y);
			}
		}
	}
	cairo_close_path(cr);
}

static void fibres(cairo_t *cr, double w, double h, const struct tz_dye *d, unsigned id, double k)
{
	uint32_t r = seed_of(id, 23);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	/* the dye taken unevenly: a few wide clouds of it a shade off, drawn small and laid over
	 * the paper larger (they have no edges to lose) */
	{
		int cw = (int)ceil(w / 8.0) + 2, ch = (int)ceil(h / 8.0) + 2;
		cairo_surface_t *cl = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, cw, ch);
		cairo_t *cc = cairo_create(cl);
		cairo_scale(cc, 1.0 / 8.0, 1.0 / 8.0);
		for (int i = 0; i < 7; i++) {
			double cx = unit(&r) * w, cy = unit(&r) * h, rad = (0.4 + 0.6 * unit(&r)) * w;
			bool light = unit(&r) < 0.5;
			const double *c = light ? d->fibre : d->edge;
			cairo_pattern_t *p = cairo_pattern_create_radial(cx, cy, 0, cx, cy, rad);
			cairo_pattern_add_color_stop_rgba(p, 0, c[0], c[1], c[2], 0.07);
			cairo_pattern_add_color_stop_rgba(p, 1, c[0], c[1], c[2], 0.0);
			cairo_set_source(cc, p);
			cairo_paint(cc);
			cairo_pattern_destroy(p);
		}
		cairo_destroy(cc);
		cairo_save(cr);
		cairo_scale(cr, 8.0, 8.0);
		cairo_set_source_surface(cr, cl, 0, 0);
		cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
		cairo_paint(cr);
		cairo_restore(cr);
		cairo_surface_destroy(cl);
	}
	/* short fibres all over, pale and fine */
	int n = (int)(w * h / 1000.0 * 2.6);
	for (int i = 0; i < n; i++) {
		double px = unit(&r) * w, py = unit(&r) * h;
		double len = (3.0 + 13.0 * unit(&r) * unit(&r)) * k;
		double a = unit(&r) * 2.0 * M_PI, ca = cos(a), sa = sin(a);
		double bend = (unit(&r) - 0.5) * len * 0.8;
		cairo_move_to(cr, px, py);
		cairo_curve_to(cr, px + ca * len * 0.33 - sa * bend, py + sa * len * 0.33 + ca * bend,
			px + ca * len * 0.66 + sa * bend * 0.5, py + sa * len * 0.66 - ca * bend * 0.5,
			px + ca * len, py + sa * len);
		bool light = unit(&r) < 0.72;
		const double *c = light ? d->fibre : d->edge;
		cairo_set_source_rgba(cr, c[0], c[1], c[2], light ? 0.28 + 0.30 * unit(&r) : 0.22 + 0.2 * unit(&r));
		cairo_set_line_width(cr, (0.35 + 0.45 * unit(&r)) * k);
		cairo_stroke(cr);
	}
	/* and a few of the long kozo fibres, laid in the sheet as it was made */
	for (int i = 0; i < 6; i++) {
		double px = unit(&r) * w, py = unit(&r) * h;
		double len = (30.0 + 50.0 * unit(&r)) * k;
		double a = (unit(&r) - 0.5) * 1.4 + (unit(&r) < 0.5 ? 0.0 : M_PI / 2.0);
		double ca = cos(a), sa = sin(a), bend = (unit(&r) - 0.5) * len * 0.5;
		cairo_move_to(cr, px, py);
		cairo_curve_to(cr, px + ca * len * 0.3 - sa * bend, py + sa * len * 0.3 + ca * bend,
			px + ca * len * 0.7 + sa * bend, py + sa * len * 0.7 - ca * bend, px + ca * len, py + sa * len);
		cairo_set_source_rgba(cr, d->fibre[0], d->fibre[1], d->fibre[2], 0.30);
		cairo_set_line_width(cr, 0.55 * k);
		cairo_stroke(cr);
	}
}

/* Gold leaf cut small and scattered (kirihaku), most at the two ends. */
static void flecks(cairo_t *cr, double w, double h, const struct tz_dye *d, unsigned id, double k)
{
	if (d->fleck <= 0.0) {
		return;
	}
	uint32_t r = seed_of(id, 37);
	int n = (int)(22.0 * d->fleck);
	for (int i = 0; i < n; i++) {
		double u = unit(&r);
		double py = u < 0.55 ? unit(&r) * unit(&r) * h * 0.30 : h - unit(&r) * unit(&r) * h * 0.25;
		double px = unit(&r) * w;
		double s = (0.7 + 2.2 * unit(&r) * unit(&r)) * k;
		double a = unit(&r) * M_PI;
		cairo_save(cr);
		cairo_translate(cr, px, py);
		cairo_rotate(cr, a);
		cairo_move_to(cr, -s * 0.5, -s * 0.4);
		cairo_line_to(cr, s * (0.4 + 0.3 * unit(&r)), -s * 0.5);
		cairo_line_to(cr, s * 0.5, s * (0.3 + 0.2 * unit(&r)));
		cairo_line_to(cr, -s * (0.3 + 0.3 * unit(&r)), s * 0.45);
		cairo_close_path(cr);
		double g = 0.85 + 0.15 * unit(&r);
		cairo_set_source_rgba(cr, 0.80 * g, 0.66 * g, 0.38 * g, 0.80);
		cairo_fill(cr);
		cairo_restore(cr);
	}
}

/* The writing, in ink that has sunk a little into the paper. */
static void writing(cairo_t *cr, const struct tz_strip *s, double k, const struct geo *g,
	const struct tz_dye *d, const struct tz_look *look)
{
	cairo_save(cr);
	cairo_translate(cr, g->x0, g->y0);
	if (g->down) {
		cairo_rotate(cr, M_PI / 2.0);
	}
	PangoLayout *l = layout_on(cr, s, k, g);
	const double *ink = d->ink;
	int a = look ? look->sel_a : 0, b = look ? look->sel_b : 0;
	if (a > b) {
		int t = a;
		a = b;
		b = t;
	}
	if (a != b) {
		/* what is chosen: washed over with the ink, thinly */
		PangoLayoutIter *it = pango_layout_get_iter(l);
		do {
			PangoLayoutLine *line = pango_layout_iter_get_line_readonly(it);
			int y0, y1;
			pango_layout_iter_get_line_yrange(it, &y0, &y1);
			int *xr = NULL, nr = 0;
			int la = a > line->start_index ? a : line->start_index;
			int lb = b < line->start_index + line->length ? b : line->start_index + line->length;
			if (la < lb) {
				pango_layout_line_get_x_ranges(line, la, lb, &xr, &nr);
			}
			for (int i = 0; i < nr; i++) {
				cairo_rectangle(cr, xr[2 * i] / (double)PANGO_SCALE, y0 / (double)PANGO_SCALE,
					(xr[2 * i + 1] - xr[2 * i]) / (double)PANGO_SCALE, (y1 - y0) / (double)PANGO_SCALE);
			}
			g_free(xr);
		} while (pango_layout_iter_next_line(it));
		pango_layout_iter_free(it);
		cairo_set_source_rgba(cr, ink[0], ink[1], ink[2], 0.16);
		cairo_fill(cr);
	}
	/* the ink spread a hair into the fibres, under the stroke itself */
	cairo_save(cr);
	cairo_translate(cr, 0.35 * k, 0.30 * k);
	cairo_set_source_rgba(cr, ink[0], ink[1], ink[2], 0.20);
	pango_cairo_show_layout(cr, l);
	cairo_restore(cr);
	cairo_set_source_rgba(cr, ink[0], ink[1], ink[2], 0.95);
	pango_cairo_show_layout(cr, l);
	if (look && look->caret >= 0) {
		PangoRectangle pos;
		int at = look->caret > (int)strlen(s->text) ? (int)strlen(s->text) : look->caret;
		pango_layout_get_cursor_pos(l, at, &pos, NULL);
		double x = pos.x / (double)PANGO_SCALE, y = pos.y / (double)PANGO_SCALE;
		double hh = pos.height / (double)PANGO_SCALE;
		if (hh < 1.0) {
			hh = (g->down ? DOWN_PT : ACROSS_PT) * k * 1.2;
		}
		/* a fine brushed stroke where the next letter goes: across the column, down the line */
		cairo_rectangle(cr, x - 0.7 * k, y + hh * 0.08, 1.4 * k, hh * 0.84);
		cairo_set_source_rgba(cr, ink[0], ink[1], ink[2], 0.85);
		cairo_fill(cr);
	}
	g_object_unref(l);
	cairo_restore(cr);
}

/* The paper alone is the same whatever is written on it, so it is kept: its body -- the dye, its
 * clouds, its fibres -- made once for a strip at the longest it can be, and the paper cut from
 * that at the length it is now, with its gold and its deckled edge. Each for the few strips last
 * wanted. A body can be made ahead of being wanted (tz_prepare). */
#define KEPT 16
struct kept {
	unsigned id;
	int colour, pw, ph;
	double scale, k;
	const struct tz_dye *dye;
	unsigned gen;   /* tz_palette_gen when it was made */
	cairo_surface_t *s;
	unsigned used;
};
static struct kept g_body[KEPT], g_paper[KEPT];
static unsigned g_turn;

static cairo_surface_t *kept_find(struct kept *list, const struct tz_strip *s, double k, double scale, int pw,
	int ph, int *slot)
{
	const struct tz_dye *d = tz_palette(s->colour);
	int oldest = 0;
	for (int i = 0; i < KEPT; i++) {
		if (list[i].s && list[i].id == s->id && list[i].colour == s->colour && list[i].pw == pw
			&& list[i].ph == ph && list[i].scale == scale && list[i].k == k && list[i].dye == d
			&& list[i].gen == tz_palette_gen()) {
			list[i].used = ++g_turn;
			return list[i].s;
		}
		if (list[i].used < list[oldest].used) {
			oldest = i;
		}
	}
	*slot = oldest;
	return NULL;
}

static void kept_put(struct kept *list, int slot, const struct tz_strip *s, double k, double scale, int pw,
	int ph, cairo_surface_t *surf)
{
	if (list[slot].s) {
		cairo_surface_destroy(list[slot].s);
	}
	list[slot] = (struct kept){ .id = s->id, .colour = s->colour, .pw = pw, .ph = ph, .scale = scale,
		.k = k, .dye = tz_palette(s->colour), .gen = tz_palette_gen(), .s = surf, .used = ++g_turn };
}

static cairo_surface_t *body(const struct tz_strip *s, double k, double scale)
{
	double w = TZ_W_PT * k, h = TZ_H_MAX_PT * k;
	int pw = (int)ceil(w * scale) + 2, ph = (int)ceil(h * scale) + 2, slot = 0;
	cairo_surface_t *surf = kept_find(g_body, s, k, scale, pw, ph, &slot);
	if (surf) {
		return surf;
	}
	const struct tz_dye *d = tz_palette(s->colour);
	surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, pw, ph);
	cairo_t *cr = cairo_create(surf);
	cairo_scale(cr, scale, scale);
	cairo_translate(cr, 1.0 / scale, 1.0 / scale);
	cairo_set_source_rgb(cr, d->paper[0], d->paper[1], d->paper[2]);
	cairo_paint(cr);
	fibres(cr, w, h, d, s->id, k);
	cairo_destroy(cr);
	kept_put(g_body, slot, s, k, scale, pw, ph, surf);
	return surf;
}

void tz_prepare(const struct tz_strip *s, double k, double scale)
{
	body(s, k, scale);
}

static cairo_surface_t *paper(const struct tz_strip *s, double k, double scale, double w, double h, int pw,
	int ph)
{
	int slot = 0;
	cairo_surface_t *surf = kept_find(g_paper, s, k, scale, pw, ph, &slot);
	if (surf) {
		return surf;
	}
	const struct tz_dye *d = tz_palette(s->colour);
	cairo_surface_t *b = body(s, k, scale);
	surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
	cairo_t *cr = cairo_create(surf);
	cairo_set_source_surface(cr, b, 0, 0);
	cairo_paint(cr);
	cairo_scale(cr, scale, scale);
	cairo_translate(cr, 1.0 / scale, 1.0 / scale);
	flecks(cr, w, h, d, s->id, k);
	/* cut to its deckled edge... */
	edge_path(cr, w, h, s->id);
	cairo_set_operator(cr, CAIRO_OPERATOR_DEST_IN);
	cairo_set_source_rgba(cr, 0, 0, 0, 1);
	cairo_fill(cr);
	cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
	/* ...where the paper is thinner: a fringe of the dye a shade deeper */
	edge_path(cr, w, h, s->id);
	cairo_set_source_rgba(cr, d->edge[0], d->edge[1], d->edge[2], 0.75);
	cairo_set_line_width(cr, 1.1 * k);
	cairo_stroke(cr);
	cairo_destroy(cr);
	kept_put(g_paper, slot, s, k, scale, pw, ph, surf);
	return surf;
}

cairo_surface_t *tz_face(const struct tz_strip *s, double k, double scale, const struct tz_look *look)
{
	double w, h;
	tz_size(s, k, &w, &h);
	int pw = (int)ceil(w * scale) + 2, ph = (int)ceil(h * scale) + 2;
	cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
	cairo_t *cr = cairo_create(surf);
	cairo_set_source_surface(cr, paper(s, k, scale, w, h, pw, ph), 0, 0);
	cairo_paint(cr);
	cairo_scale(cr, scale, scale);
	cairo_translate(cr, 1.0 / scale, 1.0 / scale);
	const struct tz_dye *d = tz_palette(s->colour);
	struct geo g;
	geo_for(s, k, h, &g);
	writing(cr, s, k, &g, d, look);
	cairo_destroy(cr);
	return surf;
}

/* ---- the strip as it lies --------------------------------------------- */

/* The face, bent, drawn on cr with its top left at (x, y) (the picture's own pixels): from a third of
 * the way down it curls up off the desk (curl) and is blown to the side (sway). The top, held by the
 * nail, is as it was. Below that it is drawn in bands a few pixels high, each from the rows of the
 * face that land there: the end comes up towards the eye, so a little wider and a little shorter,
 * and lit a little more. */
static void bent(cairo_t *cr, cairo_surface_t *face, double scale, double w, double h, double curl,
	double sway, double x, double y)
{
	int fw = cairo_image_surface_get_width(face), fh = cairo_image_surface_get_height(face);
	if (fabs(curl) < 0.002 && fabs(sway) < 0.002) {
		cairo_set_source_surface(cr, face, x, y);
		cairo_paint(cr);
		return;
	}
	double H = h * scale, top = floor(H * 0.36);
	double zmax = 0.20 * H, short_ = 0.07 * H, swing = 0.20 * w * scale, span = fmax(H - top, 1.0);
	cairo_save(cr);
	cairo_rectangle(cr, x, y, fw, top);
	cairo_clip(cr);
	cairo_set_source_surface(cr, face, x, y);
	cairo_paint(cr);
	cairo_restore(cr);
	double band = ceil(3.0 * scale);
	double cx = x + fw * 0.5;
	double r = top;
	for (double yy = top; yy < fh; yy += band) {
		/* the face's row r lands at r - curl * short * t^3: the r for this band's middle */
		double want = yy + band * 0.5;
		for (int it = 0; it < 4; it++) {
			double t = (r - top) / span;
			double f = r - curl * short_ * t * t * t - want;
			double df = 1.0 - 3.0 * curl * short_ * t * t / span;
			r -= f / fmax(df, 0.3);
		}
		if (r - band >= fh) {
			break;
		}
		double t = fmax(0.0, (r - top) / span);
		double z = curl * zmax * t * t;
		double dx = sway * swing * t * t;
		double sxk = 1.0 + z / (900.0 * scale);
		cairo_save(cr);
		cairo_rectangle(cr, x - fw, y + yy, fw * 3.0, band);
		cairo_clip(cr);
		cairo_translate(cr, cx + dx, y + want);
		cairo_scale(cr, sxk, 1.0);
		cairo_translate(cr, -fw * 0.5, -r);
		cairo_set_source_surface(cr, face, 0, 0);
		cairo_paint(cr);
		double lit = curl * 0.16 * t;
		if (lit > 0.004) {
			cairo_set_operator(cr, CAIRO_OPERATOR_ATOP);
			cairo_set_source_rgba(cr, 1.0, 0.96, 0.88, lit);
			cairo_rectangle(cr, 0, r - band, fw, band * 2.0);
			cairo_fill(cr);
		}
		cairo_restore(cr);
		r += band;
	}
}

/* The bent strip's outline, its top left at (0, 0), in the picture's pixels: its two long edges
 * as the rows of the face land, sampled down it. */
static void outline(cairo_t *cr, double w, double h, double curl, double sway, double scale)
{
	enum { N = 24 };
	double top = h * 0.36, span = fmax(h - top, 1.0);
	double xs[N + 1], ys[N + 1], hw[N + 1];
	for (int i = 0; i <= N; i++) {
		double r = h * i / N;
		double t = r > top ? (r - top) / span : 0.0;
		ys[i] = (r - curl * 0.07 * h * t * t * t) * scale;
		xs[i] = (w * 0.5 + sway * 0.20 * w * t * t) * scale;
		hw[i] = w * 0.5 * (1.0 + curl * 0.20 * h * t * t / 900.0) * scale;
	}
	cairo_move_to(cr, xs[0] - hw[0], ys[0]);
	for (int i = 1; i <= N; i++) {
		cairo_line_to(cr, xs[i] - hw[i], ys[i]);
	}
	for (int i = N; i >= 0; i--) {
		cairo_line_to(cr, xs[i] + hw[i], ys[i]);
	}
	cairo_close_path(cr);
}

/* A hand-forged nail (wakugi): a square head, hammered, a little rust. */
static void nail(cairo_t *cr, double x, double y, double k, unsigned id)
{
	uint32_t r = seed_of(id, 71);
	double s = 7.2 * k, a = (unit(&r) - 0.5) * 0.6;
	/* its shadow, short: the head stands just off the paper */
	cairo_pattern_t *sh = cairo_pattern_create_radial(x + 1.4 * k, y + 2.0 * k, 0, x + 1.4 * k, y + 2.0 * k,
		s * 0.95);
	cairo_pattern_add_color_stop_rgba(sh, 0.0, 0.05, 0.03, 0.01, 0.55);
	cairo_pattern_add_color_stop_rgba(sh, 0.55, 0.05, 0.03, 0.01, 0.30);
	cairo_pattern_add_color_stop_rgba(sh, 1.0, 0.05, 0.03, 0.01, 0.0);
	cairo_set_source(cr, sh);
	cairo_arc(cr, x + 1.4 * k, y + 2.0 * k, s * 0.95, 0, 2 * M_PI);
	cairo_fill(cr);
	cairo_pattern_destroy(sh);
	cairo_save(cr);
	cairo_translate(cr, x, y);
	cairo_rotate(cr, a);
	double h = s * 0.5, c = 0.9 * k;
	/* the head, its corners knocked round by the hammer */
	cairo_new_path(cr);
	cairo_arc(cr, -h + c, -h + c, c, M_PI, 1.5 * M_PI);
	cairo_arc(cr, h - c, -h + c, c, 1.5 * M_PI, 2 * M_PI);
	cairo_arc(cr, h - c, h - c, c, 0, 0.5 * M_PI);
	cairo_arc(cr, -h + c, h - c, c, 0.5 * M_PI, M_PI);
	cairo_close_path(cr);
	cairo_pattern_t *g = cairo_pattern_create_linear(-h, -h, h, h);
	cairo_pattern_add_color_stop_rgb(g, 0.0, 0.40, 0.37, 0.33);
	cairo_pattern_add_color_stop_rgb(g, 0.45, 0.22, 0.20, 0.18);
	cairo_pattern_add_color_stop_rgb(g, 1.0, 0.11, 0.10, 0.09);
	cairo_set_source(cr, g);
	cairo_fill_preserve(cr);
	cairo_pattern_destroy(g);
	cairo_set_source_rgba(cr, 0.05, 0.04, 0.03, 0.85);
	cairo_set_line_width(cr, 0.6 * k);
	cairo_stroke(cr);
	/* the hammer's flat: a dull facet where the lamp falls */
	cairo_move_to(cr, -h * 0.55, -h * 0.15);
	cairo_line_to(cr, -h * 0.10, -h * 0.60);
	cairo_line_to(cr, h * 0.20, -h * 0.30);
	cairo_line_to(cr, -h * 0.25, h * 0.10);
	cairo_close_path(cr);
	cairo_set_source_rgba(cr, 0.70, 0.64, 0.56, 0.22);
	cairo_fill(cr);
	/* rust where it has been touched by damp hands */
	for (int i = 0; i < 3; i++) {
		double rx = (unit(&r) - 0.5) * s * 0.7, ry = (unit(&r) - 0.5) * s * 0.7;
		cairo_arc(cr, rx, ry, (0.5 + 0.7 * unit(&r)) * k, 0, 2 * M_PI);
		cairo_set_source_rgba(cr, 0.46, 0.24, 0.12, 0.30);
		cairo_fill(cr);
	}
	cairo_restore(cr);
}

/* The hole a nail leaves, the fibres pushed through round it. */
static void nail_hole(cairo_t *cr, double x, double y, double k, const struct tz_dye *d)
{
	cairo_arc(cr, x, y, 1.9 * k, 0, 2 * M_PI);
	cairo_set_source_rgba(cr, d->edge[0], d->edge[1], d->edge[2], 0.9);
	cairo_fill(cr);
	cairo_arc(cr, x, y, 1.0 * k, 0, 2 * M_PI);
	cairo_set_source_rgba(cr, 0.04, 0.03, 0.02, 0.85);
	cairo_fill(cr);
}

static void frame_of(double w, double h, double k, int *ox, int *oy, int *pw, int *ph)
{
	double pad = ceil(TZ_PAD_PT * k);
	*ox = (int)pad;
	*oy = (int)pad;
	*pw = (int)ceil(w + 2.0 * pad);
	*ph = (int)ceil(h + 2.0 * pad);
}

cairo_surface_t *tz_picture(const struct tz_strip *s, cairo_surface_t *face, double k, double scale,
	const struct tz_look *look, int *ox, int *oy, int *pw, int *ph)
{
	double w = (cairo_image_surface_get_width(face) - 2) / scale;
	double h = (cairo_image_surface_get_height(face) - 2) / scale;
	double lift = look ? look->lift : 0.0, curl = look ? look->curl : 0.0, sway = look ? look->sway : 0.0;
	frame_of(w, h, k, ox, oy, pw, ph);
	int cw = (int)ceil(*pw * scale), ch = (int)ceil(*ph * scale);
	cairo_surface_t *out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, cw, ch);
	cairo_t *cr = cairo_create(out);
	/* (held up, it is the shadow that says so -- wider, softer, further off -- and the curl: the
	 * paper itself stays at the screen's own pixels, its writing sharp) */
	(void)lift;
	double nx = w * 0.5, ny = TZ_NAIL_PT * k;
	/* (the face has a pixel spare round it) */
	bent(cr, face, scale, w, h, curl, sway, *ox * scale - 1.0, *oy * scale - 1.0);
	cairo_identity_matrix(cr);
	cairo_scale(cr, scale, scale);
	const struct tz_dye *d = tz_palette(s->colour);
	nail_hole(cr, *ox + nx, *oy + ny, k, d);
	if (!look || look->pinned) {
		nail(cr, *ox + nx, *oy + ny, k, s->id);
	}
	cairo_destroy(cr);
	return out;
}

cairo_surface_t *tz_shadow(const struct tz_strip *s, double w, double h, double k, const struct tz_look *look,
	int *ox, int *oy, int *pw, int *ph)
{
	(void)s;
	double lift = look ? look->lift : 0.0, curl = look ? look->curl : 0.0, sway = look ? look->sway : 0.0;
	frame_of(w, h, k, ox, oy, pw, ph);
	/* close and dark pinned, wide and soft held up, and further off under an end curled up */
	double off_x = (1.4 + 9.0 * lift + 2.5 * curl) * k;
	double off_y = (2.2 + 15.0 * lift + 4.0 * curl) * k;
	double blur = (3.0 + 10.0 * lift + 2.0 * curl) * k;
	double alpha = 0.62 - 0.20 * lift;
	double grow = 1.0 + 0.035 * lift;
	/* drawn this small, and shown at its size: the compositor's smoothing is the blur */
	double f = 1.0 / fmax(blur * 0.9, 1.0);
	int sw = (int)ceil(*pw * f) + 1, sh = (int)ceil(*ph * f) + 1;
	cairo_surface_t *m = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sw, sh);
	cairo_t *cr = cairo_create(m);
	cairo_scale(cr, (double)sw / *pw, (double)sh / *ph);
	double nx = w * 0.5, ny = TZ_NAIL_PT * k;
	cairo_translate(cr, *ox + nx + off_x, *oy + ny + off_y);
	cairo_scale(cr, grow, grow);
	cairo_translate(cr, -nx, -ny);
	outline(cr, w, h, curl, sway, 1.0);
	/* the desk's own shadows are warm and brown, not grey */
	cairo_set_source_rgba(cr, 0.07, 0.035, 0.015, alpha);
	cairo_fill(cr);
	cairo_destroy(cr);
	return m;
}

/* ---- the writing, under the hand ---------------------------------------- */

/* the layout as it is set on the strip, and how a point on the strip is a point in it */
static PangoLayout *layout_at(const struct tz_strip *s, double k, struct geo *g)
{
	double w, h;
	tz_size(s, k, &w, &h);
	geo_for(s, k, h, g);
	cairo_t *cr = measure_cr();
	cairo_save(cr);
	cairo_identity_matrix(cr);
	if (g->down) {
		cairo_rotate(cr, M_PI / 2.0);
	}
	PangoLayout *l = layout_on(cr, s, k, g);
	cairo_restore(cr);
	return l;
}

int tz_hit(const struct tz_strip *s, double k, double lx, double ly)
{
	struct geo g;
	PangoLayout *l = layout_at(s, k, &g);
	/* down: along the column is down the strip, and the columns go leftwards */
	double x = g.down ? ly - g.y0 : lx - g.x0;
	double y = g.down ? g.x0 - lx : ly - g.y0;
	int idx = 0, trailing = 0;
	pango_layout_xy_to_index(l, (int)(x * PANGO_SCALE), (int)(y * PANGO_SCALE), &idx, &trailing);
	for (int i = 0; i < trailing && s->text[idx]; i++) {
		idx = tz_utf8_next(s->text, idx);
	}
	g_object_unref(l);
	return idx;
}

int tz_caret_line(const struct tz_strip *s, double k, int caret, int dir)
{
	struct geo g;
	PangoLayout *l = layout_at(s, k, &g);
	int len = (int)strlen(s->text);
	caret = caret < 0 ? 0 : caret > len ? len : caret;
	int line = 0, xpos = 0;
	pango_layout_index_to_line_x(l, caret, 0, &line, &xpos);
	int n = pango_layout_get_line_count(l);
	int to = caret;
	if (dir == -2 || dir == 2) {
		PangoLayoutLine *ln = pango_layout_get_line_readonly(l, line);
		if (ln) {
			to = dir < 0 ? ln->start_index : ln->start_index + ln->length;
			/* (the end of a line broken at a newline is before it) */
			if (dir > 0 && to > ln->start_index && to <= len && s->text[to - 1] == '\n') {
				to--;
			}
		}
	} else if (line + dir >= 0 && line + dir < n) {
		PangoLayoutLine *ln = pango_layout_get_line_readonly(l, line + dir);
		int idx = caret, trailing = 0;
		if (ln && pango_layout_line_x_to_index(ln, xpos, &idx, &trailing)) {
			to = idx;
			for (int i = 0; i < trailing && s->text[to]; i++) {
				to = tz_utf8_next(s->text, to);
			}
		} else if (ln) {
			to = idx;
			for (int i = 0; i < trailing && s->text[to]; i++) {
				to = tz_utf8_next(s->text, to);
			}
		}
	} else {
		to = dir < 0 ? 0 : len;
	}
	g_object_unref(l);
	return to < 0 ? 0 : to > len ? len : to;
}

/* ---- the holder ------------------------------------------------------- */

/* In points, from the box's top left. */
#define HB_WALL 7.0
#define HB_STRIP_X 8.0       /* (in the middle of the box: 7 of wall, 1 to spare each side) */
#define HB_FIRST_Y 15.0      /* the bottom strip's end */
#define HB_STEP 9.0          /* and each above it, this much lower */
#define HB_LID_Y 112.0       /* the lid, drawn halfway: from here down */

void tz_holder_top_strip(double k, double *x, double *y)
{
	*x = HB_STRIP_X * k;
	*y = (HB_FIRST_Y + HB_STEP * (TZ_COLOURS - 1)) * k;
}

int tz_holder_hit(double k, double lx, double ly)
{
	double x = lx / k, y = ly / k;
	if (x < 0 || y < 0 || x > TZ_HOLDER_W_PT || y > TZ_HOLDER_H_PT) {
		return -1;
	}
	if (x >= HB_STRIP_X && x <= HB_STRIP_X + TZ_W_PT && y >= HB_FIRST_Y && y < HB_LID_Y) {
		for (int c = TZ_COLOURS - 1; c >= 0; c--) {
			if (y >= HB_FIRST_Y + HB_STEP * c) {
				return c;
			}
		}
	}
	return TZ_COLOURS;
}

/* kiri: pale, light, its grain straight and fine */
static void kiri(cairo_t *cr, double x, double y, double w, double h, double k, uint32_t seed, double shade)
{
	cairo_rectangle(cr, x, y, w, h);
	cairo_pattern_t *g = cairo_pattern_create_linear(x, y, x + w, y + h);
	cairo_pattern_add_color_stop_rgb(g, 0.0, 0.70 * shade, 0.62 * shade, 0.50 * shade);
	cairo_pattern_add_color_stop_rgb(g, 1.0, 0.63 * shade, 0.55 * shade, 0.44 * shade);
	cairo_set_source(cr, g);
	cairo_fill(cr);
	cairo_pattern_destroy(g);
	uint32_t r = seed;
	cairo_save(cr);
	cairo_rectangle(cr, x, y, w, h);
	cairo_clip(cr);
	for (double gx = x + 1.0; gx < x + w; gx += (1.2 + 2.6 * unit(&r)) * k) {
		double wob = (unit(&r) - 0.5) * 1.6 * k;
		cairo_move_to(cr, gx, y);
		cairo_curve_to(cr, gx + wob, y + h * 0.3, gx - wob, y + h * 0.7, gx + wob * 0.5, y + h);
		bool dark = unit(&r) < 0.55;
		cairo_set_source_rgba(cr, dark ? 0.36 : 0.86, dark ? 0.29 : 0.80, dark ? 0.20 : 0.68,
			dark ? 0.10 + 0.12 * unit(&r) : 0.08);
		cairo_set_line_width(cr, (0.4 + 0.5 * unit(&r)) * k);
		cairo_stroke(cr);
	}
	cairo_restore(cr);
}

cairo_surface_t *tz_holder_picture(double k, double scale, int lifted, int *ox, int *oy, int *pw, int *ph)
{
	double pad = ceil(14.0 * k);
	double w = TZ_HOLDER_W_PT * k, h = TZ_HOLDER_H_PT * k;
	*ox = (int)pad;
	*oy = (int)pad;
	*pw = (int)ceil(w + 2 * pad);
	*ph = (int)ceil(h + 2 * pad);
	cairo_surface_t *out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)ceil(*pw * scale),
		(int)ceil(*ph * scale));
	cairo_t *cr = cairo_create(out);
	cairo_scale(cr, scale, scale);
	cairo_translate(cr, pad, pad);
	/* the box's shadow on the desk: it stands a finger's breadth high */
	for (int i = 6; i >= 1; i--) {
		double sp = i * 1.6 * k;
		cairo_rectangle(cr, 2.0 * k - sp * 0.4, 3.5 * k - sp * 0.4, w + sp * 0.8, h + sp * 0.8);
		cairo_set_source_rgba(cr, 0.06, 0.03, 0.01, 0.07);
		cairo_fill(cr);
	}
	/* the box: its rim, and inside it the floor a shade darker, in its own shadow */
	kiri(cr, 0, 0, w, h, k, 0x9e3779b9u, 0.86);
	double wl = HB_WALL * k;
	kiri(cr, wl, wl, w - 2 * wl, h - 2 * wl, k, 0x7f4a7c15u, 0.62);
	cairo_rectangle(cr, wl, wl, w - 2 * wl, h - 2 * wl);
	cairo_set_source_rgba(cr, 0.05, 0.03, 0.01, 0.35);
	cairo_set_line_width(cr, 1.4 * k);
	cairo_stroke(cr);
	cairo_rectangle(cr, 0.5, 0.5, w - 1.0, h - 1.0);
	cairo_set_source_rgba(cr, 0.25, 0.19, 0.12, 0.55);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	/* the blank strips, each lying a little lower than the one under it,
	 * so that every dye shows at the top */
	double sw = TZ_W_PT * k, sx = HB_STRIP_X * k;
	/* (inside the walls: none of them is seen past the box's rim) */
	cairo_save(cr);
	cairo_rectangle(cr, wl, wl, w - 2 * wl, h - 2 * wl);
	cairo_clip(cr);
	for (int c = 0; c < TZ_COLOURS; c++) {
		const struct tz_dye *d = tz_palette(c);
		double sy = (HB_FIRST_Y + HB_STEP * c) * k;
		double sh = h - wl - sy + 2.0 * k;
		/* not quite square in the box, nor quite on top of each other */
		double jx = (double)((c * 37) % 5 - 2) * 0.9 * k, rot = (double)((c * 53) % 7 - 3) * 0.0045;
		/* lifted: its end up off the one under it, nearer the eye, its shadow further and softer */
		double up = c == lifted ? 4.5 * k : 0.0;
		cairo_save(cr);
		cairo_translate(cr, sx + jx + sw * 0.5, sy - up);
		cairo_rotate(cr, rot);
		cairo_translate(cr, -sw * 0.5, 0);
		/* each lies on the last: its own thin shadow along its end */
		if (up > 0.0) {
			for (int i = 3; i >= 1; i--) {
				cairo_rectangle(cr, -0.4 * k * i, -0.6 * k - 1.3 * k * i, sw + 0.8 * k * i, 2.4 * k + 1.3 * k * i);
				cairo_set_source_rgba(cr, 0.05, 0.03, 0.01, 0.13);
				cairo_fill(cr);
			}
		}
		cairo_rectangle(cr, 0, -0.6 * k, sw, 2.4 * k);
		cairo_set_source_rgba(cr, 0.05, 0.03, 0.01, 0.30);
		cairo_fill(cr);
		cairo_rectangle(cr, 0, 0, sw, sh);
		cairo_clip(cr);
		edge_path(cr, sw, sh + 20 * k, 900u + (unsigned)c);
		cairo_set_source_rgb(cr, d->paper[0], d->paper[1], d->paper[2]);
		cairo_fill(cr);
		fibres(cr, sw, sh, d, 900u + (unsigned)c, k);
		cairo_move_to(cr, 0, 0.4 * k);
		cairo_line_to(cr, sw, 0.4 * k);
		cairo_set_source_rgba(cr, d->edge[0], d->edge[1], d->edge[2], 0.9);
		cairo_set_line_width(cr, 0.8 * k);
		cairo_stroke(cr);
		if (up > 0.0) {
			/* the raised end catches the light */
			cairo_move_to(cr, 0, 0.9 * k);
			cairo_line_to(cr, sw, 0.9 * k);
			cairo_set_source_rgba(cr, 1.0, 0.97, 0.90, 0.35);
			cairo_set_line_width(cr, 1.0 * k);
			cairo_stroke(cr);
		}
		cairo_restore(cr);
	}
	cairo_restore(cr);
	/* the lid, slid down in its grooves to show them; a notch for the finger */
	double ly = HB_LID_Y * k, lw = w - 2.0 * 3.0 * k;
	cairo_rectangle(cr, 3.0 * k, ly - 1.0 * k, lw, 3.0 * k);
	cairo_set_source_rgba(cr, 0.05, 0.03, 0.01, 0.40);
	cairo_fill(cr);
	kiri(cr, 3.0 * k, ly, lw, h - ly - 3.0 * k, k, 0x2545f491u, 0.90);
	cairo_rectangle(cr, 3.0 * k + 0.5, ly + 0.5, lw - 1.0, h - ly - 3.0 * k - 1.0);
	cairo_set_source_rgba(cr, 0.25, 0.19, 0.12, 0.45);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	cairo_arc(cr, w * 0.5, ly + 9.0 * k, 5.5 * k, 0, 2 * M_PI);
	cairo_set_source_rgba(cr, 0.30, 0.23, 0.15, 0.55);
	cairo_fill(cr);
	cairo_arc(cr, w * 0.5, ly + 9.0 * k, 5.5 * k, M_PI * 0.15, M_PI * 0.85);
	cairo_set_source_rgba(cr, 0.92, 0.86, 0.74, 0.30);
	cairo_set_line_width(cr, 0.8 * k);
	cairo_stroke(cr);
	/* burnt into the lid, as a maker brands a box: what is in it */
	fonts_find();
	PangoLayout *l = pango_cairo_create_layout(cr);
	PangoContext *c = pango_layout_get_context(l);
	cairo_save(cr);
	cairo_translate(cr, w * 0.5 + 6.5 * k, ly + 24.0 * k);
	cairo_rotate(cr, M_PI / 2.0);
	pango_context_set_base_gravity(c, PANGO_GRAVITY_EAST);
	pango_cairo_update_context(cr, c);
	pango_layout_context_changed(l);
	PangoFontDescription *fd = pango_font_description_new();
	pango_font_description_set_family(fd, g_cjk);
	pango_font_description_set_weight(fd, PANGO_WEIGHT_BOLD);
	pango_font_description_set_absolute_size(fd, 12.0 * k * PANGO_SCALE);
	pango_layout_set_font_description(l, fd);
	pango_font_description_free(fd);
	pango_layout_set_text(l, "短冊", -1);
	pango_cairo_update_layout(cr, l);
	/* not burnt but written: on a slip of the cream washi pasted on the lid (a daisen), in its
	 * own ink, so that it reads (about 7:1 as drawn at 12 px; a brand burnt into night-dark kiri cannot
	 * reach 4.5:1 even in black) */
	{
		const struct tz_dye *slip = tz_palette(TZ_CREAM);
		PangoRectangle ink_r;
		pango_layout_get_pixel_extents(l, &ink_r, NULL);
		/* margins as a mounter leaves them: twice as much above and below the name (along it,
		 * here, as it is turned) as at its sides */
		double px = 6.0 * k, py = 4.0 * k;
		double rx = ink_r.x - px, ry = ink_r.y - py, rw = ink_r.width + 2 * px, rh = ink_r.height + 2 * py;
		/* torn from a sheet, not cut: its edges a little uneven, as the strips' are */
		double kk = fmax(1.0, k);
		cairo_save(cr);
		cairo_translate(cr, rx + 0.8 * k, ry - 0.8 * k);   /* its edge, a hair off the wood */
		cairo_scale(cr, kk, kk);
		edge_path(cr, rw / kk, rh / kk, 77u);
		cairo_restore(cr);
		cairo_set_source_rgba(cr, 0.05, 0.03, 0.01, 0.35);
		cairo_fill(cr);
		cairo_save(cr);
		cairo_translate(cr, rx, ry);
		cairo_scale(cr, kk, kk);
		edge_path(cr, rw / kk, rh / kk, 77u);
		cairo_restore(cr);
		cairo_set_source_rgb(cr, slip->paper[0], slip->paper[1], slip->paper[2]);
		cairo_fill_preserve(cr);
		cairo_save(cr);
		cairo_clip(cr);
		cairo_translate(cr, rx, ry);
		fibres(cr, rw, rh, slip, 77u, k * 0.6);
		cairo_restore(cr);
		cairo_save(cr);
		cairo_translate(cr, rx, ry);
		cairo_scale(cr, kk, kk);
		edge_path(cr, rw / kk, rh / kk, 77u);
		cairo_restore(cr);
		cairo_set_source_rgba(cr, slip->edge[0], slip->edge[1], slip->edge[2], 0.7);
		cairo_set_line_width(cr, 0.5 * k);
		cairo_stroke(cr);
		cairo_set_source_rgb(cr, slip->ink[0], slip->ink[1], slip->ink[2]);
	}
	pango_cairo_show_layout(cr, l);
	cairo_restore(cr);
	(void)c;
	g_object_unref(l);
	cairo_destroy(cr);
	return out;
}

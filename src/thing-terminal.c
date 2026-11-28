/* ================================================================
 * rr/term: a terminal, set in a lacquered box (thing.h, docs/TERMINAL.md).
 *
 * The first of the three shapes in docs/THINGS.md: round a program that knows
 * nothing of it. kitty, foot, alacritty, wezterm, GNOME's terminals: their window
 * lies in a shallow box of black urushi, as a writing box (suzuri-bako) holds its
 * stone, with a thin line of brass where the box meets the screen. On the box's lip
 * above it the seal (端, tan: the terminal's mark), pressed in the theme's
 * vermilion, then the shell's title cut in the brass, and at the far end the mark
 * that closes it.
 *
 * It is drawn in the theme's colours (desk_theme_now: lacquer, brass, accent,
 * paper), once for each size, title and focus -- the desk keeps the picture
 * (wm.c chrome_key) and a terminal's thousand frames a second never paint it.
 * No pictures to lose: it is always ready. shell.conf terminal_style = plain
 * gives the window back to paper (asked again with its next title).
 * ================================================================ */

#include "thing.h"
#include "desk.h"
#include "fonts.h"
#include "term.h"
#include "theme.h"

#include <linux/input-event-codes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* the box: its lip at the top, and its sides; the brass line is in the sides */
enum { TB_T = 30, TB_L = 10, TB_R = 10, TB_B = 12, TB_PAD = 2, TB_SEAL = 16, TB_CLOSE = 26 };
#define TB_RADIUS 7.0

static bool tb_claims(const struct desk_toplevel *view)
{
	return desk_term_style() == DESK_TERM_DESK && !view_has_parent(view)
		&& desk_term_is_terminal(view_program_id(view));
}

static struct desk_rgb shade(struct desk_rgb a, struct desk_rgb b, double k)
{
	return (struct desk_rgb){ a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k };
}

/* c toward to until it reads this well on bg */
static struct desk_rgb tb_readable(struct desk_rgb c, struct desk_rgb bg, struct desk_rgb to, double ratio)
{
	for (double k = 0.0; k <= 1.0001; k += 0.04) {
		struct desk_rgb m = shade(c, to, k);
		if (desk_term_contrast(m, bg) >= ratio) {
			return m;
		}
	}
	return to;
}

static void rgb(cairo_t *cr, struct desk_rgb c, double a)
{
	cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
}

static void rounded(cairo_t *cr, double x, double y, double w, double h, double r)
{
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
	cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
	cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
	cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
	cairo_close_path(cr);
}

/* the title, shortened with an ellipsis to fit in room */
static void tb_title_fit(cairo_t *cr, const char *title, double room, char *out, size_t n)
{
	snprintf(out, n, "%s", title ? title : "");
	cairo_text_extents_t e;
	cairo_text_extents(cr, out, &e);
	if (e.x_advance <= room) {
		return;
	}
	size_t len = strlen(out);
	while (len > 0) {
		do {
			len--;
		} while (len > 0 && ((unsigned char)out[len] & 0xC0) == 0x80);   /* (whole letters) */
		char tryit[512];
		snprintf(tryit, sizeof tryit, "%.*s\xE2\x80\xA6", (int)len, out);
		cairo_text_extents(cr, tryit, &e);
		if (e.x_advance <= room) {
			snprintf(out, n, "%s", tryit);
			return;
		}
	}
	out[0] = '\0';
}

static void tb_paint(cairo_t *cr, struct desk_toplevel *view, double x, double y, double w,
	double h, const char *title, bool focused, bool resting)
{
	(void)view;
	(void)resting;
	const struct desk_theme *t = desk_theme_now();
	/* the screen's colour: the theme's file read once for each theme, not for each picture */
	static struct desk_term_colours tc;
	static unsigned tc_gen;
	static bool tc_have;
	if (!tc_have || tc_gen != desk_theme_gen()) {
		desk_term_colours(t, &tc);
		tc_gen = desk_theme_gen();
		tc_have = true;
	}
	const struct desk_rgb black = { 0, 0, 0 };

	/* urushi, a breath lighter than the theme's lacquer: worn, not new */
	struct desk_rgb body = shade(t->lacquer, t->paper, 0.07);
	struct desk_rgb top = shade(body, t->paper, 0.05);
	struct desk_rgb brass = tb_readable(t->brass, body, t->paper, 4.5);

	/* the box */
	cairo_pattern_t *g = cairo_pattern_create_linear(0, y, 0, y + h);
	cairo_pattern_add_color_stop_rgb(g, 0.0, top.r, top.g, top.b);
	cairo_pattern_add_color_stop_rgb(g, fmin(1.0, 60.0 / fmax(h, 1.0)), body.r, body.g, body.b);
	cairo_pattern_add_color_stop_rgb(g, 1.0, body.r * 0.92, body.g * 0.92, body.b * 0.92);
	rounded(cr, x, y, w, h, TB_RADIUS);
	cairo_set_source(cr, g);
	cairo_fill_preserve(cr);
	cairo_pattern_destroy(g);
	/* its edge: a dark line, and the light along the top of the lip */
	cairo_set_line_width(cr, 1.0);
	rgb(cr, black, 0.55);
	cairo_stroke(cr);
	cairo_move_to(cr, x + TB_RADIUS, y + 1.5);
	cairo_line_to(cr, x + w - TB_RADIUS, y + 1.5);
	rgb(cr, shade(body, t->paper, 0.22), 0.7);
	cairo_stroke(cr);

	/* where the screen is let in: the screen's own colour under it (seen as it is pulled
	 * to a new size), a groove, and the brass line round that */
	double sx = x + TB_L, sy = y + TB_T, sw = w - TB_L - TB_R, sh = h - TB_T - TB_B;
	if (sw > 0 && sh > 0) {
		rgb(cr, tc.background, 1.0);
		cairo_rectangle(cr, sx, sy, sw, sh);
		cairo_fill(cr);
		cairo_set_line_width(cr, 1.0);
		rgb(cr, black, 0.6);
		cairo_rectangle(cr, sx - 0.5, sy - 0.5, sw + 1, sh + 1);
		cairo_stroke(cr);
		rgb(cr, brass, focused ? 0.85 : 0.4);
		rounded(cr, sx - 3.5, sy - 3.5, sw + 7, sh + 7, 2.5);
		cairo_stroke(cr);
	}

	/* the seal: vermilion, its letter left as the paper (a shubun seal), and paler when
	 * the keys are elsewhere, as an old impression is */
	double cy = y + TB_T / 2.0 - 1.0;
	double kx = x + TB_L + 1, ky = cy - TB_SEAL / 2.0;
	struct desk_rgb seal = focused ? t->accent : shade(t->accent, body, 0.45);
	rgb(cr, seal, 1.0);
	rounded(cr, kx, ky, TB_SEAL, TB_SEAL, 2.0);
	cairo_fill(cr);
	const char *mark = "\xE7\xAB\xAF";   /* 端 */
	desk_font_select(cr, DESK_FONT_DISPLAY, mark, true, false);
	cairo_set_font_size(cr, 12.0);
	cairo_text_extents_t e;
	cairo_text_extents(cr, mark, &e);
	rgb(cr, shade(t->paper, seal, focused ? 0.0 : 0.25), 1.0);
	cairo_move_to(cr, kx + (TB_SEAL - e.width) / 2.0 - e.x_bearing,
		ky + (TB_SEAL - e.height) / 2.0 - e.y_bearing);
	cairo_show_text(cr, mark);

	/* the title, printed in the brass as the sheets' headings are in ink (the print face:
	 * mincho for Japanese) */
	double tx = kx + TB_SEAL + 10;
	double room = x + w - TB_R - TB_CLOSE - 8 - tx;
	if (room > 20) {
		desk_font_select(cr, DESK_FONT_PRINT, title, false, false);
		cairo_set_font_size(cr, 13.0);
		char fit[512];
		tb_title_fit(cr, title, room, fit, sizeof fit);
		struct desk_rgb ink = focused ? brass
			: tb_readable(shade(brass, body, 0.35), body, brass, 4.5);
		cairo_font_extents_t fe;
		cairo_font_extents(cr, &fe);
		rgb(cr, ink, 1.0);
		cairo_move_to(cr, round(tx), round(cy + (fe.ascent - fe.descent) / 2.0));
		cairo_show_text(cr, fit);
	}

	/* the close: a small cross in the brass at the lip's end */
	double cx = x + w - TB_R - TB_CLOSE / 2.0;
	cairo_set_line_width(cr, 1.5);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	rgb(cr, focused ? brass : shade(brass, body, 0.3), 1.0);
	cairo_move_to(cr, cx - 4, cy - 4);
	cairo_line_to(cr, cx + 4, cy + 4);
	cairo_move_to(cr, cx + 4, cy - 4);
	cairo_line_to(cr, cx - 4, cy + 4);
	cairo_stroke(cr);
}

static bool tb_on_close(struct desk_toplevel *view, double lx, double ly)
{
	double w = view_w(view);
	return ly >= 2 && ly < TB_T && lx >= w - TB_R - TB_CLOSE - 2 && lx < w - 2;
}

static void tb_press(struct desk_toplevel *view, struct wlr_surface *surface,
	struct wlr_pointer_button_event *event)
{
	if (surface) {
		view_pass_press(view, event);   /* on the screen: the program's */
		return;
	}
	if (event->button != BTN_LEFT) {
		return;
	}
	struct desk_server *server = view_server(view);
	struct wlr_cursor *cursor = desk_cursor(server);
	struct wlr_scene_tree *tree = view_tree(view);
	if (!tree) {
		return;
	}
	double lx = cursor->x - tree->node.x, ly = cursor->y - tree->node.y;
	focus_toplevel(view);
	if (tb_on_close(view, lx, ly)) {
		view_close(view);
		return;
	}
	unsigned edges = (unsigned)desk_frame_resize_edges(lx, ly, view_w(view), view_h(view));
	if (edges) {
		view_begin_resize(view, edges);
	} else {
		view_begin_move(view);
	}
}

/* desk-ctl do terminal: how terminals are, and which are in a box */
static bool tb_ctl(struct desk_server *server, const char *args, FILE *out);

const struct desk_thing desk_thing_terminal = {
	.name = "terminal",
	.claims = tb_claims,
	.by_title = true,   /* (asked again with each new title: terminal_style changed is seen) */
	.no = THING_NO_FOLD | THING_NO_CORNER | THING_NO_CRUMPLE | THING_NO_CREASES,
	.frame_always = true,
	.tiles = true,   /* (laid in the tiling as paper is) */
	.inset_l = TB_L,
	.inset_t = TB_T,
	.inset_r = TB_R,
	.inset_b = TB_B,
	.pad = TB_PAD,
	.paint = tb_paint,
	.press = tb_press,
	.shadow_amount = 0.8,
	.ctl_word = "terminal",
	.ctl = tb_ctl,
};

static bool tb_ctl(struct desk_server *server, const char *args, FILE *out)
{
	(void)args;
	const char *kc = desk_term_kitty_conf();
	fprintf(out, "style %s\ntheme %s\nkitty %s\n",
		desk_term_style() == DESK_TERM_DESK ? "desk" : "plain",
		desk_term_theme_on() ? "yes" : "no", kc ? kc : "none");
	for (struct desk_toplevel *v = view_next(server, NULL); v; v = view_next(server, v)) {
		const char *id = view_program_id(v);
		if (desk_term_is_terminal(id)) {
			fprintf(out, "window %s %dx%d %s\n", id, view_w(v), view_h(v),
				view_is(v, &desk_thing_terminal) && view_thing(v) ? "boxed" : "paper");
		}
	}
	fputs("ok\n", out);
	return true;
}

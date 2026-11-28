/* Red Ronin: the study's system tools, drawn in one language.
 *
 * Every tool is paper laid down for a moment: words are printed on washi,
 * a choice that needs a tray sits on black lacquer, hints are printed in
 * brass, and the one thing that must not be missed -- a confirmation, the
 * window you were on, a recording -- carries the vermilion hanko. There is
 * one face (the desk's mincho, DESK_FONT_PRINT), one scale and one way of
 * coming and going (tools.h). docs/redronin/TOOLS.md is the design; this is
 * the drawing and the state, and wm.c puts it on the screen. */

#include "tools.h"
#include "fonts.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <xkbcommon/xkbcommon-keysyms.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- the palette ---------------------------------------------------- */

#define HEX(v) { ((v) >> 16 & 0xff) / 255.0, ((v) >> 8 & 0xff) / 255.0, ((v) & 0xff) / 255.0 }

/* Ronin Night: the night study's own colours. The washi is the bone of the
 * desk's sheets, warmed; the sumi is the brush's; the vermilion is the
 * seal's crimson taken a step darker, so that it holds text at 4.5:1. */
static const struct desk_palette RONIN_NIGHT = {
	.name = "ronin-night",
	.washi = HEX(0xF2EDE3),
	.washi_edge = HEX(0xD9D0C1),
	.sumi = HEX(0x1E1914),
	.sumi_soft = HEX(0x5A5047),
	.vermilion = HEX(0xB5121B),
	.lacquer = HEX(0x17110E),
	.brass = HEX(0xC9A66B),
	.brass_ink = HEX(0x6E5226),
	.shade = HEX(0x0A0A0D),
};
static struct desk_palette g_pal = RONIN_NIGHT;

const struct desk_palette *desk_palette(void)
{
	return &g_pal;
}

void desk_palette_set(const struct desk_palette *p)
{
	g_pal = p ? *p : RONIN_NIGHT;
}

static double lin(double c)
{
	return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

double desk_contrast(const double a[3], const double b[3])
{
	double la = 0.2126 * lin(a[0]) + 0.7152 * lin(a[1]) + 0.0722 * lin(a[2]);
	double lb = 0.2126 * lin(b[0]) + 0.7152 * lin(b[1]) + 0.0722 * lin(b[2]);
	double hi = fmax(la, lb), lo = fmin(la, lb);
	return (hi + 0.05) / (lo + 0.05);
}

double tools_ease_out(double t)
{
	if (t <= 0.0) {
		return 0.0;
	}
	if (t >= 1.0) {
		return 1.0;
	}
	return 1.0 - pow(2.0, -10.0 * t);
}

/* ---- the type scale and spacing (points) ------------------------------
 * A 1.25 step from the caption: hint 10.5, body 13, lead 16.5, title 20.5;
 * the power slips' characters 30. Spacing on a 4-point grid. */
#define T_HINT 10.5
#define T_BODY 13.0
#define T_LEAD 16.5
#define T_TITLE 20.5
#define T_GLYPH 30.0
/* the hint size in pixels: never under 11.5 px, where a point is about a
 * pixel (1366x768) and 10.5 px of a mincho's hairlines would be lost */
#define T_HINT_MIN_PX 11.5
static double hint_px(double pt)
{
	return fmax(T_HINT * pt, T_HINT_MIN_PX);
}

/* ---- drawing helpers -------------------------------------------------- */

static void ink(cairo_t *cr, const double c[3], double a)
{
	cairo_set_source_rgba(cr, c[0], c[1], c[2], a);
}

static void rrect(cairo_t *cr, double x, double y, double w, double h, double r)
{
	r = fmin(r, fmin(w, h) * 0.5);
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
	cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
	cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
	cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
	cairo_close_path(cr);
}

static void face(cairo_t *cr, const char *text, double size, bool bold)
{
	desk_font_select(cr, DESK_FONT_PRINT, text, bold, false);
	cairo_set_font_size(cr, size);
}

static double text_w(cairo_t *cr, const char *text, double size, bool bold)
{
	face(cr, text, size, bold);
	cairo_text_extents_t e;
	cairo_text_extents(cr, text, &e);
	return e.x_advance;
}

/* text cut to max_w (whole UTF-8 letters, an ellipsis after) */
static void fit(cairo_t *cr, const char *text, double size, bool bold, double max_w, char *out,
	size_t n)
{
	snprintf(out, n, "%s", text ? text : "");
	if (max_w <= 0.0 || text_w(cr, out, size, bold) <= max_w) {
		return;
	}
	size_t len = strlen(out);
	while (len > 0) {
		do {
			len--;
		} while (len > 0 && ((unsigned char)out[len] & 0xC0) == 0x80);
		char tmp[512];
		snprintf(tmp, sizeof tmp, "%.*s\xE2\x80\xA6", (int)len, out);
		if (text_w(cr, tmp, size, bold) <= max_w) {
			snprintf(out, n, "%s", tmp);
			return;
		}
	}
	snprintf(out, n, "\xE2\x80\xA6");
}

/* align: -1 left of x, 0 centred on x, 1 right of x (ending at x) */
static double text_at(cairo_t *cr, const char *text, double x, double y, double size,
	bool bold, const double c[3], double a, int align, double max_w)
{
	char s[512];
	fit(cr, text, size, bold, max_w, s, sizeof s);
	double w = text_w(cr, s, size, bold);
	double x0 = align < 0 ? x : align == 0 ? x - w * 0.5 : x - w;
	ink(cr, c, a);
	cairo_move_to(cr, round(x0), round(y));
	cairo_show_text(cr, s);
	return w;
}

/* A soft shadow under a sheet: offset down, its edge blurred by stacking
 * rings (cairo has no blur). */
static void shadow(cairo_t *cr, double x, double y, double w, double h, double r, double dy,
	double blur, double alpha)
{
	const int K = 12;
	for (int i = K; i >= 1; i--) {
		double g = blur * i / K;
		rrect(cr, x - g * 0.5, y + dy - g * 0.5, w + g, h + g, r + g * 0.5);
		cairo_set_source_rgba(cr, 0, 0, 0, alpha / K * 1.6 * (1.0 - (double)(i - 1) / K));
		cairo_fill(cr);
	}
}

static uint32_t lcg(uint32_t *s)
{
	*s = *s * 1664525u + 1013904223u;
	return *s >> 8;
}

static double rnd(uint32_t *s)
{
	return (lcg(s) & 0xffff) / 65535.0;
}

/* Washi: the paper, and its fibres -- faint enough to leave the ink's
 * contrast as the palette has it. */
static void washi(cairo_t *cr, double x, double y, double w, double h, double r, double pt,
	uint32_t seed)
{
	const struct desk_palette *p = desk_palette();
	rrect(cr, x, y, w, h, r);
	ink(cr, p->washi, 1.0);
	cairo_fill_preserve(cr);
	cairo_save(cr);
	cairo_clip(cr);
	uint32_t s = seed ? seed : 0x9E3779B9u;
	int n = (int)(w * h / (pt * pt) / 260.0);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	for (int i = 0; i < n; i++) {
		double fx = x + rnd(&s) * w, fy = y + rnd(&s) * h;
		double len = (3.0 + rnd(&s) * 12.0) * pt, ang = rnd(&s) * M_PI;
		double bend = (rnd(&s) - 0.5) * len * 0.6;
		cairo_move_to(cr, fx, fy);
		cairo_curve_to(cr, fx + cos(ang) * len * 0.33 - sin(ang) * bend,
			fy + sin(ang) * len * 0.33 + cos(ang) * bend,
			fx + cos(ang) * len * 0.66 - sin(ang) * bend,
			fy + sin(ang) * len * 0.66 + cos(ang) * bend,
			fx + cos(ang) * len, fy + sin(ang) * len);
		cairo_set_line_width(cr, (0.3 + rnd(&s) * 0.35) * pt);
		if (i % 3 == 0) {
			ink(cr, p->washi_edge, 0.55);
		} else {
			ink(cr, p->sumi, 0.025 + rnd(&s) * 0.02);
		}
		cairo_stroke(cr);
	}
	cairo_restore(cr);
	/* the cut edge: a hair darker than the paper */
	rrect(cr, x + 0.5, y + 0.5, w - 1.0, h - 1.0, r);
	ink(cr, p->washi_edge, 0.9);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
}

/* Black lacquer, its rim catching the lamp along the top in brass. */
static void lacquer(cairo_t *cr, double x, double y, double w, double h, double r, double pt)
{
	const struct desk_palette *p = desk_palette();
	rrect(cr, x, y, w, h, r);
	ink(cr, p->lacquer, 0.97);
	cairo_fill(cr);
	rrect(cr, x + 0.5, y + 0.5, w - 1.0, h - 1.0, r);
	ink(cr, p->brass, 0.22);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	cairo_move_to(cr, x + r, y + 1.5);
	cairo_line_to(cr, x + w - r, y + 1.5);
	ink(cr, p->brass, 0.30);
	cairo_set_line_width(cr, fmax(1.0, 0.8 * pt));
	cairo_stroke(cr);
}

/* The hanko: a vermilion square, its ink not quite even, the character cut
 * out of it in the paper's colour. outline: only its edge (waiting). */
static void seal(cairo_t *cr, double cx, double cy, double size, const char *glyph, double rot,
	bool outline, double pt)
{
	const struct desk_palette *p = desk_palette();
	cairo_save(cr);
	cairo_translate(cr, cx, cy);
	cairo_rotate(cr, rot);
	double h = size * 0.5;
	if (outline) {
		rrect(cr, -h, -h, size, size, size * 0.06);
		ink(cr, p->vermilion, 1.0);
		cairo_set_line_width(cr, fmax(1.5, 1.6 * pt));
		cairo_stroke(cr);
		cairo_restore(cr);
		return;
	}
	rrect(cr, -h, -h, size, size, size * 0.06);
	ink(cr, p->vermilion, 1.0);
	cairo_fill(cr);
	/* the character, in the paper */
	double fs = size * 0.62;
	face(cr, glyph, fs, true);
	cairo_text_extents_t e;
	cairo_text_extents(cr, glyph, &e);
	ink(cr, p->washi, 1.0);
	cairo_move_to(cr, -e.x_bearing - e.width * 0.5, -e.y_bearing - e.height * 0.5);
	cairo_show_text(cr, glyph);
	/* where the ink did not take: specks of paper, the same every time */
	uint32_t s = 0x51E7u;
	for (const char *g = glyph; *g; g++) {
		s = s * 31u + (unsigned char)*g;
	}
	for (int i = 0; i < 26; i++) {
		double ex = (rnd(&s) - 0.5) * size, ey = (rnd(&s) - 0.5) * size;
		double er = (0.25 + rnd(&s) * 0.6) * pt;
		cairo_arc(cr, ex, ey, er, 0, 2 * M_PI);
		ink(cr, p->washi, 0.22 + rnd(&s) * 0.2);
		cairo_fill(cr);
	}
	cairo_restore(cr);
}

/* ---- the power tray ---------------------------------------------------- */

#define PW_PAD 20.0
#define PW_TW 104.0
#define PW_TH 128.0
#define PW_GAP 12.0
#define PW_FOOT 36.0
#define PW_SEAL 52.0

static const struct {
	const char *glyph, *label, *key, *verb, *name;
} PW[TOOLS_PW_N] = {
	[TOOLS_PW_LOCK] = { "\xE9\x8C\xA0", "Lock", "L", "lock", "lock" },               /* 錠 */
	[TOOLS_PW_LOGOUT] = { "\xE9\x80\x80", "Log out", "O", "log out", "logout" },     /* 退 */
	[TOOLS_PW_SUSPEND] = { "\xE7\x9C\xA0", "Suspend", "S", "suspend", "suspend" },  /* 眠 */
	[TOOLS_PW_REBOOT] = { "\xE5\x86\x8D", "Restart", "R", "restart", "reboot" },    /* 再 */
	[TOOLS_PW_POWEROFF] = { "\xE7\xB5\x82", "Power off", "P", "power off", "poweroff" }, /* 終 */
};

bool tools_power_destructive(int c)
{
	return c == TOOLS_PW_LOGOUT || c == TOOLS_PW_REBOOT || c == TOOLS_PW_POWEROFF;
}

bool tools_power_confirmed(int c)
{
	return tools_power_destructive(c) || c == TOOLS_PW_SUSPEND;
}

const char *tools_power_name(int c)
{
	return c >= 0 && c < TOOLS_PW_N ? PW[c].name : "?";
}

void tools_power_init(struct tools_power_state *s)
{
	memset(s, 0, sizeof *s);
	s->sel = TOOLS_PW_LOCK;
	s->armed = -1;
	s->stamped = -1;
}

enum tools_res tools_power_press(struct tools_power_state *s, int idx, double now, int *chosen)
{
	if (s->stamped >= 0 || idx < 0 || idx >= TOOLS_PW_N) {
		return TOOLS_KEEP;
	}
	s->sel = idx;
	if (!tools_power_confirmed(idx)) {
		*chosen = idx;
		return TOOLS_CHOSEN;
	}
	if (s->armed == idx && now - s->armed_at < TOOLS_ARM_GAP_S) {
		return TOOLS_KEEP;   /* a double click or a key's bounce: the same press */
	}
	if (s->armed == idx && now - s->armed_at < TOOLS_ARM_S) {
		s->stamped = idx;
		s->stamped_at = now;
		s->armed = -1;
		*chosen = idx;
		return TOOLS_STAMPED;
	}
	s->armed = idx;
	s->armed_at = now;
	s->armed_by = TOOLS_BY_POINTER;
	return TOOLS_REDRAW;
}

enum tools_res tools_power_key(struct tools_power_state *s, uint32_t sym, double now,
	int *chosen)
{
	if (s->stamped >= 0) {
		return TOOLS_KEEP;   /* it is being done: nothing takes it back now */
	}
	int step = 0;
	switch (sym) {
	case XKB_KEY_Escape:
		return TOOLS_CANCEL;
	case XKB_KEY_Left:
	case XKB_KEY_ISO_Left_Tab:
	case XKB_KEY_KP_Left:
		step = -1;
		break;
	case XKB_KEY_Right:
	case XKB_KEY_Tab:
	case XKB_KEY_KP_Right:
		step = 1;
		break;
	case XKB_KEY_Home:
		s->sel = 0;
		s->armed = -1;
		return TOOLS_REDRAW;
	case XKB_KEY_End:
		s->sel = TOOLS_PW_N - 1;
		s->armed = -1;
		return TOOLS_REDRAW;
	case XKB_KEY_Return:
	case XKB_KEY_KP_Enter:
	case XKB_KEY_space: {
		enum tools_res r = tools_power_press(s, s->sel, now, chosen);
		if (r == TOOLS_REDRAW && s->armed >= 0) {
			s->armed_by = TOOLS_BY_ENTER;
		}
		return r;
	}
	default: {
		uint32_t lower = sym >= XKB_KEY_A && sym <= XKB_KEY_Z ? sym + 32 : sym;
		for (int i = 0; i < TOOLS_PW_N; i++) {
			if (lower == (uint32_t)tolower((unsigned char)PW[i].key[0])) {
				if (s->armed >= 0 && s->armed != i) {
					s->armed = -1;
				}
				enum tools_res r = tools_power_press(s, i, now, chosen);
				if (r == TOOLS_REDRAW && s->armed >= 0) {
					s->armed_by = TOOLS_BY_LETTER;
				}
				return r;
			}
		}
		return TOOLS_KEEP;
	}
	}
	s->sel = (s->sel + step + TOOLS_PW_N) % TOOLS_PW_N;
	s->armed = -1;   /* moving away is not the second press */
	return TOOLS_REDRAW;
}

enum tools_res tools_power_tick(struct tools_power_state *s, double now)
{
	if (s->armed >= 0 && now - s->armed_at >= TOOLS_ARM_S) {
		s->armed = -1;
		return TOOLS_REDRAW;
	}
	return TOOLS_KEEP;
}

void tools_power_size(double pt, int *w, int *h)
{
	*w = (int)ceil((PW_PAD * 2 + PW_TW * TOOLS_PW_N + PW_GAP * (TOOLS_PW_N - 1)) * pt);
	*h = (int)ceil((PW_PAD + PW_TH + PW_FOOT) * pt);
}

static void pw_tile(int i, double pt, double *x, double *y)
{
	*x = (PW_PAD + i * (PW_TW + PW_GAP)) * pt;
	*y = PW_PAD * pt;
}

int tools_power_hit(double pt, double x, double y)
{
	int w, h;
	tools_power_size(pt, &w, &h);
	if (x < 0 || y < 0 || x >= w || y >= h) {
		return -2;
	}
	for (int i = 0; i < TOOLS_PW_N; i++) {
		double tx, ty;
		pw_tile(i, pt, &tx, &ty);
		if (x >= tx && x < tx + PW_TW * pt && y >= ty && y < ty + PW_TH * pt) {
			return i;
		}
	}
	return -1;
}

void tools_seal_size(double pt, int *size)
{
	*size = (int)ceil(PW_SEAL * pt * 1.25);
}

void tools_power_seal_at(double pt, int c, double *cx, double *cy)
{
	double tx, ty;
	pw_tile(c, pt, &tx, &ty);
	*cx = tx + PW_TW * pt * 0.5;
	*cy = ty + 48.0 * pt;
}

void tools_power_seal_draw(cairo_t *cr, double pt, int c)
{
	int size;
	tools_seal_size(pt, &size);
	seal(cr, size * 0.5, size * 0.5, PW_SEAL * pt, PW[c].glyph, -0.06, false, pt);
}

void tools_power_draw(cairo_t *cr, double pt, const struct tools_power_state *s)
{
	const struct desk_palette *p = desk_palette();
	int w, h;
	tools_power_size(pt, &w, &h);
	lacquer(cr, 0, 0, w, h, 6.0 * pt, pt);
	for (int i = 0; i < TOOLS_PW_N; i++) {
		double tx, ty, tw = PW_TW * pt, th = PW_TH * pt;
		pw_tile(i, pt, &tx, &ty);
		shadow(cr, tx, ty, tw, th, 1.5 * pt, 2.0 * pt, 6.0 * pt, 0.5);
		washi(cr, tx, ty, tw, th, 1.5 * pt, pt, 0x1000u + (uint32_t)i * 7919u);
		double cx = tx + tw * 0.5;
		bool armed = s->armed == i, stamped = s->stamped == i;
		if (i == s->sel) {
			/* the one chosen: framed in ink, as a brush would box it */
			rrect(cr, tx + 5.0 * pt, ty + 5.0 * pt, tw - 10.0 * pt, th - 10.0 * pt, 1.0 * pt);
			ink(cr, p->sumi, 1.0);
			cairo_set_line_width(cr, 1.5 * pt);
			cairo_stroke(cr);
		}
		/* its key, in brass ink, in the corner */
		text_at(cr, PW[i].key, tx + tw - 12.0 * pt, ty + 22.0 * pt, hint_px(pt), true,
			p->brass_ink, 1.0, 1, 0);
		if (armed) {
			/* waiting for the second press: the seal's outline, ready */
			seal(cr, cx, ty + 48.0 * pt, PW_SEAL * pt, PW[i].glyph, -0.06, true, pt);
		}
		if (!stamped) {
			face(cr, PW[i].glyph, T_GLYPH * pt, false);
			cairo_text_extents_t e;
			cairo_text_extents(cr, PW[i].glyph, &e);
			ink(cr, armed ? p->vermilion : p->sumi, 1.0);
			cairo_move_to(cr, cx - e.x_bearing - e.width * 0.5,
				ty + 48.0 * pt - e.y_bearing - e.height * 0.5);
			cairo_show_text(cr, PW[i].glyph);
		}
		text_at(cr, PW[i].label, cx, ty + 96.0 * pt, T_BODY * pt, i == s->sel, p->sumi, 1.0, 0,
			tw - 12.0 * pt);
		if (armed) {
			text_at(cr, "press again", cx, ty + 114.0 * pt, hint_px(pt), false, p->vermilion, 1.0,
				0, tw - 10.0 * pt);
		}
	}
	/* the hints, printed on the tray in brass */
	char hint[160];
	int a = s->stamped >= 0 ? s->stamped : s->armed;
	if (s->stamped >= 0) {
		snprintf(hint, sizeof hint, "Sealed. %c%s now.", toupper((unsigned char)PW[a].verb[0]),
			PW[a].verb + 1);
	} else if (a >= 0) {
		/* the second press asked for as the first was made */
		char again[24];
		if (s->armed_by == TOOLS_BY_LETTER) {
			snprintf(again, sizeof again, "%s or Enter again", PW[a].key);
		} else {
			snprintf(again, sizeof again, "%s",
				s->armed_by == TOOLS_BY_POINTER ? "Click again" : "Enter again");
		}
		snprintf(hint, sizeof hint, "%s to %s    \xC2\xB7    Esc keeps you here", again,
			PW[a].verb);
	} else {
		snprintf(hint, sizeof hint,
			"\xE2\x86\x90 \xE2\x86\x92  choose        Enter  select        Esc  cancel");
	}
	text_at(cr, hint, w * 0.5, h - 14.0 * pt, hint_px(pt), false, p->brass, 1.0, 0,
		w - 2 * PW_PAD * pt);
}

/* ---- the key scroll ---------------------------------------------------- */

static const struct {
	const char *glyph, *name;
} GROUPS[TOOLS_G_N] = {
	[TOOLS_G_WINDOWS] = { "\xE7\xAA\x93", "Windows" },        /* 窓 */
	[TOOLS_G_TILING] = { "\xE4\xB8\xA6", "Tiling" },          /* 並 */
	[TOOLS_G_WORKSPACES] = { "\xE6\xAE\xB5", "Workspaces" },  /* 段 */
	[TOOLS_G_SCREENS] = { "\xE9\x9D\xA2", "Screens" },        /* 面 */
	[TOOLS_G_PROGRAMS] = { "\xE5\x85\xB7", "Programs" },      /* 具 */
	[TOOLS_G_SYSTEM] = { "\xE7\xB3\xBB", "System" },          /* 系 */
};

const char *tools_group_name(int g)
{
	return g >= 0 && g < TOOLS_G_N ? GROUPS[g].name : "?";
}

/* A key's name as printed on the key. */
static void key_name(const char *k, char *out, size_t n)
{
	static const char *const MAP[][2] = {
		{ "Return", "Enter" }, { "Escape", "Esc" }, { "slash", "/" }, { "minus", "-" },
		{ "equal", "=" }, { "grave", "`" }, { "Left", "\xE2\x86\x90" },
		{ "Right", "\xE2\x86\x92" }, { "Up", "\xE2\x86\x91" }, { "Down", "\xE2\x86\x93" },
		{ "space", "Space" }, { "Tab", "Tab" }, { "comma", "," }, { "period", "." },
		{ "semicolon", ";" }, { "apostrophe", "'" }, { "bracketleft", "[" },
		{ "bracketright", "]" }, { "backslash", "\\" }, { "Print", "Print" },
		{ "Delete", "Del" }, { "BackSpace", "Backspace" },
	};
	for (size_t i = 0; i < sizeof MAP / sizeof MAP[0]; i++) {
		if (!strcmp(k, MAP[i][0])) {
			snprintf(out, n, "%s", MAP[i][1]);
			return;
		}
	}
	if (!strncmp(k, "XF86", 4)) {
		k += 4;
	}
	snprintf(out, n, "%s", k);
	if (out[0] && !out[1]) {
		out[0] = (char)toupper((unsigned char)out[0]);
	}
}

/* "SUPER+SHIFT+Return" as "Super + Shift + Enter"; key_out, the key alone */
static void combo_print(const char *combo, char *out, size_t n, char *mods_out, size_t mn,
	char *key_out, size_t kn)
{
	char buf[128];
	snprintf(buf, sizeof buf, "%s", combo);
	out[0] = mods_out[0] = key_out[0] = '\0';
	char *parts[8];
	int np = 0;
	for (char *t = strtok(buf, "+"); t && np < 8; t = strtok(NULL, "+")) {
		parts[np++] = t;
	}
	size_t o = 0;
	for (int i = 0; i < np; i++) {
		char word[48];
		if (i < np - 1) {
			const char *m = !strcmp(parts[i], "SUPER") ? "Super" : !strcmp(parts[i], "CTRL")
				? "Ctrl" : !strcmp(parts[i], "ALT") ? "Alt" : !strcmp(parts[i], "SHIFT")
				? "Shift" : parts[i];
			snprintf(word, sizeof word, "%s", m);
			size_t mo = strlen(mods_out);
			snprintf(mods_out + mo, mn - mo, "%s%s", mo ? "+" : "", parts[i]);
		} else {
			key_name(parts[i], word, sizeof word);
			snprintf(key_out, kn, "%s", parts[i]);
		}
		o += (size_t)snprintf(out + o, o < n ? n - o : 0, "%s%s", i ? " + " : "", word);
		if (o >= n) {
			break;
		}
	}
}

static const char *dir_word(const char *d)
{
	return !strcmp(d, "left") ? "left" : !strcmp(d, "right") ? "right" : !strcmp(d, "up")
		? "up" : !strcmp(d, "down") ? "down" : d;
}

/* What a bind does, in a few plain words; and which group it is in. */
static int describe(const char *act, char *out, size_t n)
{
	char verb[48] = "", a1[96] = "", a2[96] = "";
	sscanf(act, "%47s %95s %95s", verb, a1, a2);
	const char *rest = act + strlen(verb);
	while (*rest == ' ') {
		rest++;
	}
	static const struct {
		const char *verb, *words;
		int g;
	} SIMPLE[] = {
		{ "close", "Close the window", TOOLS_G_WINDOWS },
		{ "fullscreen", "Full screen", TOOLS_G_WINDOWS },
		{ "maximize", "Open out, or back", TOOLS_G_WINDOWS },
		{ "fold", "Fold away, or open", TOOLS_G_WINDOWS },
		{ "float", "Float, or back into the tiling", TOOLS_G_WINDOWS },
		{ "pin", "Pin to every workspace", TOOLS_G_WINDOWS },
		{ "center", "Centre the window", TOOLS_G_WINDOWS },
		{ "promote", "Make it the master", TOOLS_G_TILING },
		{ "split", "Turn the split a quarter", TOOLS_G_TILING },
		/* rr/tile2: the window keys, in words */
		{ "pseudo", "Pseudotile (its own size in its tile)", TOOLS_G_TILING },
		{ "togglegroup", "Make a group, or undo it", TOOLS_G_TILING },
		{ "moveoutofgroup", "Out of the group", TOOLS_G_TILING },
		{ "lockactivegroup", "Lock the group, or unlock", TOOLS_G_TILING },
		{ "lockgroups", "Lock every group, or unlock", TOOLS_G_TILING },
		{ "fakefullscreen", "Full screen, inside its tile", TOOLS_G_WINDOWS },
		{ "minimize", "Put by (the scratchpad)", TOOLS_G_WINDOWS },
		{ "restorelast", "The last put by, back", TOOLS_G_WINDOWS },
		{ "bringactivetotop", "Over the others", TOOLS_G_WINDOWS },
		{ "focuscurrentorlast", "The window before", TOOLS_G_WINDOWS },
		{ "togglespecial", "The scratchpad, down or up", TOOLS_G_WORKSPACES },
		/* (rr/integrate: the rest of the tiling's keys, in words, not their names) */
		{ "addmaster", "One master more", TOOLS_G_TILING },
		{ "removemaster", "One master fewer", TOOLS_G_TILING },
		{ "balance", "Even the tiles out", TOOLS_G_TILING },
		{ "focusurgentorlast", "The window asking, or the one before", TOOLS_G_WINDOWS },
		{ "terminal", "Terminal", TOOLS_G_PROGRAMS },
		{ "browser", "Browser", TOOLS_G_PROGRAMS },
		{ "files", "Files", TOOLS_G_PROGRAMS },
		{ "editor", "Text editor", TOOLS_G_PROGRAMS },
		{ "launcher", "Launcher", TOOLS_G_PROGRAMS },
		{ "shelf", "Every program (the bookcase)", TOOLS_G_PROGRAMS },
		{ "drawer", "The drawer", TOOLS_G_PROGRAMS },
		{ "console", "Control Panel", TOOLS_G_SYSTEM },
		{ "post", "Notices (the post box)", TOOLS_G_SYSTEM },
		{ "settings", "Settings", TOOLS_G_SYSTEM },   /* rr/settings */
		{ "workstation", "The workstation, in or out", TOOLS_G_PROGRAMS },   /* rr/workstation */
		{ "lock", "Lock the screen", TOOLS_G_SYSTEM },
		{ "logout", "Log out", TOOLS_G_SYSTEM },
		{ "power", "Power menu", TOOLS_G_SYSTEM },
		{ "suspend", "Suspend", TOOLS_G_SYSTEM },
		{ "reboot", "Restart", TOOLS_G_SYSTEM },
		{ "poweroff", "Power off", TOOLS_G_SYSTEM },
		{ "snip", "Screenshot", TOOLS_G_SYSTEM },
		{ "clipboard", "Clipboard", TOOLS_G_SYSTEM },
		{ "switcher", "Switch windows", TOOLS_G_WINDOWS },
		{ "reload", "Read shell.conf again", TOOLS_G_SYSTEM },
		{ "window", "Open or shut the shoji window", TOOLS_G_SYSTEM },
		{ "lightning", "Lightning", TOOLS_G_SYSTEM },
		{ "pointer", "Move the pointer", TOOLS_G_SYSTEM },
		{ "none", "Nothing (unbound)", TOOLS_G_SYSTEM },
	};
	for (size_t i = 0; i < sizeof SIMPLE / sizeof SIMPLE[0]; i++) {
		if (!strcmp(verb, SIMPLE[i].verb)) {
			snprintf(out, n, "%s", SIMPLE[i].words);
			return SIMPLE[i].g;
		}
	}
	if (!strcmp(verb, "orientation")) {
		snprintf(out, n, "%s", !strcmp(a1, "prev") ? "The master to the side before"
			: !strcmp(a1, "next") ? "The master to the next side" : "The master's side");
		return TOOLS_G_TILING;
	}
	if (!strcmp(verb, "rotate")) {
		snprintf(out, n, "%s", !strcmp(a1, "prev") ? "Every tile a place back"
			: "Every tile a place on");
		return TOOLS_G_TILING;
	}
	if (!strcmp(verb, "bringworkspace")) {
		snprintf(out, n, "Bring workspace %s to this screen", a1[0] ? a1 : "N");
		return TOOLS_G_WORKSPACES;
	}
	if (!strcmp(verb, "focus")) {
		snprintf(out, n, "Focus %s", dir_word(a1));
		return TOOLS_G_WINDOWS;
	}
	if (!strcmp(verb, "move")) {
		/* rr/tile2: a tiled one changes places; a floating one goes 40 pt, or a2 */
		snprintf(out, n, a2[0] ? "Move window %s, a little" : "Move window %s", dir_word(a1));
		return TOOLS_G_WINDOWS;
	}
	if (!strcmp(verb, "snap")) {
		/* rr/tile2: a floating one snaps; a tiled one is sized by its split */
		snprintf(out, n, "%s", !strcmp(a1, "left") ? "Snap left; tiled: narrower"
			: !strcmp(a1, "right") ? "Snap right; tiled: wider"
			: !strcmp(a1, "up") ? "Open out; tiled: shorter" : "Snap back; tiled: taller");
		return TOOLS_G_WINDOWS;
	}
	if (!strcmp(verb, "changegroupactive")) {
		snprintf(out, n, "%s in the group", !strcmp(a1, "b") ? "Previous" : "Next");
		return TOOLS_G_TILING;
	}
	if (!strcmp(verb, "moveintogroup")) {
		snprintf(out, n, "Into the group %s", dir_word(a1));
		return TOOLS_G_TILING;
	}
	if (!strcmp(verb, "cycle")) {
		snprintf(out, n, "%s window", !strcmp(a1, "prev") ? "Previous" : "Next");
		return TOOLS_G_WINDOWS;
	}
	if (!strcmp(verb, "resize")) {
		double dx = 0, dy = 0;
		sscanf(rest, "%lf %lf", &dx, &dy);
		snprintf(out, n, "%s", dx > 0 ? "Wider" : dx < 0 ? "Narrower" : dy > 0 ? "Taller"
			: dy < 0 ? "Shorter" : "Resize");
		return TOOLS_G_WINDOWS;
	}
	if (!strcmp(verb, "tiling")) {
		snprintf(out, n, "Tiling %s", !strcmp(a1, "on") ? "on" : !strcmp(a1, "off") ? "off"
			: "on or off");
		return TOOLS_G_TILING;
	}
	if (!strcmp(verb, "layout")) {
		if (!strcmp(a1, "next")) {
			snprintf(out, n, "Next layout");
		} else {
			snprintf(out, n, "Layout: %s", a1);
		}
		return TOOLS_G_TILING;
	}
	if (!strcmp(verb, "ratio")) {
		snprintf(out, n, "%s", a1[0] == '-' ? "Master narrower" : a1[0] == '+'
			? "Master wider" : "Master at a set width");
		return TOOLS_G_TILING;
	}
	if (!strcmp(verb, "gap")) {
		snprintf(out, n, "%s", a1[0] == '-' ? "Gaps narrower" : a1[0] == '+' ? "Gaps wider"
			: "Gaps at a set width");
		return TOOLS_G_TILING;
	}
	if (!strcmp(verb, "workspace") || !strcmp(verb, "movetoworkspace")
		|| !strcmp(verb, "movetoworkspacesilent")) {
		const char *to = !strcmp(verb, "workspace") ? "Go to"
			: !strcmp(verb, "movetoworkspace") ? "Send and follow to" : "Send to";
		if (!strcmp(a1, "next") || !strcmp(a1, "prev")) {
			snprintf(out, n, "%s the %s workspace", to, !strcmp(a1, "next") ? "next"
				: "previous");
		} else if (!strcmp(a1, "previous")) {
			snprintf(out, n, "%s the last workspace used", to);
		} else {
			snprintf(out, n, "%s workspace %s", to, a1);
		}
		return TOOLS_G_WORKSPACES;
	}
	if (!strcmp(verb, "focusscreen")) {
		snprintf(out, n, "To the screen %s", dir_word(a1));
		return TOOLS_G_SCREENS;
	}
	if (!strcmp(verb, "movetoscreen")) {
		snprintf(out, n, "Send to the screen %s", dir_word(a1));
		return TOOLS_G_SCREENS;
	}
	if (!strcmp(verb, "note")) {   /* the tanzaku (docs/TANZAKU.md) */
		snprintf(out, n, "%s", !strcmp(a1, "undo") ? "The last note thrown away, back"
			: "A new note (a tanzaku strip)");
		return TOOLS_G_PROGRAMS;
	}
	if (!strcmp(verb, "exec")) {
		/* the program's own name, without its path or its flags */
		char prog[96] = "";
		const char *c = rest;
		/* the desk's own tools, opened through desk-ctl: what they are */
		static const struct {
			const char *cmd, *words;
		} TOOL[] = {
			{ "desk-ctl tool keys", "Every key (this scroll)" },
			{ "desk-ctl tool power", "Power menu" },
			{ "desk-ctl tool snip", "Screenshot" },
			{ "desk-ctl tool record", "Record the screen" },
		};
		for (size_t i = 0; i < sizeof TOOL / sizeof TOOL[0]; i++) {
			if (!strcmp(c, TOOL[i].cmd)) {
				snprintf(out, n, "%s", TOOL[i].words);
				return TOOLS_G_SYSTEM;
			}
		}
		if (!strncmp(c, "sh -c ", 6)) {
			snprintf(out, n, "Run a command");
			return TOOLS_G_PROGRAMS;
		}
		sscanf(c, "%95s", prog);
		const char *base = strrchr(prog, '/');
		base = base ? base + 1 : prog;
		const char *more = strstr(c, " -e ");
		if (more) {
			char sub[64] = "";
			sscanf(more + 4, "%63s", sub);
			snprintf(out, n, "Run %s in %s", sub, base);
		} else if (strstr(c, "--class")) {
			snprintf(out, n, "Run %s (floating)", base);
		} else {
			snprintf(out, n, "Run %s", base);
		}
		return TOOLS_G_PROGRAMS;
	}
	snprintf(out, n, "%s", act);
	return TOOLS_G_SYSTEM;
}

static bool ws_verb(const char *v)
{
	return !strcmp(v, "workspace") || !strcmp(v, "movetoworkspace")
		|| !strcmp(v, "movetoworkspacesilent");
}

/* between two ways to the same thing with other mods */
#define KEYS_APART "  \xC2\xB7  "

/* keys (one or more ways, KEYS_APART between them) with one more way to
 * the same thing, add: put after the way with the same mods ("Super + H"
 * and "Super + ←": "Super + H / ←"), or as a way of its own. pre: how much
 * of add is its mods. False if there is no room. */
static bool keys_join(char *keys, size_t size, const char *add, size_t pre)
{
	size_t kl = strlen(keys), al = strlen(add), gap = strlen(KEYS_APART);
	for (char *seg = keys; seg; ) {
		char *end = strstr(seg, KEYS_APART);
		size_t sl = end ? (size_t)(end - seg) : strlen(seg);
		const char *plus = memchr(seg + (pre < sl ? pre : sl), '+', sl - (pre < sl ? pre : sl));
		if (sl > pre && !strncmp(seg, add, pre) && plus == NULL) {
			size_t more = 3 + al - pre;
			if (kl + more >= size) {
				return false;
			}
			char *at = seg + sl;
			memmove(at + more, at, kl - (size_t)(at - keys) + 1);
			memcpy(at, " / ", 3);
			memcpy(at + 3, add + pre, al - pre);
			return true;
		}
		seg = end ? end + gap : NULL;
	}
	if (kl + gap + al >= size) {
		return false;
	}
	snprintf(keys + kl, size - kl, "%s%s", KEYS_APART, add);
	return true;
}

/* the stack a digit key goes to (1..10), or 0 */
static int digit_ws(const char *key)
{
	return key[0] >= '0' && key[0] <= '9' && !key[1] ? (key[0] == '0' ? 10 : key[0] - '0') : 0;
}

void tools_keys_load(struct tools_keys_state *s, const char *const *lines, int n)
{
	memset(s, 0, sizeof *s);
	/* Super+1..0 to ten workspaces is one row, not ten: when every digit
	 * goes to its own workspace with the same mods and verb */
	struct {
		char mods[48], verb[32];
		int count;
		bool shown;
	} runs[16];
	int nr = 0;
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < n && s->n < TOOLS_KEYS_MAX; i++) {
			const char *l = lines[i];
			char combo[128] = "";
			if (sscanf(l, "%127s", combo) != 1) {
				continue;
			}
			const char *act = l + strspn(l, " \t");
			act += strlen(combo);
			act += strspn(act, " \t");
			char printed[96], mods[48], key[48], verb[32] = "", arg[32] = "";
			combo_print(combo, printed, sizeof printed, mods, sizeof mods, key, sizeof key);
			sscanf(act, "%31s %31s", verb, arg);
			int d = digit_ws(key);
			int run = -1;
			if (ws_verb(verb) && d && atoi(arg) == d) {
				for (int r = 0; r < nr; r++) {
					if (!strcmp(runs[r].mods, mods) && !strcmp(runs[r].verb, verb)) {
						run = r;
					}
				}
				if (pass == 0) {
					if (run < 0 && nr < 16) {
						run = nr++;
						snprintf(runs[run].mods, sizeof runs[run].mods, "%s", mods);
						snprintf(runs[run].verb, sizeof runs[run].verb, "%s", verb);
						runs[run].count = 0;
						runs[run].shown = false;
					}
					if (run >= 0) {
						runs[run].count++;
					}
					continue;
				}
			} else if (pass == 0) {
				continue;
			}
			struct tools_bind *b = &s->b[s->n];
			if (run >= 0 && runs[run].count == 10) {
				if (runs[run].shown) {
					continue;
				}
				runs[run].shown = true;
				/* the row for all ten */
				char p2[96];
				combo_print(combo, p2, sizeof p2, mods, sizeof mods, key, sizeof key);
				char *last = strrchr(p2, '+');
				if (last) {
					snprintf(last + 2, sizeof p2 - (size_t)(last + 2 - p2), "1 \xE2\x80\xA6 0");
				}
				snprintf(b->keys, sizeof b->keys, "%s", p2);
				const char *to = !strcmp(verb, "workspace") ? "Go to"
					: !strcmp(verb, "movetoworkspace") ? "Send and follow to" : "Send to";
				snprintf(b->what, sizeof b->what, "%s workspace 1\xE2\x80\x93" "10", to);
				b->group = TOOLS_G_WORKSPACES;
			} else {
				snprintf(b->keys, sizeof b->keys, "%s", printed);
				b->group = describe(act, b->what, sizeof b->what);
				/* the same thing on another key with the same mods (Super+H and
				 * Super+Left, both "Focus left"): one row, "Super + H / ←"; and
				 * with other mods (Super+Shift+H, Super+Alt+H, both "Move window
				 * left"): still one row, the two set apart by a dot */
				const char *cut = strrchr(b->keys, '+');
				size_t pre = cut ? (size_t)(cut - b->keys) + 2 : 0;
				bool merged = false;
				for (int j = 0; j < s->n && !merged; j++) {
					struct tools_bind *o = &s->b[j];
					if (o->group != b->group || strcmp(o->what, b->what)) {
						continue;
					}
					merged = keys_join(o->keys, sizeof o->keys, b->keys, pre);
				}
				if (merged) {
					continue;
				}
			}
			b->order = s->n;
			s->n++;
		}
	}
}

static bool icontains(const char *hay, const char *needle)
{
	if (!needle[0]) {
		return true;
	}
	size_t nl = strlen(needle);
	for (const char *h = hay; *h; h++) {
		if (!strncasecmp(h, needle, nl)) {
			return true;
		}
	}
	return false;
}

static bool bind_shown(const struct tools_keys_state *s, const struct tools_bind *b)
{
	return icontains(b->what, s->query) || icontains(b->keys, s->query)
		|| icontains(GROUPS[b->group].name, s->query);
}

int tools_keys_matching(const struct tools_keys_state *s)
{
	int m = 0;
	for (int i = 0; i < s->n; i++) {
		m += bind_shown(s, &s->b[i]);
	}
	return m;
}

enum tools_res tools_keys_scroll(struct tools_keys_state *s, int cols)
{
	int max = s->cols_total - s->cols_shown;
	int to = s->col + cols;
	to = to > max ? max : to;
	to = to < 0 ? 0 : to;
	if (to == s->col) {
		return TOOLS_KEEP;
	}
	s->col = to;
	return TOOLS_REDRAW;
}

enum tools_res tools_keys_key(struct tools_keys_state *s, uint32_t sym, const char *utf8)
{
	size_t ql = strlen(s->query);
	switch (sym) {
	case XKB_KEY_Escape:
		if (ql) {
			s->query[0] = '\0';
			s->col = 0;
			return TOOLS_REDRAW;
		}
		return TOOLS_CANCEL;
	case XKB_KEY_Return:
	case XKB_KEY_KP_Enter:
		return TOOLS_CANCEL;
	case XKB_KEY_BackSpace:
		if (!ql) {
			return TOOLS_KEEP;
		}
		do {
			ql--;
		} while (ql > 0 && ((unsigned char)s->query[ql] & 0xC0) == 0x80);
		s->query[ql] = '\0';
		s->col = 0;
		return TOOLS_REDRAW;
	case XKB_KEY_Left:
	case XKB_KEY_Page_Up:
	case XKB_KEY_Up:
		return tools_keys_scroll(s, sym == XKB_KEY_Page_Up ? -s->cols_shown : -1);
	case XKB_KEY_Right:
	case XKB_KEY_Page_Down:
	case XKB_KEY_Down:
		return tools_keys_scroll(s, sym == XKB_KEY_Page_Down ? s->cols_shown : 1);
	case XKB_KEY_Home:
		return tools_keys_scroll(s, -1000);
	case XKB_KEY_End:
		return tools_keys_scroll(s, 1000);
	default:
		break;
	}
	if (utf8 && (unsigned char)utf8[0] >= 0x20 && utf8[0] != 0x7f) {
		size_t add = strlen(utf8);
		if (ql + add < sizeof s->query) {
			memcpy(s->query + ql, utf8, add + 1);
			s->col = 0;
			return TOOLS_REDRAW;
		}
	}
	return TOOLS_KEEP;
}

#define KS_PAD 28.0
#define KS_ROLLER 16.0
#define KS_COLW 318.0
#define KS_COLGAP 36.0
#define KS_ROW 22.0
#define KS_ROW_MORE 16.0  /* each further way to the same thing, a line of its own */
#define KS_HEAD 30.0
#define KS_TOP 64.0     /* the title and the search line, above the columns */
#define KS_FOOT 34.0

void tools_keys_size(double pt, int screen_w, int screen_h, int *w, int *h)
{
	double mw = screen_w - 2.0 * 40.0 * pt, mh = screen_h - 2.0 * 40.0 * pt;
	*w = (int)fmin(mw, 1240.0 * pt);
	*h = (int)fmin(mh, 760.0 * pt);
}

/* A wooden roller with brass ends, the scroll wound on it. */
static void roller(cairo_t *cr, double x, double y, double w, double h, double pt)
{
	const struct desk_palette *p = desk_palette();
	double cap = 10.0 * pt;
	rrect(cr, x, y + cap, w, h - 2 * cap, 2.0 * pt);
	ink(cr, p->lacquer, 1.0);
	cairo_fill(cr);
	/* the light along it: one lit line, not a gradient */
	cairo_move_to(cr, x + w * 0.32, y + cap + 2.0 * pt);
	cairo_line_to(cr, x + w * 0.32, y + h - cap - 2.0 * pt);
	ink(cr, p->brass, 0.25);
	cairo_set_line_width(cr, 1.0 * pt);
	cairo_stroke(cr);
	for (int e = 0; e < 2; e++) {
		double cy = e ? y + h - cap : y;
		rrect(cr, x - 2.0 * pt, cy, w + 4.0 * pt, cap, 2.0 * pt);
		ink(cr, p->brass, 1.0);
		cairo_fill(cr);
		rrect(cr, x - 2.0 * pt + 0.5, cy + 0.5, w + 4.0 * pt - 1, cap - 1, 2.0 * pt);
		ink(cr, p->brass_ink, 0.8);
		cairo_set_line_width(cr, 1.0);
		cairo_stroke(cr);
	}
}

/* The rows laid into columns: a group's heading, then its rows; a group
 * that does not fit goes on in the next column, its heading again. For
 * each item, which column and where in it; returns the columns used. */
struct ks_item {
	int col;
	double y;
	int bind;      /* -1: a heading */
	int group;
	bool again;    /* a heading carried on from the column before */
};

/* how many ways a row's keys hold (KEYS_APART between them) */
static int ks_ways(const char *keys)
{
	int n = 1;
	for (const char *k = keys; (k = strstr(k, KEYS_APART)) != NULL; k += strlen(KEYS_APART)) {
		n++;
	}
	return n;
}

static double ks_row_h(const struct tools_bind *b)
{
	return KS_ROW + (ks_ways(b->keys) - 1) * KS_ROW_MORE;
}

static int ks_lay(const struct tools_keys_state *s, double colh, struct ks_item *items,
	int max, int *ni)
{
	int n = 0, col = 0;
	double y = 0.0;
	for (int g = 0; g < TOOLS_G_N; g++) {
		bool head = false;
		for (int i = 0; i < s->n; i++) {
			const struct tools_bind *b = &s->b[i];
			if (b->group != g || !bind_shown(s, b)) {
				continue;
			}
			if (!head) {
				double need = (y > 0 ? 12.0 : 0.0) + KS_HEAD + KS_ROW;
				if (y > 0 && y + need > colh) {
					col++;
					y = 0.0;
				}
				y += y > 0 ? 12.0 : 0.0;
				if (n < max) {
					items[n++] = (struct ks_item){ col, y, -1, g, false };
				}
				y += KS_HEAD;
				head = true;
			}
			double rh = ks_row_h(b);
			if (y + rh > colh) {
				col++;
				y = 0.0;
				if (n < max) {
					items[n++] = (struct ks_item){ col, y, -1, g, true };
				}
				y += KS_HEAD;
			}
			if (n < max) {
				items[n++] = (struct ks_item){ col, y, i, g, false };
			}
			y += rh;
		}
	}
	*ni = n;
	return n ? col + 1 : 0;
}

void tools_keys_draw(cairo_t *cr, double pt, int w, int h, struct tools_keys_state *s)
{
	const struct desk_palette *p = desk_palette();
	double rw = KS_ROLLER * pt;
	/* the paper between its rollers */
	shadow(cr, rw * 0.5, 10.0 * pt, w - rw, h - 20.0 * pt, 1.0 * pt, 6.0 * pt, 18.0 * pt, 0.55);
	washi(cr, rw * 0.5, 10.0 * pt, w - rw, h - 20.0 * pt, 0.5 * pt, pt, 0x5C2011u);
	roller(cr, 0, 0, rw, h, pt);
	roller(cr, w - rw, 0, rw, h, pt);

	double x0 = rw + KS_PAD * pt, x1 = w - rw - KS_PAD * pt;
	double top = 10.0 * pt + KS_PAD * pt;
	/* the title, with its seal; the search on the right */
	double tw = text_at(cr, "Keys", x0, top + 18.0 * pt, T_TITLE * pt, true, p->sumi, 1.0, -1, 0);
	seal(cr, x0 + tw + 18.0 * pt, top + 11.0 * pt, 20.0 * pt, "\xE9\x8D\xB5", -0.05, false, pt); /* 鍵 */
	int m = tools_keys_matching(s);
	char count[64];
	snprintf(count, sizeof count, "%d %s", m, m == 1 ? "bind" : "binds");
	double cw = text_at(cr, count, x1, top + 18.0 * pt, hint_px(pt), false, p->sumi_soft, 1.0, 1, 0);
	/* the search line: what is typed, on a ruled line */
	double sx1 = x1 - cw - 20.0 * pt, sx0 = fmax(x0 + tw + 48.0 * pt, sx1 - 300.0 * pt);
	cairo_move_to(cr, sx0, top + 23.0 * pt);
	cairo_line_to(cr, sx1, top + 23.0 * pt);
	ink(cr, p->sumi, 0.55);
	cairo_set_line_width(cr, 1.0 * pt);
	cairo_stroke(cr);
	if (s->query[0]) {
		double qw = text_at(cr, s->query, sx0 + 2.0 * pt, top + 18.0 * pt, T_BODY * pt, false,
			p->sumi, 1.0, -1, sx1 - sx0 - 10.0 * pt);
		/* the caret */
		cairo_rectangle(cr, sx0 + 4.0 * pt + qw, top + 4.0 * pt, 1.5 * pt, 17.0 * pt);
		ink(cr, p->vermilion, 1.0);
		cairo_fill(cr);
	} else {
		text_at(cr, "Type to search", sx0 + 2.0 * pt, top + 18.0 * pt, T_BODY * pt, false,
			p->sumi_soft, 1.0, -1, sx1 - sx0);
	}
	/* a rule under the head, brushed once */
	cairo_move_to(cr, x0, top + 38.0 * pt);
	cairo_line_to(cr, x1, top + 38.0 * pt);
	ink(cr, p->sumi, 0.8);
	cairo_set_line_width(cr, 1.2 * pt);
	cairo_stroke(cr);

	double ctop = top + KS_TOP * pt, cbot = h - 10.0 * pt - KS_FOOT * pt - 8.0 * pt;
	double colh = (cbot - ctop) / pt;
	static struct ks_item items[TOOLS_KEYS_MAX + TOOLS_G_N * 8];
	int ni = 0;
	int cols = ks_lay(s, colh, items, (int)(sizeof items / sizeof items[0]), &ni);
	double avail = (x1 - x0) / pt;
	int shown = (int)fmax(1.0, floor((avail + KS_COLGAP) / (KS_COLW + KS_COLGAP)));
	double colw = (avail - KS_COLGAP * (shown - 1)) / shown;
	s->cols_total = cols;
	s->cols_shown = shown;
	if (s->col > cols - shown) {
		s->col = cols - shown > 0 ? cols - shown : 0;
	}
	for (int k = 0; k < ni; k++) {
		const struct ks_item *it = &items[k];
		int c = it->col - s->col;
		if (c < 0 || c >= shown) {
			continue;
		}
		double cx = x0 + c * (colw + KS_COLGAP) * pt, cy = ctop + it->y * pt;
		if (it->bind < 0) {
			double gw = text_at(cr, GROUPS[it->group].glyph, cx, cy + 18.0 * pt, T_LEAD * pt,
				false, p->sumi_soft, 1.0, -1, 0);
			char head[64];
			snprintf(head, sizeof head, "%s%s", GROUPS[it->group].name, it->again ? ", continued" : "");
			text_at(cr, head, cx + gw + 8.0 * pt, cy + 18.0 * pt, T_BODY * pt, true, p->sumi, 1.0,
				-1, 0);
			continue;
		}
		const struct tools_bind *b = &s->b[it->bind];
		/* each way to it right-aligned on a line of its own, the first
		 * level with the words; the words take what the widest leaves */
		double kw = 0.0, ky = cy + 15.0 * pt;
		for (const char *k = b->keys; k; ky += KS_ROW_MORE * pt) {
			const char *end = strstr(k, KEYS_APART);
			char way[96];
			snprintf(way, sizeof way, "%.*s", end ? (int)(end - k) : (int)strlen(k), k);
			kw = fmax(kw, fmin(text_w(cr, way, 12.0 * pt, false), colw * pt * 0.55));
			text_at(cr, way, cx + colw * pt, ky, 12.0 * pt, false, p->brass_ink, 1.0, 1,
				colw * pt * 0.55);
			k = end ? end + strlen(KEYS_APART) : NULL;
		}
		text_at(cr, b->what, cx, cy + 15.0 * pt, T_BODY * pt, false, p->sumi, 1.0, -1,
			colw * pt - kw - 14.0 * pt);
	}
	if (!m) {
		char none[128];
		snprintf(none, sizeof none, "Nothing bound matches \xE2\x80\x9C%s\xE2\x80\x9D.", s->query);
		text_at(cr, none, w * 0.5, ctop + 60.0 * pt, T_BODY * pt, false, p->sumi_soft, 1.0, 0,
			x1 - x0);
	}
	/* the foot: how to use it, and how far it is unrolled */
	double fy = h - 10.0 * pt - 16.0 * pt;
	cairo_move_to(cr, x0, fy - 20.0 * pt);
	cairo_line_to(cr, x1, fy - 20.0 * pt);
	ink(cr, p->sumi, 0.25);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	/* (with something typed, the first Esc clears it: so it says) */
	text_at(cr, s->query[0]
		? "Backspace  edit        \xE2\x86\x90 \xE2\x86\x92  unroll        Esc  clear the search"
		: "Type to search        \xE2\x86\x90 \xE2\x86\x92  unroll        Esc  close",
		x0, fy, hint_px(pt), false, p->brass_ink, 1.0, -1, 0);
	if (cols > shown) {
		char pos[64];
		snprintf(pos, sizeof pos, "columns %d\xE2\x80\x93%d of %d", s->col + 1,
			s->col + shown < cols ? s->col + shown : cols, cols);
		text_at(cr, pos, x1, fy, hint_px(pt), false, p->brass_ink, 1.0, 1, 0);
	}
}

/* ---- the quiet slip: volume, brightness, keyboard layout --------------- */

#define OSD_W 300.0
#define OSD_H 66.0

void tools_osd_size(double pt, int *w, int *h)
{
	/* room round it for its shadow */
	*w = (int)ceil((OSD_W + 24.0) * pt);
	*h = (int)ceil((OSD_H + 28.0) * pt);
}

void tools_osd_draw(cairo_t *cr, double pt, const struct tools_osd *o)
{
	const struct desk_palette *p = desk_palette();
	double x = 12.0 * pt, y = 8.0 * pt, w = OSD_W * pt, h = OSD_H * pt;
	shadow(cr, x, y, w, h, 1.5 * pt, 3.0 * pt, 12.0 * pt, 0.5);
	washi(cr, x, y, w, h, 1.5 * pt, pt, 0x0A5Du + (uint32_t)o->kind);
	static const char *const GLYPH[] = { "\xE9\x9F\xB3", "\xE5\x85\x89", "\xE5\xAD\x97" }; /* 音 光 字 */
	static const char *const LABEL[] = { "Volume", "Brightness", "Keyboard" };
	int k = o->kind >= 0 && o->kind <= 2 ? o->kind : 0;
	text_at(cr, GLYPH[k], x + 30.0 * pt, y + h * 0.5 + 9.0 * pt, 26.0 * pt, false, p->sumi, 1.0, 0,
		0);
	/* a hairline between the character and the words */
	cairo_move_to(cr, x + 56.0 * pt, y + 14.0 * pt);
	cairo_line_to(cr, x + 56.0 * pt, y + h - 14.0 * pt);
	ink(cr, p->sumi, 0.2);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	double lx = x + 70.0 * pt, rx = x + w - 18.0 * pt;
	text_at(cr, LABEL[k], lx, y + 27.0 * pt, T_BODY * pt, true, p->sumi, 1.0, -1, 0);
	if (k == TOOLS_OSD_LAYOUT) {
		text_at(cr, o->text[0] ? o->text : "\xE2\x80\x94", lx, y + 51.0 * pt, T_LEAD * pt, false,
			p->sumi, 1.0, -1, rx - lx);
		return;
	}
	if (o->none) {
		text_at(cr, k == TOOLS_OSD_VOLUME ? "No sound device to turn" : "No backlight to turn",
			lx, y + 49.0 * pt, hint_px(pt) + 1.0 * pt, false, p->sumi_soft, 1.0, -1, rx - lx);
		return;
	}
	char val[32];
	double v = o->value < 0 ? 0 : o->value > 1 ? 1 : o->value;
	if (o->muted) {
		snprintf(val, sizeof val, "Muted");
	} else {
		snprintf(val, sizeof val, "%d%%", (int)lround(v * 100.0));
	}
	text_at(cr, val, rx, y + 27.0 * pt, T_BODY * pt, o->muted, o->muted ? p->vermilion : p->sumi,
		1.0, 1, 0);
	/* the measure: a ruled track, and the ink as far as it goes */
	double by = y + 42.0 * pt, bh = 4.0 * pt;
	cairo_rectangle(cr, lx, by, rx - lx, bh);
	ink(cr, p->sumi, 0.12);
	cairo_fill(cr);
	cairo_rectangle(cr, lx, by, (rx - lx) * v, bh);
	ink(cr, p->sumi, o->muted ? 0.35 : 1.0);
	cairo_fill(cr);
	for (int t = 0; t <= 4; t++) {
		double tx = round(lx + (rx - lx) * t / 4.0) + 0.5;
		cairo_move_to(cr, tx, by + bh + 3.0 * pt);
		cairo_line_to(cr, tx, by + bh + 7.0 * pt);
	}
	ink(cr, p->sumi_soft, 0.7);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
}

/* ---- the seal lit while recording ------------------------------------- */

#define REC_W 180.0
#define REC_H 44.0

void tools_rec_size(double pt, int *w, int *h)
{
	*w = (int)ceil((REC_W + 20.0) * pt);
	*h = (int)ceil((REC_H + 24.0) * pt);
}

bool tools_rec_hit(double pt, double x, double y)
{
	return x >= 10.0 * pt && x < (10.0 + REC_W) * pt && y >= 6.0 * pt && y < (6.0 + REC_H) * pt;
}

void tools_rec_draw(cairo_t *cr, double pt, int secs)
{
	const struct desk_palette *p = desk_palette();
	double x = 10.0 * pt, y = 6.0 * pt, w = REC_W * pt, h = REC_H * pt;
	shadow(cr, x, y, w, h, 1.5 * pt, 3.0 * pt, 10.0 * pt, 0.5);
	washi(cr, x, y, w, h, 1.5 * pt, pt, 0x2EC0u);
	seal(cr, x + 24.0 * pt, y + h * 0.5, 30.0 * pt, "\xE9\x8C\xB2", -0.04, false, pt); /* 録 */
	char t[32];
	if (secs < 0) {
		snprintf(t, sizeof t, "ready");
	} else if (secs >= 3600) {
		snprintf(t, sizeof t, "%d:%02d:%02d", secs / 3600, secs / 60 % 60, secs % 60);
	} else {
		snprintf(t, sizeof t, "%d:%02d", secs / 60, secs % 60);
	}
	text_at(cr, "Recording", x + 48.0 * pt, y + 18.0 * pt, hint_px(pt), false, p->sumi_soft, 1.0,
		-1, 0);
	text_at(cr, t, x + 48.0 * pt, y + 36.0 * pt, T_LEAD * pt, true, p->sumi, 1.0, -1, 0);
	cairo_move_to(cr, x + 118.5 * pt, y + 9.0 * pt);
	cairo_line_to(cr, x + 118.5 * pt, y + h - 9.0 * pt);
	ink(cr, p->sumi, 0.2);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	text_at(cr, "Stop", x + 149.0 * pt, y + 22.0 * pt, T_BODY * pt, true, p->sumi, 1.0, 0, 0);
	text_at(cr, "Print", x + 149.0 * pt, y + 36.0 * pt, hint_px(pt) - 0.5 * pt, false,
		p->brass_ink, 1.0, 0, 0);
}

/* ---- the switcher's name slip ------------------------------------------ */

#define TAG_H 46.0

static void tag_lay(cairo_t *cr, const char *title, const char *app, double pt, double max_w,
	bool current, double *w)
{
	(void)current;
	double lead = 40.0 * pt;   /* the seal's column, or the program's letter */
	double tw = fmax(text_w(cr, title && *title ? title : app, T_BODY * pt, true),
		text_w(cr, app, hint_px(pt), false));
	*w = fmin(max_w, lead + tw + 16.0 * pt);
	*w = fmax(*w, fmin(max_w, 120.0 * pt));
}

void tools_tag_size(const char *title, const char *app, double pt, double max_w, int *w,
	int *h, int *pad)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
	cairo_t *cr = cairo_create(s);
	double tw;
	tag_lay(cr, title, app, pt, max_w, true, &tw);
	cairo_destroy(cr);
	cairo_surface_destroy(s);
	*pad = (int)ceil(10.0 * pt);
	*w = (int)ceil(tw) + *pad * 2;
	*h = (int)ceil(TAG_H * pt) + *pad * 2;
}

/* A name slip in the tools' dress, like the quiet slip: a column at the
 * left for the 今 hanko (the window you were on) or, on the others, the
 * program's letter in ink; a hairline; then the title in bold sumi and the
 * program in thinner ink, on a ruled line. */
void tools_tag_draw(cairo_t *cr, const char *title, const char *app, double pt, double max_w,
	bool current)
{
	const struct desk_palette *p = desk_palette();
	double tw;
	tag_lay(cr, title, app, pt, max_w, true, &tw);
	double pad = ceil(10.0 * pt), h = TAG_H * pt;
	shadow(cr, pad, pad, tw, h, 1.5 * pt, 2.0 * pt, 8.0 * pt, 0.5);
	washi(cr, pad, pad, tw, h, 1.5 * pt, pt, 0x7A6u);
	double col = 40.0 * pt, cx = pad + col * 0.5, cy = pad + h * 0.5;
	if (current) {
		/* the window you were on: 今, "now" */
		seal(cr, cx, cy, 22.0 * pt, "\xE4\xBB\x8A", -0.05, false, pt);
	} else {
		/* the program's letter, brushed in sumi */
		const char *src = app && *app ? app : title && *title ? title : "?";
		char letter[8] = "";
		unsigned char c0 = (unsigned char)src[0];
		int n = c0 >= 0xF0 ? 4 : c0 >= 0xE0 ? 3 : c0 >= 0xC0 ? 2 : 1;
		snprintf(letter, sizeof letter, "%.*s", n, src);
		if (n == 1) {
			letter[0] = (char)toupper(c0);
		}
		face(cr, letter, T_LEAD * pt + 2.0 * pt, true);
		cairo_text_extents_t e;
		cairo_text_extents(cr, letter, &e);
		ink(cr, p->sumi, 1.0);
		cairo_move_to(cr, round(cx - e.x_bearing - e.width * 0.5),
			round(cy - e.y_bearing - e.height * 0.5));
		cairo_show_text(cr, letter);
	}
	/* a hairline between the column and the words */
	cairo_move_to(cr, round(pad + col) + 0.5, pad + 9.0 * pt);
	cairo_line_to(cr, round(pad + col) + 0.5, pad + h - 9.0 * pt);
	ink(cr, p->sumi, 0.22);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	double lx = pad + col + 10.0 * pt, rx = pad + tw - 10.0 * pt;
	const char *t = title && *title ? title : app;
	bool two = title && *title && app && *app && strcmp(title, app);
	text_at(cr, t, lx, pad + (two ? 21.0 : 28.0) * pt, T_BODY * pt, true, p->sumi, 1.0, -1,
		rx - lx);
	if (two) {
		/* ruled under the title, as a line of a ledger */
		cairo_move_to(cr, lx, round(pad + 26.0 * pt) + 0.5);
		cairo_line_to(cr, rx, round(pad + 26.0 * pt) + 0.5);
		ink(cr, p->sumi, 0.12);
		cairo_set_line_width(cr, 1.0);
		cairo_stroke(cr);
		text_at(cr, app, lx, pad + 39.0 * pt, hint_px(pt), false, p->sumi_soft, 1.0, -1,
			rx - lx);
	}
	if (current) {
		/* and framed in ink, as the tray's chosen slip is */
		rrect(cr, pad + 3.0 * pt, pad + 3.0 * pt, tw - 6.0 * pt, h - 6.0 * pt, 1.0 * pt);
		ink(cr, p->sumi, 0.9);
		cairo_set_line_width(cr, 1.25 * pt);
		cairo_stroke(cr);
	}
}

/* ---- the snip --------------------------------------------------------- */

#define SB_H 54.0
#define SB_MODE_W 92.0
#define SB_TAKE_W 84.0
#define SB_REC_W 92.0
#define SB_PAD 10.0
#define SB_SPLIT 18.0

void tools_snip_bar_size(double pt, int *w, int *h)
{
	*w = (int)ceil((SB_PAD * 2 + SB_MODE_W * 3 + SB_SPLIT + SB_TAKE_W + 8.0 + SB_REC_W + 24.0) * pt);
	*h = (int)ceil((SB_H + 24.0) * pt);
}

static void sb_box(int which, double pt, double *x, double *w)
{
	double bx = 12.0 * pt + SB_PAD * pt;
	if (which < 3) {
		*x = bx + which * SB_MODE_W * pt;
		*w = SB_MODE_W * pt;
	} else if (which == 3) {
		*x = bx + (3 * SB_MODE_W + SB_SPLIT) * pt;
		*w = SB_TAKE_W * pt;
	} else {
		*x = bx + (3 * SB_MODE_W + SB_SPLIT + SB_TAKE_W + 8.0) * pt;
		*w = SB_REC_W * pt;
	}
}

int tools_snip_bar_hit(double pt, double x, double y)
{
	if (y < 8.0 * pt || y > (8.0 + SB_H) * pt) {
		return -1;
	}
	for (int i = 0; i < 5; i++) {
		double bx, bw;
		sb_box(i, pt, &bx, &bw);
		if (x >= bx && x < bx + bw) {
			return i < 3 ? i : i == 3 ? TOOLS_SNIP_HIT_TAKE : TOOLS_SNIP_HIT_RECORD;
		}
	}
	return -1;
}

void tools_snip_bar_draw(cairo_t *cr, double pt, int mode, bool ready, bool can_record)
{
	const struct desk_palette *p = desk_palette();
	int W, H;
	tools_snip_bar_size(pt, &W, &H);
	double x = 12.0 * pt, y = 8.0 * pt, w = W - 24.0 * pt, h = SB_H * pt;
	shadow(cr, x, y, w, h, 1.5 * pt, 3.0 * pt, 12.0 * pt, 0.5);
	washi(cr, x, y, w, h, 1.5 * pt, pt, 0x5A1Fu);
	static const char *const MODE[] = { "Region", "Window", "Screen" };
	static const char *const KEY[] = { "R", "W", "S" };
	for (int i = 0; i < 3; i++) {
		double bx, bw;
		sb_box(i, pt, &bx, &bw);
		bool on = i == mode;
		text_at(cr, MODE[i], bx + bw * 0.5, y + 25.0 * pt, T_BODY * pt, on,
			on ? p->sumi : p->sumi_soft, 1.0, 0, bw - 8.0 * pt);
		text_at(cr, KEY[i], bx + bw * 0.5, y + 42.0 * pt, hint_px(pt), false, p->brass_ink, 1.0, 0,
			0);
		if (on) {
			cairo_rectangle(cr, bx + 14.0 * pt, y + h - 4.0 * pt, bw - 28.0 * pt, 2.0 * pt);
			ink(cr, p->sumi, 1.0);
			cairo_fill(cr);
		}
	}
	/* the split between choosing and doing */
	double sx = 12.0 * pt + (SB_PAD + 3 * SB_MODE_W + SB_SPLIT * 0.5) * pt;
	cairo_move_to(cr, round(sx) + 0.5, y + 10.0 * pt);
	cairo_line_to(cr, round(sx) + 0.5, y + h - 10.0 * pt);
	ink(cr, p->sumi, 0.2);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	/* Take: ink, the paper's colour on it -- the button that does it */
	double bx, bw;
	sb_box(3, pt, &bx, &bw);
	rrect(cr, bx + 4.0 * pt, y + 8.0 * pt, bw - 8.0 * pt, h - 16.0 * pt, 1.5 * pt);
	if (ready) {
		ink(cr, p->sumi, 1.0);
		cairo_fill(cr);
	} else {
		ink(cr, p->sumi_soft, 1.0);
		cairo_set_line_width(cr, 1.0 * pt);
		cairo_stroke(cr);
	}
	text_at(cr, "Take", bx + bw * 0.5, y + 26.0 * pt, T_BODY * pt, true,
		ready ? p->washi : p->sumi_soft, 1.0, 0, 0);
	text_at(cr, "Enter", bx + bw * 0.5, y + 40.0 * pt, hint_px(pt) - 1.0 * pt, false,
		ready ? p->washi : p->brass_ink, 1.0, 0, 0);
	sb_box(4, pt, &bx, &bw);
	rrect(cr, bx + 4.0 * pt, y + 8.0 * pt, bw - 8.0 * pt, h - 16.0 * pt, 1.5 * pt);
	ink(cr, can_record && ready ? p->vermilion : p->sumi_soft, 1.0);
	cairo_set_line_width(cr, 1.0 * pt);
	cairo_stroke(cr);
	text_at(cr, "Record", bx + bw * 0.5, y + 26.0 * pt, T_BODY * pt, true,
		can_record && ready ? p->vermilion : p->sumi_soft, 1.0, 0, 0);
	text_at(cr, "Shift Enter", bx + bw * 0.5, y + 40.0 * pt, hint_px(pt) - 1.0 * pt, false,
		p->brass_ink, 1.0, 0, 0);
}

#define SH_ARM 20.0
#define SH_THICK 4.0

void tools_snip_handle_size(double pt, int *size, int *inset)
{
	*size = (int)ceil((SH_ARM + 4.0) * pt);
	*inset = (int)round((SH_THICK * 0.5 + 1.0) * pt);
}

void tools_snip_handle_draw(cairo_t *cr, double pt, int corner)
{
	const struct desk_palette *p = desk_palette();
	int size, inset;
	tools_snip_handle_size(pt, &size, &inset);
	cairo_save(cr);
	/* drawn as the top left, turned for the others */
	cairo_translate(cr, size * 0.5, size * 0.5);
	cairo_rotate(cr, corner * M_PI * 0.5);
	cairo_translate(cr, -size * 0.5, -size * 0.5);
	double o = 1.0 * pt, t = SH_THICK * pt, a = SH_ARM * pt;
	cairo_move_to(cr, o, o);
	cairo_line_to(cr, o + a, o);
	cairo_line_to(cr, o + a, o + t);
	cairo_line_to(cr, o + t, o + t);
	cairo_line_to(cr, o + t, o + a);
	cairo_line_to(cr, o, o + a);
	cairo_close_path(cr);
	ink(cr, p->washi, 1.0);
	cairo_fill_preserve(cr);
	ink(cr, p->sumi, 1.0);
	cairo_set_line_width(cr, 1.0 * pt);
	cairo_stroke(cr);
	cairo_restore(cr);
}

void tools_label_size(const char *text, double pt, int *w, int *h)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
	cairo_t *cr = cairo_create(s);
	double tw = fmin(text_w(cr, text, T_BODY * pt, false), 520.0 * pt);
	cairo_destroy(cr);
	cairo_surface_destroy(s);
	*w = (int)ceil(tw + 24.0 * pt + 16.0 * pt);
	*h = (int)ceil(28.0 * pt + 16.0 * pt);
}

void tools_label_draw(cairo_t *cr, const char *text, double pt)
{
	const struct desk_palette *p = desk_palette();
	int w, h;
	tools_label_size(text, pt, &w, &h);
	double x = 8.0 * pt, y = 6.0 * pt, lw = w - 16.0 * pt, lh = 28.0 * pt;
	shadow(cr, x, y, lw, lh, 1.0 * pt, 2.0 * pt, 6.0 * pt, 0.45);
	washi(cr, x, y, lw, lh, 1.0 * pt, pt, 0x1AB3u);
	text_at(cr, text, x + 12.0 * pt, y + 19.0 * pt, T_BODY * pt, false, p->sumi, 1.0, -1,
		lw - 24.0 * pt);
}

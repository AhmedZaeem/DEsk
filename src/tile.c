/*
 * The pure parts of tiling, the stacks (workspaces) and key binds: see
 * include/tile.h. Nothing here touches wlroots; tests/tile-test.c checks it.
 */

#include "tile.h"

#include <ctype.h>
#include <regex.h>
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <xkbcommon/xkbcommon.h>

static const char *const LAYOUT_NAMES[TILE_LAYOUT_COUNT] = { "master", "dwindle", "columns",
	"monocle", "centered", "workstation" };

const char *tile_layout_name(enum tile_layout l)
{
	return l >= 0 && l < TILE_LAYOUT_COUNT ? LAYOUT_NAMES[l] : "master";
}

bool tile_layout_parse(const char *s, enum tile_layout *out)
{
	for (int i = 0; s && i < TILE_LAYOUT_COUNT; i++) {
		if (!strcasecmp(s, LAYOUT_NAMES[i])) {
			*out = (enum tile_layout)i;
			return true;
		}
	}
	/* rr/tiling: Hyprland's and the common spellings of the centred master */
	if (s && (!strcasecmp(s, "center") || !strcasecmp(s, "centre") || !strcasecmp(s, "centred")
			|| !strcasecmp(s, "centeredmaster") || !strcasecmp(s, "orientationcenter"))) {
		*out = TILE_LAYOUT_CENTERED;
		return true;
	}
	return false;
}

/* ---- laying them out ---- */

static int at_least_1(int v)
{
	return v < 1 ? 1 : v;
}

static double clamp_ratio(double r)
{
	return !(r >= 0.1) ? 0.1 : r > 0.9 ? 0.9 : r;
}

/* box cut in two across (side by side) or down (one over the other), gap
 * between, the first getting share of what is left after the gap. Too
 * small to cut with a gap, it is cut without; too small to cut at all, both
 * are the whole of it. */
static void split(struct tile_box b, bool across, double share, int gap, struct tile_box *first,
	struct tile_box *rest)
{
	int len = across ? b.w : b.h;
	if (len < 2) {
		*first = *rest = b;
		return;
	}
	int g = gap < len - 2 ? gap : len - 2;
	g = g < 0 ? 0 : g;
	int room = len - g;
	int a = (int)lround(room * share);
	a = a < 1 ? 1 : a > room - 1 ? room - 1 : a;
	if (across) {
		*first = (struct tile_box){ b.x, b.y, a, b.h };
		*rest = (struct tile_box){ b.x + a + g, b.y, len - a - g, b.h };
	} else {
		*first = (struct tile_box){ b.x, b.y, b.w, a };
		*rest = (struct tile_box){ b.x, b.y + a + g, b.w, len - a - g };
	}
}

/* n boxes as alike as they can be, in a row (across) or a column: what is
 * left after the gaps shared out, the first ones taking the odd pixels */
static void even(struct tile_box b, bool across, int n, int gap, struct tile_box *out)
{
	int len = across ? b.w : b.h;
	int g = n > 1 && gap * (n - 1) <= len - n ? gap : 0;
	int room = len - g * (n - 1);
	if (room < n) {
		for (int i = 0; i < n; i++) {
			out[i] = b;
		}
		return;
	}
	int each = room / n, odd = room % n, at = across ? b.x : b.y;
	for (int i = 0; i < n; i++) {
		int a = each + (i < odd ? 1 : 0);
		out[i] = across ? (struct tile_box){ at, b.y, a, b.h } : (struct tile_box){ b.x, at, b.w, a };
		at += a + g;
	}
}

void tile_arrange(enum tile_layout layout, struct tile_box area, int n, double ratio, int gap,
	struct tile_box *out)
{
	tile_arrange_gaps(layout, area, n, ratio, gap, gap, false, out);
}

void tile_arrange_turned(enum tile_layout layout, struct tile_box area, int n, double ratio,
	int gap, bool turned, struct tile_box *out)
{
	tile_arrange_gaps(layout, area, n, ratio, gap, gap, turned, out);
}

/* rr/tiling: the centred master -- the first in the middle, ratio of the
 * width, the rest in a column either side of it, the next one to the right,
 * the one after to the left, and so on (as Hyprland's master layout with
 * orientation center). Two sheets are master and stack. */
static bool centered(struct tile_box b, bool across, int n, int nm, double ratio, int gap,
	struct tile_box *out)
{
	int len = across ? b.w : b.h;
	int g = gap * 2 <= len - 3 ? gap : 0;
	int room = len - 2 * g;
	/* (rr/tiling: nm masters share the middle, one over the other) */
	if (nm < 1) {
		nm = 1;
	}
	if (n - nm < 2 || room < 3) {
		return false;
	}
	int mw = (int)lround(room * ratio);
	mw = mw < 1 ? 1 : mw > room - 2 ? room - 2 : mw;
	int lw = (room - mw) / 2, rw = room - mw - lw;
	int at = across ? b.x : b.y;
	struct tile_box left, mid, right;
	if (across) {
		left = (struct tile_box){ at, b.y, lw, b.h };
		mid = (struct tile_box){ at + lw + g, b.y, mw, b.h };
		right = (struct tile_box){ at + lw + g + mw + g, b.y, rw, b.h };
	} else {
		left = (struct tile_box){ b.x, at, b.w, lw };
		mid = (struct tile_box){ b.x, at + lw + g, b.w, mw };
		right = (struct tile_box){ b.x, at + lw + g + mw + g, b.w, rw };
	}
	int rest = n - nm;
	int nl = rest / 2, nr = rest - nl;
	struct tile_box lb[64], rb[64];
	if (nl > 64 || nr > 64 || nm > 64) {
		return false;
	}
	even(mid, !across, nm, gap, out);
	even(left, !across, nl, gap, lb);
	even(right, !across, nr, gap, rb);
	for (int k = 0; k < rest; k++) {
		out[nm + k] = k % 2 == 0 ? rb[k / 2] : lb[k / 2];
	}
	return true;
}

struct tile_box tile_pseudo_box(struct tile_box tile, int w, int h)
{
	w = w < 1 ? tile.w : w > tile.w ? tile.w : w;
	h = h < 1 ? tile.h : h > tile.h ? tile.h : h;
	return (struct tile_box){ tile.x + (tile.w - w) / 2, tile.y + (tile.h - h) / 2, w, h };
}

void tile_arrange_gaps(enum tile_layout layout, struct tile_box area, int n, double ratio,
	int gap_in, int gap_out, bool turned, struct tile_box *out)
{
	struct tile_shape sh = { 1, turned, false };
	tile_arrange_shape(layout, area, n, ratio, gap_in, gap_out, &sh, out);
}

/* rr/tiling: the boxes laid the other way about inside b, the master on the
 * far side (orientation right, or bottom when turned) */
static void mirror(struct tile_box b, bool across, int n, struct tile_box *out)
{
	for (int i = 0; i < n; i++) {
		if (across) {
			out[i].x = 2 * b.x + b.w - out[i].x - out[i].w;
		} else {
			out[i].y = 2 * b.y + b.h - out[i].y - out[i].h;
		}
	}
}

double tile_ratio_next_preset(double r)
{
	static const double PRESET[] = { 1.0 / 3.0, 0.5, 2.0 / 3.0 };
	for (size_t i = 0; i < sizeof PRESET / sizeof PRESET[0]; i++) {
		if (PRESET[i] > r + 0.01) {
			return PRESET[i];
		}
	}
	return PRESET[0];
}

void tile_arrange_shape(enum tile_layout layout, struct tile_box area, int n, double ratio,
	int gap_in, int gap_out, const struct tile_shape *shape, struct tile_box *out)
{
	if (n <= 0) {
		return;
	}
	bool turned = shape && shape->turned;
	int nm = shape && shape->nmaster > 1 ? shape->nmaster : 1;
	nm = nm > TILE_MASTERS_MAX ? TILE_MASTERS_MAX : nm;
	int gap = gap_in < 0 ? 0 : gap_in;
	/* round the edge too, but never more than leaves the sheets nothing */
	int eg = gap_out < 0 ? 0 : gap_out;
	if (eg * 2 >= area.w) {
		eg = (area.w - 1) / 2;
	}
	if (eg * 2 >= area.h) {
		eg = (area.h - 1) / 2;
	}
	eg = eg < 0 ? 0 : eg;
	struct tile_box b = { area.x + eg, area.y + eg, at_least_1(area.w - 2 * eg),
		at_least_1(area.h - 2 * eg) };
	ratio = clamp_ratio(ratio);
	if (layout == TILE_LAYOUT_WORKSTATION) {   /* rr/workstation: its own gaps, from area */
		tile_station_arrange(area, n, ratio, gap_in, gap_out, out, NULL);
		return;
	}
	if (n == 1 || layout == TILE_LAYOUT_MONOCLE) {
		for (int i = 0; i < n; i++) {
			out[i] = b;
		}
		return;
	}
	switch (layout) {
	case TILE_LAYOUT_COLUMNS:
		even(b, !turned, n, gap, out);   /* (turned: rows) */
		return;
	case TILE_LAYOUT_DWINDLE:
		for (int i = 0; i < n; i++) {
			if (i == n - 1) {
				out[i] = b;
				break;
			}
			/* across while the piece left is wider than tall, as Hyprland's
			 * dwindle turns, so that a wide screen's pieces stay readable */
			bool across = (b.w >= b.h) != turned;
			struct tile_box first, rest;
			split(b, across, i == 0 ? ratio : 0.5, gap, &first, &rest);
			out[i] = first;
			b = rest;
		}
		return;
	case TILE_LAYOUT_CENTERED: {
		bool across = (b.w >= b.h) != turned;
		if (centered(b, across, n, nm, ratio, gap, out)) {
			if (shape && shape->mirror) {
				mirror(b, across, n, out);
			}
			return;
		}
	}
		/* fall through: two sheets, or no room, are master and stack */
		__attribute__((fallthrough));
	case TILE_LAYOUT_MASTER:
	default: {
		struct tile_box master, stack;
		/* on a screen taller than wide, the master is on top; turned, the
		 * other way about */
		bool across = (b.w >= b.h) != turned;
		if (nm >= n) {
			/* rr/tiling: every one a master, one over the other */
			even(b, !across, n, gap, out);
		} else {
			split(b, across, ratio, gap, &master, &stack);
			even(master, !across, nm, gap, out);
			even(stack, !across, n - nm, gap, out + nm);
		}
		if (shape && shape->mirror) {
			mirror(b, across, n, out);
		}
		return;
	}
	}
}

/* ---- rr/workstation: the editor in its case, the side cabinet by it ---- */

static int clampi(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static int g_tray_want;

void tile_station_tray_want(int px)
{
	g_tray_want = px < 0 ? 0 : px;
}

void tile_station_arrange(struct tile_box area, int n, double ratio, int gap_in, int gap_out,
	struct tile_box *out, struct tile_station *st)
{
	int eg = gap_out < 0 ? 0 : gap_out;
	eg = eg * 2 >= area.w || eg * 2 >= area.h ? 0 : eg;
	struct tile_station s;
	/* (room kept under it for its feet and its shadow on the desk) */
	int foot = clampi(area.h / 80, 14, 20);
	s.carcass = (struct tile_box){ area.x + eg, area.y + eg, at_least_1(area.w - 2 * eg),
		at_least_1(area.h - 2 * eg - foot) };
	/* the carcass round it all: a cornice rail along the top for the nameboard, a plinth
	 * at its foot, a rail down each side, a stile between the editor and the cabinet */
	struct tile_box c = s.carcass;
	s.cornice = clampi(c.h / 32, 30, 42);
	s.plinth = clampi(c.h / 70, 14, 20);
	int rail = clampi(c.w / 240, 6, 10);
	struct tile_box b = { c.x + rail, c.y + s.cornice, at_least_1(c.w - 2 * rail),
		at_least_1(c.h - s.cornice - s.plinth) };
	int gap = gap_in < 12 ? 12 : gap_in;
	s.portrait = b.h > b.w;
	ratio = clamp_ratio(ratio);
	if (!s.portrait) {
		/* the cabinet never narrower than a terminal of 60 columns wants (about 420
		 * pixels) nor than a fifth, the editor never less than half */
		int side_min = clampi(b.w / 5, 1, 420);
		int room = b.w - gap;
		int ew = clampi((int)lround(room * ratio), room / 2, room - side_min);
		ew = clampi(ew, 1, room > 1 ? room - 1 : 1);
		s.editor = (struct tile_box){ b.x, b.y, ew, b.h };
		s.side = (struct tile_box){ b.x + ew + gap, b.y, at_least_1(room - ew), b.h };
	} else {
		/* stacked downward: a little less of the height for the editor, for the
		 * terminal and the tray under it are both as wide as the screen */
		int room = b.h - gap;
		int eh = clampi((int)lround(room * (ratio - 0.07)), room * 2 / 5, room - room / 4);
		eh = clampi(eh, 1, room > 1 ? room - 1 : 1);
		s.editor = (struct tile_box){ b.x, b.y, b.w, eh };
		s.side = (struct tile_box){ b.x, b.y + eh + gap, b.w, at_least_1(room - eh) };
	}
	/* the cabinet's lip round the bay, and the tray along its foot */
	int lip = clampi((s.portrait ? s.side.h : s.side.w) / 30, 14, 22);
	int th = g_tray_want > 0 ? g_tray_want
		: s.portrait ? clampi(s.side.h * 34 / 100, 150, 260) : clampi(s.side.h * 36 / 100, 220, 420);
	th = th > s.side.h * 45 / 100 ? s.side.h * 45 / 100 : th;
	s.tray = (struct tile_box){ s.side.x, s.side.y + s.side.h - th, s.side.w, th };
	s.bay = (struct tile_box){ s.side.x + lip, s.side.y + lip, at_least_1(s.side.w - 2 * lip),
		at_least_1(s.side.h - th - 2 * lip) };
	if (out && n > 0) {
		out[0] = s.editor;
		if (n > 1) {
			/* the bay's sheets side by side in a bay more than twice as wide as
			 * tall (a portrait screen's), else one under the other */
			even(s.bay, s.bay.w > s.bay.h * 2, n - 1, gap, out + 1);
		}
	}
	if (st) {
		*st = s;
	}
}

/* ---- which way ---- */

bool tile_dir_parse(const char *s, enum tile_dir *out)
{
	static const struct { const char *name; enum tile_dir d; } NAMES[] = {
		{ "left", TILE_LEFT }, { "l", TILE_LEFT }, { "h", TILE_LEFT },
		{ "right", TILE_RIGHT }, { "r", TILE_RIGHT },
		{ "up", TILE_UP }, { "u", TILE_UP }, { "k", TILE_UP }, { "top", TILE_UP },
		{ "down", TILE_DOWN }, { "d", TILE_DOWN }, { "j", TILE_DOWN }, { "bottom", TILE_DOWN },
	};
	for (size_t i = 0; s && i < sizeof NAMES / sizeof NAMES[0]; i++) {
		if (!strcasecmp(s, NAMES[i].name)) {
			*out = NAMES[i].d;
			return true;
		}
	}
	/* (l alone is Hyprland's left, as in movefocus l; vim's l, right, is
	 * written right) */
	return false;
}

/* how far b is from f that way, and across: below 1 along, it is not that way.
 * edges: b must lie past f's edge (tiled sheets); else past its middle
 * (floating ones lying over each other) */
static bool way_of(const struct tile_box *f, const struct tile_box *b, enum tile_dir d, bool edges,
	double *along, double *across, bool *overlap)
{
	double fx = f->x + f->w / 2.0, fy = f->y + f->h / 2.0;
	double bx = b->x + b->w / 2.0, by = b->y + b->h / 2.0;
	bool lr = d == TILE_LEFT || d == TILE_RIGHT;
	if (edges) {
		/* (a pixel or two of slop, for gaps of nothing) */
		switch (d) {
		case TILE_LEFT:
			*along = (double)f->x - (b->x + b->w) + 2.0;
			break;
		case TILE_RIGHT:
			*along = (double)b->x - (f->x + f->w) + 2.0;
			break;
		case TILE_UP:
			*along = (double)f->y - (b->y + b->h) + 2.0;
			break;
		case TILE_DOWN:
		default:
			*along = (double)b->y - (f->y + f->h) + 2.0;
			break;
		}
		if (*along < 0.0) {
			return false;
		}
		*along += 1.0;
	} else {
		*along = d == TILE_LEFT ? fx - bx : d == TILE_RIGHT ? bx - fx : d == TILE_UP ? fy - by : by - fy;
		if (*along < 1.0) {
			return false;
		}
	}
	*across = lr ? fabs(by - fy) : fabs(bx - fx);
	*overlap = lr ? b->y < f->y + f->h && f->y < b->y + b->h : b->x < f->x + f->w && f->x < b->x + b->w;
	return true;
}

int tile_pick_dir(const struct tile_box *boxes, int n, int from, enum tile_dir d)
{
	if (from < 0 || from >= n) {
		return -1;
	}
	const struct tile_box *f = &boxes[from];
	for (int pass = 0; pass < 2; pass++) {
		int best = -1;
		double best_score = 0.0;
		for (int i = 0; i < n; i++) {
			double along, across;
			bool overlap;
			if (i == from || !way_of(f, &boxes[i], d, pass == 0, &along, &across, &overlap)) {
				continue;
			}
			/* past the middle only counts for one lying over this one */
			const struct tile_box *b = &boxes[i];
			if (pass == 1 && !(b->x < f->x + f->w && f->x < b->x + b->w && b->y < f->y + f->h
					&& f->y < b->y + b->h)) {
				continue;
			}
			/* overlapping across counts for nothing: a stack's sheets beside a
			 * master are all to its right, the nearest of them first */
			double score = along + (overlap ? 0.0 : across * 2.0) + across * 0.001;
			if (best < 0 || score < best_score) {
				best = i;
				best_score = score;
			}
		}
		if (best >= 0) {
			return best;
		}
	}
	return -1;
}

/* ---- actions ---- */

static const char *const ACT_NAMES[TILE_ACT_COUNT] = {
	[TILE_ACT_NONE] = "none",
	[TILE_ACT_EXEC] = "exec",
	[TILE_ACT_CLOSE] = "close",
	[TILE_ACT_FULLSCREEN] = "fullscreen",
	[TILE_ACT_MAXIMIZE] = "maximize",
	[TILE_ACT_FOLD] = "fold",
	[TILE_ACT_FLOAT] = "float",
	[TILE_ACT_TILING] = "tiling",
	[TILE_ACT_LAYOUT] = "layout",
	[TILE_ACT_RATIO] = "ratio",
	[TILE_ACT_GAP] = "gap",
	[TILE_ACT_FOCUS] = "focus",
	[TILE_ACT_MOVE] = "move",
	[TILE_ACT_PROMOTE] = "promote",
	[TILE_ACT_CYCLE] = "cycle",
	[TILE_ACT_WORKSPACE] = "workspace",
	[TILE_ACT_TO_WORKSPACE] = "movetoworkspace",
	[TILE_ACT_TO_WORKSPACE_SILENT] = "movetoworkspacesilent",
	[TILE_ACT_PIN] = "pin",
	[TILE_ACT_CENTER] = "center",
	[TILE_ACT_TERMINAL] = "terminal",
	[TILE_ACT_BROWSER] = "browser",
	[TILE_ACT_FILES] = "files",
	[TILE_ACT_EDITOR] = "editor",
	[TILE_ACT_DRAWER] = "drawer",
	[TILE_ACT_SHELF] = "shelf",
	[TILE_ACT_CONSOLE] = "console",
	[TILE_ACT_POST] = "post",
	[TILE_ACT_LOCK] = "lock",
	[TILE_ACT_LOGOUT] = "logout",
	[TILE_ACT_SNIP] = "snip",
	[TILE_ACT_CLIPBOARD] = "clipboard",
	[TILE_ACT_SWITCHER] = "switcher",
	[TILE_ACT_RELOAD] = "reload",
	[TILE_ACT_RESIZE] = "resize",
	[TILE_ACT_SPLIT] = "split",
	[TILE_ACT_LAUNCHER] = "launcher",
	[TILE_ACT_WINDOW] = "window",
	[TILE_ACT_LIGHTNING] = "lightning",
	[TILE_ACT_POWER] = "power",
	[TILE_ACT_SUSPEND] = "suspend",
	[TILE_ACT_REBOOT] = "reboot",
	[TILE_ACT_SETTINGS] = "settings",   /* rr/settings */
	[TILE_ACT_POWEROFF] = "poweroff",
	[TILE_ACT_SCREEN] = "focusscreen",
	[TILE_ACT_TO_SCREEN] = "movetoscreen",
	[TILE_ACT_POINTER] = "pointer",
	[TILE_ACT_SOUND] = "sound",
	[TILE_ACT_CABINET] = "cabinet",   /* rr/console */
	[TILE_ACT_NOTE] = "note",   /* rr/tanzaku */
	[TILE_ACT_BUTTON] = "button",
	[TILE_ACT_PSEUDO] = "pseudo",
	[TILE_ACT_SPECIAL] = "togglespecial",
	[TILE_ACT_GROUP] = "togglegroup",
	[TILE_ACT_GROUP_ACTIVE] = "changegroupactive",
	[TILE_ACT_INTO_GROUP] = "moveintogroup",
	[TILE_ACT_OUT_OF_GROUP] = "moveoutofgroup",
	[TILE_ACT_LOCK_GROUPS] = "lockgroups",
	[TILE_ACT_LOCK_GROUP] = "lockactivegroup",
	[TILE_ACT_SNAP] = "snap",
	[TILE_ACT_MASTERS] = "masters",
	[TILE_ACT_ORIENT] = "orientation",
	[TILE_ACT_FAKEFULL] = "fakefullscreen",
	[TILE_ACT_WORKSTATION] = "workstation",   /* rr/workstation */
	[TILE_ACT_FOCUS_LAST] = "focuscurrentorlast",
	[TILE_ACT_TO_TOP] = "bringactivetotop",
	[TILE_ACT_BALANCE] = "balance",
	[TILE_ACT_ROTATE] = "rotate",
	[TILE_ACT_MINIMIZE] = "minimize",
	[TILE_ACT_RESTORE_LAST] = "restorelast",
	[TILE_ACT_SWAP_NEXT] = "swapnext",
	[TILE_ACT_BRING_WS] = "bringworkspace",
	[TILE_ACT_RECORD] = "record",   /* rr/capture */
};

/* rr/tiling: the master's side by name (orientation, layoutmsg orientationX) */
static const char *const ORIENT_NAMES[TILE_ORIENT_COUNT] = { "left", "top", "right", "bottom",
	"center" };

static bool orient_arg(const char *s, int *out)
{
	if (!s || !*s || !strcasecmp(s, "next")) {
		*out = TILE_ORIENT_NEXT;
		return true;
	}
	if (!strcasecmp(s, "prev") || !strcasecmp(s, "previous")) {
		*out = TILE_ORIENT_PREV;
		return true;
	}
	for (int i = 0; i < TILE_ORIENT_COUNT; i++) {
		if (!strcasecmp(s, ORIENT_NAMES[i])) {
			*out = i;
			return true;
		}
	}
	if (!strcasecmp(s, "centre")) {
		*out = TILE_ORIENT_CENTER;
		return true;
	}
	return false;
}

/* lock, unlock, toggle (or nothing): 1, 0, -1 */
static bool lock_arg(const char *s, int *out)
{
	if (!s || !*s || !strcasecmp(s, "toggle")) {
		*out = -1;
	} else if (!strcasecmp(s, "lock") || !strcasecmp(s, "on")) {
		*out = 1;
	} else if (!strcasecmp(s, "unlock") || !strcasecmp(s, "off")) {
		*out = 0;
	} else {
		return false;
	}
	return true;
}

const char *tile_act_name(enum tile_act a)
{
	return a >= 0 && a < TILE_ACT_COUNT && ACT_NAMES[a] ? ACT_NAMES[a] : "?";
}

__attribute__((format(printf, 3, 4)))
static void say(char *err, size_t errn, const char *fmt, ...)
{
	if (err && errn) {
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(err, errn, fmt, ap);
		va_end(ap);
	}
}

/* a whole number from 1 to max, and nothing after it */
static bool whole(const char *s, int max, int *out)
{
	if (!s || !*s) {
		return false;
	}
	char *end;
	long v = strtol(s, &end, 10);
	if (*end || v < 1 || v > max) {
		return false;
	}
	*out = (int)v;
	return true;
}

static bool number(const char *s, double *out, bool *abs)
{
	if (!s || !*s) {
		return false;
	}
	*abs = !(s[0] == '+' || s[0] == '-');
	char *end;
	double v = strtod(s, &end);
	if (*end || !isfinite(v)) {
		return false;
	}
	*out = v;
	return true;
}

static bool ws_arg(const char *s, int *out)
{
	if (whole(s, TILE_WS_MAX, out)) {
		return true;
	}
	if (s && (!strcasecmp(s, "next") || !strcasecmp(s, "e+1") || !strcasecmp(s, "+1"))) {
		*out = TILE_WS_NEXT;
		return true;
	}
	if (s && (!strcasecmp(s, "prev") || !strcasecmp(s, "e-1") || !strcasecmp(s, "-1"))) {
		*out = TILE_WS_PREV;
		return true;
	}
	if (s && (!strcasecmp(s, "previous") || !strcasecmp(s, "back"))) {
		*out = TILE_WS_BACK;
		return true;
	}
	/* rr/tiling: the scratchpad, by Hyprland's name for it too (special:NAME;
	 * there is the one) */
	if (s && (!strcasecmp(s, "special") || !strncasecmp(s, "special:", 8)
			|| !strcasecmp(s, "scratchpad"))) {
		*out = TILE_WS_SPECIAL;
		return true;
	}
	return false;
}

/* rr/tiling: Hyprland's layoutmsg, what it means here; false for one this
 * does not know (then read as a layout) */
static bool layoutmsg(const char *arg, struct tile_action *out)
{
	char word[40] = "";
	const char *rest = arg;
	size_t n = 0;
	while (*rest && !isspace((unsigned char)*rest) && n + 1 < sizeof word) {
		word[n++] = *rest++;
	}
	word[n] = '\0';
	while (isspace((unsigned char)*rest)) {
		rest++;
	}
	if (!strcasecmp(word, "mfact") || !strcasecmp(word, "splitratio")) {
		out->act = TILE_ACT_RATIO;
		/* rr/tiling: Hyprland's "mfact exact 0.5", and the presets in turn */
		if (!strncasecmp(rest, "exact", 5) && isspace((unsigned char)rest[5])) {
			rest += 6;
			while (isspace((unsigned char)*rest)) {
				rest++;
			}
			out->abs = true;
			char *end;
			out->num = strtod(rest, &end);
			return end != rest && !*end && isfinite(out->num);
		}
		if (!strcasecmp(rest, "cycle")) {
			out->arg = 1;
			return true;
		}
		return number(rest, &out->num, &out->abs);
	}
	/* rr/tiling: the master's side, and the rest of Hyprland's master messages */
	if (!strncasecmp(word, "orientation", 11) && !*rest) {
		int o;
		if (orient_arg(word + 11, &o)) {
			out->act = TILE_ACT_ORIENT;
			out->arg = o;
			/* (orientationcenter as it was read before: the centred layout) */
			if (o == TILE_ORIENT_CENTER) {
				out->act = TILE_ACT_LAYOUT;
				out->arg = TILE_LAYOUT_CENTERED;
			}
			return true;
		}
	}
	static const struct { const char *msg; enum tile_act a; int arg; } MSG[] = {
		{ "togglesplit", TILE_ACT_SPLIT, 0 }, { "swapwithmaster", TILE_ACT_PROMOTE, 0 },
		{ "focusmaster", TILE_ACT_PROMOTE, 0 }, { "cyclenext", TILE_ACT_CYCLE, 1 },
		{ "cycleprev", TILE_ACT_CYCLE, -1 },
		{ "pseudo", TILE_ACT_PSEUDO, 0 },
		/* rr/tiling */
		{ "addmaster", TILE_ACT_MASTERS, 1 }, { "removemaster", TILE_ACT_MASTERS, -1 },
		{ "rollnext", TILE_ACT_ROTATE, 1 }, { "rollprev", TILE_ACT_ROTATE, -1 },
		{ "rotate", TILE_ACT_ROTATE, 1 }, { "balance", TILE_ACT_BALANCE, 0 },
		{ "swapnext", TILE_ACT_SWAP_NEXT, 1 }, { "swapprev", TILE_ACT_SWAP_NEXT, -1 },
	};
	for (size_t i = 0; i < sizeof MSG / sizeof MSG[0]; i++) {
		if (!strcasecmp(word, MSG[i].msg) && !*rest) {
			out->act = MSG[i].a;
			out->arg = MSG[i].arg;
			return true;
		}
	}
	return false;
}

/* rr/tiling: "left", "super+left", "SUPER+right": the button and what is held */
static bool button_arg(const char *s, struct tile_action *out)
{
	char buf[64];
	snprintf(buf, sizeof buf, "%s", s);
	char *sp = buf;
	while (*sp && !isspace((unsigned char)*sp)) {
		sp++;
	}
	const char *state = "";
	if (*sp) {
		*sp++ = '\0';
		while (isspace((unsigned char)*sp)) {
			sp++;
		}
		state = sp;
	}
	uint32_t mods = 0;
	int btn = 0;
	char *save = NULL;
	for (char *tok = strtok_r(buf, "+", &save); tok; tok = strtok_r(NULL, "+", &save)) {
		if (!strcasecmp(tok, "super") || !strcasecmp(tok, "logo") || !strcasecmp(tok, "win")) {
			mods |= TILE_MOD_LOGO;
		} else if (!strcasecmp(tok, "shift")) {
			mods |= TILE_MOD_SHIFT;
		} else if (!strcasecmp(tok, "ctrl") || !strcasecmp(tok, "control")) {
			mods |= TILE_MOD_CTRL;
		} else if (!strcasecmp(tok, "alt")) {
			mods |= TILE_MOD_ALT;
		} else if (!btn && (!strcasecmp(tok, "left") || !strcasecmp(tok, "mouse:272"))) {
			btn = TILE_BTN_LEFT;
		} else if (!btn && (!strcasecmp(tok, "right") || !strcasecmp(tok, "mouse:273"))) {
			btn = TILE_BTN_RIGHT;
		} else if (!btn && (!strcasecmp(tok, "middle") || !strcasecmp(tok, "mouse:274"))) {
			btn = TILE_BTN_MIDDLE;
		} else {
			return false;
		}
	}
	if (!btn) {
		return false;
	}
	double st;
	/* rr/tiling: "click 2", a double click at a double click's pace */
	out->count = 1;
	if (!strncasecmp(state, "click", 5) && isspace((unsigned char)state[5])) {
		char *end;
		long k = strtol(state + 6, &end, 10);
		if (*end || k < 1 || k > 4) {
			return false;
		}
		out->count = (int)k;
		state = "click";
	} else if (!strcasecmp(state, "double") || !strcasecmp(state, "dblclick")) {
		out->count = 2;
		state = "click";
	}
	if (!*state || !strcasecmp(state, "click")) {
		st = 2.0;
	} else if (!strcasecmp(state, "down") || !strcasecmp(state, "press")) {
		st = 1.0;
	} else if (!strcasecmp(state, "up") || !strcasecmp(state, "release")) {
		st = 0.0;
	} else {
		return false;
	}
	out->arg = btn;
	out->num = st;
	out->num2 = (double)mods;
	return true;
}

bool tile_action_parse(const char *s, struct tile_action *out, char *err, size_t errn)
{
	memset(out, 0, sizeof *out);
	if (err && errn) {
		err[0] = '\0';
	}
	while (s && isspace((unsigned char)*s)) {
		s++;
	}
	if (!s || !*s) {
		say(err, errn, "%s", "no action");
		return false;
	}
	char verb[40];
	size_t n = 0;
	while (s[n] && !isspace((unsigned char)s[n]) && n + 1 < sizeof verb) {
		verb[n] = s[n];
		n++;
	}
	verb[n] = '\0';
	const char *rest = s + n;
	while (isspace((unsigned char)*rest)) {
		rest++;
	}
	/* the argument, without the spaces after it */
	char arg[TILE_CMD_MAX];
	snprintf(arg, sizeof arg, "%s", rest);
	for (size_t k = strlen(arg); k > 0 && isspace((unsigned char)arg[k - 1]); k--) {
		arg[k - 1] = '\0';
	}
	int act = -1;
	for (int i = 0; i < TILE_ACT_COUNT; i++) {
		if (ACT_NAMES[i] && !strcasecmp(verb, ACT_NAMES[i])) {
			act = i;
			break;
		}
	}
	/* Hyprland's names for the same, so a bind can be copied across */
	if (act < 0) {
		static const struct { const char *name; enum tile_act a; } ALIAS[] = {
			{ "killactive", TILE_ACT_CLOSE }, { "togglefloating", TILE_ACT_FLOAT },
			{ "movefocus", TILE_ACT_FOCUS }, { "movewindow", TILE_ACT_MOVE },
			{ "focusmonitor", TILE_ACT_SCREEN }, { "movewindowmonitor", TILE_ACT_TO_SCREEN },
			{ "swapwindow", TILE_ACT_MOVE }, { "swap", TILE_ACT_MOVE },
			{ "centerwindow", TILE_ACT_CENTER },
			{ "maximise", TILE_ACT_MAXIMIZE }, { "unfold", TILE_ACT_MAXIMIZE },
			{ "exit", TILE_ACT_LOGOUT }, { "screenshot", TILE_ACT_SNIP },
			{ "apps", TILE_ACT_SHELF }, { "resizeactive", TILE_ACT_RESIZE },
			{ "notifications", TILE_ACT_POST }, { "controlpanel", TILE_ACT_CONSOLE },
			{ "dock", TILE_ACT_DRAWER }, { "togglesplit", TILE_ACT_SPLIT },
			{ "layoutmsg", TILE_ACT_LAYOUT }, { "splitratio", TILE_ACT_RATIO },
			{ "cyclenext", TILE_ACT_CYCLE }, { "swapmaster", TILE_ACT_PROMOTE },
			/* rr/tiling */
			{ "togglespecialworkspace", TILE_ACT_SPECIAL }, { "scratchpad", TILE_ACT_SPECIAL },
			{ "special", TILE_ACT_SPECIAL }, { "pseudotile", TILE_ACT_PSEUDO },
			{ "focusworkspaceoncurrentmonitor", TILE_ACT_BRING_WS },
			{ "group", TILE_ACT_GROUP }, { "groupnext", TILE_ACT_GROUP_ACTIVE },
			{ "snapwindow", TILE_ACT_SNAP }, { "unminimise", TILE_ACT_RESTORE_LAST },
			{ "minimise", TILE_ACT_MINIMIZE }, { "lockgroup", TILE_ACT_LOCK_GROUP },
		};
		for (size_t i = 0; i < sizeof ALIAS / sizeof ALIAS[0]; i++) {
			if (!strcasecmp(verb, ALIAS[i].name)) {
				act = (int)ALIAS[i].a;
				break;
			}
		}
	}
	/* rr/tiling: Hyprland's names that are one of ours with its argument */
	if (act < 0) {
		static const struct { const char *name; enum tile_act a; int arg; } ALIAS_ARG[] = {
			{ "addmaster", TILE_ACT_MASTERS, 1 }, { "removemaster", TILE_ACT_MASTERS, -1 },
			{ "focusurgentorlast", TILE_ACT_FOCUS_LAST, 1 },
			{ "focuslast", TILE_ACT_FOCUS_LAST, 0 },
			{ "rollnext", TILE_ACT_ROTATE, 1 }, { "rollprev", TILE_ACT_ROTATE, -1 },
			{ "cycleprev", TILE_ACT_CYCLE, -1 }, { "orientationnext", TILE_ACT_ORIENT,
				TILE_ORIENT_NEXT }, { "orientationprev", TILE_ACT_ORIENT, TILE_ORIENT_PREV },
			{ "unminimize", TILE_ACT_RESTORE_LAST, 0 }, { "restore", TILE_ACT_RESTORE_LAST, 0 },
			{ "fakefullscreen", TILE_ACT_FAKEFULL, 0 }, { "equalize", TILE_ACT_BALANCE, 0 },
			{ "swapwithmaster", TILE_ACT_PROMOTE, 0 }, { "totop", TILE_ACT_TO_TOP, 0 },
			{ "raise", TILE_ACT_TO_TOP, 0 }, { "swapprev", TILE_ACT_SWAP_NEXT, -1 },
		};
		for (size_t i = 0; i < sizeof ALIAS_ARG / sizeof ALIAS_ARG[0]; i++) {
			if (!strcasecmp(verb, ALIAS_ARG[i].name)) {
				if (arg[0]) {
					say(err, errn, "%s takes nothing after it", ALIAS_ARG[i].name);
					return false;
				}
				out->act = ALIAS_ARG[i].a;
				out->arg = ALIAS_ARG[i].arg;
				return true;
			}
		}
		/* "alterzorder top" */
		if (!strcasecmp(verb, "alterzorder") && !strcasecmp(arg, "top")) {
			out->act = TILE_ACT_TO_TOP;
			return true;
		}
	}
	if (act < 0) {
		say(err, errn, "no action called \"%s\"", verb);
		return false;
	}
	out->act = (enum tile_act)act;
	/* rr/tiling: layoutmsg's messages, and the scratchpad gone to as a stack */
	if (!strcasecmp(verb, "layoutmsg") && arg[0] && layoutmsg(arg, out)) {
		return true;
	}
	if (out->act == TILE_ACT_WORKSPACE && arg[0] && ws_arg(arg, &out->arg)
		&& out->arg == TILE_WS_SPECIAL) {
		out->act = TILE_ACT_SPECIAL;
		out->arg = 0;
		return true;
	}
	switch (out->act) {
	case TILE_ACT_SETTINGS:   /* rr/settings: nothing, or the leaf to open at ("settings sound") */
		for (const char *c = arg; *c; c++) {
			if (!isalnum((unsigned char)*c) || c - arg >= 31) {
				say(err, errn, "settings takes the name of a leaf, such as sound, not \"%s\"", arg);
				return false;
			}
		}
		snprintf(out->cmd, sizeof out->cmd, "%s", arg);
		return true;
	case TILE_ACT_SNIP:     /* rr/capture: nothing (an area picked), screen, window */
	case TILE_ACT_RECORD:   /* rr/capture: nothing (an area picked), screen */
	{
		const char *w = !strcasecmp(arg, "region") || !strcasecmp(arg, "area") ? "" : arg;
		if (w[0] && strcasecmp(w, "screen")
			&& (out->act == TILE_ACT_RECORD || strcasecmp(w, "window"))) {
			say(err, errn, out->act == TILE_ACT_SNIP ? "snip is nothing, screen or window, not \"%s\""
				: "record is nothing or screen, not \"%s\"", w);
			return false;
		}
		snprintf(out->cmd, sizeof out->cmd, "%s", w);
	}
		for (char *c = out->cmd; *c; c++) {
			*c = (char)tolower((unsigned char)*c);
		}
		return true;
	case TILE_ACT_WORKSTATION:   /* rr/workstation: toggle (nothing), enter, leave */
		if (arg[0] && strcmp(arg, "toggle") && strcmp(arg, "enter") && strcmp(arg, "leave")) {
			say(err, errn, "workstation is toggle, enter or leave, not \"%s\"", arg);
			return false;
		}
		snprintf(out->cmd, sizeof out->cmd, "%s", arg);
		return true;
	case TILE_ACT_NOTE:   /* rr/tanzaku: nothing or "new [dye]" a new strip, "undo" the last back */
		if (strlen(arg) >= sizeof out->cmd) {
			say(err, errn, "%s", "note is new [dye] or undo");
			return false;
		}
		if (arg[0] && strncmp(arg, "new", 3) && strcmp(arg, "undo")) {
			say(err, errn, "note is new [dye] or undo, not \"%s\"", arg);
			return false;
		}
		snprintf(out->cmd, sizeof out->cmd, "%s", arg);
		return true;
	case TILE_ACT_CABINET:   /* rr/console: what to do with the drawers, as words */
		if (!arg[0] || strlen(arg) >= sizeof out->cmd) {
			say(err, errn, "%s", "cabinet needs what to do: click X Y, wifi, bt, shut, type ...");
			return false;
		}
		snprintf(out->cmd, sizeof out->cmd, "%s", arg);
		return true;
	case TILE_ACT_SPECIAL:
		return true;   /* (Hyprland's name after it: there is the one scratchpad) */
	/* ---- rr/tiling ---- */
	case TILE_ACT_INTO_GROUP:
	case TILE_ACT_SNAP:
		if (!tile_dir_parse(arg, &out->dir)) {
			say(err, errn, "a way: left, right, up or down, not \"%s\"", arg);
			return false;
		}
		return true;
	case TILE_ACT_OUT_OF_GROUP:
		/* (a way: before the group's tile, left or up, or after it) */
		if (!arg[0]) {
			return true;
		}
		if (!tile_dir_parse(arg, &out->dir)) {
			say(err, errn, "moveoutofgroup takes a way or nothing, not \"%s\"", arg);
			return false;
		}
		out->arg = out->dir == TILE_LEFT || out->dir == TILE_UP ? 1 : 0;
		return true;
	case TILE_ACT_LOCK_GROUPS:
	case TILE_ACT_LOCK_GROUP:
		if (!lock_arg(arg, &out->arg)) {
			say(err, errn, "%s is lock, unlock or toggle, not \"%s\"", ACT_NAMES[act], arg);
			return false;
		}
		return true;
	case TILE_ACT_MASTERS:
		out->arg = 1;
		if (!arg[0] || !strcmp(arg, "+1") || !strcasecmp(arg, "add")) {
			return true;
		}
		if (!strcmp(arg, "-1") || !strcasecmp(arg, "remove")) {
			out->arg = -1;
			return true;
		}
		say(err, errn, "masters is +1 or -1, not \"%s\"", arg);
		return false;
	case TILE_ACT_ORIENT:
		if (!orient_arg(arg, &out->arg)) {
			say(err, errn, "orientation is left, top, right, bottom, center, next or prev,"
				" not \"%s\"", arg);
			return false;
		}
		return true;
	case TILE_ACT_SWAP_NEXT:
	case TILE_ACT_ROTATE:
		out->arg = 1;
		if (!arg[0] || !strcasecmp(arg, "next") || !strcmp(arg, "+1")) {
			return true;
		}
		if (!strcasecmp(arg, "prev") || !strcmp(arg, "-1")) {
			out->arg = -1;
			return true;
		}
		say(err, errn, "%s is next or prev, not \"%s\"", ACT_NAMES[act], arg);
		return false;
	case TILE_ACT_FOCUS_LAST:
		if (arg[0]) {
			say(err, errn, "%s takes nothing after it", ACT_NAMES[act]);
			return false;
		}
		return true;
	case TILE_ACT_FULLSCREEN:
		/* Hyprland's fullscreen 1: opened out, the clock and the bars still seen */
		if (!arg[0] || !strcmp(arg, "0")) {
			return true;
		}
		if (!strcmp(arg, "1") || !strcasecmp(arg, "maximize") || !strcasecmp(arg, "maximized")) {
			out->act = TILE_ACT_MAXIMIZE;
			return true;
		}
		say(err, errn, "fullscreen is 0 (the whole screen) or 1 (opened out), not \"%s\"", arg);
		return false;
	/* ---- end rr/tiling ---- */
	case TILE_ACT_BUTTON:
		if (!button_arg(arg, out)) {
			say(err, errn, "button takes [super+]left|right|middle [down|up|click], not \"%s\"",
				arg);
			return false;
		}
		return true;
	case TILE_ACT_GROUP_ACTIVE:
		out->arg = 1;
		if (!arg[0] || !strcasecmp(arg, "f") || !strcasecmp(arg, "forward")
			|| !strcasecmp(arg, "next")) {
			return true;
		}
		if (!strcasecmp(arg, "b") || !strcasecmp(arg, "back") || !strcasecmp(arg, "prev")) {
			out->arg = -1;
			return true;
		}
		say(err, errn, "changegroupactive is f or b, not \"%s\"", arg);
		return false;
	case TILE_ACT_EXEC:
		if (strlen(rest) >= sizeof out->cmd) {
			say(err, errn, "the command is longer than %zu characters", sizeof out->cmd - 1);
			return false;
		}
		if (!arg[0]) {
			say(err, errn, "%s", "exec needs a command");
			return false;
		}
		snprintf(out->cmd, sizeof out->cmd, "%s", arg);
		return true;
	case TILE_ACT_TILING:
		out->arg = -1;
		if (!arg[0] || !strcasecmp(arg, "toggle")) {
			return true;
		}
		if (!strcasecmp(arg, "on") || !strcasecmp(arg, "yes")) {
			out->arg = 1;
			return true;
		}
		if (!strcasecmp(arg, "off") || !strcasecmp(arg, "no")) {
			out->arg = 0;
			return true;
		}
		say(err, errn, "tiling is on, off or toggle, not \"%s\"", arg);
		return false;
	case TILE_ACT_LAYOUT: {
		out->arg = -1;
		enum tile_layout l;
		if (!arg[0] || !strcasecmp(arg, "next") || !strcasecmp(arg, "togglesplit")) {
			return true;
		}
		if (tile_layout_parse(arg, &l)) {
			out->arg = (int)l;
			return true;
		}
		say(err, errn, "layout is master, dwindle, columns, monocle, centered or next, not \"%s\"",
			arg);
		return false;
	}
	case TILE_ACT_RATIO:
	case TILE_ACT_GAP:
		if (out->act == TILE_ACT_RATIO && !strcasecmp(arg, "cycle")) {
			out->arg = 1;   /* rr/tiling: 1/3, 1/2, 2/3 in turn */
			return true;
		}
		if (!number(arg, &out->num, &out->abs)) {
			say(err, errn, "a number such as +0.05 or 0.6, not \"%s\"", arg);
			return false;
		}
		return true;
	case TILE_ACT_SOUND:
		/* "sound furin": the name is looked up where it is played (wm.c) */
		if (!arg[0] || strchr(arg, ' ') || strlen(arg) >= 40) {
			say(err, errn, "sound takes the name of one, such as furin, not \"%s\"", arg);
			return false;
		}
		snprintf(out->cmd, sizeof out->cmd, "%s", arg);
		return true;
	case TILE_ACT_POINTER: {
		/* "pointer 400 300": where on the layout */
		char *e1 = NULL, *e2 = NULL;
		double px = strtod(arg, &e1);
		while (e1 && (*e1 == ' ' || *e1 == ',')) {
			e1++;
		}
		double py = e1 && *e1 ? strtod(e1, &e2) : NAN;
		if (e1 == arg || !e2 || *e2 || !isfinite(px) || !isfinite(py)) {
			say(err, errn, "pointer takes where on the layout, such as 400 300, not \"%s\"", arg);
			return false;
		}
		out->num = px;
		out->num2 = py;
		return true;
	}
	case TILE_ACT_RESIZE: {
		/* "resize 80 0", "resize -80 0", Hyprland's "80 0" or "80,0" */
		char *e1 = NULL, *e2 = NULL;
		double dx = strtod(arg, &e1);
		while (e1 && (*e1 == ' ' || *e1 == ',' || *e1 == '\t')) {
			e1++;
		}
		double dy = e1 && *e1 ? strtod(e1, &e2) : 0.0;
		if (e1 == arg || (e2 && *e2) || !isfinite(dx) || !isfinite(dy)
			|| fabs(dx) > 4000.0 || fabs(dy) > 4000.0 || (dx == 0.0 && dy == 0.0)) {
			say(err, errn, "resize takes points wider and taller, such as 80 0, not \"%s\"", arg);
			return false;
		}
		out->num = dx;
		out->num2 = dy;
		return true;
	}
	case TILE_ACT_MOVE: {
		/* rr/tile2: "move left", or "move left 8": how many points a floating
		 * sheet goes (40 unless said; a tiled one changes places either way) */
		char w[16];
		const char *sp = strpbrk(arg, " \t,");
		size_t wl = sp ? (size_t)(sp - arg) : strlen(arg);
		if (sp && wl < sizeof w) {
			memcpy(w, arg, wl);
			w[wl] = '\0';
			while (*sp == ' ' || *sp == '\t' || *sp == ',') {
				sp++;
			}
			char *e = NULL;
			double st = strtod(sp, &e);
			if (!tile_dir_parse(w, &out->dir) || e == sp || (e && *e) || !isfinite(st) || st < 1.0
				|| st > 2000.0) {
				say(err, errn, "move takes a way and how far, such as left or left 8, not \"%s\"",
					arg);
				return false;
			}
			out->num = st;
			return true;
		}
		if (!tile_dir_parse(arg, &out->dir)) {
			say(err, errn, "a way: left, right, up or down, not \"%s\"", arg);
			return false;
		}
		return true;
	}
	case TILE_ACT_FOCUS:
	case TILE_ACT_SCREEN:
	case TILE_ACT_TO_SCREEN:
		if (!tile_dir_parse(arg, &out->dir)) {
			say(err, errn, "a way: left, right, up or down, not \"%s\"", arg);
			return false;
		}
		return true;
	case TILE_ACT_CYCLE:
		out->arg = 1;
		if (!arg[0] || !strcasecmp(arg, "next")) {
			return true;
		}
		if (!strcasecmp(arg, "prev") || !strcasecmp(arg, "previous")) {
			out->arg = -1;
			return true;
		}
		say(err, errn, "cycle is next or prev, not \"%s\"", arg);
		return false;
	case TILE_ACT_WORKSPACE:
	case TILE_ACT_TO_WORKSPACE:
	case TILE_ACT_TO_WORKSPACE_SILENT:
	case TILE_ACT_BRING_WS:
		if (!ws_arg(arg, &out->arg)) {
			say(err, errn, "a workspace: 1 to 10, next, prev, previous or special, not \"%s\"",
				arg);
			return false;
		}
		return true;
	default:
		if (arg[0]) {
			say(err, errn, "%s takes nothing after it", ACT_NAMES[act]);
			return false;
		}
		return true;
	}
}

/* ---- rr/shelf-perf: the test-only actions, desk-ctl's alone ---- */
int tile_test_action_parse(const char *s, struct tile_action *out, char *err, size_t errn)
{
	memset(out, 0, sizeof *out);
	if (err && errn) {
		err[0] = '\0';
	}
	while (s && isspace((unsigned char)*s)) {
		s++;
	}
	if (!s) {
		return 0;
	}
	size_t n = 0;
	while (s[n] && !isspace((unsigned char)s[n])) {
		n++;
	}
	const char *arg = s + n;
	while (isspace((unsigned char)*arg)) {
		arg++;
	}
	char a[64];
	snprintf(a, sizeof a, "%s", arg);
	for (size_t k = strlen(a); k > 0 && isspace((unsigned char)a[k - 1]); k--) {
		a[k - 1] = '\0';
	}
	if (n == 5 && !strncasecmp(s, "click", 5)) {
		out->act = TILE_ACT_TEST_CLICK;
		if (!a[0] || !strcasecmp(a, "left")) {
			return 1;
		}
		if (!strcasecmp(a, "right")) {
			out->arg = 1;
			return 1;
		}
		say(err, errn, "click is left or right, not \"%s\"", a);
		return -1;
	}
	if (n == 6 && !strncasecmp(s, "scroll", 6)) {
		out->act = TILE_ACT_TEST_SCROLL;
		char *e1 = NULL;
		double d = strtod(a, &e1);
		if (e1 == a || (e1 && *e1) || !isfinite(d) || d == 0.0 || fabs(d) > 1000.0) {
			say(err, errn, "scroll takes how far, such as 15 or -15, not \"%s\"", a);
			return -1;
		}
		out->num = d;
		return 1;
	}
	return 0;
}
/* ---- end rr/shelf-perf ---- */

/* ---- the keys ---- */

bool tile_combo_parse(const char *s, uint32_t *mods, uint32_t *sym, char *err, size_t errn)
{
	*mods = 0;
	*sym = 0;
	char buf[96];
	snprintf(buf, sizeof buf, "%s", s ? s : "");
	char *save = NULL;
	bool key = false;
	for (char *tok = strtok_r(buf, "+ ", &save); tok; tok = strtok_r(NULL, "+ ", &save)) {
		if (!strcasecmp(tok, "SUPER") || !strcasecmp(tok, "LOGO") || !strcasecmp(tok, "WIN")
			|| !strcasecmp(tok, "MOD4") || !strcasecmp(tok, "META")) {
			*mods |= TILE_MOD_LOGO;
		} else if (!strcasecmp(tok, "SHIFT")) {
			*mods |= TILE_MOD_SHIFT;
		} else if (!strcasecmp(tok, "CTRL") || !strcasecmp(tok, "CONTROL")) {
			*mods |= TILE_MOD_CTRL;
		} else if (!strcasecmp(tok, "ALT") || !strcasecmp(tok, "MOD1")) {
			*mods |= TILE_MOD_ALT;
		} else {
			if (key) {
				say(err, errn, "two keys in one bind (\"%s\")", tok);
				return false;
			}
			/* the names xkb has, as Hyprland takes them: Return, grave, minus, F4 */
			xkb_keysym_t k = xkb_keysym_from_name(tok, XKB_KEYSYM_NO_FLAGS);
			if (k == XKB_KEY_NoSymbol) {
				k = xkb_keysym_from_name(tok, XKB_KEYSYM_CASE_INSENSITIVE);
			}
			if (k == XKB_KEY_NoSymbol) {
				say(err, errn, "no key called \"%s\"", tok);
				return false;
			}
			*sym = xkb_keysym_to_lower(k);
			key = true;
		}
	}
	if (!key) {
		say(err, errn, "%s", "a bind needs a key as well as its modifiers");
		return false;
	}
	/* a key alone would be taken from what is typed, and from the desk's own
	 * Escape and arrows: only the function keys and the media keys may be */
	bool bare_ok = (*sym >= XKB_KEY_F1 && *sym <= XKB_KEY_F35) || (*sym >= 0x1008FF00 && *sym <= 0x1008FFFF)
		|| *sym == XKB_KEY_Print;
	if (*mods == 0 && !bare_ok) {
		say(err, errn, "%s", "a bind on a key alone must be a function, media or Print key");
		return false;
	}
	return true;
}

/* ---- shell.conf ---- */

void tile_conf_defaults(struct tile_conf *c)
{
	memset(c, 0, sizeof *c);
	c->tiling = false;
	c->layout = TILE_LAYOUT_MASTER;
	c->ratio = 0.55;
	c->gap_pt = 6.0;
	c->gap_out_pt = 6.0;
	c->ws_wrap = true;
	c->ws_per_screen = true;
	memset(c->ws_screen, 0, sizeof c->ws_screen);
	/* rr/tiling: as DEsk was made, a second click on a heading takes the
	 * sheet again; the Red Ronin preset says heading_double_click = maximize */
	c->heading_dc = TILE_DC_NONE;
	c->dc_ms = 0;
	c->dc_dist = 6;
	c->float_snap = TILE_SNAP_HALVES;
}

static bool yes_no(const char *v, bool *out)
{
	if (!strcasecmp(v, "yes") || !strcasecmp(v, "on") || !strcasecmp(v, "true")) {
		*out = true;
		return true;
	}
	if (!strcasecmp(v, "no") || !strcasecmp(v, "off") || !strcasecmp(v, "false")) {
		*out = false;
		return true;
	}
	return false;
}

/* [s, end) is nothing but modifiers (or nothing): Hyprland's way of
 * writing a bind, "SUPER SHIFT, H, movewindow, l", and not a command of
 * ours with a comma in it */
static bool only_mods(const char *s, const char *end)
{
	char buf[96];
	size_t n = (size_t)(end - s) < sizeof buf - 1 ? (size_t)(end - s) : sizeof buf - 1;
	memcpy(buf, s, n);
	buf[n] = '\0';
	char *save = NULL;
	for (char *tok = strtok_r(buf, "+ \t", &save); tok; tok = strtok_r(NULL, "+ \t", &save)) {
		uint32_t m, k;
		char probe[40];
		snprintf(probe, sizeof probe, "%s+a", tok);
		if (!tile_combo_parse(probe, &m, &k, NULL, 0) || m == 0) {
			return false;
		}
	}
	return true;
}

static void bind_add(struct tile_conf *c, uint32_t mods, uint32_t sym, const struct tile_action *a)
{
	/* a later line for the same keys takes the place of the earlier */
	for (int i = 0; i < c->n_binds; i++) {
		if (c->binds[i].mods == mods && c->binds[i].sym == sym) {
			c->binds[i].action = *a;
			return;
		}
	}
	if (c->n_binds < TILE_BINDS_MAX) {
		c->binds[c->n_binds++] = (struct tile_bind){ mods, sym, *a };
	}
}

bool tile_conf_key(struct tile_conf *c, const char *key, const char *val, char *err, size_t errn)
{
	if (err && errn) {
		err[0] = '\0';
	}
	bool b;
	if (!strcmp(key, "tiling")) {
		if (!yes_no(val, &b)) {
			say(err, errn, "tiling is yes or no, not \"%s\"", val);
		} else {
			c->tiling = b;
		}
		return true;
	}
	if (!strcmp(key, "tiling_split")) {
		if (!strcasecmp(val, "flipped") || !strcasecmp(val, "yes")) {
			c->split_flip = true;
		} else if (!strcasecmp(val, "normal") || !strcasecmp(val, "no")) {
			c->split_flip = false;
		} else {
			say(err, errn, "tiling_split is normal or flipped, not \"%s\"", val);
		}
		return true;
	}
	if (!strcmp(key, "launcher")) {
		if (strlen(val) >= sizeof c->launcher) {
			say(err, errn, "the launcher command is longer than %zu characters",
				sizeof c->launcher - 1);
		} else {
			snprintf(c->launcher, sizeof c->launcher, "%s", val);
		}
		return true;
	}
	if (!strcmp(key, "super_tap")) {
		struct tile_action a;
		char why[160];
		if (tile_action_parse(val, &a, why, sizeof why)) {
			c->super_tap = a;
			c->super_tap_set = true;
		} else {
			say(err, errn, "super_tap: %s", why);
		}
		return true;
	}
	if (!strcmp(key, "tiling_layout")) {
		if (!tile_layout_parse(val, &c->layout)) {
			say(err, errn, "tiling_layout is master, dwindle, columns or monocle, not \"%s\"", val);
		}
		return true;
	}
	if (!strcmp(key, "tiling_ratio")) {
		char *end;
		double r = strtod(val, &end);
		if (*end || !(r >= 0.1 && r <= 0.9)) {
			say(err, errn, "tiling_ratio is from 0.1 to 0.9, not \"%s\"", val);
		} else {
			c->ratio = r;
		}
		return true;
	}
	if (!strcmp(key, "tiling_gap") || !strcmp(key, "tiling_gap_inner")
		|| !strcmp(key, "tiling_gap_outer")) {
		char *end;
		double g = strtod(val, &end);
		if (*end || !(g >= 0.0 && g <= 64.0)) {
			say(err, errn, "%s is points from 0 to 64, not \"%s\"", key, val);
		} else {
			/* rr/tiling: tiling_gap both, the others the one each */
			if (strcmp(key, "tiling_gap_outer")) {
				c->gap_pt = g;
			}
			if (strcmp(key, "tiling_gap_inner")) {
				c->gap_out_pt = g;
			}
		}
		return true;
	}
	/* ---- rr/tiling ---- */
	if (!strcmp(key, "heading_double_click")) {
		if (!strcasecmp(val, "maximize") || !strcasecmp(val, "maximise")) {
			c->heading_dc = TILE_DC_MAXIMIZE;
		} else if (!strcasecmp(val, "fold")) {
			c->heading_dc = TILE_DC_FOLD;
		} else if (!strcasecmp(val, "none") || !strcasecmp(val, "no")) {
			c->heading_dc = TILE_DC_NONE;
		} else {
			say(err, errn, "heading_double_click is maximize, fold or none, not \"%s\"", val);
		}
		return true;
	}
	if (!strcmp(key, "double_click_ms") || !strcmp(key, "double_click_distance")) {
		bool ms = !strcmp(key, "double_click_ms");
		char *end;
		long v = strtol(val, &end, 10);
		if (!strcasecmp(val, "system") && ms) {
			c->dc_ms = 0;
		} else if (*end || end == val || v < (ms ? 100 : 0) || v > (ms ? 2000 : 64)) {
			say(err, errn, ms ? "double_click_ms is 100 to 2000 (or system), not \"%s\""
				: "double_click_distance is 0 to 64 pixels, not \"%s\"", val);
		} else if (ms) {
			c->dc_ms = (int)v;
		} else {
			c->dc_dist = (int)v;
		}
		return true;
	}
	if (!strcmp(key, "float_snap")) {
		if (!strcasecmp(val, "corners") || !strcasecmp(val, "yes") || !strcasecmp(val, "all")) {
			c->float_snap = TILE_SNAP_CORNERS;
		} else if (!strcasecmp(val, "halves")) {
			c->float_snap = TILE_SNAP_HALVES;
		} else if (!strcasecmp(val, "none") || !strcasecmp(val, "no")) {
			c->float_snap = TILE_SNAP_NONE;
		} else {
			say(err, errn, "float_snap is corners, halves or none, not \"%s\"", val);
		}
		return true;
	}
	if (!strcmp(key, "smart_gaps")) {
		if (!yes_no(val, &b)) {
			say(err, errn, "smart_gaps is yes or no, not \"%s\"", val);
		} else {
			c->smart_gaps = b;
		}
		return true;
	}
	if (!strcmp(key, "rule") || !strcmp(key, "windowrule") || !strcmp(key, "windowrulev2")) {
		struct tile_rule r;
		char why[200];
		if (!tile_rule_parse(val, &r, why, sizeof why)) {
			say(err, errn, "rule: %s", why);
		} else if (c->n_rules >= TILE_RULES_MAX) {
			say(err, errn, "more than %d rules: the rest are left out", TILE_RULES_MAX);
		} else {
			c->rules[c->n_rules++] = r;
			if (why[0]) {
				say(err, errn, "rule: %s", why);
			}
		}
		return true;
	}
	if (!strcmp(key, "bindm")) {
		/* "SUPER, mouse:272, movewindow" or "SUPER+left move" */
		char line[160];
		snprintf(line, sizeof line, "%s", val);
		for (char *p = line; *p; p++) {
			if (*p == ',') {
				*p = ' ';
			}
		}
		char *save = NULL, *keys = NULL, *what = NULL;
		uint32_t mods = 0, btn = 0;
		bool bad = false;
		for (char *tok = strtok_r(line, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
			struct tile_action ba;
			char probe[80];
			snprintf(probe, sizeof probe, "%s", tok);
			if (!btn && button_arg(probe, &ba)) {
				btn = (uint32_t)ba.arg;
				mods |= (uint32_t)ba.num2;
			} else if (!btn && !strcasecmp(tok, "SUPER")) {
				mods |= TILE_MOD_LOGO;
			} else if (!btn && only_mods(tok, tok + strlen(tok))) {
				uint32_t m, k;
				snprintf(probe, sizeof probe, "%s+a", tok);
				tile_combo_parse(probe, &m, &k, NULL, 0);
				mods |= m;
			} else if (btn && !what) {
				what = tok;
			} else {
				bad = true;
			}
			keys = keys ? keys : tok;
		}
		bool move = what && (!strcasecmp(what, "movewindow") || !strcasecmp(what, "move"));
		bool size = what && (!strcasecmp(what, "resizewindow") || !strcasecmp(what, "resize"));
		bool none = what && !strcasecmp(what, "none");
		if (bad || !btn || !(move || size || none)) {
			say(err, errn, "bindm is MODS, mouse:272|273|left|right, movewindow|resizewindow|none,"
				" not \"%s\"", val);
			return true;
		}
		c->mouse_set = true;
		/* the same button for the other one: it is this one's now */
		if (c->mouse_move_btn == btn && c->mouse_move_mods == mods) {
			c->mouse_move_btn = 0;
		}
		if (c->mouse_size_btn == btn && c->mouse_size_mods == mods) {
			c->mouse_size_btn = 0;
		}
		if (move) {
			c->mouse_move_mods = mods;
			c->mouse_move_btn = btn;
		} else if (size) {
			c->mouse_size_mods = mods;
			c->mouse_size_btn = btn;
		}
		return true;
	}
	if (!strcmp(key, "workspaces_per_screen")) {
		if (!yes_no(val, &b)) {
			say(err, errn, "workspaces_per_screen is yes or no, not \"%s\"", val);
		} else {
			c->ws_per_screen = b;
		}
		return true;
	}
	if (!strcmp(key, "workspace_screen")) {
		/* N, then what names the screen */
		char *end;
		long n = strtol(val, &end, 10);
		while (*end == ' ' || *end == '\t') {
			end++;
		}
		if (end == val || n < 1 || n > TILE_WS_MAX || !*end || strlen(end) >= sizeof c->ws_screen[0]) {
			say(err, errn, "workspace_screen is a stack and a screen (1 DELL P2720DC), not \"%s\"", val);
		} else {
			snprintf(c->ws_screen[n], sizeof c->ws_screen[n], "%s", end);
		}
		return true;
	}
	if (!strcmp(key, "workspaces_wrap")) {
		if (!yes_no(val, &b)) {
			say(err, errn, "workspaces_wrap is yes or no, not \"%s\"", val);
		} else {
			c->ws_wrap = b;
		}
		return true;
	}
	if (!strcmp(key, "ui_style")) {
		if (!strcasecmp(val, "redronin")) {
			c->style_redronin = true;
		} else if (!strcasecmp(val, "desk")) {
			c->style_redronin = false;
		} else {
			say(err, errn, "ui_style is desk or redronin, not \"%s\"", val);
		}
		return true;
	}
	if (!strcmp(key, "bind_defaults")) {
		if (!strcasecmp(val, "redronin")) {
			c->binds_default = true;
		} else if (!strcasecmp(val, "desk") || !strcasecmp(val, "none")) {
			c->binds_default = false;
		} else {
			say(err, errn, "bind_defaults is desk or redronin, not \"%s\"", val);
		}
		return true;
	}
	if (!strcmp(key, "bind")) {
		/* "SUPER+SHIFT+H move left", or Hyprland's "SUPER SHIFT, H, movewindow, l" */
		char line[TILE_CMD_MAX + 96];
		snprintf(line, sizeof line, "%s", val);
		char *combo = line, *action = NULL;
		char *comma = strchr(line, ',');
		if (comma && only_mods(line, comma)) {
			/* the keys up to the first comma or two: the modifiers, then the key */
			*comma = '\0';
			char *next = comma + 1;
			char *comma2 = strchr(next, ',');
			char keys[sizeof line + 2];
			if (comma2) {
				*comma2 = '\0';
				snprintf(keys, sizeof keys, "%s+%s", line, next);
				action = comma2 + 1;
			} else {
				snprintf(keys, sizeof keys, "%s", line);
				action = next;
			}
			/* and the action's own commas made spaces: "movefocus, l" */
			for (char *p = action; *p; p++) {
				if (*p == ',') {
					*p = ' ';
				}
			}
			uint32_t mods, sym;
			struct tile_action a;
			if (!tile_combo_parse(keys, &mods, &sym, err, errn)) {
				return true;
			}
			if (!tile_action_parse(action, &a, err, errn)) {
				return true;
			}
			bind_add(c, mods, sym, &a);
			return true;
		}
		while (*combo && isspace((unsigned char)*combo)) {
			combo++;
		}
		char *sp = combo;
		while (*sp && !isspace((unsigned char)*sp)) {
			sp++;
		}
		if (!*sp) {
			say(err, errn, "bind needs keys and an action (\"%s\")", val);
			return true;
		}
		*sp = '\0';
		action = sp + 1;
		uint32_t mods, sym;
		struct tile_action a;
		if (!tile_combo_parse(combo, &mods, &sym, err, errn)) {
			return true;
		}
		if (!tile_action_parse(action, &a, err, errn)) {
			return true;
		}
		bind_add(c, mods, sym, &a);
		return true;
	}
	return false;
}

void tile_bind_format(const struct tile_bind *b, char *out, size_t n)
{
	char key[64] = "";
	xkb_keysym_get_name(b->sym, key, sizeof key);
	/* a letter as it is printed on the key */
	if (key[0] && !key[1]) {
		key[0] = (char)toupper((unsigned char)key[0]);
	}
	const struct tile_action *a = &b->action;
	char act[TILE_CMD_MAX + 64];
	switch (a->act) {
	case TILE_ACT_EXEC:
		snprintf(act, sizeof act, "exec %s", a->cmd);
		break;
	case TILE_ACT_NOTE:      /* (their words after them: "note undo", "sound furin") */
	case TILE_ACT_WORKSTATION:
	case TILE_ACT_SOUND:
	case TILE_ACT_CABINET:
	case TILE_ACT_SETTINGS:   /* rr/settings */
	case TILE_ACT_SNIP:       /* rr/capture */
	case TILE_ACT_RECORD:
		snprintf(act, sizeof act, "%s%s%s", ACT_NAMES[a->act], a->cmd[0] ? " " : "", a->cmd);
		break;
	case TILE_ACT_FOCUS:
	case TILE_ACT_MOVE:
	case TILE_ACT_SCREEN:
	case TILE_ACT_TO_SCREEN: {
		static const char *const W[] = { "left", "right", "up", "down" };
		if (a->act == TILE_ACT_MOVE && a->num > 0.0) {
			snprintf(act, sizeof act, "move %s %g", W[a->dir], a->num);   /* rr/tile2 */
			break;
		}
		snprintf(act, sizeof act, "%s %s", tile_act_name(a->act), W[a->dir]);
		break;
	}
	case TILE_ACT_WORKSPACE:
	case TILE_ACT_TO_WORKSPACE:
	case TILE_ACT_TO_WORKSPACE_SILENT:
	case TILE_ACT_BRING_WS:
		if (a->arg == TILE_WS_SPECIAL) {
			snprintf(act, sizeof act, "%s special", tile_act_name(a->act));
		} else if (a->arg > 0) {
			snprintf(act, sizeof act, "%s %d", tile_act_name(a->act), a->arg);
		} else {
			snprintf(act, sizeof act, "%s %s", tile_act_name(a->act),
				a->arg == TILE_WS_NEXT ? "next" : a->arg == TILE_WS_PREV ? "prev" : "previous");
		}
		break;
	case TILE_ACT_RATIO:
	case TILE_ACT_GAP:
		if (a->act == TILE_ACT_RATIO && a->arg == 1) {
			snprintf(act, sizeof act, "ratio cycle");
			break;
		}
		snprintf(act, sizeof act, a->abs ? "%s %g" : "%s %+g", tile_act_name(a->act), a->num);
		break;
	/* ---- rr/tiling ---- */
	case TILE_ACT_INTO_GROUP:
	case TILE_ACT_SNAP: {
		static const char *const W[] = { "left", "right", "up", "down" };
		snprintf(act, sizeof act, "%s %s", tile_act_name(a->act), W[a->dir]);
		break;
	}
	case TILE_ACT_OUT_OF_GROUP:
		snprintf(act, sizeof act, "moveoutofgroup%s", a->arg ? " left" : "");
		break;
	case TILE_ACT_LOCK_GROUPS:
	case TILE_ACT_LOCK_GROUP:
		snprintf(act, sizeof act, "%s %s", tile_act_name(a->act),
			a->arg < 0 ? "toggle" : a->arg ? "lock" : "unlock");
		break;
	case TILE_ACT_MASTERS:
		snprintf(act, sizeof act, "%s", a->arg > 0 ? "addmaster" : "removemaster");
		break;
	case TILE_ACT_ORIENT:
		snprintf(act, sizeof act, "orientation %s", a->arg == TILE_ORIENT_NEXT ? "next"
			: a->arg == TILE_ORIENT_PREV ? "prev" : a->arg >= 0 && a->arg < TILE_ORIENT_COUNT
			? ORIENT_NAMES[a->arg] : "?");
		break;
	case TILE_ACT_FOCUS_LAST:
		snprintf(act, sizeof act, "%s", a->arg ? "focusurgentorlast" : "focuscurrentorlast");
		break;
	case TILE_ACT_ROTATE:
		snprintf(act, sizeof act, "rotate %s", a->arg < 0 ? "prev" : "next");
		break;
	case TILE_ACT_SWAP_NEXT:
		snprintf(act, sizeof act, "%s", a->arg < 0 ? "swapprev" : "swapnext");
		break;
	/* ---- end rr/tiling ---- */
	case TILE_ACT_LAYOUT:
		snprintf(act, sizeof act, "layout %s", a->arg < 0 ? "next" : tile_layout_name(a->arg));
		break;
	case TILE_ACT_TILING:
		snprintf(act, sizeof act, "tiling %s", a->arg < 0 ? "toggle" : a->arg ? "on" : "off");
		break;
	case TILE_ACT_CYCLE:
		snprintf(act, sizeof act, "cycle %s", a->arg < 0 ? "prev" : "next");
		break;
	case TILE_ACT_GROUP_ACTIVE:
		snprintf(act, sizeof act, "changegroupactive %s", a->arg < 0 ? "b" : "f");
		break;
	case TILE_ACT_RESIZE:
		snprintf(act, sizeof act, "resize %g %g", a->num, a->num2);
		break;
	default:
		snprintf(act, sizeof act, "%s", tile_act_name(a->act));
		break;
	}
	char combo[128];
	snprintf(combo, sizeof combo, "%s%s%s%s%s", b->mods & TILE_MOD_LOGO ? "SUPER+" : "",
		b->mods & TILE_MOD_CTRL ? "CTRL+" : "", b->mods & TILE_MOD_ALT ? "ALT+" : "",
		b->mods & TILE_MOD_SHIFT ? "SHIFT+" : "", key);
	snprintf(out, n, "%-24s %s", combo, act);
}

const struct tile_bind *tile_bind_find(const struct tile_conf *c, uint32_t mods,
	const uint32_t *syms, int nsyms)
{
	mods &= TILE_MOD_MASK;
	for (int k = 0; k < nsyms; k++) {
		uint32_t s = xkb_keysym_to_lower(syms[k]);
		for (int i = c->n_binds - 1; i >= 0; i--) {
			if (c->binds[i].mods == mods && c->binds[i].sym == s) {
				return &c->binds[i];
			}
		}
	}
	return NULL;
}

/* ---- the set Red Ronin OS comes with ----
 *
 * The keys of ~/.config/hypr/ronin-binds.lua, so that hands that know the
 * Hyprland session know this one: launching on T, E, B; focus and moving on
 * the vim keys; the stacks on the number row. Where the desk has a thing of
 * its own for the job (the bookcase for the launcher, the post box for
 * notices) the key opens that. */
void tile_binds_redronin(struct tile_conf *c)
{
	static const char *const SET[][2] = {
		{ "SUPER+T", "terminal" },
		{ "SUPER+Return", "terminal" },
		{ "SUPER+E", "files" },
		{ "SUPER+B", "browser" },
		{ "SUPER+D", "launcher" },
		{ "SUPER+A", "shelf" },
		{ "SUPER+SHIFT+D", "drawer" },
		{ "SUPER+Q", "close" },
		{ "SUPER+F", "fullscreen" },
		{ "SUPER+SHIFT+F", "maximize" },
		{ "SUPER+SHIFT+V", "float" },
		{ "SUPER+V", "split" },
		{ "SUPER+CTRL+V", "layout next" },
		{ "SUPER+ALT+V", "clipboard" },
		{ "SUPER+ALT+C", "center" },
		{ "SUPER+P", "pin" },
		{ "SUPER+W", "tiling toggle" },
		{ "SUPER+M", "fold" },
		{ "SUPER+H", "focus left" },
		{ "SUPER+J", "focus down" },
		{ "SUPER+K", "focus up" },
		{ "SUPER+L", "focus right" },
		{ "SUPER+Left", "focus left" },
		{ "SUPER+Down", "focus down" },
		{ "SUPER+Up", "focus up" },
		{ "SUPER+Right", "focus right" },
		{ "SUPER+SHIFT+H", "move left" },
		{ "SUPER+SHIFT+J", "move down" },
		{ "SUPER+SHIFT+K", "move up" },
		{ "SUPER+SHIFT+L", "move right" },
		{ "SUPER+SHIFT+Left", "move left" },
		{ "SUPER+SHIFT+Down", "move down" },
		{ "SUPER+SHIFT+Up", "move up" },
		{ "SUPER+SHIFT+Right", "move right" },
		/* rr/tile2: with Alt, a floating sheet goes a little (8 pt) at a time */
		{ "SUPER+ALT+H", "move left 8" },
		{ "SUPER+ALT+J", "move down 8" },
		{ "SUPER+ALT+K", "move up 8" },
		{ "SUPER+ALT+L", "move right 8" },
		{ "SUPER+ALT+SHIFT+Left", "move left 8" },
		{ "SUPER+ALT+SHIFT+Down", "move down 8" },
		{ "SUPER+ALT+SHIFT+Up", "move up 8" },
		{ "SUPER+ALT+SHIFT+Right", "move right 8" },
		{ "SUPER+SHIFT+Return", "promote" },
		{ "SUPER+minus", "resize -60 0" },
		{ "SUPER+equal", "resize 60 0" },
		{ "SUPER+SHIFT+minus", "resize 0 -60" },
		{ "SUPER+SHIFT+equal", "resize 0 60" },
		{ "SUPER+CTRL+minus", "ratio -0.05" },
		{ "SUPER+CTRL+equal", "ratio +0.05" },
		{ "SUPER+CTRL+SHIFT+minus", "gap -2" },
		{ "SUPER+CTRL+SHIFT+equal", "gap +2" },
		{ "SUPER+Tab", "cycle next" },
		{ "SUPER+SHIFT+Tab", "cycle prev" },
		{ "SUPER+grave", "workspace previous" },
		/* (rr/tiling: Super+Ctrl+Left / Right snap a loose sheet now; the stack
		 * after and before stay on Super+Ctrl+L and H) */
		{ "SUPER+CTRL+L", "workspace next" },
		{ "SUPER+CTRL+H", "workspace prev" },
		{ "SUPER+CTRL+Escape", "lock" },
		{ "SUPER+Escape", "power" },   /* a menu, not out at once */
		{ "SUPER+SHIFT+Escape", "logout" },
		{ "SUPER+N", "post" },
		{ "SUPER+C", "console" },
		/* rr/capture: Windows 11's keys -- Print and Win+Shift+S an area (or a
		 * window, or the screen, clicked), Win+Print the screen and Alt+Print
		 * the window at once; Win+Shift+R records an area, Win+Alt+R the
		 * screen (the same key again stops it) */
		{ "SUPER+SHIFT+S", "snip" },
		{ "Print", "snip" },
		{ "SUPER+Print", "snip screen" },
		{ "ALT+Print", "snip window" },
		{ "SUPER+SHIFT+R", "record" },
		{ "SUPER+ALT+R", "record screen" },
		/* the screens: to the one that way, or the front sheet sent there */
		{ "SUPER+ALT+Left", "focusscreen left" },
		{ "SUPER+ALT+Right", "focusscreen right" },
		{ "SUPER+ALT+Up", "focusscreen up" },
		{ "SUPER+ALT+Down", "focusscreen down" },
		{ "SUPER+CTRL+SHIFT+Left", "movetoscreen left" },
		{ "SUPER+CTRL+SHIFT+Right", "movetoscreen right" },
		{ "SUPER+CTRL+SHIFT+Up", "movetoscreen up" },
		{ "SUPER+CTRL+SHIFT+Down", "movetoscreen down" },
		{ "SUPER+CTRL+SHIFT+R", "reload" },   /* (rr/capture: Super+Shift+R records) */
		/* rr/tiling: the scratchpad, groups, pseudotiling, the centred master */
		{ "SUPER+S", "togglespecial" },
		{ "SUPER+ALT+S", "movetoworkspacesilent special" },
		{ "SUPER+G", "togglegroup" },
		{ "SUPER+bracketright", "changegroupactive f" },
		{ "SUPER+bracketleft", "changegroupactive b" },
		{ "SUPER+SHIFT+P", "pseudo" },
		{ "SUPER+CTRL+C", "layout centered" },
		/* rr/tiling, the second set: snapping, groups, masters, the last sheet */
		{ "SUPER+CTRL+Left", "snap left" },
		{ "SUPER+CTRL+Right", "snap right" },
		{ "SUPER+CTRL+Up", "snap up" },
		{ "SUPER+CTRL+Down", "snap down" },
		{ "SUPER+CTRL+SHIFT+H", "moveintogroup left" },
		{ "SUPER+CTRL+SHIFT+J", "moveintogroup down" },
		{ "SUPER+CTRL+SHIFT+K", "moveintogroup up" },
		{ "SUPER+CTRL+SHIFT+L", "moveintogroup right" },
		{ "SUPER+CTRL+G", "moveoutofgroup" },
		{ "SUPER+SHIFT+G", "lockactivegroup toggle" },
		{ "SUPER+CTRL+SHIFT+G", "lockgroups toggle" },
		{ "SUPER+CTRL+Return", "layoutmsg swapwithmaster" },
		/* (rr/settings: Super+I is Settings now, below; a master more is Super+Ctrl+I) */
		{ "SUPER+CTRL+I", "addmaster" },
		{ "SUPER+SHIFT+I", "removemaster" },
		{ "SUPER+O", "orientation next" },
		{ "SUPER+SHIFT+O", "orientation prev" },
		{ "SUPER+CTRL+R", "ratio cycle" },
		{ "SUPER+SHIFT+B", "balance" },
		{ "SUPER+comma", "rotate next" },
		{ "SUPER+SHIFT+comma", "rotate prev" },
		{ "SUPER+CTRL+F", "fakefullscreen" },
		{ "SUPER+backslash", "focuscurrentorlast" },
		{ "SUPER+SHIFT+backslash", "focusurgentorlast" },
		{ "SUPER+SHIFT+T", "bringactivetotop" },
		{ "SUPER+U", "pseudo" },
		{ "SUPER+Z", "minimize" },
		{ "SUPER+SHIFT+Z", "restorelast" },
		/* rr/tanzaku, bound here since the integration (they were the strips' own keys):
		 * Super+Shift+N a new strip; the last thrown away back on Super+Alt+N, as
		 * Super+Shift+Z is the tiling's restorelast, the other half of Super+Z */
		{ "SUPER+SHIFT+N", "note new" },
		{ "SUPER+ALT+N", "note undo" },
		/* ---- rr/settings: Settings, as on most desktops ---- */
		{ "SUPER+I", "settings" },
		/* ---- (rr/settings) ---- */
		/* ---- rr/workstation: into the editor's workstation and out (Super+E is the
		 * file manager; Super+Shift+E is free here and in ronin-binds.lua) ---- */
		{ "SUPER+SHIFT+E", "workstation" },
		/* ---- end rr/workstation ---- */
	};
	/* rr/tiling: Super and the left button moves a sheet, the right one sizes it */
	if (!c->mouse_set) {
		c->mouse_move_mods = TILE_MOD_LOGO;
		c->mouse_move_btn = TILE_BTN_LEFT;
		c->mouse_size_mods = TILE_MOD_LOGO;
		c->mouse_size_btn = TILE_BTN_RIGHT;
	}
	/* Super pressed and let go on its own: nothing, unless said otherwise
	 * (rr/tile2: the launcher is Super+D; a lone tap opened it on every
	 * Super chord let go a moment too slowly, as an ex-Hyprland hand does) */
	if (!c->super_tap_set) {
		tile_action_parse("none", &c->super_tap, NULL, 0);
		c->super_tap_set = true;
	}
	struct tile_conf have = *c;
	for (size_t i = 0; i < sizeof SET / sizeof SET[0]; i++) {
		uint32_t mods, sym;
		struct tile_action a;
		if (!tile_combo_parse(SET[i][0], &mods, &sym, NULL, 0)
			|| !tile_action_parse(SET[i][1], &a, NULL, 0)) {
			continue;
		}
		if (!tile_bind_find(&have, mods, &sym, 1)) {
			bind_add(c, mods, sym, &a);
		}
	}
	for (int n = 1; n <= TILE_WS_MAX; n++) {
		char keys[32], act[48];
		const char *k = n == 10 ? "0" : (char[]){ (char)('0' + n), '\0' };
		struct { const char *mod, *verb; } ROW[] = {
			{ "SUPER+", "workspace" },
			{ "SUPER+SHIFT+", "movetoworkspace" },
			{ "SUPER+ALT+", "movetoworkspacesilent" },
			{ "SUPER+CTRL+", "bringworkspace" },   /* rr/tiling */
		};
		for (size_t r = 0; r < sizeof ROW / sizeof ROW[0]; r++) {
			snprintf(keys, sizeof keys, "%s%s", ROW[r].mod, k);
			snprintf(act, sizeof act, "%s %d", ROW[r].verb, n);
			uint32_t mods, sym;
			struct tile_action a;
			if (tile_combo_parse(keys, &mods, &sym, NULL, 0) && tile_action_parse(act, &a, NULL, 0)
				&& !tile_bind_find(&have, mods, &sym, 1)) {
				bind_add(c, mods, sym, &a);
			}
		}
	}
}

/* ---- rr/tiling: window rules ---- */

static const char *match_key(const char *s, int *which)
{
	static const struct { const char *k; int w; } KEYS[] = {
		{ "app_id:", 0 }, { "appid:", 0 }, { "class:", 0 }, { "initialclass:", 0 },
		{ "title:", 1 }, { "initialtitle:", 1 },
	};
	for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) {
		size_t n = strlen(KEYS[i].k);
		if (!strncasecmp(s, KEYS[i].k, n)) {
			*which = KEYS[i].w;
			return s + n;
		}
	}
	return NULL;
}

static bool pattern_ok(const char *pat, char *err, size_t errn)
{
	regex_t re;
	int rc = regcomp(&re, pat, REG_EXTENDED | REG_NOSUB);
	if (rc) {
		char m[96];
		regerror(rc, &re, m, sizeof m);
		say(err, errn, "the pattern \"%s\" is not a regex: %s", pat, m);
		return false;
	}
	regfree(&re);
	return true;
}

static void trim(char *s)
{
	char *a = s;
	while (isspace((unsigned char)*a)) {
		a++;
	}
	memmove(s, a, strlen(a) + 1);
	for (size_t k = strlen(s); k > 0 && isspace((unsigned char)s[k - 1]); k--) {
		s[k - 1] = '\0';
	}
}

/* "app_id:^foot$ title:scratch": each key's pattern runs to the next key */
static bool rule_matches_parse(char *f, struct tile_rule *r, char *err, size_t errn)
{
	int which;
	const char *v = match_key(f, &which);
	while (v) {
		/* to the next " key:" or the end */
		const char *end = v, *next = NULL;
		int nwhich = 0;
		for (; *end; end++) {
			if (isspace((unsigned char)*end)) {
				const char *w = end;
				while (isspace((unsigned char)*w)) {
					w++;
				}
				if ((next = match_key(w, &nwhich))) {
					break;
				}
			}
		}
		char pat[TILE_RULE_PAT_MAX];
		size_t n = (size_t)(end - v);
		if (n >= sizeof pat) {
			say(err, errn, "a pattern is longer than %zu characters", sizeof pat - 1);
			return false;
		}
		/* (a comma written \, is a comma: not left to the regex library) */
		size_t k = 0;
		for (size_t i = 0; i < n; i++) {
			if (v[i] == '\\' && i + 1 < n && v[i + 1] == ',') {
				continue;
			}
			pat[k++] = v[i];
			if (v[i] == '\\' && i + 1 < n) {
				pat[k++] = v[++i];
			}
		}
		pat[k] = '\0';
		trim(pat);
		if (!pat[0] || !pattern_ok(pat, err, errn)) {
			if (!pat[0]) {
				say(err, errn, "%s", "an empty pattern");
			}
			return false;
		}
		snprintf(which ? r->title : r->app_id, TILE_RULE_PAT_MAX, "%s", pat);
		v = next;
		which = nwhich;
	}
	return true;
}

static bool rule_effect_parse(char *f, struct tile_rule *r, char *err, size_t errn)
{
	char *save = NULL;
	char *w = strtok_r(f, " \t", &save);
	char *a1 = strtok_r(NULL, " \t", &save);
	char *a2 = strtok_r(NULL, " \t", &save);
	if (!w) {
		return true;
	}
	if (!strcasecmp(w, "float") || !strcasecmp(w, "floating")) {
		r->fx = (r->fx & ~TILE_FX_TILE) | TILE_FX_FLOAT;
	} else if (!strcasecmp(w, "tile") || !strcasecmp(w, "tiled")) {
		r->fx = (r->fx & ~TILE_FX_FLOAT) | TILE_FX_TILE;
	} else if (!strcasecmp(w, "silent")) {
		r->fx |= TILE_FX_SILENT;
	} else if (!strcasecmp(w, "pin") || !strcasecmp(w, "pinned")) {
		r->fx |= TILE_FX_PIN;
	} else if (!strcasecmp(w, "pseudo") || !strcasecmp(w, "pseudotile")) {
		r->fx |= TILE_FX_PSEUDO;
	} else if (!strcasecmp(w, "maximize") || !strcasecmp(w, "maximise")
		|| !strcasecmp(w, "maximized")) {
		r->fx = (r->fx & ~TILE_FX_FULLSCREEN) | TILE_FX_MAXIMIZE;   /* rr/tiling */
	} else if (!strcasecmp(w, "fullscreen")) {
		r->fx = (r->fx & ~TILE_FX_MAXIMIZE) | TILE_FX_FULLSCREEN;
	} else if (!strcasecmp(w, "center") || !strcasecmp(w, "centre")) {
		r->fx |= TILE_FX_CENTER;
		return true;   /* (Hyprland writes "center 1") */
	} else if (!strcasecmp(w, "workspace")) {
		int n;
		if (!a1 || !ws_arg(a1, &n) || n < 1) {
			say(err, errn, "workspace is 1 to 10 or special, not \"%s\"", a1 ? a1 : "");
			return false;
		}
		r->fx |= TILE_FX_WORKSPACE;
		r->ws = n;
		if (a2 && !strcasecmp(a2, "silent")) {
			r->fx |= TILE_FX_SILENT;
			a2 = NULL;
		}
		a1 = NULL;
	} else if (!strcasecmp(w, "screen") || !strcasecmp(w, "monitor")) {
		if (!a1 || strlen(a1) >= sizeof r->screen) {
			say(err, errn, "%s", "screen needs a number or a name");
			return false;
		}
		r->fx |= TILE_FX_SCREEN;
		snprintf(r->screen, sizeof r->screen, "%s", a1);
		a1 = NULL;
	} else if (!strcasecmp(w, "size")) {
		/* "size 800x500" or Hyprland's "size 800 500" */
		char *e = NULL;
		long x = a1 ? strtol(a1, &e, 10) : 0, y = 0;
		if (e && (*e == 'x' || *e == 'X') && !a2) {
			y = strtol(e + 1, &e, 10);
		} else if (e && !*e && a2) {
			y = strtol(a2, &e, 10);
			a2 = NULL;
		}
		if (!e || *e || x < 80 || y < 60 || x > 16384 || y > 16384) {
			say(err, errn, "%s", "size is WIDTHxHEIGHT, at least 80x60");
			return false;
		}
		r->fx |= TILE_FX_SIZE;
		r->w = (int)x;
		r->h = (int)y;
		a1 = NULL;
	} else if (!strcasecmp(w, "opacity")) {
		/* not done here: said, and the rest of the rule kept */
		say(err, errn, "%s", "opacity is not done on the desk (left out)");
		return true;
	} else {
		say(err, errn, "no rule effect called \"%s\"", w);
		return false;
	}
	if (a1 || a2) {
		say(err, errn, "\"%s\" takes nothing after it here", w);
		return false;
	}
	return true;
}

/* The next comma-parted field of a rule: a comma in a pattern's {2,3}, in a
 * [,;] or written \, is the pattern's own, not the end of the field. */
static char *rule_field(char **rest)
{
	char *s = *rest;
	if (!s) {
		return NULL;
	}
	int brace = 0;
	for (char *q = s; *q; q++) {
		if (*q == '\\' && q[1]) {
			q++;
		} else if (*q == '[') {
			/* a bracket expression runs to its ']' ("[]a]" and "[^]a]" too) */
			char *b = q + 1;
			if (*b == '^') {
				b++;
			}
			if (*b == ']') {
				b++;
			}
			while (*b && *b != ']') {
				b++;
			}
			if (*b) {
				q = b;
			}
		} else if (*q == '{') {
			brace++;
		} else if (*q == '}' && brace > 0) {
			brace--;
		} else if (*q == ',' && !brace) {
			*q = '\0';
			*rest = q + 1;
			return s;
		}
	}
	*rest = NULL;
	return s;
}

bool tile_rule_parse(const char *s, struct tile_rule *out, char *err, size_t errn)
{
	memset(out, 0, sizeof *out);
	if (err && errn) {
		err[0] = '\0';
	}
	char buf[512];
	if (!s || strlen(s) >= sizeof buf) {
		say(err, errn, "%s", "a rule of nothing, or too long");
		return false;
	}
	snprintf(buf, sizeof buf, "%s", s);
	bool matched = false;
	char note[160] = "";
	char *rest = buf;
	for (char *f = rule_field(&rest); f; f = rule_field(&rest)) {
		trim(f);
		int which;
		if (!*f) {
			continue;
		}
		if (match_key(f, &which)) {
			if (!rule_matches_parse(f, out, err, errn)) {
				return false;
			}
			matched = true;
			continue;
		}
		char e[160] = "";
		if (!rule_effect_parse(f, out, e, sizeof e)) {
			say(err, errn, "%s", e);
			return false;
		}
		if (e[0]) {
			snprintf(note, sizeof note, "%s", e);
		}
	}
	if (!matched) {
		say(err, errn, "%s", "a rule needs app_id:REGEX or title:REGEX");
		return false;
	}
	if (!out->fx && !note[0]) {
		say(err, errn, "%s", "a rule needs something to do (float, workspace 3, ...)");
		return false;
	}
	say(err, errn, "%s", note);
	return true;
}

static bool pat_match(const char *pat, const char *s)
{
	if (!pat[0]) {
		return true;
	}
	regex_t re;
	if (regcomp(&re, pat, REG_EXTENDED | REG_NOSUB)) {
		return false;
	}
	bool ok = regexec(&re, s ? s : "", 0, NULL, 0) == 0;
	regfree(&re);
	return ok;
}

bool tile_rule_matches(const struct tile_rule *r, const char *app_id, const char *title)
{
	return (r->app_id[0] || r->title[0]) && pat_match(r->app_id, app_id) && pat_match(r->title, title);
}

bool tile_rules_for(const struct tile_rule *rules, int n, const char *app_id, const char *title,
	struct tile_rule *m)
{
	const char *ids[1] = { app_id };
	return tile_rules_for_ids(rules, n, ids, 1, title, m);
}

/* rr/tile2: a rule's app_id: matches any of the names a window goes by --
 * its Wayland app_id, its X11 class and instance, its desktop file's id --
 * as a Hyprland class: does (kitty --class kitty-float has no desktop file:
 * matched by the desktop id alone, its rule never matched) */
static bool rule_matches_ids(const struct tile_rule *r, const char *const *ids, int nids,
	const char *title)
{
	if ((!r->app_id[0] && !r->title[0]) || !pat_match(r->title, title)) {
		return false;
	}
	if (!r->app_id[0]) {
		return true;
	}
	bool any = false;
	for (int i = 0; i < nids; i++) {
		if (ids[i] && ids[i][0]) {
			any = true;
			if (pat_match(r->app_id, ids[i])) {
				return true;
			}
		}
	}
	return !any && pat_match(r->app_id, "");   /* (a window with no name at all) */
}

bool tile_rules_for_ids(const struct tile_rule *rules, int n, const char *const *ids, int nids,
	const char *title, struct tile_rule *m)
{
	memset(m, 0, sizeof *m);
	bool any = false;
	for (int i = 0; i < n; i++) {
		const struct tile_rule *r = &rules[i];
		if (!rule_matches_ids(r, ids, nids, title)) {
			continue;
		}
		any = true;
		if (r->fx & (TILE_FX_FLOAT | TILE_FX_TILE)) {
			m->fx &= ~(TILE_FX_FLOAT | TILE_FX_TILE);
		}
		if (r->fx & (TILE_FX_MAXIMIZE | TILE_FX_FULLSCREEN)) {
			m->fx &= ~(TILE_FX_MAXIMIZE | TILE_FX_FULLSCREEN);   /* rr/tiling: the later wins */
		}
		m->fx |= r->fx;
		if (r->fx & TILE_FX_WORKSPACE) {
			m->ws = r->ws;
		}
		if (r->fx & TILE_FX_SCREEN) {
			snprintf(m->screen, sizeof m->screen, "%s", r->screen);
		}
		if (r->fx & TILE_FX_SIZE) {
			m->w = r->w;
			m->h = r->h;
		}
	}
	return any;
}

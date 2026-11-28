/* The dojo's lessons: Red Ronin's first-run guide (include/lessons.h).
 *
 * A handscroll (makimono) lies along the front of the desk, its rollers at
 * either end. It reads as a makimono does, from the right: each lesson is a
 * section, and when one is done its seal is stamped and the paper is wound
 * on, the section going into the right roller and the next coming out of the
 * left. Paused, the paper is wound into the right roller and the scroll lies
 * rolled at the desk's front right corner, a slip on it saying what it is.
 *
 * Nothing here runs while nothing changes: a picture is made when the state
 * or the hand over it changes, and frames are asked for only while the paper
 * or a seal is moving. While the room is still being made, the first-run
 * check looks once a second (say) and stops looking once it has started.
 *
 * Every colour comes through lessons_ink (the Ronin Night palette), so a
 * theme can drive it later; every word is this file's own. */

#define _GNU_SOURCE
#include "lessons.h"
#include "thing.h"
#include "desk.h"
#include "fonts.h"
#include "lock.h"
#include "sound.h"
#include "tile.h"
#include "theme.h"   /* lessons_ink moves with the theme */
#include "testenv.h"

#include <errno.h>
#include <fcntl.h>
#include <dirent.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/util/log.h>

/* ================================================================
 * The palette: Ronin Night. HOOK for rr/themes: lessons_ink is the only
 * place a colour comes from; a theme's palette can answer it instead.
 * ================================================================ */

enum lessons_colour {
	INK_WASHI,        /* the scroll's paper */
	INK_WASHI_EDGE,   /* its edge, a shade darker */
	INK_FIBRE,        /* fibres in it, darker ones */
	INK_SUMI,         /* text: titles, the lines */
	INK_SUMI_SOFT,    /* the sensei's line, notes */
	INK_SUMI_FAINT,   /* the smallest notes (still 4.5:1 on the washi, in the lamp's falloff) */
	INK_PENCIL,       /* pencilled rules and leaders; not text */
	INK_SHU,          /* the seal's cinnabar */
	INK_SHU_DARK,     /* its worn edge; vermilion text on washi (5:1) */
	INK_ROLLER,       /* the rollers: black lacquer */
	INK_ROLLER_LIT,   /* where the lamp catches them */
	INK_KNOB,         /* the rollers' ends: pale bone */
	INK_CAP,          /* a key cap: boxwood */
	INK_CAP_EDGE,     /* its side */
	INK_CAP_TEXT,     /* the key cut into it */
	INK_SILK,         /* the certificate's mount: indigo silk */
	INK_SHADOW,       /* under all of it */
	INK_COUNT
};

static const double RONIN_NIGHT[INK_COUNT][4] = {
	[INK_WASHI] = { 0.937, 0.910, 0.855, 1.0 },      /* #EFE8DA */
	[INK_WASHI_EDGE] = { 0.874, 0.839, 0.772, 1.0 }, /* #DFD6C5 */
	[INK_FIBRE] = { 0.50, 0.43, 0.33, 0.12 },
	[INK_SUMI] = { 0.118, 0.102, 0.090, 1.0 },       /* #1E1A17: 15:1 on the washi */
	/* (the lamp falls off towards the desk's edges: the paper is shown as dark as
	 * about #ADA89F at the scroll's right end, and these are reckoned there) */
	[INK_SUMI_SOFT] = { 0.247, 0.212, 0.180, 1.0 },  /* #3F362E: 6.4:1 there, 9.4:1 lit */
	[INK_SUMI_FAINT] = { 0.290, 0.251, 0.212, 1.0 }, /* #4A4036: 5.7:1 there, 8.3:1 lit */
	[INK_PENCIL] = { 0.55, 0.50, 0.44, 0.75 },
	[INK_SHU] = { 0.780, 0.090, 0.080, 1.0 },        /* as the window's seal (draw.c) */
	[INK_SHU_DARK] = { 0.620, 0.090, 0.070, 1.0 },   /* #9E1712: 6:1 */
	[INK_ROLLER] = { 0.090, 0.070, 0.062, 1.0 },
	[INK_ROLLER_LIT] = { 0.300, 0.250, 0.220, 1.0 },
	[INK_KNOB] = { 0.851, 0.812, 0.722, 1.0 },
	[INK_CAP] = { 0.851, 0.769, 0.604, 1.0 },        /* #D9C49A */
	[INK_CAP_EDGE] = { 0.600, 0.490, 0.330, 1.0 },
	[INK_CAP_TEXT] = { 0.165, 0.122, 0.078, 1.0 },   /* 10:1 on the cap */
	[INK_SILK] = { 0.149, 0.188, 0.271, 1.0 },       /* #263045 */
	[INK_SHADOW] = { 0.0, 0.0, 0.0, 1.0 },
};

/* which part of a theme each moves with (desk_theme_shift); -1 none: the same in every theme */
static const int INK_PART[INK_COUNT] = {
	[INK_WASHI] = DESK_THEME_PAPER, [INK_WASHI_EDGE] = DESK_THEME_PAPER,
	[INK_FIBRE] = -1, [INK_SUMI] = DESK_THEME_SUMI, [INK_SUMI_SOFT] = DESK_THEME_INK,
	[INK_SUMI_FAINT] = DESK_THEME_INK, [INK_PENCIL] = -1, [INK_SHU] = DESK_THEME_ACCENT,
	[INK_SHU_DARK] = DESK_THEME_ACCENT, [INK_ROLLER] = DESK_THEME_LACQUER,
	[INK_ROLLER_LIT] = DESK_THEME_LACQUER, [INK_KNOB] = -1, [INK_CAP] = -1, [INK_CAP_EDGE] = -1,
	[INK_CAP_TEXT] = -1, [INK_SILK] = -1, [INK_SHADOW] = -1,
};

static void lessons_ink(cairo_t *cr, enum lessons_colour c, double alpha)
{
	/* Ronin Night's, moved with the theme the desk is in (rr/themes) */
	const double *v = RONIN_NIGHT[c];
	double o[3] = { v[0], v[1], v[2] };
	if (INK_PART[c] >= 0) {
		desk_theme_shift((enum desk_theme_part)INK_PART[c], v, o);
	}
	cairo_set_source_rgba(cr, o[0], o[1], o[2], v[3] * alpha);
}

/* ================================================================
 * The lessons
 * ================================================================ */

enum { N_LESSONS = 10, MAX_STEPS = 3 };

enum lesson_id {
	LS_TERMINAL, LS_LAUNCHER, LS_TILE, LS_FOCUS, LS_ROOMS, LS_SCREENS, LS_SHOJI, LS_PLACES,
	LS_LOCK, LS_KEYS,
};

struct lesson {
	const char *title;
	const char *term;      /* the Japanese, a small accent */
	const char *reading;
	const char *line;      /* the sensei's */
};

/* (the words are this file's own, written for it) */
static const struct lesson LESSONS[N_LESSONS] = {
	{ "Open a terminal", "\xe7\xab\xaf\xe6\x9c\xab", "tanmatsu",
		"Welcome. Every study begins with a blank page; this one has a cursor." },
	{ "Call the launcher", "\xe5\x91\xbc\xe5\x87\xba", "yobidashi",
		"Tap Super by itself, like ringing for tea. Name a program and it is brought." },
	{ "Share the table", "\xe7\x9b\xb8\xe5\xb8\xad", "aiseki",
		"Windows never sit on one another here. They share the table, as strangers do at a busy counter." },
	{ "Move your eyes", "\xe7\x9b\xae\xe4\xbb\x98", "metsuke",
		"Look before you step. The keys go wherever your eyes go first." },
	{ "Walk the rooms", "\xe9\x96\x93", "ma",
		"Ten rooms in this house, each with its own clutter. Visit the second, then come home." },
	{ "Cross to the next screen", "\xe6\xb8\xa1\xe3\x82\x8a", "watari",
		"A second screen is a second desk. Walk over to it; don't carry everything by hand." },
	{ "Open the shoji", "\xe9\x9a\x9c\xe5\xad\x90", "sh\xc5\x8dji",
		"Behind the desk is a paper window. Pull its cord to see the weather, and again when you have seen enough." },
	{ "Know the room", "\xe9\x83\xa8\xe5\xb1\x8b", "heya",
		"The panel keeps the machine's lamps; the bookcase keeps every program you own. Escape brings you back to your seat." },
	{ "Lock the door", "\xe6\x88\xb8\xe7\xb7\xa0\xe3\x82\x8a", "tojimari",
		"When you leave the room, slide the door shut. Not now, though: you would only have to let yourself back in." },
	{ "The scroll of every key", "\xe5\xb7\xbb\xe7\x89\xa9", "makimono",
		"Nobody keeps every key in their head. That is what scrolls are for." },
};

/* the lessons counted as the stacks are, in daiji */
static const char *const DAIJI[N_LESSONS] = {
	"\xe5\xa3\xb1", "\xe5\xbc\x90", "\xe5\x8f\x82", "\xe5\x9b\x9b", "\xe4\xba\x94",
	"\xe5\x85\xad", "\xe4\xb8\x83", "\xe5\x85\xab", "\xe4\xb9\x9d", "\xe6\x8b\xbe",
};

#define GLYPH_RYAKU "\xe7\x95\xa5"        /* 略: left out */
#define GLYPH_KEIKO "\xe7\xa8\xbd\xe5\x8f\xa4"  /* 稽古: practice, on the rolled scroll's slip */

/* what each lesson's section has against it */
enum mark { MK_NONE = '.', MK_SEALED = 'S', MK_SKIPPED = 'K', MK_OMITTED = 'O' };

enum phase {
	PH_OFF,        /* nothing on the desk */
	PH_WAITING,    /* to begin once the room is up */
	PH_OPEN,       /* unrolled on the desk */
	PH_PAUSED,     /* rolled at the corner */
	PH_CERT,       /* the menkyo held up */
};

enum anim {
	AN_NONE,
	AN_UNROLL,     /* out of the right roller, leftwards */
	AN_ROLLUP,     /* back into it */
	AN_STAMP,      /* the seal coming down on the section */
	AN_HOLD,       /* a beat to see it (a timer, not frames) */
	AN_WIND,       /* the paper wound on to the next section */
	AN_CERT_IN,    /* the certificate unrolling downwards */
	AN_CERT_SEAL,  /* and its seal */
	AN_CERT_OUT,   /* rolled up again */
};

/* what follows a roll-up */
enum after { AF_NOTHING, AF_PAUSE, AF_CERT, AF_END };

/* the buttons on the paper, and the rolled scroll and the certificate as one each */
enum btn { BT_NONE, BT_PRIMARY, BT_SKIP, BT_LATER, BT_SKIP_ALL, BT_ROLLED, BT_CERT, BT_PAPER };

struct box {
	double x, y, w, h;
};

static bool box_has(const struct box *b, double x, double y)
{
	return b->w > 0 && x >= b->x && y >= b->y && x < b->x + b->w && y < b->y + b->h;
}

static struct {
	bool loaded;
	bool existing;         /* the desk had a state of its own before this login */
	enum phase phase;
	int cur;
	char marks[N_LESSONS + 1];
	char menkyo[16];       /* YYYY-MM-DD it was given, "" none */
	/* the lesson in hand */
	unsigned steps;        /* bits: its steps seen done */
	int ws_home;
	double terminal_at;    /* when a terminal's key was last pressed */
	bool keys_scroll_seen;
	bool terminal_seen;    /* a terminal's window has come onto the desk this login */
	/* the picture */
	enum anim anim;
	double anim_t0, anim_dur;
	enum after after;
	int wind_from;         /* the section being wound away */
	unsigned wind_steps;   /* its steps, as they were done */
	bool stamped_this;     /* the section in hand shows its seal (sealed or left out) */
	enum btn hover;
	bool hand_shaped;
	bool keys;             /* the scroll had the keys when last drawn */
	bool f1_held;
	uint32_t taken_key;    /* a keycode whose release is ours too */
	enum phase cert_back;  /* what the certificate goes back to: off, or rolled at the corner */
	struct wl_event_source *timer;
	struct wl_event_source *warm_timer;
	struct wl_event_source *keys_idle;   /* keys_recheck, after this frame's work */
	double open_now;       /* how far out, as last laid out (scroll_open) */
	int warm_next;         /* the next piece of the warming (warm_cb), -1 none to do */
	int warm_stage;        /* (within a piece done over several moments) */
	double ready_seen;     /* when the room was first seen ready, 0 not yet */
	/* where things are, as last laid out (layout coordinates) */
	struct desk_lessons_facts f;
	double u;              /* a unit: 1 at 1080 tall */
	struct box scroll;     /* the whole scroll, rollers and all */
	struct box paper;      /* the paper between the rollers, fully out */
	struct box rolled;     /* the scroll rolled up, at the corner */
	struct box cert;
	struct box btn[BT_PAPER + 1];
	int reserving;         /* RESERVE_*: what the windows keep clear of */
	bool rolled_here;      /* rolled up at the corner in this login (not left so at the last) */
} L;

enum { RESERVE_NONE, RESERVE_BOTTOM, RESERVE_RIGHT };

static void lessons_timer_arm(struct desk_server *server, int ms);
/* what warm_cb makes ready, from piece: 0.. before the first unroll; WARM_LESSON..
 * while a lesson waits to be done, its seal and its sealed and skipped section;
 * WARM_CERT.. after the last lesson, the certificate; WARM_NEXT while one sits
 * marked, the next section */
enum { WARM_FIRST = 0, WARM_LESSON = 20, WARM_CERT = 30, WARM_NEXT = 40 };
static void warm_begin(struct desk_server *server, int first_piece, int after_ms);
static void paint(struct desk_server *server);
static void reserve_update(struct desk_server *server);
static void step_check(struct desk_server *server, const struct tile_action *a, bool ok,
	const char *app_id);

/* ================================================================
 * Where it is kept: $XDG_STATE_HOME/desk/lessons
 * ================================================================ */

static bool state_dir(char *out, size_t n)
{
	const char *st = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
	if (st && *st) {
		snprintf(out, n, "%s/desk", st);
	} else if (home && *home) {
		snprintf(out, n, "%s/.local/state/desk", home);
	} else {
		return false;
	}
	return true;
}

/* What is written in the state directory from outside the desk, before it
 * starts: desk-session's log (session.log, opened by the shell before desk is
 * run, and the one before it), install_session.sh's install.log, and
 * desk-session's look-given. A first login already has these, so they say
 * nothing of whether the desk has been used. */
static char g_existing_by[64];   /* what said so, for the log */

static bool written_before_desk(const char *name)
{
	static const char *const OUTSIDE[] = { "session.log", "install.log", "look-given", NULL };
	for (int i = 0; OUTSIDE[i]; i++) {
		size_t n = strlen(OUTSIDE[i]);
		/* (and session.log.old, install.log.1 ...) */
		if (!strncmp(name, OUTSIDE[i], n) && (name[n] == '\0' || name[n] == '.')) {
			return true;
		}
	}
	size_t n = strlen(name);
	return n > 4 && !strcmp(name + n - 4, ".log");
}

/* Whether this desk had been used before this login: anything the desk itself
 * keeps in its state directory there when the process started (before it
 * writes there itself) -- not what the login wrapper or the installer put
 * there. An existing desk is not taught over: its owner has the row in Shell
 * Settings for that. */
__attribute__((constructor)) static void lessons_existing_at_start(void)
{
	char dir[512];
	if (!state_dir(dir, sizeof dir)) {
		return;
	}
	DIR *d = opendir(dir);
	if (!d) {
		return;
	}
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] != '.' && !written_before_desk(e->d_name)) {
			snprintf(g_existing_by, sizeof g_existing_by, "%.63s", e->d_name);
			L.existing = true;
			break;
		}
	}
	closedir(d);
}

static const char *phase_word(enum phase p)
{
	switch (p) {
	case PH_OPEN:
	case PH_WAITING:
		return "open";
	case PH_PAUSED:
		return "paused";
	case PH_CERT:
	case PH_OFF:
	default:
		return "done";
	}
}

static void state_save(void)
{
	char dir[512], path[600], tmp[620];
	if (!state_dir(dir, sizeof dir)) {
		return;
	}
	/* the whole path (a new account may have no ~/.local/state yet, and a desk
	 * not started by desk-session has had nothing make it) */
	for (char *q = dir + 1;; q++) {
		if (*q == '/' || *q == '\0') {
			char c = *q;
			*q = '\0';
			mkdir(dir, 0700);
			*q = c;
			if (!c) {
				break;
			}
		}
	}
	snprintf(path, sizeof path, "%s/lessons", dir);
	snprintf(tmp, sizeof tmp, "%s/.lessons.new", dir);
	FILE *f = fopen(tmp, "we");
	if (!f) {
		wlr_log(WLR_ERROR, "lessons: cannot keep where they got to (%s)", strerror(errno));
		return;
	}
	/* (decided and still moving: kept as it will be once the movement is over) */
	enum phase ph = L.phase;
	if (L.anim == AN_ROLLUP) {
		ph = L.after == AF_PAUSE ? PH_PAUSED : L.after == AF_CERT ? PH_CERT
			: L.after == AF_END ? PH_OFF : ph;
	} else if (L.anim == AN_CERT_OUT) {
		ph = L.cert_back;
	}
	fprintf(f, "# the dojo's lessons (DEsk Red Ronin): where they got to\n"
		"state = %s\nlesson = %d\nmarks = %s\n", phase_word(ph), L.cur + 1, L.marks);
	if (L.menkyo[0]) {
		fprintf(f, "menkyo = %s\n", L.menkyo);
	}
	bool ok = fflush(f) == 0;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
	}
}

/* Kept once this moment's work is done, not in the middle of a frame (an idle
 * turn of the loop after it); and at exit if that has not come. */
static bool g_save_due;
static struct wl_event_source *g_save_idle;

static void state_save_due(void *data)
{
	(void)data;
	g_save_idle = NULL;
	if (g_save_due) {
		g_save_due = false;
		state_save();
	}
}

static void state_save_at_exit(void)
{
	if (g_save_due) {
		g_save_due = false;
		state_save();
	}
}

static void state_save_soon(struct desk_server *server)
{
	static bool at_exit;
	if (!at_exit) {
		at_exit = atexit(state_save_at_exit) == 0;
	}
	g_save_due = true;
	if (!g_save_idle) {
		g_save_idle = wl_event_loop_add_idle(wl_display_get_event_loop(desk_display(server)),
			state_save_due, NULL);
	}
	if (!g_save_idle) {
		state_save_due(NULL);   /* (no loop to wait for: now) */
	}
}

static void marks_clear(void)
{
	memset(L.marks, MK_NONE, N_LESSONS);
	L.marks[N_LESSONS] = '\0';
}

/* Read once, the first time it is wanted. No file: a first login (lessons to
 * come) unless the desk was in use before. */
static void state_load(void)
{
	if (L.loaded) {
		return;
	}
	L.loaded = true;
	marks_clear();
	L.phase = PH_OFF;
	char dir[512], path[600];
	if (!state_dir(dir, sizeof dir)) {
		return;
	}
	snprintf(path, sizeof path, "%s/lessons", dir);
	FILE *f = fopen(path, "re");
	if (!f) {
		if (L.existing) {
			wlr_log(WLR_INFO, "lessons: a desk already in use (it keeps %s); not shown (Shell "
				"Settings, The dojo's lessons, or desk-ctl do lessons)", g_existing_by);
			L.phase = PH_OFF;
			state_save();
		} else {
			wlr_log(WLR_INFO, "lessons: a first login; the scroll comes when the room is up");
			L.phase = PH_WAITING;
			/* kept at once ("open": to come at the next login too): what the desk
			 * itself writes here before the scroll comes -- the CPU's letter, a
			 * memo -- would otherwise make the next login look like a desk in use */
			state_save();
		}
		return;
	}
	char line[256];
	char state[32] = "done";
	while (fgets(line, sizeof line, f)) {
		char k[32], v[64];
		if (line[0] == '#' || sscanf(line, " %31[^= ] = %63s", k, v) != 2) {
			continue;
		}
		if (!strcmp(k, "state")) {
			snprintf(state, sizeof state, "%.31s", v);
		} else if (!strcmp(k, "lesson")) {
			int n = atoi(v);
			L.cur = n >= 1 && n <= N_LESSONS ? n - 1 : 0;
		} else if (!strcmp(k, "marks")) {
			for (int i = 0; i < N_LESSONS && v[i]; i++) {
				char c = v[i];
				L.marks[i] = c == MK_SEALED || c == MK_SKIPPED || c == MK_OMITTED ? c : MK_NONE;
			}
		} else if (!strcmp(k, "menkyo")) {
			snprintf(L.menkyo, sizeof L.menkyo, "%.10s", v);
		}
	}
	fclose(f);
	/* left open at the last logout: open again; paused: still rolled at the corner */
	L.phase = !strcmp(state, "open") ? PH_WAITING : !strcmp(state, "paused") ? PH_PAUSED : PH_OFF;
	wlr_log(WLR_INFO, "lessons: %s at lesson %d (%s)", state, L.cur + 1, L.marks);
}

/* ================================================================
 * The binds in force, as key caps
 * ================================================================ */

enum { MAX_CAPS = 6 };

struct combo {
	int n;
	char cap[MAX_CAPS][16];
};

static const char *const TERMINALS[] = { "kitty", "foot", "footclient", "alacritty", "Alacritty",
	"wezterm", "org.wezfurlong.wezterm", "ghostty", "com.mitchellh.ghostty", "konsole",
	"org.kde.konsole", "gnome-terminal", "gnome-terminal-server", "org.gnome.Terminal",
	"org.gnome.Console", "kgx", "xterm", "urxvt", "st", "xfce4-terminal", "tilix",
	"terminator", "sakura", "lxterminal", "qterminal", "desk-terminal", NULL };

static bool word_is_terminal(const char *w, size_t n)
{
	/* the program's name, without its directory */
	const char *base = w;
	for (size_t i = 0; i < n; i++) {
		if (w[i] == '/') {
			base = w + i + 1;
		}
	}
	size_t bn = n - (size_t)(base - w);
	for (int i = 0; TERMINALS[i]; i++) {
		if (strlen(TERMINALS[i]) == bn && !strncmp(TERMINALS[i], base, bn)) {
			return true;
		}
	}
	return false;
}

static bool app_is_terminal(const char *app_id)
{
	return app_id && *app_id && word_is_terminal(app_id, strlen(app_id));
}

/* an exec bind that starts a terminal: its first word one (kitty, foot, ...) */
static bool action_is_terminal(const struct tile_action *a)
{
	if (a->act == TILE_ACT_TERMINAL) {
		return true;
	}
	if (a->act != TILE_ACT_EXEC) {
		return false;
	}
	const char *p = a->cmd;
	while (*p == ' ') {
		p++;
	}
	size_t n = strcspn(p, " \t");
	return n > 0 && word_is_terminal(p, n);
}

static bool action_is_note(const struct tile_action *a)
{
	const char *name = tile_act_name(a->act);
	return name && !strcmp(name, "note");
}

static bool action_is_keys_scroll(const struct tile_action *a)
{
	const char *name = tile_act_name(a->act);
	return name && (!strcmp(name, "keys") || !strcmp(name, "cheatsheet")
		|| !strcmp(name, "help"));
}

static void cap_name(uint32_t sym, char *out, size_t n)
{
	switch (sym) {
	case XKB_KEY_Return: snprintf(out, n, "Enter"); return;
	case XKB_KEY_Escape: snprintf(out, n, "Esc"); return;
	case XKB_KEY_slash: snprintf(out, n, "/"); return;
	case XKB_KEY_grave: snprintf(out, n, "`"); return;
	case XKB_KEY_minus: snprintf(out, n, "-"); return;
	case XKB_KEY_equal: snprintf(out, n, "="); return;
	case XKB_KEY_space: snprintf(out, n, "Space"); return;
	case XKB_KEY_Tab: snprintf(out, n, "Tab"); return;
	case XKB_KEY_Left: snprintf(out, n, "\xe2\x86\x90"); return;
	case XKB_KEY_Right: snprintf(out, n, "\xe2\x86\x92"); return;
	case XKB_KEY_Up: snprintf(out, n, "\xe2\x86\x91"); return;
	case XKB_KEY_Down: snprintf(out, n, "\xe2\x86\x93"); return;
	case XKB_KEY_Print: snprintf(out, n, "PrtSc"); return;
	default: break;
	}
	char name[64];
	if (xkb_keysym_get_name(sym, name, sizeof name) <= 0) {
		snprintf(out, n, "?");
		return;
	}
	if (strlen(name) == 1) {
		name[0] = (char)(name[0] >= 'a' && name[0] <= 'z' ? name[0] - 32 : name[0]);
	}
	snprintf(out, n, "%s", name);
}

static void combo_from(uint32_t mods, uint32_t sym, struct combo *c)
{
	c->n = 0;
	static const struct { uint32_t m; const char *w; } MODS[] = {
		{ TILE_MOD_LOGO, "Super" }, { TILE_MOD_CTRL, "Ctrl" }, { TILE_MOD_ALT, "Alt" },
		{ TILE_MOD_SHIFT, "Shift" },
	};
	for (size_t i = 0; i < sizeof MODS / sizeof MODS[0]; i++) {
		if ((mods & MODS[i].m) && c->n < MAX_CAPS - 1) {
			snprintf(c->cap[c->n++], sizeof c->cap[0], "%s", MODS[i].w);
		}
	}
	if (sym) {
		cap_name(sym, c->cap[c->n++], sizeof c->cap[0]);
	}
}

/* The first bind in force that does this, shortest first (Super+T before
 * Super+Return): the one a hand is likeliest to know. */
static bool bind_for(struct desk_server *server, bool (*want)(const struct tile_action *, void *),
	void *arg, struct combo *out)
{
	const struct tile_conf *c = desk_lessons_binds(server);
	const struct tile_bind *best = NULL;
	int best_n = 99;
	for (int i = 0; c && i < c->n_binds; i++) {
		const struct tile_bind *b = &c->binds[i];
		if (!want(&b->action, arg)) {
			continue;
		}
		int n = __builtin_popcount(b->mods & TILE_MOD_MASK);
		/* letters before named keys, at the same reach */
		if (b->sym > 0xff) {
			n++;
		}
		if (n < best_n) {
			best = b;
			best_n = n;
		}
	}
	if (!best) {
		return false;
	}
	combo_from(best->mods, best->sym, out);
	return true;
}

static bool want_act(const struct tile_action *a, void *arg)
{
	return a->act == (enum tile_act)(intptr_t)arg;
}

static bool want_terminal(const struct tile_action *a, void *arg)
{
	(void)arg;
	return action_is_terminal(a);
}

static bool want_note(const struct tile_action *a, void *arg)
{
	(void)arg;
	return action_is_note(a);
}

struct want_arg {
	enum tile_act act;
	int arg;
	enum tile_dir dir;
	bool by_dir;
};

static bool want_act_arg(const struct tile_action *a, void *p)
{
	const struct want_arg *w = p;
	if (a->act != w->act) {
		return false;
	}
	return w->by_dir ? a->dir == w->dir : a->arg == w->arg;
}

/* the key the scroll of every key is on: Super+/ (rr/tools' scroll, or whatever
 * shell.conf put there), or an action that is that scroll by name */
static const struct tile_bind *keys_scroll_bind(struct desk_server *server)
{
	const struct tile_conf *c = desk_lessons_binds(server);
	for (int i = 0; c && i < c->n_binds; i++) {
		if (action_is_keys_scroll(&c->binds[i].action)) {
			return &c->binds[i];
		}
	}
	for (int i = 0; c && i < c->n_binds; i++) {
		if (c->binds[i].sym == XKB_KEY_slash && (c->binds[i].mods & TILE_MOD_LOGO)) {
			return &c->binds[i];
		}
	}
	return NULL;
}

/* A note can be taken: an action called "note", or the tanzaku's strips on the
 * desk (rr/tanzaku: a thing named "tanzaku", Super+Shift+N; it tells the lessons
 * a strip was taken out with desk_lessons_saw(LESSON_SAW_NOTE)). */
static bool tanzaku_here(void)
{
	for (int i = 0; desk_things[i]; i++) {
		if (desk_things[i]->name && !strcmp(desk_things[i]->name, "tanzaku")) {
			return true;
		}
	}
	return false;
}

static bool note_action_exists(void)
{
	struct tile_action a;
	return tile_action_parse("note", &a, NULL, 0) || tanzaku_here();
}

/* ================================================================
 * Drawing: text, key caps, washi, seals
 * ================================================================ */

static PangoLayout *text_layout(cairo_t *cr, enum desk_font font, const char *text, double size,
	PangoWeight weight, double maxw)
{
	PangoLayout *pl = pango_cairo_create_layout(cr);
	PangoFontDescription *d = pango_font_description_new();
	pango_font_description_set_family(d, desk_font_family(font, text));
	pango_font_description_set_absolute_size(d, size * PANGO_SCALE);
	pango_font_description_set_weight(d, weight);
	pango_layout_set_font_description(pl, d);
	pango_font_description_free(d);
	if (maxw > 0) {
		pango_layout_set_width(pl, (int)(maxw * PANGO_SCALE));
		pango_layout_set_wrap(pl, PANGO_WRAP_WORD);
	}
	pango_layout_set_text(pl, text, -1);
	return pl;
}

/* Parts of a section (warm_cb draws them one at a time, to open its faces and
 * set its glyphs ahead in slices): what is drawn is what is in g_only. */
enum { SEC_RIGHT = 1, SEC_LEFT = 2, SEC_TITLE = 4, SEC_STEPS = 8, SEC_ALL = 15 };
static unsigned g_only = SEC_ALL, g_part = SEC_ALL;
static bool g_warming;     /* drawn ahead, as the scroll will be shown */
static bool g_warm_keys;   /* (so: with its keys, or without) */
/* warm_cb's list of the words a picture sets, taken down rather than set */
enum { RECORDS = 72 };
static struct {
	int font, weight;
	double size, maxw;
	char *text;
} g_rec[RECORDS];
static int g_nrec, g_rec_done;
static bool g_record;

static void records_drop(void)
{
	for (int k = 0; k < g_nrec; k++) {
		free(g_rec[k].text);
	}
	g_nrec = g_rec_done = 0;
}

static void record(enum desk_font font, const char *text, double size, PangoWeight weight,
	double maxw)
{
	for (int k = 0; k < g_nrec; k++) {
		if (g_rec[k].font == (int)font && g_rec[k].weight == (int)weight && g_rec[k].size == size
			&& g_rec[k].maxw == maxw && !strcmp(g_rec[k].text, text)) {
			return;
		}
	}
	if (g_nrec < RECORDS && (g_rec[g_nrec].text = strdup(text))) {
		g_rec[g_nrec].font = (int)font;
		g_rec[g_nrec].weight = (int)weight;
		g_rec[g_nrec].size = size;
		g_rec[g_nrec].maxw = maxw;
		g_nrec++;
	}
}

/* Layouts kept: a section is measured and then drawn, and drawn again whenever
 * a mark or the keys change, with nearly all its words as they were; set once,
 * they are only laid down after that. Known by everything that sets them. */
enum { LAYOUTS_KEPT = 128 };
static struct {
	PangoLayout *pl;
	char *text;
	int font, weight;
	double size, maxw;
	unsigned age;
} g_lay[LAYOUTS_KEPT];
static unsigned g_lay_age;

static void layouts_drop(void)
{
	for (int k = 0; k < LAYOUTS_KEPT; k++) {
		if (g_lay[k].pl) {
			g_object_unref(g_lay[k].pl);
			free(g_lay[k].text);
		}
	}
	memset(g_lay, 0, sizeof g_lay);
}

/* a layout of this text, kept or set now; the caller unrefs it */
static PangoLayout *text_layout_kept(cairo_t *cr, enum desk_font font, const char *text,
	double size, PangoWeight weight, double maxw)
{
	int oldest = 0;
	for (int k = 0; k < LAYOUTS_KEPT; k++) {
		if (g_lay[k].pl && g_lay[k].font == (int)font && g_lay[k].weight == (int)weight
			&& g_lay[k].size == size && g_lay[k].maxw == maxw && !strcmp(g_lay[k].text, text)) {
			g_lay[k].age = ++g_lay_age;
			/* (the context follows this cairo's scale; a move alone changes nothing) */
			pango_cairo_update_layout(cr, g_lay[k].pl);
			return g_object_ref(g_lay[k].pl);
		}
		if (!g_lay[k].pl || (g_lay[oldest].pl && g_lay[k].age < g_lay[oldest].age)) {
			oldest = k;
		}
	}
	PangoLayout *pl = text_layout(cr, font, text, size, weight, maxw);
	char *copy = strdup(text);
	if (!copy) {
		return pl;
	}
	if (g_lay[oldest].pl) {
		g_object_unref(g_lay[oldest].pl);
		free(g_lay[oldest].text);
	}
	g_lay[oldest].pl = g_object_ref(pl);
	g_lay[oldest].text = copy;
	g_lay[oldest].font = (int)font;
	g_lay[oldest].weight = (int)weight;
	g_lay[oldest].size = size;
	g_lay[oldest].maxw = maxw;
	g_lay[oldest].age = ++g_lay_age;
	return pl;
}

/* text with its top left at x, y; its size back */
static void text_at(cairo_t *cr, enum desk_font font, const char *text, double size,
	PangoWeight weight, double maxw, double x, double y, enum lessons_colour ink, double alpha,
	double *w, double *h)
{
	if (g_record) {
		/* (only taken down: sizes made up, which is all right for a list) */
		record(font, text, size, weight, maxw);
		if (w) {
			*w = size * 0.5 * (double)strlen(text);
		}
		if (h) {
			*h = size * 1.3;
		}
		return;
	}
	PangoLayout *pl = text_layout_kept(cr, font, text, size, weight, maxw);
	int pw, ph;
	pango_layout_get_pixel_size(pl, &pw, &ph);
	if (w) {
		*w = pw;
	}
	if (h) {
		*h = ph;
	}
	if (ink != INK_COUNT && (g_only & g_part)) {
		cairo_move_to(cr, x, y);
		lessons_ink(cr, ink, alpha);
		pango_cairo_show_layout(cr, pl);
		cairo_new_path(cr);
	}
	g_object_unref(pl);
}

static double text_w(cairo_t *cr, enum desk_font font, const char *text, double size,
	PangoWeight weight)
{
	double w;
	text_at(cr, font, text, size, weight, 0, 0, 0, INK_COUNT, 1, &w, NULL);
	return w;
}

static void rounded(cairo_t *cr, double x, double y, double w, double h, double r)
{
	r = fmin(r, fmin(w, h) / 2);
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
	cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
	cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
	cairo_arc(cr, x + r, y + r, r, M_PI, 1.5 * M_PI);
	cairo_close_path(cr);
}

/* One key, carved from boxwood: its face, the side under it, the letter cut
 * in (a light line under the cut where the lamp catches its lip). Its width
 * back; nothing drawn when draw is false. */
static double keycap(cairo_t *cr, const char *label, double x, double y, double h, bool draw)
{
	double fs = fmax(10.5, h * 0.52);
	double tw = text_w(cr, DESK_FONT_ENGRAVE, label, fs, PANGO_WEIGHT_MEDIUM);
	double w = fmax(h, tw + h * 0.62);
	if (!draw) {
		return w;
	}
	double side = fmax(1.5, h * 0.09);
	rounded(cr, x, y, w, h, h * 0.16);
	lessons_ink(cr, INK_CAP_EDGE, 1.0);
	cairo_fill(cr);
	rounded(cr, x + 0.5, y, w - 1.0, h - side, h * 0.15);
	lessons_ink(cr, INK_CAP, 1.0);
	cairo_fill(cr);
	/* the face's lip, lit */
	cairo_move_to(cr, x + h * 0.18, y + 0.9);
	cairo_line_to(cr, x + w - h * 0.18, y + 0.9);
	cairo_set_source_rgba(cr, 1, 0.97, 0.88, 0.55);
	cairo_set_line_width(cr, 0.9);
	cairo_stroke(cr);
	double th;
	text_at(cr, DESK_FONT_ENGRAVE, label, fs, PANGO_WEIGHT_MEDIUM, 0, 0, 0, INK_COUNT, 1, NULL,
		&th);
	double tx = x + (w - tw) / 2, ty = y + (h - side - th) / 2;
	text_at(cr, DESK_FONT_ENGRAVE, label, fs, PANGO_WEIGHT_MEDIUM, 0, tx, ty + 0.8,
		INK_WASHI, 0.55, NULL, NULL);
	text_at(cr, DESK_FONT_ENGRAVE, label, fs, PANGO_WEIGHT_MEDIUM, 0, tx, ty, INK_CAP_TEXT, 1.0,
		NULL, NULL);
	return w;
}

static double combo_draw(cairo_t *cr, const struct combo *c, double x, double y, double h, bool draw)
{
	double gap = h * 0.18, w = 0;
	for (int i = 0; i < c->n; i++) {
		w += keycap(cr, c->cap[i], x + w, y, h, draw) + (i + 1 < c->n ? gap : 0);
	}
	return w;
}

static uint32_t hash_str(const char *s, uint32_t seed)
{
	for (; s && *s; s++) {
		seed = (seed ^ (unsigned char)*s) * 16777619u;
	}
	return seed | 1u;
}

static double rnd(uint32_t *r)
{
	*r ^= *r << 13;
	*r ^= *r >> 17;
	*r ^= *r << 5;
	return (double)(*r & 0xffffff) / 16777215.0;
}

/* washi: the paper, and short fibres laid in it */
static void washi_draw(cairo_t *cr, double x, double y, double w, double h, uint32_t seed)
{
	cairo_rectangle(cr, x, y, w, h);
	lessons_ink(cr, INK_WASHI, 1.0);
	cairo_fill(cr);
	cairo_save(cr);
	cairo_rectangle(cr, x, y, w, h);
	cairo_clip(cr);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	uint32_t r = seed;
	int n = (int)fmin(900.0, w * h / 1000.0 * 1.6);
	for (int i = 0; i < n; i++) {
		double px = x + rnd(&r) * w, py = y + rnd(&r) * h;
		double len = 3.0 + 16.0 * rnd(&r) * rnd(&r);
		double a = rnd(&r) * 2.0 * M_PI, bend = (rnd(&r) - 0.5) * len * 0.6;
		cairo_move_to(cr, px, py);
		cairo_curve_to(cr, px + cos(a) * len * 0.33 - sin(a) * bend,
			py + sin(a) * len * 0.33 + cos(a) * bend,
			px + cos(a) * len * 0.66, py + sin(a) * len * 0.66,
			px + cos(a) * len, py + sin(a) * len);
		if (rnd(&r) < 0.65) {
			cairo_set_source_rgba(cr, 1.0, 0.99, 0.96, 0.35 + 0.3 * rnd(&r));
			cairo_set_line_width(cr, 0.5 + 0.6 * rnd(&r));
		} else {
			lessons_ink(cr, INK_FIBRE, 0.7 + 0.6 * rnd(&r));
			cairo_set_line_width(cr, 0.35 + 0.3 * rnd(&r));
		}
		cairo_stroke(cr);
	}
	/* the long edges, where the paper was cut, a shade darker */
	cairo_rectangle(cr, x, y, w, 1.2);
	cairo_rectangle(cr, x, y + h - 1.2, w, 1.2);
	lessons_ink(cr, INK_WASHI_EDGE, 1.0);
	cairo_fill(cr);
	cairo_restore(cr);
}

/* A kept picture (made at the screen's pixels) laid with its top left at x, y:
 * on whole pixels, unfiltered, so it is a straight copy. */
static void blit(cairo_t *cr, cairo_surface_t *surf, double x, double y)
{
	cairo_save(cr);
	cairo_user_to_device(cr, &x, &y);
	cairo_identity_matrix(cr);
	cairo_set_source_surface(cr, surf, round(x), round(y));
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_paint(cr);
	cairo_restore(cr);
}

/* The paper made once for each size it is wanted at (the scroll's, the
 * certificate's), at the screen's pixels, and laid down from then on. */
static struct {
	cairo_surface_t *surf;
	double w, h, sc;
	uint32_t seed;
} g_washi[2];

static void washi(cairo_t *cr, double x, double y, double w, double h, uint32_t seed)
{
	if (g_record) {
		return;   /* (only the words are being taken down) */
	}
	double sc = L.f.scale > 0 ? L.f.scale : 1.0;
	int k = 0;
	for (; k < 2; k++) {
		if (g_washi[k].surf && g_washi[k].seed == seed && g_washi[k].w == w && g_washi[k].h == h
			&& g_washi[k].sc == sc) {
			break;
		}
	}
	if (k == 2) {
		/* the slot this paper had (by its seed), or the other */
		k = g_washi[0].seed == seed || !g_washi[0].surf ? 0 : 1;
		if (g_washi[k].surf) {
			cairo_surface_destroy(g_washi[k].surf);
		}
		g_washi[k].surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)ceil(w * sc),
			(int)ceil(h * sc));
		g_washi[k].w = w;
		g_washi[k].h = h;
		g_washi[k].sc = sc;
		g_washi[k].seed = seed;
		cairo_t *c2 = cairo_create(g_washi[k].surf);
		cairo_scale(c2, sc, sc);
		washi_draw(c2, 0, 0, w, h, seed);
		cairo_destroy(c2);
		cairo_surface_flush(g_washi[k].surf);
	}
	blit(cr, g_washi[k].surf, x, y);
}

/* the scroll's paper made ahead (warm_cb) */
static void washi_warm(void)
{
	cairo_surface_t *t = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
	cairo_t *c = cairo_create(t);
	washi(c, 0, 0, L.paper.w, L.paper.h, 0x9e3779b9u);
	cairo_destroy(c);
	cairo_surface_destroy(t);
}

/* a soft shadow under a box lying on the desk: offset towards the front, its
 * edge blurred by a few widening steps */
static void shadow(cairo_t *cr, double x, double y, double w, double h, double r, double depth)
{
	/* only the ring that shows: what lies on it hides the rest */
	cairo_save(cr);
	cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
	double in = fmin(depth, fmin(w, h) / 4);
	for (int i = 6; i >= 1; i--) {
		double g = depth * i / 6.0;
		rounded(cr, x - g * 0.6, y - g * 0.3 + depth * 0.5, w + g * 1.2, h + g * 1.2, r + g);
		cairo_rectangle(cr, x + in, y + in, w - 2 * in, h - 2 * in);
		lessons_ink(cr, INK_SHADOW, 0.055);
		cairo_fill(cr);
	}
	cairo_restore(cr);
}

/* A seal's square as the stone left it on the paper: its edge not quite straight
 * where the stone is worn and the paste took unevenly, its corners eased. inset
 * is how far in from the square of side s (centred on 0, 0). */
static void worn_square(cairo_t *cr, double s, double inset, uint32_t seed)
{
	double h = s / 2 - inset, rc = s * 0.07;
	uint32_t r = seed * 2654435761u + 1u;
	enum { PER_SIDE = 9 };
	for (int side = 0; side < 4; side++) {
		for (int k = 0; k < PER_SIDE; k++) {
			double t = (double)k / PER_SIDE;
			double along = -h + rc + t * (2 * h - 2 * rc);
			double wob = (rnd(&r) - 0.55) * s * 0.018;
			double x, y;
			switch (side) {
			case 0: x = along; y = -h - wob; break;
			case 1: x = h + wob; y = along; break;
			case 2: x = -along; y = h + wob; break;
			default: x = -h - wob; y = -along; break;
			}
			if (side == 0 && k == 0) {
				cairo_move_to(cr, x, y);
			} else {
				cairo_line_to(cr, x, y);
			}
		}
		/* round the corner to the next side */
		static const double CX[4] = { 1, 1, -1, -1 }, CY[4] = { -1, 1, 1, -1 };
		double cxk = CX[side] * (h - rc), cyk = CY[side] * (h - rc);
		double a0 = (side - 1) * M_PI / 2;
		cairo_arc(cr, cxk, cyk, rc, a0, a0 + M_PI / 2);
	}
	cairo_close_path(cr);
}

/* 道場 in seal script (tensho), as a seal-cutter squares it: strokes of one
 * width, round at their ends, filling a tall cell each -- 道 in the right
 * column, 場 in the left, read from the right. Each stroke a run of points in a
 * cell 1 across and 2 down; a NaN x ends a stroke, two end the character. */
#define TS_END NAN
static const double TENSHO_DO[][2] = {
	/* 辶: its dot, the stroke down the left, the foot along the bottom */
	{ 0.08, 0.08 }, { 0.08, 0.38 }, { TS_END, 0 },
	{ 0.00, 0.56 }, { 0.21, 0.56 }, { 0.21, 1.92 }, { TS_END, 0 },
	{ 0.00, 1.92 }, { 1.00, 1.92 }, { TS_END, 0 },
	/* 首: the two horns, the bar, the stroke down to 自 */
	{ 0.46, 0.02 }, { 0.53, 0.22 }, { TS_END, 0 },
	{ 0.92, 0.02 }, { 0.85, 0.22 }, { TS_END, 0 },
	{ 0.36, 0.33 }, { 1.00, 0.33 }, { TS_END, 0 },
	{ 0.68, 0.33 }, { 0.68, 0.50 }, { TS_END, 0 },
	/* 自: its box and the two bars in it */
	{ 0.43, 0.50 }, { 0.95, 0.50 }, { 0.95, 1.68 }, { 0.43, 1.68 }, { 0.43, 0.50 }, { TS_END, 0 },
	{ 0.43, 0.90 }, { 0.95, 0.90 }, { TS_END, 0 },
	{ 0.43, 1.29 }, { 0.95, 1.29 }, { TS_END, 0 },
	{ TS_END, 0 },
};
static const double TENSHO_JO[][2] = {
	/* 土: the cross and its ground */
	{ 0.17, 0.58 }, { 0.17, 1.84 }, { TS_END, 0 },
	{ 0.02, 1.04 }, { 0.32, 1.04 }, { TS_END, 0 },
	{ 0.00, 1.84 }, { 0.34, 1.84 }, { TS_END, 0 },
	/* 昜: the sun, the bar under it */
	{ 0.50, 0.02 }, { 0.95, 0.02 }, { 0.95, 0.50 }, { 0.50, 0.50 }, { 0.50, 0.02 }, { TS_END, 0 },
	{ 0.50, 0.26 }, { 0.95, 0.26 }, { TS_END, 0 },
	{ 0.42, 0.67 }, { 1.00, 0.67 }, { TS_END, 0 },
	/* 勿: its arm, hooked at the foot, and the two sweeps under it */
	{ 0.52, 0.84 }, { 0.97, 0.84 }, { 0.97, 1.84 }, { 0.86, 1.94 }, { TS_END, 0 },
	{ 0.64, 0.84 }, { 0.64, 1.30 }, { 0.47, 1.62 }, { TS_END, 0 },
	{ 0.81, 0.84 }, { 0.81, 1.52 }, { 0.62, 1.90 }, { TS_END, 0 },
	{ TS_END, 0 },
};

static void tensho_char(cairo_t *cr, const double (*pts)[2], double x0, double y0, double w,
	double h, uint32_t *r)
{
	bool fresh = true;
	for (int k = 0;; k++) {
		if (isnan(pts[k][0])) {
			if (fresh) {
				break;   /* (two together: the character's end) */
			}
			fresh = true;
			continue;
		}
		/* (a hair of unevenness, as a cutter's knife leaves) */
		double jx = (rnd(r) - 0.5) * w * 0.025, jy = (rnd(r) - 0.5) * h * 0.012;
		double x = x0 + pts[k][0] * w + jx, y = y0 + pts[k][1] / 2.0 * h + jy;
		if (fresh) {
			cairo_move_to(cr, x, y);
			fresh = false;
		} else {
			cairo_line_to(cr, x, y);
		}
	}
}

/* the two characters, in a seal of side s centred on 0, 0 */
static void tensho_dojo(cairo_t *cr, double s, uint32_t seed)
{
	uint32_t r = seed ^ 0x7e5u;
	double in = s * 0.375, gap = s * 0.045, cw = in - gap / 2;
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
	cairo_set_line_width(cr, s * 0.056);
	tensho_char(cr, TENSHO_DO, gap / 2, -in, cw, 2 * in, &r);
	tensho_char(cr, TENSHO_JO, -in, -in, cw, 2 * in, &r);
	cairo_stroke(cr);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
	cairo_set_line_join(cr, CAIRO_LINE_JOIN_MITER);
}

/* A seal pressed in cinnabar: the characters cut out of it (hakubun) or left
 * standing (shubun, with a border), its paste uneven at the edge as a seal
 * pressed by hand is. size is its side. */
static void seal(cairo_t *cr, double cx, double cy, double size, const char *chars, bool shubun,
	uint32_t seed, double alpha)
{
	if (g_record) {
		return;
	}
	/* small (a register's): set straight and kept clean, or it only blurs */
	double dev = size * (L.f.scale > 0 ? L.f.scale : 1.0);
	bool small = dev < 26;
	double tilt = small ? 0 : (((seed >> 4) % 1000) / 1000.0 - 0.5) * 0.09;
	cairo_save(cr);
	cairo_translate(cr, cx, cy);
	cairo_rotate(cr, tilt);
	double s = size;
	int n = 0;
	for (const unsigned char *p = (const unsigned char *)chars; *p; p++) {
		n += (*p & 0xc0) != 0x80;
	}
	if (!shubun) {
		worn_square(cr, s, 0, seed);
		lessons_ink(cr, INK_SHU, 0.93 * alpha);
		cairo_fill(cr);
	} else {
		/* the border cut standing: the outer and inner edge each worn its own way */
		cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
		worn_square(cr, s, s * 0.005, seed);
		worn_square(cr, s, s * 0.075, seed ^ 0x9e37u);
		lessons_ink(cr, INK_SHU, 0.93 * alpha);
		cairo_fill(cr);
		cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
	}
	/* the characters, one above the other (two: side by side, read from the right) */
	enum lessons_colour ink = shubun ? INK_SHU : INK_WASHI;
	double ga = shubun ? 0.93 * alpha : alpha;
	const char *p = chars;
	if (shubun && !strcmp(chars, "\xe9\x81\x93\xe5\xa0\xb4")) {
		lessons_ink(cr, ink, ga);
		tensho_dojo(cr, s, seed);
		n = 0;
	}
	for (int i = 0; i < n; i++) {
		const char *q = p + 1;
		while (*q && ((unsigned char)*q & 0xc0) == 0x80) {
			q++;
		}
		char one[8];
		snprintf(one, sizeof one, "%.*s", (int)(q - p), p);
		p = q;
		double fs = n == 1 ? s * (small ? 0.80 : 0.70) : s * 0.42;
		double tw, th;
		PangoLayout *pl = pango_cairo_create_layout(cr);
		PangoFontDescription *d = pango_font_description_new();
		pango_font_description_set_family(d, desk_font_family_wide(DESK_FONT_PRINT, one));
		pango_font_description_set_absolute_size(d, fs * PANGO_SCALE);
		pango_font_description_set_weight(d, PANGO_WEIGHT_HEAVY);
		pango_layout_set_font_description(pl, d);
		pango_font_description_free(d);
		pango_layout_set_text(pl, one, -1);
		int pw, ph;
		pango_layout_get_pixel_size(pl, &pw, &ph);
		tw = pw;
		th = ph;
		/* one in the middle; two one above the other, read downwards */
		double gx = -tw / 2, gy = n == 1 ? -th / 2 : (i == 0 ? -s * 0.47 : -s * 0.03);
		if (small) {
			gx = round(gx);
			gy = round(gy);
		}
		cairo_move_to(cr, gx, gy);
		lessons_ink(cr, ink, ga);
		pango_cairo_show_layout(cr, pl);
		cairo_new_path(cr);
		g_object_unref(pl);
	}
	if (small) {
		cairo_restore(cr);
		return;
	}
	/* where the stone was pressed less hard: the paste thinner in a patch or two */
	uint32_t r = seed;
	cairo_save(cr);
	worn_square(cr, s, 0, seed);
	cairo_clip(cr);
	for (int i = 0; i < 3; i++) {
		double px = (rnd(&r) - 0.5) * s * 0.8, py = (rnd(&r) - 0.5) * s * 0.8;
		double rr = s * (0.14 + 0.16 * rnd(&r));
		cairo_pattern_t *g = cairo_pattern_create_radial(px, py, 0, px, py, rr);
		const double *w = RONIN_NIGHT[INK_WASHI];
		cairo_pattern_add_color_stop_rgba(g, 0, w[0], w[1], w[2], 0.20 * alpha);
		cairo_pattern_add_color_stop_rgba(g, 1, w[0], w[1], w[2], 0.0);
		cairo_arc(cr, px, py, rr, 0, 2 * M_PI);
		cairo_set_source(cr, g);
		cairo_fill(cr);
		cairo_pattern_destroy(g);
	}
	cairo_restore(cr);
	/* where the paste did not take */
	for (int i = 0; i < 22; i++) {
		double px = (rnd(&r) - 0.5) * s * 0.94, py = (rnd(&r) - 0.5) * s * 0.94;
		cairo_arc(cr, px, py, s * (0.004 + 0.008 * rnd(&r)), 0, 2 * M_PI);
		lessons_ink(cr, INK_WASHI, 0.55 * alpha);
		cairo_fill(cr);
	}
	cairo_restore(cr);
}

/* 略 brushed where a seal would be: left out */
static void ryaku(cairo_t *cr, double cx, double cy, double s)
{
	double tw, th;
	text_at(cr, DESK_FONT_PRINT, GLYPH_RYAKU, s * 0.52, PANGO_WEIGHT_NORMAL, 0, 0, 0, INK_COUNT, 1,
		&tw, &th);
	text_at(cr, DESK_FONT_PRINT, GLYPH_RYAKU, s * 0.52, PANGO_WEIGHT_NORMAL, 0, cx - tw / 2,
		cy - th / 2, INK_SUMI_SOFT, 1.0, NULL, NULL);
}

/* ================================================================
 * Layout
 * ================================================================ */

static double ease_out(double t)
{
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return 1.0 - pow(1.0 - t, 3.0);
}

static double ease_in_out(double t)
{
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return t < 0.5 ? 4 * t * t * t : 1 - pow(-2 * t + 2, 3) / 2;
}

static bool still(void)
{
	/* 2D: nothing moves (desk.h, desk_gfx) */
	return desk_gfx_level() == DESK_GFX_2D;
}

/* the rod at the scroll's right end (its jiku there), across */
#define STAVE_U 10.0

static double anim_t(void);

/* how far out the scroll is (0 rolled .. 1 out), as paint draws it */
static double scroll_open(void)
{
	double t = anim_t();
	switch (L.phase) {
	case PH_OPEN:
		return L.anim == AN_UNROLL ? ease_out(t) : L.anim == AN_ROLLUP ? 1.0 - ease_in_out(t) : 1.0;
	case PH_PAUSED:
	case PH_WAITING:
		return 0.0;
	default:
		return 1.0;
	}
}

static void layout(struct desk_server *server)
{
	desk_lessons_facts(server, &L.f);
	double W = L.f.desk_w, H = L.f.desk_h;
	double u = H / 1080.0;
	u = u < 0.80 ? 0.80 : u > 1.4 ? 1.4 : u;
	L.u = u;
	double m = 22 * u;
	double sh = 190 * u, knob = 12 * u;
	/* (no wider than its words want: their column kept to a reading measure, so a
	 * wide screen does not stretch it into a bar of empty paper) */
	double sw = fmin(W - 2 * m, 1360 * u);
	/* out, it lies in the middle of the desk's front; rolled, at its right-hand
	 * corner (where it waits after Later, out of the windows' way): it slides
	 * there as it rolls up, and from there as it unrolls -- by whole pixels, so
	 * its pictures are only moved */
	double xr = L.f.desk_x + W - m, y1 = L.f.desk_y + H - 14 * u;
	double xc = round(L.f.desk_x + (W + sw) / 2);
	L.open_now = scroll_open();
	double x1 = xc + round((1.0 - L.open_now) * fmax(0.0, round(xr - xc)));
	L.scroll = (struct box){ x1 - sw, y1 - sh, sw, sh };
	/* the roller at the left (jiku), the paper, its silk cover and the stave at the right */
	double jw = 20 * u, silk = 30 * u, stave = STAVE_U * u;
	L.paper = (struct box){ L.scroll.x + jw, L.scroll.y + knob, sw - jw - silk - stave,
		sh - 2 * knob };
	/* rolled: all of it wound on the roller, its silk outside, at the right end */
	L.rolled = (struct box){ xr - 1.9 * jw - 6 * u, L.scroll.y - 2 * u, 1.9 * jw + 10 * u, sh + 4 * u };
	double ch = fmin(H * 0.84, 860 * u), cwid = ch * 0.64;
	L.cert = (struct box){ L.f.desk_x + (W - cwid) / 2, L.f.desk_y + (H - ch) / 2 + 10 * u, cwid, ch };
}

/* ================================================================
 * The state of the lesson in hand: its steps, its keys
 * ================================================================ */

struct step {
	const char *text;
	struct combo keys;
	bool has_keys;
	const char *or_text;   /* "or" a second way, after the keys */
	struct combo keys2;
	bool has_keys2;
};

/* A lesson as it is to be shown: its steps (the first ones done ticked), a
 * note under them, and its main button if it only asks to be read. */
struct shown {
	int nsteps;
	struct step steps[MAX_STEPS];
	char note[200];
	const char *line;        /* the sensei's line, or another for this desk */
	const char *primary;     /* "Continue" for a lesson that is only read; NULL: one to do */
	enum mark primary_mark;
};

static void shown_for(struct desk_server *server, int i, struct shown *s)
{
	memset(s, 0, sizeof *s);
	s->line = LESSONS[i].line;
	struct step *st = s->steps;
	switch (i) {
	case LS_TERMINAL:
		st[0].text = "Press";
		st[0].has_keys = bind_for(server, want_terminal, NULL, &st[0].keys);
		if (!st[0].has_keys) {
			st[0].text = "Open one from the bookcase";
		}
		s->nsteps = 1;
		snprintf(s->note, sizeof s->note, "and a terminal comes onto the desk. The scroll waits for it.");
		break;
	case LS_LAUNCHER: {
		const struct tile_conf *c = desk_lessons_binds(server);
		bool tap = c && c->super_tap_set && c->super_tap.act == TILE_ACT_LAUNCHER;
		st[0].text = tap ? "Tap" : "Press";
		if (tap) {
			combo_from(TILE_MOD_LOGO, 0, &st[0].keys);
			st[0].has_keys = true;
			st[0].or_text = "on its own, or";
			st[0].has_keys2 = bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_LAUNCHER,
				&st[0].keys2);
		} else {
			st[0].has_keys = bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_LAUNCHER,
				&st[0].keys);
		}
		s->nsteps = 1;
		snprintf(s->note, sizeof s->note, "to call it; Esc sends it away.");
		break;
	}
	case LS_TILE:
		st[0].text = "Open a second window";
		st[0].has_keys = bind_for(server, want_terminal, NULL, &st[0].keys);
		st[1].text = "Lay them out another way";
		st[1].has_keys = bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_LAYOUT,
			&st[1].keys);
		if (!st[1].has_keys) {
			st[1].has_keys = bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_SPLIT,
				&st[1].keys);
		}
		s->nsteps = 2;
		if (!L.f.tiling) {
			struct combo t;
			if (bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_TILING, &t)) {
				snprintf(s->note, sizeof s->note, "Tiling is off on this desk; %s+%s turns it on.",
					t.cap[0], t.cap[t.n - 1]);
			} else {
				snprintf(s->note, sizeof s->note, "Tiling is off on this desk "
					"(tiling = yes in shell.conf).");
			}
		}
		break;
	case LS_FOCUS: {
		/* the arrows' binds, and the letters', each as one set of caps */
		const struct tile_conf *c = desk_lessons_binds(server);
		uint32_t arrow_mods = 0, letter_mods = 0;
		char letters[4][16] = { "", "", "", "" };
		bool arrows = false;
		for (int b = 0; c && b < c->n_binds; b++) {
			const struct tile_bind *tb = &c->binds[b];
			if (tb->action.act != TILE_ACT_FOCUS) {
				continue;
			}
			bool arrow = tb->sym == XKB_KEY_Left || tb->sym == XKB_KEY_Right
				|| tb->sym == XKB_KEY_Up || tb->sym == XKB_KEY_Down;
			if (arrow && !arrows) {
				arrows = true;
				arrow_mods = tb->mods;
			} else if (!arrow && tb->action.dir <= TILE_DOWN && !letters[tb->action.dir][0]) {
				letter_mods = letter_mods ? letter_mods : tb->mods;
				if (tb->mods == letter_mods) {
					cap_name(tb->sym, letters[tb->action.dir], sizeof letters[0]);
				}
			}
		}
		st[0].text = "Move the keys with";
		if (arrows) {
			combo_from(arrow_mods, 0, &st[0].keys);
			static const char *const AR[] = { "\xe2\x86\x90", "\xe2\x86\x93", "\xe2\x86\x91",
				"\xe2\x86\x92" };
			for (int k = 0; k < 4 && st[0].keys.n < MAX_CAPS; k++) {
				snprintf(st[0].keys.cap[st[0].keys.n++], sizeof st[0].keys.cap[0], "%s", AR[k]);
			}
			st[0].has_keys = true;
		}
		/* left, down, up, right: as Hyprland's hands know them */
		static const int ORDER[] = { TILE_LEFT, TILE_DOWN, TILE_UP, TILE_RIGHT };
		if (letters[0][0] && letters[1][0] && letters[2][0] && letters[3][0]) {
			struct combo *k = arrows ? &st[0].keys2 : &st[0].keys;
			combo_from(letter_mods, 0, k);
			for (int d = 0; d < 4; d++) {
				snprintf(k->cap[k->n++], sizeof k->cap[0], "%s", letters[ORDER[d]]);
			}
			if (arrows) {
				st[0].or_text = "or";
				st[0].has_keys2 = true;
			} else {
				st[0].has_keys = true;
			}
		}
		s->nsteps = 1;
		snprintf(s->note, sizeof s->note, L.f.windows_here < 2
			? "It needs two windows; open another first."
			: "The pointer does it too: rest it on a window and the keys follow, no click needed.");
		break;
	}
	case LS_ROOMS: {
		st[0].text = "To room 2";
		struct want_arg w2 = { TILE_ACT_WORKSPACE, 2, 0, false };
		st[0].has_keys = bind_for(server, want_act_arg, &w2, &st[0].keys);
		st[1].text = "Home again";
		struct want_arg wh = { TILE_ACT_WORKSPACE, L.ws_home > 0 ? L.ws_home : 1, 0, false };
		st[1].has_keys = bind_for(server, want_act_arg, &wh, &st[1].keys);
		st[2].text = "Send a window ahead";
		struct want_arg wt = { TILE_ACT_TO_WORKSPACE, 2, 0, false };
		st[2].has_keys = bind_for(server, want_act_arg, &wt, &st[2].keys);
		if (!st[2].has_keys) {
			wt.act = TILE_ACT_TO_WORKSPACE_SILENT;
			st[2].has_keys = bind_for(server, want_act_arg, &wt, &st[2].keys);
		}
		s->nsteps = 3;
		snprintf(s->note, sizeof s->note, "The room turns over like a scroll as you go. "
			"A window sent ahead waits for you there.");
		break;
	}
	case LS_SCREENS: {
		struct want_arg ws = { TILE_ACT_SCREEN, 0, TILE_RIGHT, true };
		struct want_arg wm = { TILE_ACT_TO_SCREEN, 0, TILE_RIGHT, true };
		if (L.f.screens < 2) {
			s->line = "Only one screen tonight, so there is nowhere to cross to.";
			st[0].text = "When another is plugged in,";
			st[0].has_keys = bind_for(server, want_act_arg, &ws, &st[0].keys);
			s->nsteps = 1;
			snprintf(s->note, sizeof s->note, "walks you over to it.");
			s->primary = "Continue";
			s->primary_mark = MK_OMITTED;
		} else {
			st[0].text = "Walk across";
			st[0].has_keys = bind_for(server, want_act_arg, &ws, &st[0].keys);
			st[0].or_text = "or take the window with you";
			st[0].has_keys2 = bind_for(server, want_act_arg, &wm, &st[0].keys2);
			s->nsteps = 1;
		}
		break;
	}
	case LS_SHOJI:
		if (!L.f.have_shoji) {
			s->line = "In this light the shoji stays painted shut; the weather needs the graphics card.";
			s->nsteps = 0;
			snprintf(s->note, sizeof s->note, "On a machine that draws on its GPU, "
				"the cord by the clock opens it.");
			s->primary = "Continue";
			s->primary_mark = MK_OMITTED;
			break;
		}
		st[0].text = "Open it: the cord hangs by the clock";
		st[0].has_keys = bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_WINDOW,
			&st[0].keys);
		st[1].text = "Shut it again";
		s->nsteps = 2;
		break;
	case LS_PLACES:
		st[0].text = "The Control Panel";
		st[0].has_keys = bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_CONSOLE,
			&st[0].keys);
		if (!st[0].has_keys) {
			combo_from(TILE_MOD_LOGO, XKB_KEY_c, &st[0].keys);
			st[0].has_keys = true;
		}
		st[1].text = "The bookcase";
		st[1].has_keys = bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_SHELF,
			&st[1].keys);
		if (!st[1].has_keys) {
			combo_from(TILE_MOD_LOGO, XKB_KEY_a, &st[1].keys);
			st[1].has_keys = true;
		}
		s->nsteps = 2;
		if (note_action_exists()) {
			st[2].text = "Take a note";
			st[2].has_keys = bind_for(server, want_note, NULL, &st[2].keys);
			if (!st[2].has_keys && tanzaku_here()) {
				combo_from(TILE_MOD_LOGO | TILE_MOD_SHIFT, XKB_KEY_n, &st[2].keys);
				st[2].has_keys = true;
			}
			s->nsteps = 3;
		}
		break;
	case LS_LOCK:
		st[0].text = "To lock the desk:";
		st[0].has_keys = bind_for(server, want_act, (void *)(intptr_t)TILE_ACT_LOCK, &st[0].keys);
		if (!st[0].has_keys) {
			st[0].text = "LOCK on the Control Panel locks the desk.";
		}
		s->nsteps = 1;
		snprintf(s->note, sizeof s->note, "Your password opens it again.");
		s->primary = "Understood";
		s->primary_mark = MK_SEALED;
		break;
	case LS_KEYS: {
		const struct tile_bind *kb = keys_scroll_bind(server);
		st[0].text = "Press";
		/* a bind for it in shell.conf, or the study's own Super+/ (rr/tools' key scroll,
		 * which tells the lessons with desk_lessons_saw(LESSON_SAW_KEYS_SCROLL)) */
		combo_from(kb ? kb->mods : TILE_MOD_LOGO, kb ? kb->sym : XKB_KEY_slash, &st[0].keys);
		st[0].has_keys = true;
		s->nsteps = 1;
		snprintf(s->note, sizeof s->note, "to unroll every key in force. desk-ctl binds prints "
			"them too.");
		/* read and understood, as the lock's: until rr/tools' key scroll is in
		 * (and then pressing it seals this by itself) Super+/ may do nothing */
		s->primary = "Understood";
		s->primary_mark = MK_SEALED;
		break;
	}
	default:
		break;
	}
}

/* which steps of the lesson in hand count, and whether all are done */
static bool lesson_done(int i, unsigned steps)
{
	switch (i) {
	case LS_TILE:
		return (steps & 3u) == 3u;
	case LS_ROOMS:
		return (steps & 7u) == 7u;
	case LS_SHOJI:
		return (steps & 3u) == 3u;
	case LS_PLACES:
		return (steps & (note_action_exists() ? 7u : 3u)) == (note_action_exists() ? 7u : 3u);
	default:
		return (steps & 1u) != 0;
	}
}

/* ================================================================
 * Painting the scroll
 * ================================================================ */

static bool scroll_has_keys(struct desk_server *server)
{
	if (L.phase != PH_OPEN && L.phase != PH_CERT) {
		return false;
	}
	struct wlr_seat *seat = desk_seat(server);
	return seat && !seat->keyboard_state.focused_surface && !desk_covered(server)
		&& !desk_lessons_keys_elsewhere(server);
}

/* Super+F1 is the lessons' while they are not put away -- unless shell.conf
 * binds it to something of its own, which wins as a bind does. */
static bool f1_ours(struct desk_server *server)
{
	/* (drawn ahead while waiting, it is drawn as it will be once the scroll is out) */
	if (L.phase == PH_OFF || (L.phase == PH_WAITING && !g_warming)) {
		return false;
	}
	uint32_t sym = XKB_KEY_F1;
	return !tile_bind_find(desk_lessons_binds(server), WLR_MODIFIER_LOGO, &sym, 1);
}

bool desk_lessons_key_line(struct desk_server *server, char *out, size_t n)
{
	state_load();
	if (!f1_ours(server)) {
		return false;
	}
	/* as tile_bind_format writes a bind; `desk-ctl do lessons keys` does the same */
	snprintf(out, n, "SUPER+F1  lessons keys");
	return true;
}

/* set while section_get draws a section to keep: its seal is left off, to be pressed over */
static bool g_seal_over;

/* a word to press on the paper, and the keys it is pressed with */
struct button {
	enum btn id;
	const char *word;
	const char *k1, *k2;
};
/* as last laid out by section (keep): each button and where it is, from the section's top left */
static struct button g_btn_def[BT_PAPER + 1];
static double g_btn_at[BT_PAPER + 1][2];

/* One button: its word underlined, and when the scroll has the keys, its keys
 * after it; its width back. */
static double button_draw(cairo_t *cr, const struct button *B, double bx, double yy, double bh,
	double bfs, bool keys, bool hov)
{
	double u = L.u;
	bool prim = B->id == BT_PRIMARY;
	double ww, wh;
	PangoWeight wt = prim ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL;
	text_at(cr, DESK_FONT_PRINT, B->word, bfs, wt, 0, 0, 0, INK_COUNT, 1, &ww, &wh);
	enum lessons_colour ink = prim || hov ? INK_SUMI : INK_SUMI_SOFT;
	if (hov && !prim) {
		ink = INK_SHU_DARK;
	}
	text_at(cr, DESK_FONT_PRINT, B->word, bfs, wt, 0, bx, yy + (bh - wh) / 2, ink, 1.0, NULL, NULL);
	/* underlined, the primary in a heavier stroke */
	cairo_move_to(cr, bx, yy + bh - 2 * u);
	cairo_line_to(cr, bx + ww, yy + bh - 2 * u);
	cairo_set_line_width(cr, prim ? 1.8 * u : (hov ? 1.4 : 0.9));
	lessons_ink(cr, hov ? INK_SHU_DARK : INK_SUMI_SOFT, prim || hov ? 1.0 : 0.55);
	cairo_stroke(cr);
	double cw = 0;
	if (keys) {
		struct combo c = { 0 };
		snprintf(c.cap[c.n++], sizeof c.cap[0], "%s", B->k1);
		if (B->k2) {
			snprintf(c.cap[c.n++], sizeof c.cap[0], "%s", B->k2);
		}
		double ch = 21 * u;
		cw = combo_draw(cr, &c, bx + ww + 9 * u, yy + (bh - ch) / 2, ch, true);
		cw += 9 * u;
	}
	return ww + cw;
}

/* One lesson's section, drawn with the paper's right edge at x1 (the section
 * fills the paper's width). Buttons' boxes kept when keep is set. */
static void section(cairo_t *cr, struct desk_server *server, int i, double x0, double x1, double y0,
	double ph, bool keep, double stamp_t)
{
	double u = L.u;
	struct shown s;
	shown_for(server, i, &s);
	bool keys = g_warming ? g_warm_keys : scroll_has_keys(server);
	double pad = 22 * u;
	g_part = SEC_RIGHT;
	/* right: the lesson's number, big, and its word under it */
	double rc = 132 * u, rx = x1 - pad - rc;
	double nw, nh;
	text_at(cr, DESK_FONT_PRINT, DAIJI[i], 50 * u, PANGO_WEIGHT_BOLD, 0, 0, 0, INK_COUNT, 1, &nw,
		&nh);
	text_at(cr, DESK_FONT_PRINT, DAIJI[i], 50 * u, PANGO_WEIGHT_BOLD, 0, rx + (rc - nw) / 2,
		y0 + 14 * u, INK_SUMI, 1.0, NULL, NULL);
	double tw, th;
	text_at(cr, DESK_FONT_PRINT, LESSONS[i].term, 17 * u, PANGO_WEIGHT_NORMAL, 0, 0, 0, INK_COUNT, 1,
		&tw, &th);
	double ty = y0 + 14 * u + nh + 2 * u;
	text_at(cr, DESK_FONT_PRINT, LESSONS[i].term, 17 * u, PANGO_WEIGHT_NORMAL, 0,
		rx + (rc - tw) / 2, ty, INK_SUMI_SOFT, 1.0, NULL, NULL);
	double rw2;
	double rfs = fmax(12.0, 13 * u);
	text_at(cr, DESK_FONT_PRINT, LESSONS[i].reading, rfs, PANGO_WEIGHT_NORMAL, 0, 0, 0,
		INK_COUNT, 1, &rw2, NULL);
	text_at(cr, DESK_FONT_PRINT, LESSONS[i].reading, rfs, PANGO_WEIGHT_NORMAL, 0,
		rx + (rc - rw2) / 2, ty + th + 1 * u, INK_SUMI_SOFT, 1.0, NULL, NULL);
	/* the ten, under it: each a square to be read at a glance (no smaller than 9
	 * px), sealed ones filled, in two fives */
	double sq = fmax(9.0, 10.5 * u), sg = fmax(2.0, 2.2 * u), mid = 4 * u;
	double rowx = rx + (rc - (10 * sq + 9 * sg + mid)) / 2;
	rowx = round(rowx);
	double rowy = round(y0 + ph - 12 * u - sq);
	for (int k = 0; k < N_LESSONS; k++) {
		double qx = round(rowx + k * (sq + sg) + (k >= 5 ? mid : 0));
		char m = L.marks[k];
		if (m == MK_SEALED) {
			cairo_rectangle(cr, qx, rowy, sq, sq);
			lessons_ink(cr, INK_SHU, 0.92);
			cairo_fill(cr);
		} else {
			double lw = k == i ? 2.0 : 1.0;
			cairo_rectangle(cr, qx + lw / 2, rowy + lw / 2, sq - lw, sq - lw);
			cairo_set_line_width(cr, lw);
			/* (one to come: still 3:1 on the paper, as a mark to be read must be) */
			lessons_ink(cr, k == i ? INK_SUMI : INK_SUMI_SOFT, k == i || m != MK_NONE ? 1.0 : 0.62);
			cairo_stroke(cr);
			if (m == MK_SKIPPED || m == MK_OMITTED) {
				cairo_move_to(cr, qx + 2, rowy + sq - 2);
				cairo_line_to(cr, qx + sq - 2, rowy + 2);
				lessons_ink(cr, INK_SUMI_SOFT, 1.0);
				cairo_set_line_width(cr, 1.2);
				cairo_stroke(cr);
			}
		}
	}
	/* a hairline between the number and the text, brushed thin */
	cairo_move_to(cr, rx - 4 * u, y0 + 18 * u);
	cairo_line_to(cr, rx - 4 * u, y0 + ph - 18 * u);
	lessons_ink(cr, INK_PENCIL, 0.45);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);

	/* left: the seal's place, and the buttons */
	g_part = SEC_LEFT;
	double lc = 240 * u, lx = x0 + pad;
	double ss = 74 * u, scx = lx + lc - ss / 2 - 6 * u, scy = y0 + 18 * u + ss / 2;
	char m = L.marks[i];
	if (L.stamped_this && m == MK_SEALED) {
		/* (the seal is a part of its own, pressed over the kept picture) */
		if (!g_seal_over) {
			double k = 1.0 + 0.14 * (1.0 - ease_out(stamp_t));
			seal(cr, scx, scy, ss * 0.86 * k, "\xe6\xb5\xaa", false, hash_str(LESSONS[i].title, 7),
				1.0);
		}
	} else if (L.stamped_this && (m == MK_SKIPPED || m == MK_OMITTED)) {
		ryaku(cr, scx, scy, ss);
	}
	/* (nothing where the seal will go until it comes: an empty frame there read
	 * as a picture that had not loaded) */
	/* the buttons, a column at the left: what they are pressed with, when the
	 * scroll has the keys */
	double by = y0 + 16 * u, bh = 25 * u, bfs = 15.5 * u;
	double bx = lx;
	struct button B[4];
	int nb = 0;
	if (s.primary) {
		B[nb++] = (struct button){ BT_PRIMARY, s.primary, "Enter", NULL };
	}
	B[nb++] = (struct button){ BT_SKIP, "Skip", "Tab", NULL };
	B[nb++] = (struct button){ BT_LATER, "Later", "Esc", NULL };
	B[nb++] = (struct button){ BT_SKIP_ALL, "Skip all", "Shift", "Esc" };
	if (keep) {
		for (int b = BT_PRIMARY; b <= BT_SKIP_ALL; b++) {
			L.btn[b] = (struct box){ 0, 0, 0, 0 };
		}
	}
	double rowh = nb > 3 ? 25 * u : 30 * u;
	for (int b = 0; b < nb; b++) {
		double yy = by + b * rowh;
		/* (drawn as the hand is not over it: paint_scroll lays a hovered one over) */
		double w = button_draw(cr, &B[b], bx, yy, bh, bfs, keys, false);
		if (keep) {
			L.btn[B[b].id] = (struct box){ bx - 4 * u, yy - 2 * u, w + 8 * u, bh + 4 * u };
			g_btn_def[B[b].id] = B[b];
			g_btn_at[B[b].id][0] = bx;
			g_btn_at[B[b].id][1] = yy;
		}
	}
	/* how the scroll gets the keys, when it has not got them */
	if (!keys) {
		/* (Super+F1, unless shell.conf has it for something else: then a click) */
		bool f1 = f1_ours(server);
		struct combo f1c;
		combo_from(TILE_MOD_LOGO, XKB_KEY_F1, &f1c);
		double ch = 20 * u, hy = y0 + ph - 12 * u - ch;
		double kw = f1 ? combo_draw(cr, &f1c, lx, hy, ch, true) : -7 * u;
		double hw, hh;
		const char *hint = f1 ? "for the scroll's keys" : "A click on the paper gives it the keys";
		double hfs = fmax(12.5, 13.5 * u);
		text_at(cr, DESK_FONT_PRINT, hint, hfs, PANGO_WEIGHT_NORMAL, 0, 0, 0, INK_COUNT, 1, &hw, &hh);
		text_at(cr, DESK_FONT_PRINT, hint, hfs, PANGO_WEIGHT_NORMAL, 0, lx + kw + 7 * u,
			hy + (ch - hh) / 2, INK_SUMI_SOFT, 1.0, NULL, NULL);
	}
	cairo_move_to(cr, lx + lc + 8 * u, y0 + 18 * u);
	cairo_line_to(cr, lx + lc + 8 * u, y0 + ph - 18 * u);
	lessons_ink(cr, INK_PENCIL, 0.45);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);

	/* the middle: the title, the sensei's line, what to do */
	g_part = SEC_TITLE;
	double cx0 = lx + lc + 30 * u, cx1 = rx - 26 * u, cw = cx1 - cx0;
	double y = y0 + 15 * u;
	double tw2, th2;
	text_at(cr, DESK_FONT_PRINT, LESSONS[i].title, 27 * u, PANGO_WEIGHT_BOLD, cw, cx0, y, INK_SUMI,
		1.0, &tw2, &th2);
	y += th2 + 3 * u;
	double lw, lh;
	text_at(cr, DESK_FONT_HAND, s.line, 17.5 * u, PANGO_WEIGHT_NORMAL, cw, cx0, y, INK_SUMI_SOFT,
		1.0, &lw, &lh);
	y += lh + 11 * u;
	/* the steps, one after another along a line, wrapping */
	g_part = SEC_STEPS;
	double capH = 24 * u, fs = 16.5 * u, x = cx0, rowH = capH + 9 * u;
	for (int k = 0; k < s.nsteps; k++) {
		const struct step *st = &s.steps[k];
		/* (a lesson of one step is shown done by its seal, not by crossing it out) */
		bool done = s.nsteps > 1 && ((L.steps >> k) & 1u);
		/* measure first, to wrap whole steps */
		double need = 0, w1, h1;
		if (s.nsteps > 1) {
			need += 20 * u;
		}
		text_at(cr, DESK_FONT_PRINT, st->text, fs, PANGO_WEIGHT_NORMAL, 0, 0, 0, INK_COUNT, 1, &w1,
			&h1);
		need += w1;
		if (st->has_keys) {
			need += 8 * u + combo_draw(cr, &st->keys, 0, 0, capH, false);
		}
		if (st->or_text) {
			need += 8 * u + text_w(cr, DESK_FONT_PRINT, st->or_text, fs, PANGO_WEIGHT_NORMAL);
		}
		if (st->has_keys2) {
			need += 8 * u + combo_draw(cr, &st->keys2, 0, 0, capH, false);
		}
		if (x > cx0 && x + need > cx1) {
			x = cx0;
			y += rowH;
		}
		double ty2 = y + (capH - h1) / 2 - 1 * u;
		if (s.nsteps > 1) {
			/* a ring, filled in vermilion once done */
			double rr = 6.2 * u, ccx = x + rr + 1, ccy = y + capH / 2;
			cairo_arc(cr, ccx, ccy, rr, 0, 2 * M_PI);
			if (done) {
				lessons_ink(cr, INK_SHU, 0.92);
				cairo_fill(cr);
				cairo_move_to(cr, ccx - rr * 0.45, ccy + rr * 0.02);
				cairo_line_to(cr, ccx - rr * 0.08, ccy + rr * 0.40);
				cairo_line_to(cr, ccx + rr * 0.50, ccy - rr * 0.38);
				lessons_ink(cr, INK_WASHI, 1.0);
				cairo_set_line_width(cr, 1.6 * u);
				cairo_stroke(cr);
			} else {
				lessons_ink(cr, INK_SUMI_SOFT, 1.0);
				cairo_set_line_width(cr, 1.2);
				cairo_stroke(cr);
			}
			x += 20 * u;
		}
		text_at(cr, DESK_FONT_PRINT, st->text, fs, PANGO_WEIGHT_NORMAL, 0, x, ty2,
			done ? INK_SUMI_FAINT : INK_SUMI, 1.0, NULL, NULL);
		if (done) {
			/* crossed through, lightly: done */
			cairo_move_to(cr, x, ty2 + h1 * 0.56);
			cairo_line_to(cr, x + w1, ty2 + h1 * 0.56);
			lessons_ink(cr, INK_SUMI_FAINT, 0.8);
			cairo_set_line_width(cr, 1.0);
			cairo_stroke(cr);
		}
		x += w1;
		if (st->has_keys) {
			x += 8 * u;
			x += combo_draw(cr, &st->keys, x, y, capH, true);
		}
		if (st->or_text) {
			double ow, oh;
			text_at(cr, DESK_FONT_PRINT, st->or_text, fs, PANGO_WEIGHT_NORMAL, 0, 0, 0, INK_COUNT, 1,
				&ow, &oh);
			text_at(cr, DESK_FONT_PRINT, st->or_text, fs, PANGO_WEIGHT_NORMAL, 0, x + 8 * u,
				y + (capH - oh) / 2 - 1 * u, INK_SUMI_SOFT, 1.0, NULL, NULL);
			x += 8 * u + ow;
		}
		if (st->has_keys2) {
			x += 8 * u;
			x += combo_draw(cr, &st->keys2, x, y, capH, true);
		}
		x += 26 * u;
	}
	double y_end = y + capH;
	if (s.note[0]) {
		double nw2, nh2;
		text_at(cr, DESK_FONT_PRINT, s.note, fs * 0.94, PANGO_WEIGHT_NORMAL, 0, 0, 0, INK_COUNT, 1,
			&nw2, &nh2);
		/* on the same line if it fits after the last step, else under them */
		if (s.nsteps == 1 && x - 18 * u + nw2 < cx1) {
			text_at(cr, DESK_FONT_PRINT, s.note, fs * 0.94, PANGO_WEIGHT_NORMAL, 0, x - 18 * u,
				y + (capH - nh2) / 2 - 1 * u, INK_SUMI_SOFT, 1.0, NULL, NULL);
		} else {
			y += rowH;
			text_at(cr, DESK_FONT_PRINT, s.note, fs * 0.94, PANGO_WEIGHT_NORMAL, cw, cx0, y - 2 * u,
				INK_SUMI_FAINT, 1.0, NULL, &nh2);
			y_end = y - 2 * u + nh2;
		}
	}
	if (keep && y_end > y0 + ph - 4 * u) {
		wlr_log(WLR_ERROR, "lessons: lesson %d's words run %.0f px past the paper", i + 1,
			y_end - (y0 + ph - 4 * u));
	}
	g_part = SEC_ALL;
}

/* ================================================================
 * Pictures kept: a lesson's section is drawn once (washi, words, key caps)
 * and only laid down again while the paper moves, so a frame of the scroll
 * rolling costs a copy, not the words set again. A section is known by
 * everything it shows (its lesson as shown_for has it, the marks, the steps,
 * the hand over it, the keys); a seal coming down is drawn over it.
 * ================================================================ */

/* (the one in hand, its sealed and its skipped look made ahead, the next, and the
 * one in hand with the keys and without) */
enum { PIC_SLOTS = 6 };

struct pic {
	cairo_surface_t *surf;
	uint32_t key;
	unsigned age;
	struct box btn[BT_PAPER + 1];   /* the buttons, from the section's top left */
	struct button def[BT_PAPER + 1];
	double at[BT_PAPER + 1][2];
};

static struct pic g_pics[PIC_SLOTS];
static unsigned g_pic_age;

static uint32_t hash_bytes(const void *p, size_t n, uint32_t seed)
{
	const unsigned char *c = p;
	for (size_t i = 0; i < n; i++) {
		seed = (seed ^ c[i]) * 16777619u;
	}
	return seed;
}

/* where a lesson's seal goes in its section (as section draws it) */
static void seal_spot(double x0, double y0, double *cx, double *cy, double *ss)
{
	double u = L.u, pad = 22 * u, lc = 240 * u;
	*ss = 74 * u;
	*cx = x0 + pad + lc - *ss / 2 - 6 * u;
	*cy = y0 + 18 * u + *ss / 2;
}

static void pics_drop(void)
{
	layouts_drop();
	for (int k = 0; k < PIC_SLOTS; k++) {
		if (g_pics[k].surf) {
			cairo_surface_destroy(g_pics[k].surf);
		}
		g_pics[k] = (struct pic){ 0 };
	}
}

/* A lesson's section with its paper, as it shows with these steps done and
 * stamped or not: from the kept pictures when it has not changed, else drawn
 * (as section() draws it, the seal left off) and kept. */
static struct pic *section_get(struct desk_server *server, int i, unsigned steps, bool stamped,
	double pw, double ph)
{
	double sc = L.f.scale > 0 ? L.f.scale : 1.0;
	/* what section() reads of the lesson in hand, as this section has it */
	int cur_saved = L.cur;
	unsigned steps_saved = L.steps;
	bool st_saved = L.stamped_this;
	L.cur = i;
	L.steps = steps;
	L.stamped_this = stamped;
	struct shown sh;
	shown_for(server, i, &sh);
	bool keys = g_warming ? g_warm_keys : scroll_has_keys(server);
	uint32_t key = hash_bytes(&sh, sizeof sh, 2166136261u);
	struct { int i; unsigned steps; bool stamped, keys, f1; char marks[N_LESSONS + 1];
		double pw, ph, sc, u; } kv;
	memset(&kv, 0, sizeof kv);
	kv.i = i;
	kv.steps = steps;
	kv.stamped = stamped;
	kv.keys = keys;
	kv.f1 = f1_ours(server);
	memcpy(kv.marks, L.marks, sizeof kv.marks);
	kv.pw = pw;
	kv.ph = ph;
	kv.sc = sc;
	kv.u = L.u;
	key = hash_bytes(&kv, sizeof kv, key) | 1u;
	struct pic *pc = NULL;
	for (int k = 0; k < PIC_SLOTS; k++) {
		if (g_pics[k].surf && g_pics[k].key == key) {
			pc = &g_pics[k];
		}
	}
	if (!pc) {
		/* the oldest made again */
		pc = &g_pics[0];
		for (int k = 1; k < PIC_SLOTS; k++) {
			if (!g_pics[k].surf || (pc->surf && g_pics[k].age < pc->age)) {
				pc = &g_pics[k];
			}
		}
		if (pc->surf) {
			cairo_surface_destroy(pc->surf);
		}
		pc->surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)ceil(pw * sc),
			(int)ceil(ph * sc));
		pc->key = key;
		cairo_t *c2 = cairo_create(pc->surf);
		cairo_scale(c2, sc, sc);
		washi(c2, 0, 0, pw, ph, 0x9e3779b9u);
		struct box saved[BT_PAPER + 1];
		memcpy(saved, L.btn, sizeof saved);
		g_seal_over = true;
		section(c2, server, i, 0, pw, 0, ph, true, 1.0);
		g_seal_over = false;
		memcpy(pc->btn, L.btn, sizeof pc->btn);
		memcpy(pc->def, g_btn_def, sizeof pc->def);
		memcpy(pc->at, g_btn_at, sizeof pc->at);
		memcpy(L.btn, saved, sizeof saved);
		cairo_destroy(c2);
		cairo_surface_flush(pc->surf);
	}
	L.cur = cur_saved;
	L.steps = steps_saved;
	L.stamped_this = st_saved;
	pc->age = ++g_pic_age;
	return pc;
}

/* While a seal sits for a beat (nothing moving), the next lesson's section is
 * drawn ahead, so the paper winding on to it costs nothing to draw. */
static void prewarm_next(struct desk_server *server)
{
	if (L.cur + 1 >= N_LESSONS || L.paper.w <= 0) {
		return;
	}
	(void)section_get(server, L.cur + 1, 0, false, L.paper.w, L.paper.h);
}

/* ================================================================
 * In the scene: each part of the scroll (and of the certificate) a picture
 * of its own, made when what it shows changes and otherwise only moved and
 * cropped -- so a frame of the paper unrolling, winding on or rolling up
 * paints nothing but the small roller, and the seal once as it comes down.
 * ================================================================ */

struct part {
	struct wlr_scene_buffer *b;
	uint32_t key;          /* what is on it (0: nothing yet) */
	int pw, ph;            /* its pixels */
};

/* (a seal has two parts: at rest, and a little bigger as it comes down -- both
 * drawn ahead, so the press itself draws nothing) */
enum { SP_BASE, SP_ROD, SP_SEC_IN, SP_SEC, SP_SEAL, SP_SEAL_BIG, SP_HOVER, SP_CURL, SP_KNOBS,
	SP_ROLL, SP_ROLL_SILK, SP_N };
enum { CP_SHADOW, CP_BODY, CP_SEAL, CP_SEAL_BIG, CP_ROD_TOP, CP_ROD_BOT, CP_N };

static struct { struct wlr_scene_tree *tree; struct part p[SP_N]; } S;   /* the scroll */
static struct { struct wlr_scene_tree *tree; struct part p[CP_N]; } C;   /* the certificate */

static struct wlr_scene_tree *parts_tree(struct wlr_scene_tree **tree, struct wlr_scene_tree *parent)
{
	if (!parent) {
		return NULL;
	}
	if (!*tree) {
		*tree = wlr_scene_tree_create(parent);
	} else if ((*tree)->node.parent != parent) {
		wlr_scene_node_reparent(&(*tree)->node, parent);
	}
	return *tree;
}

static void parts_drop(struct wlr_scene_tree **tree, struct part *p, int n)
{
	if (*tree) {
		wlr_scene_node_destroy(&(*tree)->node);
		*tree = NULL;
	}
	memset(p, 0, sizeof *p * (size_t)n);
}

/* a picture put on a part, when it is not on it already */
static void part_set_surface(struct part *pt, struct wlr_scene_tree *tree, cairo_surface_t *surf,
	uint32_t key)
{
	if (pt->b && pt->key == key) {
		return;
	}
	int w = cairo_image_surface_get_width(surf), h = cairo_image_surface_get_height(surf);
	struct desk_buf *b = buf_create(w, h);
	cairo_set_operator(b->cr, CAIRO_OPERATOR_SOURCE);
	cairo_set_source_surface(b->cr, surf, 0, 0);
	cairo_paint(b->cr);
	cairo_set_operator(b->cr, CAIRO_OPERATOR_OVER);
	scene_put(&pt->b, tree, b, 0, 0, NULL);
	pt->b->point_accepts_input = shadow_accepts;
	pt->key = key;
	pt->pw = w;
	pt->ph = h;
}

/* a picture just drawn put on a part (scene_put takes it over) */
static void part_set_buf(struct part *pt, struct wlr_scene_tree *tree, struct desk_buf *b,
	uint32_t key)
{
	pt->pw = b->base.width;
	pt->ph = b->base.height;
	scene_put(&pt->b, tree, b, 0, 0, NULL);
	pt->b->point_accepts_input = shadow_accepts;
	pt->key = key;
}

static void part_hide(struct part *pt)
{
	if (pt->b) {
		wlr_scene_node_set_enabled(&pt->b->node, false);
	}
}

/* The part's whole picture laid over x, y, w by h (layout), and only what of
 * it lies in the clip [cx0, cx1) by [cy0, cy1) shown: cropped, not drawn again. */
static void part_show(struct part *pt, double x, double y, double w, double h, double cx0,
	double cx1, double cy0, double cy1)
{
	if (!pt->b) {
		return;
	}
	long rx0 = lround(x), ry0 = lround(y), rx1 = lround(x + w), ry1 = lround(y + h);
	long vx0 = rx0 > lround(cx0) ? rx0 : lround(cx0), vx1 = rx1 < lround(cx1) ? rx1 : lround(cx1);
	long vy0 = ry0 > lround(cy0) ? ry0 : lround(cy0), vy1 = ry1 < lround(cy1) ? ry1 : lround(cy1);
	if (vx1 <= vx0 || vy1 <= vy0 || rx1 <= rx0 || ry1 <= ry0) {
		part_hide(pt);
		return;
	}
	double fx = (double)pt->pw / (double)(rx1 - rx0), fy = (double)pt->ph / (double)(ry1 - ry0);
	if (vx0 == rx0 && vx1 == rx1 && vy0 == ry0 && vy1 == ry1) {
		wlr_scene_buffer_set_source_box(pt->b, NULL);
	} else {
		struct wlr_fbox src = { (double)(vx0 - rx0) * fx, (double)(vy0 - ry0) * fy,
			(double)(vx1 - vx0) * fx, (double)(vy1 - vy0) * fy };
		scene_source(pt->b, &src);
	}
	wlr_scene_buffer_set_dest_size(pt->b, (int)(vx1 - vx0), (int)(vy1 - vy0));
	wlr_scene_node_set_position(&pt->b->node, (int)vx0, (int)vy0);
	wlr_scene_node_set_enabled(&pt->b->node, true);
}

/* the parts stacked in their order (a no-op once they are) */
static void parts_order(struct part *p, int n)
{
	for (int k = 0; k < n; k++) {
		if (p[k].b) {
			wlr_scene_node_raise_to_top(&p[k].b->node);
		}
	}
}

static uint32_t hash_doubles(const double *v, int n, uint32_t seed)
{
	return hash_bytes(v, sizeof *v * (size_t)n, seed) | 1u;
}

/* A seal on a part of its own, drawn at size (and kept at that size), with
 * room round it for its tilt. */
enum { SEAL_LESSON, SEAL_DOJO };
static void seal_part(struct part *pt, struct wlr_scene_tree *tree, int which, int lesson,
	double size)
{
	double sc = L.f.scale > 0 ? L.f.scale : 1.0;
	double box = ceil(size * 1.16) + 2;
	double kv[5] = { (double)which, (double)lesson, size, sc, box };
	uint32_t key = hash_doubles(kv, 5, 0x5ea1u);
	if (pt->b && pt->key == key) {
		return;
	}
	struct desk_buf *b = buf_create((int)ceil(box * sc), (int)ceil(box * sc));
	cairo_save(b->cr);
	cairo_scale(b->cr, sc, sc);
	if (which == SEAL_DOJO) {
		seal(b->cr, box / 2, box / 2, size, "\xe9\x81\x93\xe5\xa0\xb4", true, 0x5ea1u, 1.0);
	} else {
		seal(b->cr, box / 2, box / 2, size, "\xe6\xb5\xaa", false,
			hash_str(LESSONS[lesson].title, 7), 1.0);
	}
	cairo_restore(b->cr);
	part_set_buf(pt, tree, b, key);
}

/* the seal shown with its middle at cx, cy, k times the size it was drawn at */
static void seal_show(struct part *pt, double cx, double cy, double k, double cx0, double cx1,
	double cy0, double cy1)
{
	double sc = L.f.scale > 0 ? L.f.scale : 1.0;
	double box = pt->pw / sc * k;
	part_show(pt, cx - box / 2, cy - box / 2, box, box, cx0, cx1, cy0, cy1);
}

/* Silk, woven: indigo, a fine twill across it, the lamp along one edge. */
static void silk(cairo_t *cr, double x, double y, double w, double h, double alpha)
{
	cairo_save(cr);
	cairo_rectangle(cr, x, y, w, h);
	cairo_clip(cr);
	lessons_ink(cr, INK_SILK, alpha);
	cairo_paint(cr);
	cairo_set_line_width(cr, 0.6);
	cairo_set_source_rgba(cr, 0.55, 0.62, 0.78, 0.10 * alpha);
	for (double d = -h; d < w; d += 3.0) {
		cairo_move_to(cr, x + d, y + h);
		cairo_line_to(cr, x + d + h, y);
	}
	cairo_stroke(cr);
	cairo_restore(cr);
}

/* The roller at the scroll's left and what is wound on it: d across, top to
 * bottom over the paper, its two bone ends (jiku-saki) standing out past the
 * paper's edges; covered in washi while paper is wound on it, in the silk of
 * the cover (cover 0..1) once all of it is. Lying on its side: lit down its
 * left, shaded round to its right. */
static void bundle_knobs(cairo_t *cr, double cx, double top, double bottom, double kw,
	double knob)
{
	for (int e = 0; e < 2; e++) {
		double ky = e == 0 ? top - knob : bottom;
		rounded(cr, cx - kw / 2, ky, kw, knob, kw * 0.28);
		lessons_ink(cr, INK_KNOB, 1.0);
		cairo_fill(cr);
		/* where the bone meets the roller, a dark ring */
		cairo_rectangle(cr, cx - kw / 2, e == 0 ? bottom - (bottom - top) - 1.6 : bottom, kw, 1.6);
		lessons_ink(cr, INK_ROLLER, 0.8);
		cairo_fill(cr);
	}
}

static void bundle_body(cairo_t *cr, double x, double top, double bottom, double d, double cover)
{
	cairo_rectangle(cr, x, top, d, bottom - top);
	lessons_ink(cr, INK_WASHI, 1.0);
	cairo_fill(cr);
	if (cover > 0) {
		silk(cr, x, top, d, bottom - top, cover);
	}
	cairo_pattern_t *g = cairo_pattern_create_linear(x, 0, x + d, 0);
	cairo_pattern_add_color_stop_rgba(g, 0.0, 0.10, 0.07, 0.04, 0.30);
	cairo_pattern_add_color_stop_rgba(g, 0.28, 1.0, 0.98, 0.92, 0.18);
	cairo_pattern_add_color_stop_rgba(g, 0.55, 0.10, 0.07, 0.04, 0.0);
	cairo_pattern_add_color_stop_rgba(g, 1.0, 0.10, 0.07, 0.04, 0.42);
	cairo_rectangle(cr, x, top, d, bottom - top);
	cairo_set_source(cr, g);
	cairo_fill(cr);
	cairo_pattern_destroy(g);
}

static void bundle(cairo_t *cr, double x, double top, double bottom, double d, double knob,
	double cover)
{
	bundle_knobs(cr, x + d / 2, top, bottom, fmin(d * 0.70, 15 * L.u), knob);
	bundle_body(cr, x, top, bottom, d, cover);
}

/* What lies still while the paper moves: the scroll's shadow on the desk, the
 * silk cover and the stave at its right end, all as when it is fully out;
 * made once for the scroll's place and laid under the paper each frame
 * (left of the roller, nothing: the frame is clipped there). */
static struct {
	cairo_surface_t *surf;
	double key[6];
	uint32_t gen;          /* made how many times: what is on the scene's part */
} g_base;

static void base_make(int bx, int by, int bw, int bh)
{
	double sc = L.f.scale > 0 ? L.f.scale : 1.0, u = L.u;
	/* (where it lies from the picture's corner: moved whole pixels, it is the same) */
	double key[6] = { L.scroll.x - bx, L.scroll.y - by, L.scroll.w, L.scroll.h, sc, u };
	if (g_base.surf && !memcmp(key, g_base.key, sizeof key)) {
		return;
	}
	if (g_base.surf) {
		cairo_surface_destroy(g_base.surf);
	}
	memcpy(g_base.key, key, sizeof key);
	g_base.surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)ceil(bw * sc),
		(int)ceil(bh * sc));
	cairo_t *c = cairo_create(g_base.surf);
	cairo_scale(c, sc, sc);
	cairo_translate(c, -bx, -by);
	struct box p = L.paper, scb = L.scroll;
	double x1 = scb.x + scb.w, stave = STAVE_U * u;
	shadow(c, scb.x, p.y - 2 * u, scb.w, p.h + 4 * u, 4 * u, 9 * u);
	double sx0 = p.x + p.w, sw2 = x1 - stave - sx0;
	if (sw2 > 0) {
		silk(c, sx0, p.y, sw2, p.h, 1.0);
		/* gold where the paper is pasted to it */
		cairo_rectangle(c, sx0, p.y, 1.4 * u, p.h);
		cairo_set_source_rgba(c, 0.66, 0.54, 0.29, 0.85);
		cairo_fill(c);
	}
	if (sw2 > 0) {
		/* its edges bound in gold thread: what keeps the silk apart from a dark
		 * window it lies over */
		for (int e = 0; e < 2; e++) {
			cairo_rectangle(c, sx0, e == 0 ? p.y : p.y + p.h - 1.6 * u, sw2, 1.6 * u);
			cairo_set_source_rgba(c, 0.74, 0.62, 0.36, 0.90);
			cairo_fill(c);
		}
	}
	cairo_destroy(c);
	cairo_surface_flush(g_base.surf);
	g_base.gen++;
}

/* The rod at the right end (the scroll's start), as the roller at the left: black
 * lacquer lit down its left, its bone ends standing out past the paper's edges.
 * A part of its own, made once: the roller, rolling up over it, takes it in
 * (it is shown only right of the roller). */
static void rod_end_part(double br)
{
	double u = L.u, s = L.f.scale > 0 ? L.f.scale : 1.0;
	struct box p = L.paper, sc = L.scroll;
	double stave = STAVE_U * u, x1 = sc.x + sc.w, knob = p.y - sc.y;
	double kw = stave + 4 * u;
	int ox = (int)floor(x1 - stave - 3 * u), oy = (int)floor(sc.y) - 1;
	int ow = (int)ceil(x1 + 3 * u) - ox, oh = (int)ceil(sc.y + sc.h) - oy + 1;
	double kv[6] = { x1 - ox, p.y - oy, p.h, u, s, (double)ow * 10000 + oh };
	uint32_t key = hash_doubles(kv, 6, 0x7d0eu);
	struct part *pt = &S.p[SP_ROD];
	if (!pt->b || pt->key != key) {
		struct desk_buf *b = buf_create((int)ceil(ow * s), (int)ceil(oh * s));
		cairo_t *cr = b->cr;
		cairo_save(cr);
		cairo_scale(cr, s, s);
		cairo_translate(cr, -ox, -oy);
		double cx = x1 - stave / 2, top = p.y - 1, bottom = p.y + p.h + 1;
		for (int e = 0; e < 2; e++) {
			double ky = e == 0 ? top - (knob - 1) : bottom;
			rounded(cr, cx - kw / 2, ky, kw, knob - 1, kw * 0.28);
			lessons_ink(cr, INK_KNOB, 1.0);
			cairo_fill(cr);
			/* lit along its left, as the roller's are */
			rounded(cr, cx - kw / 2 + 1.2 * u, ky + 1.2 * u, kw * 0.22, knob - 3.4 * u, kw * 0.1);
			cairo_set_source_rgba(cr, 1.0, 0.98, 0.92, 0.45);
			cairo_fill(cr);
			cairo_rectangle(cr, cx - kw / 2, e == 0 ? top - 1.6 : bottom, kw, 1.6);
			lessons_ink(cr, INK_ROLLER, 0.8);
			cairo_fill(cr);
		}
		cairo_pattern_t *g = cairo_pattern_create_linear(x1 - stave, 0, x1, 0);
		const double *k = RONIN_NIGHT[INK_ROLLER], *l = RONIN_NIGHT[INK_ROLLER_LIT];
		cairo_pattern_add_color_stop_rgb(g, 0.0, k[0], k[1], k[2]);
		cairo_pattern_add_color_stop_rgb(g, 0.30, l[0] * 1.35, l[1] * 1.35, l[2] * 1.35);
		cairo_pattern_add_color_stop_rgb(g, 0.55, l[0], l[1], l[2]);
		cairo_pattern_add_color_stop_rgb(g, 1.0, k[0] * 0.6, k[1] * 0.6, k[2] * 0.6);
		cairo_rectangle(cr, x1 - stave, top, stave, bottom - top);
		cairo_set_source(cr, g);
		cairo_fill(cr);
		cairo_pattern_destroy(g);
		cairo_restore(cr);
		part_set_buf(pt, S.tree, b, key);
	}
	part_show(pt, ox, oy, ow, oh, br, 1e9, -1e9, 1e9);
}

/* The roller (jiku) with the paper wound on it, d across, its right side at
 * br; the paper's curl into it when the paper is out past it; rolled (cover
 * 1), its silk outside, a slip saying what it is and its cord. On a small
 * part of its own: this is all that is drawn while the paper moves. */
static void roller_draw(cairo_t *cr, double bxl, double d, double br, double cover, bool curl,
	double right);
static void slip_lay(cairo_t *cr, double bxl, double d, double cover);
static void slip_draw(cairo_t *cr, double d);

/* a part's picture, w by h (layout) from x0, y0, made by draw once for what key
 * says it shows */
static void still_part(struct part *pt, uint32_t key, double x0, double y0, double w, double h,
	void (*draw)(cairo_t *cr))
{
	if (pt->b && pt->key == key) {
		return;
	}
	double s = L.f.scale > 0 ? L.f.scale : 1.0;
	struct desk_buf *b = buf_create((int)ceil(w * s), (int)ceil(h * s));
	cairo_save(b->cr);
	cairo_scale(b->cr, s, s);
	cairo_translate(b->cr, -x0, -y0);
	draw(b->cr);
	cairo_restore(b->cr);
	part_set_buf(pt, S.tree, b, key);
}

/* the roller's pieces, each drawn once where it lies fully out (open) or fully
 * rolled, with its left at R_X0 */
#define R_X0 0.0
static void draw_curl(cairo_t *cr)
{
	double gw = 14 * L.u, h = L.paper.h;
	cairo_pattern_t *g = cairo_pattern_create_linear(R_X0, 0, R_X0 + gw, 0);
	cairo_pattern_add_color_stop_rgba(g, 0, 0.25, 0.18, 0.10, 0.22);
	cairo_pattern_add_color_stop_rgba(g, 1, 0.25, 0.18, 0.10, 0.0);
	cairo_rectangle(cr, R_X0, 0, gw, h);
	cairo_set_source(cr, g);
	cairo_fill(cr);
	cairo_pattern_destroy(g);
}

static double roller_kw(void)
{
	return fmin((L.paper.x - L.scroll.x) * 0.70, 15 * L.u);
}

static void draw_knobs(cairo_t *cr)
{
	struct box p = L.paper, sc = L.scroll;
	double knob = p.y - sc.y, kw = roller_kw();
	bundle_knobs(cr, R_X0 + kw / 2 + 1, knob, knob + p.h + 2, kw, knob - 1);
}

static void draw_body(cairo_t *cr)
{
	bundle_body(cr, R_X0, 0, L.paper.h + 2, L.paper.x - L.scroll.x, 0.0);
}

static void draw_body_rolled(cairo_t *cr)
{
	double dr = (L.paper.x - L.scroll.x) * 1.9;
	bundle_body(cr, R_X0 + 2, 0, L.paper.h + 2, dr, 1.0);
	/* (slip_lay lays it from the paper's top: one down from the body's) */
	cairo_save(cr);
	cairo_translate(cr, 0, 1 - L.paper.y);
	slip_lay(cr, R_X0 + 2, dr, 1.0);
	cairo_restore(cr);
}

/* The roller as it is now: d across, its left at bxl, the paper curling into it
 * when it is out past it, and rolled (cover 0..1) in its silk and slip. Each
 * piece a picture made once and only moved, stretched across and faded: a
 * frame of the paper moving hands the scene no new picture (a new one each
 * frame cost the renderer a texture made and thrown away, several ms). */
static void roller_part(struct desk_server *server, double bxl, double d, double br,
	double cover)
{
	(void)server;
	double u = L.u, s = L.f.scale > 0 ? L.f.scale : 1.0;
	struct box p = L.paper, sc = L.scroll;
	double gw = 14 * u, jw = p.x - sc.x, dr = jw * 1.9, kw = roller_kw();
	double clip_r = p.x + p.w, top = p.y - 1, bh = p.h + 2;
	double kv[5] = { u, s, p.h, jw, sc.h };
	uint32_t key = hash_doubles(kv, 5, 0x70113du) | 1u;
	/* the paper curving up into the roller */
	struct part *cu = &S.p[SP_CURL];
	still_part(cu, key, R_X0, 0, gw, p.h, draw_curl);
	if (br < clip_r) {
		part_show(cu, round(br), round(p.y), gw, round(p.h), -1e9, clip_r, -1e9, 1e9);
	} else {
		part_hide(cu);
	}
	struct part *kn = &S.p[SP_KNOBS];
	still_part(kn, key, R_X0, 0, kw + 2, sc.h + 2, draw_knobs);
	part_show(kn, bxl + d / 2 - kw / 2 - 1, sc.y - 1, kw + 2, sc.h + 2, -1e9, 1e9, -1e9, 1e9);
	struct part *bo = &S.p[SP_ROLL];
	still_part(bo, key, R_X0, 0, jw, bh, draw_body);
	part_show(bo, bxl, top, d, bh, -1e9, 1e9, -1e9, 1e9);
	struct part *si = &S.p[SP_ROLL_SILK];
	if (cover > 0) {
		still_part(si, key, R_X0, 0, dr + 4, bh, draw_body_rolled);
		double k = d / dr;
		part_show(si, bxl - 2 * k, top, (dr + 4) * k, bh, -1e9, 1e9, -1e9, 1e9);
		wlr_scene_buffer_set_opacity(si->b, (float)fmin(1.0, cover));
	} else {
		part_hide(si);
	}
}

static void roller_draw(cairo_t *cr, double bxl, double d, double br, double cover, bool curl,
	double right)
{
	double u = L.u;
	struct box p = L.paper, sc = L.scroll;
	double knob = p.y - sc.y, gw = 14 * u;
	{
		if (curl) {
			/* the paper curving up into the roller */
			cairo_pattern_t *g = cairo_pattern_create_linear(br, 0, br + gw, 0);
			cairo_pattern_add_color_stop_rgba(g, 0, 0.25, 0.18, 0.10, 0.22);
			cairo_pattern_add_color_stop_rgba(g, 1, 0.25, 0.18, 0.10, 0.0);
			cairo_rectangle(cr, round(br), round(p.y), right - round(br), round(p.h));
			cairo_set_source(cr, g);
			cairo_fill(cr);
			cairo_pattern_destroy(g);
		}
		bundle(cr, bxl, p.y - 1, p.y + p.h + 1, d, knob - 1, cover);
		if (cover > 0) {
			/* rolled: its slip and cord, drawn once and laid on as it comes round */
			slip_lay(cr, bxl, d, cover);
		}
	}
}

/* The rolled scroll's slip, pasted on, saying what it is -- 稽古 and, for a
 * reader of English, "Lessons" up its length -- and its cord tied round:
 * drawn once at the size it is rolled to and kept. */
static struct {
	cairo_surface_t *surf;
	double key[4];
	double x0, y0, w, h;   /* where it lies from the roller's left, top */
} g_slip;

static void slip_lay(cairo_t *cr, double bxl, double d, double cover)
{
	double u = L.u, sc = L.f.scale > 0 ? L.f.scale : 1.0;
	struct box p = L.paper;
	double jw = p.x - L.scroll.x, dr = jw * 1.9;   /* the roller, rolled up */
	double key[4] = { dr, p.h, u, sc };
	if (g_record) {
		slip_draw(cr, dr);   /* (its words taken down) */
		return;
	}
	if (!g_slip.surf || memcmp(key, g_slip.key, sizeof key)) {
		if (g_slip.surf) {
			cairo_surface_destroy(g_slip.surf);
		}
		memcpy(g_slip.key, key, sizeof key);
		g_slip.x0 = -2;
		g_slip.y0 = 0;
		g_slip.w = dr + 4;
		g_slip.h = p.h;
		g_slip.surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)ceil(g_slip.w * sc),
			(int)ceil(g_slip.h * sc));
		cairo_t *c = cairo_create(g_slip.surf);
		cairo_scale(c, sc, sc);
		cairo_translate(c, -g_slip.x0, 0);
		slip_draw(c, dr);
		cairo_destroy(c);
		cairo_surface_flush(g_slip.surf);
	}
	/* (centred on the roller, which is within a hair of its rolled size by now) */
	cairo_save(cr);
	double x = bxl + (d - dr) / 2 + g_slip.x0, y = p.y;
	cairo_translate(cr, x, y);
	cairo_scale(cr, 1.0 / sc, 1.0 / sc);
	cairo_set_source_surface(cr, g_slip.surf, 0, 0);
	cairo_paint_with_alpha(cr, cover);
	cairo_restore(cr);
}

/* the slip and cord on a roller d across, its left at 0 and the paper's top at 0 */
static void slip_draw(cairo_t *cr, double d)
{
	double u = L.u, bxl = 0;
	struct box p = L.paper;
	p.y = 0;
	double cover = 1.0;
	{
		{
			double slw = d * 0.56, slh = p.h * 0.64;
			double slx = bxl + (d - slw) / 2, sly = p.y + p.h * 0.07;
			cairo_rectangle(cr, slx, sly, slw, slh);
			lessons_ink(cr, INK_WASHI, cover);
			cairo_fill(cr);
			cairo_rectangle(cr, slx + 0.5, sly + 0.5, slw - 1, slh - 1);
			lessons_ink(cr, INK_WASHI_EDGE, cover);
			cairo_set_line_width(cr, 1.0);
			cairo_stroke(cr);
			double fs = fmin(slw * 0.70, slh / 5.6);
			double ky = sly + 4 * u;
			for (int k = 0; k < 2; k++) {
				const char *ch = k == 0 ? "\xe7\xa8\xbd" : "\xe5\x8f\xa4";
				double cw2, chh;
				text_at(cr, DESK_FONT_PRINT, ch, fs, PANGO_WEIGHT_BOLD, 0, 0, 0, INK_COUNT, 1, &cw2,
					&chh);
				text_at(cr, DESK_FONT_PRINT, ch, fs, PANGO_WEIGHT_BOLD, 0, slx + (slw - cw2) / 2,
					ky, INK_SUMI, cover, NULL, NULL);
				ky += fs * 1.12;
			}
			/* the English along the slip, read from the bottom up */
			double efs = fmax(11.0, fmin(slw * 0.62, 12.5 * u));
			double ew, eh;
			text_at(cr, DESK_FONT_PRINT, "Lessons", efs, PANGO_WEIGHT_NORMAL, 0, 0, 0, INK_COUNT, 1,
				&ew, &eh);
			double room = sly + slh - 4 * u - (ky + 3 * u);
			if (ew <= room) {
				cairo_save(cr);
				cairo_translate(cr, slx + (slw - eh) / 2, sly + slh - 4 * u - (room - ew) / 2);
				cairo_rotate(cr, -M_PI / 2);
				text_at(cr, DESK_FONT_PRINT, "Lessons", efs, PANGO_WEIGHT_NORMAL, 0, 0, 0,
					INK_SUMI_SOFT, cover, NULL, NULL);
				cairo_restore(cr);
			}
			double cy = sly + slh + p.h * 0.07;
			for (int k = 0; k < 2; k++) {
				cairo_rectangle(cr, bxl - 0.5, cy + k * 4.6 * u, d + 1, 2.6 * u);
				lessons_ink(cr, INK_SHU_DARK, cover);
				cairo_fill(cr);
			}
		}
	}
}

/* a section on a part: the one in hand, or (winding) the one going or coming;
 * the other slot has it already when it was the other a moment ago */
static struct pic *section_part(struct desk_server *server, int slot, int i, unsigned steps,
	bool stamped)
{
	struct pic *pc = section_get(server, i, steps, stamped, L.paper.w, L.paper.h);
	int other = slot == SP_SEC ? SP_SEC_IN : SP_SEC;
	if (S.p[slot].key != pc->key && S.p[other].b && S.p[other].key == pc->key) {
		struct part t = S.p[slot];
		S.p[slot] = S.p[other];
		S.p[other] = t;
	}
	part_set_surface(&S.p[slot], S.tree, pc->surf, pc->key);
	return pc;
}

/* The scroll as it is now: how far out (open 0..1), wound how far towards the
 * next section (wind 0..1), the seal how far down (stamp 0..1). */
static void paint_scroll(struct desk_server *server, double open, double wind, double stamp)
{
	if (!parts_tree(&S.tree, desk_on_desk(server))) {
		return;
	}
	double u = L.u;
	struct box sc = L.scroll;
	double padx = 22 * u, pady = 16 * u;
	int bx = (int)floor(sc.x - padx), by = (int)floor(sc.y - pady);
	int bw = (int)ceil(sc.w + 2 * padx), bh = (int)ceil(sc.h + 2 * pady);
	struct box p = L.paper;
	double jw = p.x - sc.x;
	double x1 = sc.x + sc.w;
	double tail = x1 - (p.x + p.w);          /* the silk cover and the stave */
	/* the roller travels from the paper's right end (rolled) to its left (out);
	 * as it nears the end, it takes up the silk cover too */
	double d = jw * (1.0 + 0.9 * (1.0 - open));
	double br = p.x + (p.w + tail) * (1.0 - open);   /* the roller's right side */
	if (br > x1) {
		br = x1;
	}
	double bxl = br - d;
	double cover = open < 0.06 ? (0.06 - open) / 0.06 : 0.0;
	/* what lies still, right of the roller (and its shadow a little left of it) */
	base_make(bx, by, bw, bh);
	part_set_surface(&S.p[SP_BASE], S.tree, g_base.surf, g_base.gen | 1u);
	part_show(&S.p[SP_BASE], bx, by, bw, bh, floor(bxl - 6 * u), 1e9, -1e9, 1e9);
	/* the paper out of the roller: the sections, cropped to it */
	double wx0 = round(br), wx1 = round(p.x + p.w), wy0 = round(p.y), wy1 = round(p.y + p.h);
	bool paper_out = br < p.x + p.w && L.cur < N_LESSONS;
	bool held = open >= 1.0 && wind <= 0.0;
	struct pic *in_hand = NULL;
	if (paper_out && L.anim == AN_WIND && L.wind_from >= 0) {
		double off = round(ease_in_out(wind) * p.w);
		/* the one in hand goes on under the cover; the next comes out of the roller */
		section_part(server, SP_SEC, L.wind_from, L.wind_steps, true);
		part_show(&S.p[SP_SEC], p.x + off, p.y, p.w, p.h, wx0, wx1, wy0, wy1);
		section_part(server, SP_SEC_IN, L.cur, L.steps, false);
		part_show(&S.p[SP_SEC_IN], p.x + off - p.w, p.y, p.w, p.h, wx0, wx1, wy0, wy1);
		if (L.marks[L.wind_from] == MK_SEALED) {
			double cx, cy, ss;
			seal_spot(p.x + off, p.y, &cx, &cy, &ss);
			seal_part(&S.p[SP_SEAL], S.tree, SEAL_LESSON, L.wind_from, ss * 0.86);
			seal_show(&S.p[SP_SEAL], cx, cy, 1.0, wx0, wx1, wy0, wy1);
		} else {
			part_hide(&S.p[SP_SEAL]);
		}
		part_hide(&S.p[SP_SEAL_BIG]);
		part_hide(&S.p[SP_HOVER]);
	} else if (paper_out) {
		in_hand = section_part(server, SP_SEC, L.cur, L.steps, L.stamped_this);
		part_show(&S.p[SP_SEC], p.x, p.y, p.w, p.h, wx0, wx1, wy0, wy1);
		part_hide(&S.p[SP_SEC_IN]);
		if (L.stamped_this && L.marks[L.cur] == MK_SEALED) {
			double cx, cy, ss;
			seal_spot(p.x, p.y, &cx, &cy, &ss);
			/* pressed down: from a little above the paper (bigger) to it, drawn once
			 * at the biggest and only shown smaller; drawn again at its own size there */
			bool coming = L.anim == AN_STAMP && stamp < 1.0;
			double k = 1.0 + 0.14 * (1.0 - ease_out(stamp));
			struct part *on = &S.p[coming ? SP_SEAL_BIG : SP_SEAL];
			seal_part(on, S.tree, SEAL_LESSON, L.cur, ss * 0.86 * (coming ? 1.14 : 1.0));
			seal_show(on, cx, cy, coming ? k / 1.14 : 1.0, wx0, wx1, wy0, wy1);
			part_hide(&S.p[coming ? SP_SEAL : SP_SEAL_BIG]);
		} else {
			part_hide(&S.p[SP_SEAL]);
			part_hide(&S.p[SP_SEAL_BIG]);
		}
	} else {
		part_hide(&S.p[SP_SEC]);
		part_hide(&S.p[SP_SEC_IN]);
		part_hide(&S.p[SP_SEAL]);
		part_hide(&S.p[SP_SEAL_BIG]);
	}
	/* the buttons where the hand can reach them; the one it is over drawn lit */
	if (held && in_hand) {
		for (int b = 0; b <= BT_PAPER; b++) {
			struct box bb = in_hand->btn[b];
			L.btn[b] = bb.w > 0 ? (struct box){ bb.x + p.x, bb.y + p.y, bb.w, bb.h }
				: (struct box){ 0, 0, 0, 0 };
		}
	}
	if (held && in_hand && L.hover >= BT_PRIMARY && L.hover <= BT_SKIP_ALL
		&& in_hand->btn[L.hover].w > 0) {
		struct box bb = in_hand->btn[L.hover];
		double s = L.f.scale > 0 ? L.f.scale : 1.0;
		uint32_t key = hash_bytes(&L.hover, sizeof L.hover, in_hand->key) | 1u;
		struct part *hp = &S.p[SP_HOVER];
		if (!hp->b || hp->key != key) {
			struct desk_buf *b = buf_create((int)ceil(bb.w * s), (int)ceil(bb.h * s));
			cairo_save(b->cr);
			cairo_scale(b->cr, s, s);
			cairo_translate(b->cr, -bb.x, -bb.y);
			washi(b->cr, 0, 0, p.w, p.h, 0x9e3779b9u);
			button_draw(b->cr, &in_hand->def[L.hover], in_hand->at[L.hover][0],
				in_hand->at[L.hover][1], 25 * L.u, 15.5 * L.u, scroll_has_keys(server), true);
			cairo_restore(b->cr);
			part_set_buf(hp, S.tree, b, key);
		}
		part_show(hp, p.x + bb.x, p.y + bb.y, bb.w, bb.h, wx0, wx1, wy0, wy1);
	} else {
		part_hide(&S.p[SP_HOVER]);
	}
	rod_end_part(br);
	roller_part(server, bxl, d, br, cover);
	parts_order(S.p, SP_N);
	wlr_scene_node_set_enabled(&S.tree->node, true);
	wlr_scene_node_raise_to_top(&S.tree->node);
}

/* ================================================================
 * The certificate (menkyo)
 * ================================================================ */

static const char *const MONTHS[] = { "January", "February", "March", "April", "May", "June",
	"July", "August", "September", "October", "November", "December" };

static void kanji_number(int v, char *out, size_t n, bool digits)
{
	static const char *const D[] = { "\xe3\x80\x87", "\xe4\xb8\x80", "\xe4\xba\x8c",
		"\xe4\xb8\x89", "\xe5\x9b\x9b", "\xe4\xba\x94", "\xe5\x85\xad", "\xe4\xb8\x83",
		"\xe5\x85\xab", "\xe4\xb9\x9d" };
	out[0] = '\0';
	char tmp[16];
	if (digits) {
		snprintf(tmp, sizeof tmp, "%d", v);
		for (char *c = tmp; *c; c++) {
			strncat(out, D[*c - '0'], n - strlen(out) - 1);
		}
		return;
	}
	/* 1..31: 十 for the tens */
	if (v >= 20) {
		strncat(out, D[v / 10], n - strlen(out) - 1);
	}
	if (v >= 10) {
		strncat(out, "\xe5\x8d\x81", n - strlen(out) - 1);
	}
	if (v % 10 || v < 10) {
		strncat(out, D[v % 10], n - strlen(out) - 1);
	}
}

static void menkyo_dates(char *en, size_t ne, char *ja, size_t nj)
{
	int y = 0, mo = 0, d = 0;
	if (sscanf(L.menkyo, "%d-%d-%d", &y, &mo, &d) != 3 || mo < 1 || mo > 12) {
		time_t t = time(NULL);
		struct tm tm;
		localtime_r(&t, &tm);
		y = tm.tm_year + 1900;
		mo = tm.tm_mon + 1;
		d = tm.tm_mday;
	}
	snprintf(en, ne, "%d %s %d", d, MONTHS[mo - 1], y);
	char ys[64], ms[32], ds[32];
	kanji_number(y, ys, sizeof ys, true);
	kanji_number(mo, ms, sizeof ms, false);
	kanji_number(d, ds, sizeof ds, false);
	/* (a year, a month and a day in kanji fit easily; cut short if ever not) */
	snprintf(ja, nj, "%.40s\xe5\xb9\xb4%.15s\xe6\x9c\x88%.15s\xe6\x97\xa5", ys, ms, ds);
}

/* the name on it: one the desk was given (DESK_LOCK_NAME), or the account's
 * full name; never the login name */
static void menkyo_name(char *out, size_t n)
{
	/* asked of the system once (a user database can be slow to answer) */
	static bool asked;
	static char kept[256];
	if (!asked) {
		asked = true;
		char login[128], name[256];
		desk_lock_user(login, sizeof login, name, sizeof name);
		const char *given = desk_test_env("DESK_LOCK_NAME");
		if ((given && *given) || (name[0] && strcmp(name, login))) {
			snprintf(kept, sizeof kept, "%s", name);
		}
	}
	snprintf(out, n, "%.*s", (int)(n > 0 ? n - 1 : 0), kept);
}

/* the certificate's title, 免許皆伝, brushed down its right side */
#define CERT_TITLE "\xe5\x85\x8d\xe8\xa8\xb1\xe7\x9a\x86\xe4\xbc\x9d"
#define CERT_TITLE_SEED 0xc0ffee11u

static double cert_title_size(struct box c)
{
	return (c.w - 2 * 18 * L.u) * 0.155;   /* (the paper's width inside its mount) */
}

/* The large characters in a column, brushed: heavy, and the brush running dry
 * across them in streaks of the paper's colour (kasure). Only those from the
 * from-th, count of them, are drawn (each lies where it would in the whole). */
static void brushed_draw(cairo_t *cr, const char *chars, double cx, double y, double size,
	uint32_t seed, int from, int count)
{
	const char *p = chars;
	double yy = y;
	int nth = 0;
	/* a Mincho, whose strokes keep the brush's entry, press and lift, at its
	 * heaviest; the desk's own wide face where there is none */
	char fam[256];
	while (*p) {
		const char *q = p + 1;
		while (*q && ((unsigned char)*q & 0xc0) == 0x80) {
			q++;
		}
		char one[8];
		snprintf(one, sizeof one, "%.*s", (int)(q - p), p);
		p = q;
		if (nth < from || nth >= from + count) {
			yy += size * 1.04;
			nth++;
			continue;
		}
		snprintf(fam, sizeof fam, "Noto Serif CJK JP,Source Han Serif JP,IPAexMincho,%s",
			desk_font_family_wide(DESK_FONT_PRINT, one));
		PangoLayout *pl = pango_cairo_create_layout(cr);
		PangoFontDescription *d = pango_font_description_new();
		pango_font_description_set_family(d, fam);
		pango_font_description_set_absolute_size(d, size * PANGO_SCALE);
		pango_font_description_set_weight(d, PANGO_WEIGHT_ULTRAHEAVY);
		pango_layout_set_font_description(pl, d);
		pango_font_description_free(d);
		pango_layout_set_text(pl, one, -1);
		int pw, ph;
		pango_layout_get_pixel_size(pl, &pw, &ph);
		uint32_t r = seed ^ (uint32_t)(yy * 13);
		cairo_save(cr);
		/* set down by hand: each a little off the line and turned */
		double gx = cx + (rnd(&r) - 0.5) * size * 0.05, gy = yy + ph / 2.0;
		cairo_translate(cr, gx, gy);
		cairo_rotate(cr, (rnd(&r) - 0.5) * 0.05);
		cairo_translate(cr, -pw / 2.0, -ph / 2.0);
		cairo_move_to(cr, 0, 0);
		pango_cairo_layout_path(cr, pl);
		cairo_path_t *glyph = cairo_copy_path(cr);
		/* the ink soaking a hair into the paper round the stroke */
		for (int k = 0; k < 3; k++) {
			cairo_save(cr);
			cairo_new_path(cr);
			cairo_translate(cr, (rnd(&r) - 0.5) * size * 0.012, (rnd(&r) - 0.5) * size * 0.012);
			cairo_append_path(cr, glyph);
			lessons_ink(cr, INK_SUMI, 0.16);
			cairo_fill(cr);
			cairo_restore(cr);
		}
		/* and the brush drying as it goes down the column */
		cairo_new_path(cr);
		cairo_append_path(cr, glyph);
		lessons_ink(cr, INK_SUMI, 1.0 - 0.05 * nth);
		cairo_fill_preserve(cr);
		cairo_clip(cr);
		cairo_path_destroy(glyph);
		/* the dry streaks (kasure), along the stroke's way: down and a little
		 * across, more of them as the brush runs dry */
		cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
		for (int k = 0; k < 6 + 2 * nth; k++) {
			double sx = rnd(&r) * pw, sy = rnd(&r) * ph * 0.7;
			double len = size * (0.25 + 0.5 * rnd(&r)), ang = 0.35 + 0.5 * rnd(&r);
			cairo_move_to(cr, sx, sy);
			cairo_line_to(cr, sx + cos(ang) * len, sy + sin(ang) * len);
			lessons_ink(cr, INK_WASHI, 0.55 + 0.3 * rnd(&r));
			cairo_set_line_width(cr, size * (0.006 + 0.012 * rnd(&r)));
			cairo_stroke(cr);
		}
		cairo_restore(cr);
		g_object_unref(pl);
		yy += size * 1.04;
		nth++;
	}
}

/* The column kept as a picture: made a character at a time (warm_cb spreads
 * that over a few moments) and laid down whole. True once it is whole. */
static struct {
	cairo_surface_t *surf;
	uint32_t key;
	int done, n;
	double w, h, pad;
} g_brush;

static bool brush_make(const char *chars, double size, uint32_t seed, int more)
{
	double sc = L.f.scale > 0 ? L.f.scale : 1.0;
	double kv[3] = { size, sc, (double)seed };
	uint32_t key = hash_doubles(kv, 3, hash_str(chars, 0xb7u));
	if (!g_brush.surf || g_brush.key != key) {
		if (g_brush.surf) {
			cairo_surface_destroy(g_brush.surf);
		}
		int n = 0;
		for (const unsigned char *q = (const unsigned char *)chars; *q; q++) {
			n += (*q & 0xc0) != 0x80;
		}
		g_brush.key = key;
		g_brush.n = n;
		g_brush.done = 0;
		g_brush.pad = size * 0.25;
		g_brush.w = size * 1.5;
		g_brush.h = n * size * 1.04 + 2 * g_brush.pad;
		g_brush.surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)ceil(g_brush.w * sc),
			(int)ceil(g_brush.h * sc));
	}
	if (more > 0 && g_brush.done < g_brush.n) {
		int count = more < g_brush.n - g_brush.done ? more : g_brush.n - g_brush.done;
		cairo_t *c = cairo_create(g_brush.surf);
		cairo_scale(c, sc, sc);
		brushed_draw(c, chars, g_brush.w / 2, g_brush.pad, size, seed, g_brush.done, count);
		cairo_destroy(c);
		g_brush.done += count;
		cairo_surface_flush(g_brush.surf);
	}
	return g_brush.done >= g_brush.n;
}

static void brushed_column(cairo_t *cr, const char *chars, double cx, double y, double size,
	uint32_t seed)
{
	if (g_record) {
		return;
	}
	brush_make(chars, size, seed, 1 << 20);
	blit(cr, g_brush.surf, cx - g_brush.w / 2, y - g_brush.pad);
}

/* The certificate drawn in its box, unrolled downwards to open (0..1); its
 * seal down by seal (0 not yet, 0..1 coming down, 1 there). */
/* The certificate's silk and paper and all its words, the seal left off: drawn
 * once into a kept picture (cert_body_pic), and laid down as it unrolls. */
static void cert_body(cairo_t *cr, struct box c)
{
	double u = L.u;
	cairo_rectangle(cr, c.x, c.y, c.w, c.h);
	lessons_ink(cr, INK_SILK, 1.0);
	cairo_fill(cr);
	/* its sides bound in gold thread, and a lighter selvedge outside it: over a
	 * black window the indigo alone is lost */
	cairo_rectangle(cr, c.x + 0.75, c.y, c.w - 1.5, c.h);
	cairo_set_source_rgba(cr, 0.55, 0.62, 0.78, 0.55);
	cairo_set_line_width(cr, 1.5);
	cairo_stroke(cr);
	cairo_rectangle(cr, c.x + 4 * u, c.y, c.w - 8 * u, c.h);
	cairo_set_source_rgba(cr, 0.74, 0.62, 0.36, 0.85);
	cairo_set_line_width(cr, 1.4 * u);
	cairo_stroke(cr);
	double m = 18 * u, band = 46 * u;
	struct box pa = { c.x + m, c.y + band, c.w - 2 * m, c.h - 2 * band };
	washi(cr, pa.x, pa.y, pa.w, pa.h, 0x51ed270bu);
	/* the title, down the right */
	double ts = cert_title_size(c);
	brushed_column(cr, CERT_TITLE, pa.x + pa.w - ts * 0.78, pa.y + 26 * u, ts, CERT_TITLE_SEED);
	/* the English, left of it */
	double tx = pa.x + 34 * u, tw = pa.w - ts * 1.55 - 50 * u, y = pa.y + 40 * u;
	double w, h;
	text_at(cr, DESK_FONT_PRINT, "Menkyo kaiden", 34 * u, PANGO_WEIGHT_BOLD, tw, tx, y, INK_SUMI,
		1.0, &w, &h);
	y += h + 4 * u;
	text_at(cr, DESK_FONT_PRINT, "a full licence of this study", 15 * u, PANGO_WEIGHT_NORMAL, tw, tx,
		y, INK_SUMI_SOFT, 1.0, &w, &h);
	y += h + 30 * u;
	char name[200];
	menkyo_name(name, sizeof name);
	char body[600];
	snprintf(body, sizeof body, "%s has done the lessons of this desk with their own hands.",
		name[0] ? name : "The bearer");
	text_at(cr, DESK_FONT_PRINT, body, 19 * u, PANGO_WEIGHT_NORMAL, tw, tx, y, INK_SUMI, 1.0, &w,
		&h);
	y += h + 14 * u;
	/* the second line only where the register below it can still be read (its rows
	 * at least 18 px): on a small screen the register comes first */
	const char *half = "Half of it may now be forgotten. The scroll of every key keeps the rest, "
		"and the dojo stays open.";
	text_at(cr, DESK_FONT_PRINT, half, 17 * u, PANGO_WEIGHT_NORMAL, tw, 0, 0, INK_COUNT, 1.0, &w, &h);
	double reg_bottom = pa.y + pa.h - 34 * u - fmin(118 * u, pa.w * 0.26) - 18 * u;
	double reg_room = reg_bottom - (y + h + 24 * u + 16 * u * 1.5 + 14 * u);
	if (reg_room / N_LESSONS >= 18.0) {
		text_at(cr, DESK_FONT_PRINT, half, 17 * u, PANGO_WEIGHT_NORMAL, tw, tx, y, INK_SUMI_SOFT,
			1.0, &w, &h);
		y += h + 24 * u;
	}
	int sealed = 0;
	for (int i = 0; i < N_LESSONS; i++) {
		sealed += L.marks[i] == MK_SEALED;
	}
	static const char *const NUM[] = { "No lessons", "One lesson", "Two lessons", "Three lessons",
		"Four lessons", "Five lessons", "Six lessons", "Seven lessons", "Eight lessons",
		"Nine lessons", "All ten lessons" };
	char count[80];
	snprintf(count, sizeof count, sealed == N_LESSONS ? "%s sealed." : "%s sealed of ten.",
		NUM[sealed]);
	text_at(cr, DESK_FONT_PRINT, count, 16 * u, PANGO_WEIGHT_NORMAL, tw, tx, y, INK_SUMI_SOFT, 1.0,
		&w, &h);
	y += h + 14 * u;
	/* the register: each lesson, and what it has against it */
	double ss0 = fmin(118 * u, pa.w * 0.26);
	double room = (pa.y + pa.h - 34 * u - ss0 - 18 * u) - y;
	double row = fmin(24 * u, room / N_LESSONS);
	if (row >= 13 * u) {
		double rfs = fmax(row * 0.60, fmin(11.0, row * 0.72));
		/* its marks as big as the line allows, whole pixels, so they read */
		double mk = round(fmax(13.0, row * 0.78)), gk = round(fmax(11.0, row * 0.60));
		for (int i = 0; i < N_LESSONS; i++) {
			double ry = y + i * row;
			text_at(cr, DESK_FONT_PRINT, DAIJI[i], rfs, PANGO_WEIGHT_BOLD, 0, tx, ry, INK_SUMI, 1.0,
				NULL, NULL);
			text_at(cr, DESK_FONT_PRINT, LESSONS[i].title, rfs, PANGO_WEIGHT_NORMAL, 0,
				tx + rfs * 1.9, ry, INK_SUMI_SOFT, 1.0, NULL, NULL);
			double mx = round(tx + tw - mk), my = round(ry + (row - mk) / 2 - row * 0.04);
			/* a dotted leader to its mark */
			double tl = text_w(cr, DESK_FONT_PRINT, LESSONS[i].title, rfs, PANGO_WEIGHT_NORMAL);
			cairo_set_line_width(cr, 1.0);
			double dash[] = { 1.0, 3.5 };
			cairo_set_dash(cr, dash, 2, 0);
			cairo_move_to(cr, tx + rfs * 1.9 + tl + 6 * u, my + mk * 0.7);
			cairo_line_to(cr, mx - 6 * u, my + mk * 0.7);
			lessons_ink(cr, INK_PENCIL, 0.8);
			cairo_stroke(cr);
			cairo_set_dash(cr, NULL, 0, 0);
			if (L.marks[i] == MK_SEALED) {
				seal(cr, mx + mk / 2, my + mk / 2, mk, "\xe6\xb5\xaa", false,
					hash_str(LESSONS[i].title, 7), 1.0);
			} else {
				double gw, gh;
				/* (in the soft ink, heavy enough that its thin strokes still read
				 * at this size: 4.5:1 and more) */
				text_at(cr, DESK_FONT_PRINT, GLYPH_RYAKU, gk, PANGO_WEIGHT_BOLD, 0, 0, 0, INK_COUNT, 1,
					&gw, &gh);
				text_at(cr, DESK_FONT_PRINT, GLYPH_RYAKU, gk, PANGO_WEIGHT_BOLD, 0,
					round(mx + (mk - gw) / 2), round(my + (mk - gh) / 2), INK_SUMI_SOFT, 1.0, NULL,
					NULL);
			}
		}
	}
	/* the day, and the seal at the foot */
	char en[64], ja[96];
	menkyo_dates(en, sizeof en, ja, sizeof ja);
	double ss = fmin(118 * u, pa.w * 0.26);
	double fy = pa.y + pa.h - 34 * u - ss;
	char given[120];
	snprintf(given, sizeof given, "Given at this desk, %s", en);
	text_at(cr, DESK_FONT_PRINT, given, 15.5 * u, PANGO_WEIGHT_NORMAL, tw, tx, fy + ss * 0.18,
		INK_SUMI, 1.0, &w, &h);
	text_at(cr, DESK_FONT_PRINT, ja, 14 * u, PANGO_WEIGHT_NORMAL, tw, tx, fy + ss * 0.18 + h + 4 * u,
		INK_SUMI_SOFT, 1.0, &w, &h);
}

/* The certificate's body, kept: drawn in CERT_BANDS bands across, so the
 * drawing can be spread over a few moments (warm_cb); it is whole once every
 * band is in. */
enum { CERT_BANDS = 3 };
static struct {
	cairo_surface_t *surf;
	uint32_t key;
	int bands;             /* how many are drawn */
} g_cert_pic;

static uint32_t cert_key(struct box c)
{
	char name[200];
	menkyo_name(name, sizeof name);
	struct { double w, h, sc, u; char marks[N_LESSONS + 1]; char menkyo[16]; } kv;
	memset(&kv, 0, sizeof kv);
	kv.w = c.w;
	kv.h = c.h;
	kv.sc = L.f.scale > 0 ? L.f.scale : 1.0;
	kv.u = L.u;
	memcpy(kv.marks, L.marks, sizeof kv.marks);
	memcpy(kv.menkyo, L.menkyo, sizeof kv.menkyo);
	return hash_bytes(&kv, sizeof kv, hash_str(name, 2166136261u)) | 1u;
}

/* one more band of it (all that are left, when upto is CERT_BANDS) */
static void cert_body_bands(struct box c, int upto)
{
	double sc = L.f.scale > 0 ? L.f.scale : 1.0;
	uint32_t key = cert_key(c);
	if (!g_cert_pic.surf || g_cert_pic.key != key) {
		if (g_cert_pic.surf) {
			cairo_surface_destroy(g_cert_pic.surf);
		}
		g_cert_pic.surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)ceil(c.w * sc),
			(int)ceil(c.h * sc));
		g_cert_pic.key = key;
		g_cert_pic.bands = 0;
	}
	while (g_cert_pic.bands < upto && g_cert_pic.bands < CERT_BANDS) {
		int k = g_cert_pic.bands++;
		cairo_t *c2 = cairo_create(g_cert_pic.surf);
		cairo_scale(c2, sc, sc);
		/* (each band is all of it drawn through a slot: what falls outside costs
		 * little, its words already set) */
		double y0 = floor(c.h * k / CERT_BANDS), y1 = k == CERT_BANDS - 1 ? c.h + 1
			: floor(c.h * (k + 1) / CERT_BANDS);
		cairo_rectangle(c2, 0, y0, c.w + 1, y1 - y0);
		cairo_clip(c2);
		cert_body(c2, (struct box){ 0, 0, c.w, c.h });
		/* under the paper, on the silk: what to do with it, in the paper's colour
		 * (it comes into sight only as the paper is all down) */
		double u = L.u, band = 46 * u, fw, fh;
		const char *foot = "Click it, or press Enter, to roll it up.";
		text_at(c2, DESK_FONT_PRINT, foot, 13 * u, PANGO_WEIGHT_NORMAL, 0, 0, 0, INK_COUNT, 1, &fw,
			&fh);
		text_at(c2, DESK_FONT_PRINT, foot, 13 * u, PANGO_WEIGHT_NORMAL, 0, (c.w - fw) / 2,
			c.h - band + (band - fh) / 2, INK_WASHI, 0.92, NULL, NULL);
		cairo_destroy(c2);
	}
	cairo_surface_flush(g_cert_pic.surf);
}

static void cert_body_pic(struct box c)
{
	cert_body_bands(c, CERT_BANDS);
}

/* one of the certificate's rods, with its knobs (the bottom one) and the
 * shadow it lays on the desk below it (the bottom one) */
static void rod_draw(cairo_t *cr, double x0, double x1, double y, double rod, bool bottom)
{
	double u = L.u;
	if (bottom) {
		for (int i = 4; i >= 1; i--) {
			double g = 3.2 * u * i;
			rounded(cr, x0 - (bottom ? 12 * u : 0), y + rod * 0.5, x1 - x0 + 24 * u, rod * 0.5 + g,
				rod * 0.3 + g * 0.5);
			lessons_ink(cr, INK_SHADOW, 0.06);
			cairo_fill(cr);
		}
	}
	cairo_pattern_t *g = cairo_pattern_create_linear(0, y, 0, y + rod);
	const double *k = RONIN_NIGHT[INK_ROLLER], *l = RONIN_NIGHT[INK_ROLLER_LIT];
	cairo_pattern_add_color_stop_rgb(g, 0.0, k[0], k[1], k[2]);
	cairo_pattern_add_color_stop_rgb(g, 0.3, l[0], l[1], l[2]);
	cairo_pattern_add_color_stop_rgb(g, 1.0, k[0] * 0.6, k[1] * 0.6, k[2] * 0.6);
	cairo_rectangle(cr, x0, y, x1 - x0, rod);
	cairo_set_source(cr, g);
	cairo_fill(cr);
	cairo_pattern_destroy(g);
	if (bottom) {
		for (int s2 = 0; s2 < 2; s2++) {
			double kx = s2 == 0 ? x0 - 12 * u : x1;
			rounded(cr, kx, y + rod * 0.1, 12 * u, rod * 0.8, 3 * u);
			lessons_ink(cr, INK_KNOB, 1.0);
			cairo_fill(cr);
		}
	}
}

/* a rod's picture, made once for the certificate's size */
static void rod_part(struct part *pt, bool bottom)
{
	double u = L.u, s = L.f.scale > 0 ? L.f.scale : 1.0, rod = 16 * u;
	struct box c = L.cert;
	double w = ceil(c.w + 20 * u + 24 * u) + 2, h = ceil(rod + (bottom ? rod * 0.5 + 14 * u : 0)) + 2;
	double kv[6] = { c.w, u, s, w, h, bottom ? 1.0 : 0.0 };
	uint32_t key = hash_doubles(kv, 6, 0x60d5u);
	if (pt->b && pt->key == key) {
		return;
	}
	struct desk_buf *b = buf_create((int)ceil(w * s), (int)ceil(h * s));
	cairo_save(b->cr);
	cairo_scale(b->cr, s, s);
	/* x0 of the rod at 12u + 1 in, so the left knob fits */
	rod_draw(b->cr, 12 * u + 1, 12 * u + 1 + c.w + 20 * u, 1, rod, bottom);
	cairo_restore(b->cr);
	part_set_buf(pt, C.tree, b, key);
}

/* the certificate's shadow on the desk, its full size: shown cropped to what
 * has come down */
static void cert_shadow_part(struct part *pt, int bx, int by, int bw, int bh)
{
	double u = L.u, s = L.f.scale > 0 ? L.f.scale : 1.0;
	struct box c = L.cert;
	double kv[7] = { c.x - bx, c.y - by, c.w, c.h, u, s, (double)bw * 10000 + bh };
	uint32_t key = hash_doubles(kv, 7, 0x5ad0u);
	if (pt->b && pt->key == key) {
		return;
	}
	struct desk_buf *b = buf_create((int)ceil(bw * s), (int)ceil(bh * s));
	cairo_save(b->cr);
	cairo_scale(b->cr, s, s);
	cairo_translate(b->cr, -bx, -by);
	shadow(b->cr, c.x, c.y, c.w, c.h + 16 * u, 3 * u, 14 * u);
	cairo_restore(b->cr);
	part_set_buf(pt, C.tree, b, key);
}

/* The certificate as it is now: unrolled downwards to open (0..1), its seal
 * down by seal_t. Moved and cropped; nothing on it drawn again as it moves. */
static void paint_cert(struct desk_server *server, double open, double seal_t, bool show_seal)
{
	if (!parts_tree(&C.tree, desk_lessons_top(server))) {
		return;
	}
	double u = L.u, s = L.f.scale > 0 ? L.f.scale : 1.0;
	struct box c = L.cert;
	double pad = 34 * u, rod = 16 * u;
	int bx = (int)floor(c.x - pad), by = (int)floor(c.y - pad);
	int bw = (int)ceil(c.w + 2 * pad), bh = (int)ceil(c.h + 2 * pad);
	double sh = c.h * open;
	double ybot = c.y + sh - rod * 0.4;      /* the bottom rod's top */
	cert_shadow_part(&C.p[CP_SHADOW], bx, by, bw, bh);
	part_show(&C.p[CP_SHADOW], bx, by, bw, bh, -1e9, 1e9, -1e9, ybot + rod * 0.5);
	cert_body_pic(c);
	part_set_surface(&C.p[CP_BODY], C.tree, g_cert_pic.surf, g_cert_pic.key);
	part_show(&C.p[CP_BODY], c.x, c.y, c.w, c.h, -1e9, 1e9, c.y - 2, c.y + sh);
	if (show_seal) {
		double m = 18 * u, band = 46 * u;
		struct box pa = { c.x + m, c.y + band, c.w - 2 * m, c.h - 2 * band };
		double ss = fmin(118 * u, pa.w * 0.26);
		double fy = pa.y + pa.h - 34 * u - ss;
		bool coming = L.anim == AN_CERT_SEAL && seal_t < 1.0;
		double k = 1.0 + 0.14 * (1.0 - ease_out(seal_t));
		struct part *on = &C.p[coming ? CP_SEAL_BIG : CP_SEAL];
		part_hide(&C.p[coming ? CP_SEAL : CP_SEAL_BIG]);
		seal_part(on, C.tree, SEAL_DOJO, 0, ss * (coming ? 1.14 : 1.0));
		seal_show(on, pa.x + pa.w - ss * 0.5 - 30 * u, fy + ss * 0.5,
			coming ? k / 1.14 : 1.0, -1e9, 1e9, c.y - 2, c.y + sh);
	} else {
		part_hide(&C.p[CP_SEAL]);
		part_hide(&C.p[CP_SEAL_BIG]);
	}
	/* the rods: at the top, and the one the paper comes down on */
	double rx = c.x - 10 * u - 12 * u - 1;
	rod_part(&C.p[CP_ROD_TOP], false);
	part_show(&C.p[CP_ROD_TOP], rx, c.y - rod * 0.6 - 1, C.p[CP_ROD_TOP].pw / s,
		C.p[CP_ROD_TOP].ph / s, -1e9, 1e9, -1e9, 1e9);
	rod_part(&C.p[CP_ROD_BOT], true);
	part_show(&C.p[CP_ROD_BOT], rx, ybot - 1, C.p[CP_ROD_BOT].pw / s, C.p[CP_ROD_BOT].ph / s,
		-1e9, 1e9, -1e9, 1e9);
	parts_order(C.p, CP_N);
	wlr_scene_node_set_enabled(&C.tree->node, true);
	wlr_scene_node_raise_to_top(&C.tree->node);
}

/* ================================================================
 * Painting, as things are
 * ================================================================ */

static double anim_t(void)
{
	if (L.anim_dur <= 0) {
		return 1.0;
	}
	double t = (monotonic_sec() - L.anim_t0) / L.anim_dur;
	return t < 0 ? 0 : t > 1 ? 1 : t;
}

static void hide_scroll(void)
{
	if (S.tree) {
		wlr_scene_node_set_enabled(&S.tree->node, false);
	}
}

static void hide_cert(void)
{
	if (C.tree) {
		wlr_scene_node_set_enabled(&C.tree->node, false);
	}
}

/* wall time, for the slow-paint log: the desk's own (monotonic_sec) runs slower
 * under DESK_SLOW and stands still in 2D */
static double wall_sec(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + ts.tv_nsec / 1e9;
}

static void paint(struct desk_server *server)
{
	if (!desk_on_desk(server)) {
		return;
	}
	double p0 = wall_sec();
	struct timespec c0, c1;
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c0);
	layout(server);
	L.keys = scroll_has_keys(server);
	double t = anim_t();
	switch (L.phase) {
	case PH_OPEN:
		hide_cert();
		if (L.anim == AN_UNROLL || L.anim == AN_ROLLUP) {
			paint_scroll(server, L.open_now, 0, 1);   /* (as layout placed it for) */
		} else if (L.anim == AN_WIND) {
			paint_scroll(server, 1.0, t, 1);
		} else if (L.anim == AN_STAMP) {
			paint_scroll(server, 1.0, 0, t);
		} else {
			paint_scroll(server, 1.0, 0, 1);
		}
		break;
	case PH_PAUSED:
		hide_cert();
		paint_scroll(server, 0.0, 0, 1);
		break;
	case PH_CERT:
		hide_scroll();
		if (L.anim == AN_CERT_IN) {
			paint_cert(server, ease_out(t), 0, false);
		} else if (L.anim == AN_CERT_SEAL) {
			paint_cert(server, 1.0, t, true);
		} else if (L.anim == AN_CERT_OUT) {
			paint_cert(server, 1.0 - ease_in_out(t), 1, true);
		} else {
			paint_cert(server, 1.0, 1, true);
		}
		break;
	default:
		hide_scroll();
		hide_cert();
		break;
	}
	/* what a movement cost, frame by frame, in the log when it is over: one line */
	static double dearest;
	static int frames;
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c1);
	double work = (c1.tv_sec - c0.tv_sec) * 1e3 + (c1.tv_nsec - c0.tv_nsec) / 1e6;
	if (L.anim != AN_NONE && L.anim != AN_HOLD) {
		frames++;
		dearest = fmax(dearest, work);
	} else if (frames) {
		wlr_log(WLR_INFO, "lessons: a movement of %d frames, the dearest %.2f ms of work",
			frames, dearest);
		frames = 0;
		dearest = 0;
	}
	/* (a picture that held the desk up, in the log: at most one line a second) */
	static double said_at;
	double took = (wall_sec() - p0) * 1000.0;
	if (took > 4.0 && p0 - said_at >= 1.0) {
		said_at = p0;
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c1);
		double cpu = (c1.tv_sec - c0.tv_sec) * 1e3 + (c1.tv_nsec - c0.tv_nsec) / 1e6;
		wlr_log(WLR_INFO, "lessons: a picture took %.1f ms (%.1f ms of it working; anim %d)", took,
			cpu, (int)L.anim);
	}
}

/* What the windows keep off: the strip along the front while the paper is out (and
 * while it rolls up, so that is seen), and the rolled scroll at the corner while
 * it waits there after Later in this login -- a narrow strip at the right, so it
 * can be found and opened. Left rolled at an earlier login, it lies on the desk
 * without a strip (windows may lie over it); Super+F1 still opens it. */
static void reserve_update(struct desk_server *server)
{
	int want = L.phase == PH_OPEN ? RESERVE_BOTTOM
		: L.phase == PH_PAUSED && L.rolled_here ? RESERVE_RIGHT : RESERVE_NONE;
	if (want != L.reserving) {
		L.reserving = want;
		desk_lessons_area_changed(server);
	}
}

static void anim_begin(struct desk_server *server, enum anim a, double dur)
{
	L.anim = a;
	L.anim_t0 = monotonic_sec();
	L.anim_dur = still() ? 0.0 : dur;
	reserve_update(server);
	paint(server);
	server_schedule_frames(server);
}

/* ================================================================
 * Going from one lesson to the next
 * ================================================================ */

static void lesson_begin(struct desk_server *server)
{
	L.steps = 0;
	L.stamped_this = false;
	L.terminal_at = 0;
	L.keys_scroll_seen = false;
	desk_lessons_facts(server, &L.f);
	L.ws_home = L.f.ws;
	wlr_log(WLR_INFO, "lessons: lesson %d, %s", L.cur + 1, L.cur < N_LESSONS
		? LESSONS[L.cur].title : "-");
}

static void open_scroll(struct desk_server *server, bool from_start)
{
	if (from_start) {
		L.cur = 0;
		marks_clear();
	}
	/* from the first lesson not yet sealed or left out */
	while (L.cur < N_LESSONS && L.marks[L.cur] != MK_NONE) {
		L.cur++;
	}
	if (L.cur >= N_LESSONS) {
		L.cur = 0;
		marks_clear();
	}
	L.phase = PH_OPEN;
	L.hover = BT_NONE;
	state_save_soon(server);
	lesson_begin(server);
	wlr_log(WLR_INFO, "lessons: the scroll unrolls at lesson %d", L.cur + 1);
	anim_begin(server, AN_UNROLL, 0.70);
}

static void end_lessons(struct desk_server *server, enum after af)
{
	L.after = af;
	anim_begin(server, AN_ROLLUP, af == AF_PAUSE ? 0.30 : 0.36);
	/* kept as decided, not when the roll is over (a logout in it would lose it) */
	state_save_soon(server);
}

/* the section in hand marked, and the next one wound on after a beat */
static void lesson_mark(struct desk_server *server, enum mark m)
{
	if (L.phase != PH_OPEN || L.cur >= N_LESSONS || L.anim == AN_ROLLUP || L.anim == AN_WIND
		|| L.anim == AN_UNROLL || L.stamped_this) {
		return;
	}
	L.marks[L.cur] = (char)m;
	L.stamped_this = true;
	if (L.cur == N_LESSONS - 1) {
		/* the last: the certificate dated, and made ready while this one is seen */
		if (!L.menkyo[0]) {
			time_t t = time(NULL);
			struct tm tm;
			localtime_r(&t, &tm);
			strftime(L.menkyo, sizeof L.menkyo, "%Y-%m-%d", &tm);
		}
		warm_begin(server, WARM_CERT, 120);
	}
	if (L.cur == LS_TERMINAL) {
		L.terminal_seen = false;   /* (it has done its work) */
	}
	state_save_soon(server);
	wlr_log(WLR_INFO, "lessons: lesson %d %s", L.cur + 1,
		m == MK_SEALED ? "sealed" : m == MK_OMITTED ? "left out (not for this desk)" : "skipped");
	if (m == MK_SEALED) {
		/* the one sound the lessons make; none when sounds are off */
		snd_at(server, DESK_SND_PAPER_PRESS, L.scroll.x + 120 * L.u, 0.45);
		anim_begin(server, AN_STAMP, 0.17);
	} else {
		L.anim = AN_HOLD;
		paint(server);
		lessons_timer_arm(server, still() ? 700 : 650);
		if (L.cur + 1 < N_LESSONS) {
			warm_begin(server, WARM_NEXT, 60);   /* (the last: the certificate is warming) */
		}
	}
}

static void wind_on(struct desk_server *server)
{
	int from = L.cur;
	L.cur++;
	if (L.cur >= N_LESSONS) {
		/* the last: the scroll is rolled up, and the menkyo given */
		L.cur = N_LESSONS - 1;
		if (!L.menkyo[0]) {
			time_t t = time(NULL);
			struct tm tm;
			localtime_r(&t, &tm);
			strftime(L.menkyo, sizeof L.menkyo, "%Y-%m-%d", &tm);
		}
		state_save_soon(server);
		end_lessons(server, AF_CERT);
		return;
	}
	L.wind_from = from;
	L.wind_steps = L.steps;
	lesson_begin(server);
	state_save_soon(server);
	anim_begin(server, AN_WIND, 0.46);
}

/* ================================================================
 * Watching for what a lesson asks
 * ================================================================ */

static void step_check(struct desk_server *server, const struct tile_action *a, bool ok,
	const char *app_id)
{
	if (L.phase != PH_OPEN || L.cur >= N_LESSONS || L.stamped_this) {
		return;
	}
	desk_lessons_facts(server, &L.f);
	unsigned was = L.steps;
	int i = L.cur;
	double now = monotonic_sec();
	switch (i) {
	case LS_TERMINAL:
		if (a && ok && action_is_terminal(a)) {
			L.terminal_at = now;
		}
		if (L.terminal_seen
			|| (app_id && (app_is_terminal(app_id) || (L.terminal_at > 0 && now - L.terminal_at < 20)))) {
			L.steps |= 1u;
		}
		break;
	case LS_LAUNCHER:
		if (a && ok && a->act == TILE_ACT_LAUNCHER) {
			L.steps |= 1u;
		}
		break;
	case LS_TILE:
		if (L.f.windows_here >= 2) {
			L.steps |= 1u;
		}
		if ((L.steps & 1u) && a && ok && (a->act == TILE_ACT_LAYOUT || a->act == TILE_ACT_SPLIT)) {
			L.steps |= 2u;
		}
		break;
	case LS_FOCUS:
		if (a && ok && (a->act == TILE_ACT_FOCUS || a->act == TILE_ACT_CYCLE)
			&& L.f.windows_here >= 2) {
			L.steps |= 1u;
		}
		break;
	case LS_ROOMS:
		if (L.f.ws != L.ws_home) {
			L.steps |= 1u;
		} else if (L.steps & 1u) {
			L.steps |= 2u;
		}
		if (a && ok && (a->act == TILE_ACT_TO_WORKSPACE || a->act == TILE_ACT_TO_WORKSPACE_SILENT)) {
			L.steps |= 4u;
		}
		break;
	case LS_SCREENS:
		if (L.f.screens >= 2 && a && ok
			&& (a->act == TILE_ACT_SCREEN || a->act == TILE_ACT_TO_SCREEN)) {
			L.steps |= 1u;
		}
		break;
	case LS_SHOJI:
		if (L.f.have_shoji && L.f.shoji_open) {
			L.steps |= 1u;
		} else if (L.f.have_shoji && (L.steps & 1u)) {
			L.steps |= 2u;
		}
		break;
	case LS_PLACES:
		if (L.f.console) {
			L.steps |= 1u;
		}
		if (L.f.shelf) {
			L.steps |= 2u;
		}
		if (a && ok && action_is_note(a)) {
			L.steps |= 4u;
		}
		break;
	case LS_LOCK:
		if (a && ok && a->act == TILE_ACT_LOCK) {
			L.steps |= 1u;
		}
		break;
	case LS_KEYS: {
		const struct tile_bind *kb = keys_scroll_bind(server);
		if (a && ok && ((kb && a == &kb->action) || action_is_keys_scroll(a))) {
			L.steps |= 1u;
		}
		if (L.keys_scroll_seen) {
			L.steps |= 1u;
		}
		break;
	}
	default:
		break;
	}
	bool keys_now = scroll_has_keys(server);
	if (lesson_done(i, L.steps)) {
		lesson_mark(server, MK_SEALED);
	} else if (L.steps != was || keys_now != L.keys) {
		if (L.anim == AN_NONE || L.anim == AN_HOLD) {
			paint(server);
		}
	}
}

/* ================================================================
 * Timers and frames
 * ================================================================ */

static int timer_cb(void *data)
{
	struct desk_server *server = data;
	static int waited;
	if (L.anim == AN_HOLD) {
		/* the last: the certificate is not rolled up to before it is made ready
		 * (else its first frames would draw it); a few seconds at most */
		if (L.cur == N_LESSONS - 1 && L.warm_next >= WARM_CERT && L.warm_next < WARM_NEXT
			&& waited++ < 40) {
			lessons_timer_arm(server, 100);
			return 0;
		}
		waited = 0;
		L.anim = AN_NONE;
		wind_on(server);
	}
	return 0;
}

static void lessons_timer_arm(struct desk_server *server, int ms)
{
	if (!L.timer) {
		L.timer = wl_event_loop_add_timer(wl_display_get_event_loop(desk_display(server)),
			timer_cb, server);
	}
	if (L.timer) {
		wl_event_source_timer_update(L.timer, ms);
	}
}

/* an animation come to its end: what follows it */
static void anim_end(struct desk_server *server)
{
	enum anim a = L.anim;
	L.anim = AN_NONE;
	switch (a) {
	case AN_STAMP:
		L.anim = AN_HOLD;
		paint(server);
		lessons_timer_arm(server, 900);
		if (L.cur + 1 < N_LESSONS) {
			warm_begin(server, WARM_NEXT, 60);   /* (the last: the certificate is warming) */
		}
		return;
	case AN_WIND:
	case AN_UNROLL:
		L.wind_from = -1;
		paint(server);
		/* whatever is already so counts at once (two windows open, say) */
		step_check(server, NULL, false, NULL);
		/* and while the lesson waits to be done, its seal made ready */
		if (L.phase == PH_OPEN && !L.stamped_this && L.anim == AN_NONE) {
			warm_begin(server, WARM_LESSON, 120);
		}
		return;
	case AN_ROLLUP:
		if (L.after == AF_PAUSE) {
			L.phase = PH_PAUSED;
			L.rolled_here = true;
			L.hover = BT_NONE;
			state_save_soon(server);
			wlr_log(WLR_INFO, "lessons: rolled up at the corner, for later");
		} else if (L.after == AF_CERT) {
			L.phase = PH_CERT;
			state_save_soon(server);
			wlr_log(WLR_INFO, "lessons: all done; the menkyo is given");
			reserve_update(server);
			desk_take_keys(server);
			anim_begin(server, AN_CERT_IN, 0.62);
			return;
		} else {
			L.phase = PH_OFF;
			state_save_soon(server);
			pics_drop();
			if (g_base.surf) {
				cairo_surface_destroy(g_base.surf);
				g_base.surf = NULL;
			}
			parts_drop(&S.tree, S.p, SP_N);
			wlr_log(WLR_INFO, "lessons: put away");
		}
		L.after = AF_NOTHING;
		reserve_update(server);
		break;
	case AN_CERT_IN:
		anim_begin(server, AN_CERT_SEAL, 0.17);
		return;
	case AN_CERT_OUT:
		L.phase = L.cert_back;
		L.cert_back = PH_OFF;
		state_save_soon(server);
		wlr_log(WLR_INFO, "lessons: the menkyo rolled up (desk-ctl do lessons certificate "
			"shows it again)");
		hide_cert();
		pics_drop();
		parts_drop(&C.tree, C.p, CP_N);
		/* (its picture is kept: taken down from the bookcase again, it is only
		 * put up, not drawn) */
		focus_next(server);
		break;
	default:
		break;
	}
	paint(server);
}

/* Whether the keys have come to the scroll or gone from it (a drawer shut, a
 * view turned from, a window closed): its key caps drawn again at once, not at
 * the next second's look. Asked once the frame's work is done, so a change made
 * by something else later in the same frame is seen too. */
static void keys_recheck(void *data)
{
	struct desk_server *server = data;
	L.keys_idle = NULL;
	if (L.phase == PH_OPEN && L.anim == AN_NONE && S.tree && scroll_has_keys(server) != L.keys) {
		paint(server);
	}
}

static void lessons_tick(struct desk_server *server)
{
	if (L.phase == PH_OPEN && L.anim == AN_NONE && !L.keys_idle) {
		L.keys_idle = wl_event_loop_add_idle(wl_display_get_event_loop(desk_display(server)),
			keys_recheck, server);
	}
	if (L.anim == AN_NONE || L.anim == AN_HOLD) {
		return;
	}
	if (anim_t() >= 1.0) {
		anim_end(server);
	} else {
		paint(server);
	}
	if (L.anim != AN_NONE && L.anim != AN_HOLD) {
		server_schedule_frames(server);
	}
}

/* Before the first unroll, while the room settles: what it will draw first made
 * ready a piece at a time, each well under a frame's worth -- the faces it sets
 * its words in opened, the paper, the still parts, the first section -- so the
 * scroll's first frames are not held up by any of it. */
/* somewhere to draw what is drawn only to be ready: as big as what is drawn
 * on it (cairo leaves alone glyphs that would fall off a surface), at the
 * screen's scale, and thrown away */
static cairo_t *scratch(double w, double h)
{
	double sc = L.f.scale > 0 ? L.f.scale : 1.0;
	cairo_surface_t *t = cairo_image_surface_create(CAIRO_FORMAT_A8, (int)ceil(w * sc),
		(int)ceil(h * sc));
	cairo_t *c = cairo_create(t);
	cairo_surface_destroy(t);   /* (the cairo_t keeps it) */
	cairo_scale(c, sc, sc);
	return c;
}


/* The words taken down set, a few at a time: each face opened and its glyphs
 * made at the size it is shown, by what is drawn here onto nothing much.
 * True while there are more. */
static bool warm_records(const struct timespec *c0)
{
	struct timespec c1;
	while (g_rec_done < g_nrec) {
		int k = g_rec_done++;
		double w = g_rec[k].maxw > 0 ? g_rec[k].maxw : 1400;
		cairo_t *c = scratch(w, g_rec[k].size * 4);
		text_at(c, (enum desk_font)g_rec[k].font, g_rec[k].text, g_rec[k].size,
			(PangoWeight)g_rec[k].weight, g_rec[k].maxw, 0, 0, INK_SUMI, 1.0, NULL, NULL);
		cairo_destroy(c);
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c1);
		if ((c1.tv_sec - c0->tv_sec) * 1e3 + (c1.tv_nsec - c0->tv_nsec) / 1e6 > 2.5) {
			break;
		}
	}
	return g_rec_done < g_nrec;
}


static int warm_cb(void *data)
{
	struct desk_server *server = data;
	bool go = L.warm_next >= WARM_NEXT ? L.phase == PH_OPEN
		: L.warm_next >= WARM_CERT ? L.phase == PH_OPEN || L.phase == PH_CERT
		: L.warm_next >= WARM_LESSON ? L.phase == PH_OPEN && !L.stamped_this
			&& L.anim == AN_NONE
		: L.phase == PH_WAITING;
	if (L.warm_next < 0 || !go) {
		L.warm_next = -1;
		records_drop();
		return 0;
	}
	double t0 = wall_sec();
	struct timespec c0, c1;
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c0);
	layout(server);
	int i = L.cur < N_LESSONS ? L.cur : 0;
	int piece = L.warm_next++;
	switch (piece) {
	case 0: {
		/* the words the first frames set: taken down, not set */
		records_drop();
		cairo_t *c = scratch(1, 1);
		g_record = g_warming = true;
		/* (with the keys, and without: a window opened takes them) */
		g_warm_keys = false;
		section(c, server, i, 0, L.paper.w, 0, L.paper.h, false, 1.0);
		g_warm_keys = true;
		section(c, server, i, 0, L.paper.w, 0, L.paper.h, false, 1.0);
		double jw = L.paper.x - L.scroll.x, x1 = L.scroll.x + L.scroll.w;
		roller_draw(c, x1 - jw * 1.9, jw * 1.9, x1, 1.0, false, x1);
		g_record = g_warming = false;
		cairo_destroy(c);
		break;
	}
	case 1:
		/* then set, a few at a time */
		if (warm_records(&c0)) {
			L.warm_next = 1;   /* more to set: the next slice */
		}
		break;
	case 2: {
		/* the seal's face, at its weight and the two sizes it is drawn at */
		double cx, cy, ss;
		seal_spot(0, 0, &cx, &cy, &ss);
		cairo_t *c = scratch(ss * 1.3, ss * 1.3);
		seal(c, ss * 0.65, ss * 0.65, ss * 0.86, "\xe6\xb5\xaa", false, 7, 1.0);
		seal(c, ss * 0.65, ss * 0.65, ss * 0.86 * 1.14, "\xe6\xb5\xaa", false, 7, 1.0);
		cairo_destroy(c);
		break;
	}
	case 3:
		washi_warm();
		break;
	case 4: {
		/* and the slip the scroll has rolled up */
		cairo_t *c = scratch(1, 1);
		slip_lay(c, 0, (L.paper.x - L.scroll.x) * 1.9, 1.0);
		cairo_destroy(c);
		break;
	}
	case 5: {
		struct box sc = L.scroll;
		double padx = 22 * L.u, pady = 16 * L.u;
		base_make((int)floor(sc.x - padx), (int)floor(sc.y - pady), (int)ceil(sc.w + 2 * padx),
			(int)ceil(sc.h + 2 * pady));
		break;
	}
	case 6:
		/* and the section itself, as it will first be shown */
		g_warming = g_warm_keys = true;
		(void)section_get(server, i, 0, false, L.paper.w, L.paper.h);
		g_warming = false;
		L.warm_next = -1;
		break;
	case WARM_LESSON: {
		/* the section in hand as it will be when sealed: on the spare part,
		 * hidden, so the press finds it there */
		if (!S.tree || L.cur >= N_LESSONS) {
			break;
		}
		struct shown sh;
		shown_for(server, L.cur, &sh);
		unsigned all = sh.nsteps > 0 ? (1u << sh.nsteps) - 1u : 0u;
		char was = L.marks[L.cur];
		L.marks[L.cur] = MK_SEALED;
		/* (a lesson done by opening a window is sealed as that window takes the keys) */
		g_warming = true;
		g_warm_keys = L.cur == LS_TERMINAL || L.cur == LS_TILE ? false : scroll_has_keys(server);
		struct pic *pc = section_get(server, L.cur, sh.nsteps > 1 ? all : (L.steps | 1u), true,
			L.paper.w, L.paper.h);
		g_warming = false;
		L.marks[L.cur] = was;
		if (S.p[SP_SEC].key != pc->key) {
			part_set_surface(&S.p[SP_SEC_IN], S.tree, pc->surf, pc->key);
			part_hide(&S.p[SP_SEC_IN]);
		}
		break;
	}
	case WARM_LESSON + 1:
	case WARM_LESSON + 2: {
		/* its seal, at rest and (the next moment) coming down */
		if (!S.tree || L.cur >= N_LESSONS) {
			break;
		}
		double cx, cy, ss;
		seal_spot(0, 0, &cx, &cy, &ss);
		bool big = piece == WARM_LESSON + 2;
		struct part *pt = &S.p[big ? SP_SEAL_BIG : SP_SEAL];
		seal_part(pt, S.tree, SEAL_LESSON, L.cur, ss * 0.86 * (big ? 1.14 : 1.0));
		part_hide(pt);
		break;
	}
	case WARM_LESSON + 3: {
		/* and the section as it will be when skipped (略, the mark on the ten) */
		if (L.cur < N_LESSONS) {
			char was = L.marks[L.cur];
			L.marks[L.cur] = MK_SKIPPED;
			g_warming = true;
			g_warm_keys = scroll_has_keys(server);
			(void)section_get(server, L.cur, L.steps, true, L.paper.w, L.paper.h);
			g_warming = false;
			L.marks[L.cur] = was;
		}
		L.warm_next = -1;
		break;
	}
	case WARM_NEXT:
		prewarm_next(server);
		L.warm_next = -1;
		break;
	case WARM_CERT: {
		/* the certificate's words, taken down */
		records_drop();
		cairo_t *c = scratch(1, 1);
		g_record = true;
		cert_body(c, (struct box){ 0, 0, L.cert.w, L.cert.h });
		g_record = false;
		cairo_destroy(c);
		break;
	}
	case WARM_CERT + 1:
		/* set a few at a time, as before the first unroll */
		if (warm_records(&c0)) {
			L.warm_next = WARM_CERT + 1;
		}
		break;
	case WARM_CERT + 2: {
		double m = 18 * L.u, band = 46 * L.u;
		cairo_t *c = scratch(1, 1);
		washi(c, 0, 0, L.cert.w - 2 * m, L.cert.h - 2 * band, 0x51ed270bu);
		cairo_destroy(c);
		break;
	}
	case WARM_CERT + 3:
		/* the title brushed, a character at a time */
		layout(server);
		if (!brush_make(CERT_TITLE, cert_title_size(L.cert), CERT_TITLE_SEED, 1)) {
			L.warm_next = WARM_CERT + 3;
		}
		break;
	case WARM_CERT + 4:
		layout(server);
		cert_body_bands(L.cert, g_cert_pic.key == cert_key(L.cert) ? g_cert_pic.bands + 1 : 1);
		if (g_cert_pic.bands < CERT_BANDS) {
			L.warm_next = WARM_CERT + 4;   /* the next band, the next moment */
		}
		break;
	case WARM_CERT + 5:
		/* the parts the certificate is held up on, hidden till then */
		layout(server);
		if (parts_tree(&C.tree, desk_lessons_top(server))) {
			bool shown = C.tree->node.enabled && L.phase == PH_CERT;
			if (!shown) {
				wlr_scene_node_set_enabled(&C.tree->node, false);
			}
			double u = L.u, pad = 34 * u;
			struct box c = L.cert;
			double mm = 18 * u, ss = fmin(118 * u, (c.w - 2 * mm) * 0.26);
			switch (L.warm_stage++) {
			case 0:
				cert_shadow_part(&C.p[CP_SHADOW], (int)floor(c.x - pad), (int)floor(c.y - pad),
					(int)ceil(c.w + 2 * pad), (int)ceil(c.h + 2 * pad));
				break;
			case 1:
				rod_part(&C.p[CP_ROD_TOP], false);
				rod_part(&C.p[CP_ROD_BOT], true);
				break;
			case 2:
				seal_part(&C.p[CP_SEAL], C.tree, SEAL_DOJO, 0, ss);
				break;
			case 3:
				seal_part(&C.p[CP_SEAL_BIG], C.tree, SEAL_DOJO, 0, ss * 1.14);
				break;
			default:
				/* the body itself onto its part (when it is all drawn) */
				if (g_cert_pic.surf && g_cert_pic.bands >= CERT_BANDS
					&& g_cert_pic.key == cert_key(c)) {
					part_set_surface(&C.p[CP_BODY], C.tree, g_cert_pic.surf, g_cert_pic.key);
				}
				break;
			}
			if (!shown) {
				for (int k = 0; k < CP_N; k++) {
					part_hide(&C.p[k]);
				}
				wlr_scene_node_set_enabled(&C.tree->node, true);
			}
		} else {
			L.warm_stage = 5;
		}
		L.warm_next = L.warm_stage < 5 ? WARM_CERT + 5 : -1;
		break;
	default:
		L.warm_next = -1;
		records_drop();
		return 0;
	}
	double ms = (wall_sec() - t0) * 1000.0;
	if (ms > 4.0) {
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c1);
		double cpu = (c1.tv_sec - c0.tv_sec) * 1e3 + (c1.tv_nsec - c0.tv_nsec) / 1e6;
		wlr_log(WLR_INFO, "lessons: warming piece %d took %.1f ms (%.1f ms of it working)",
			piece, ms, cpu);
	}
	if (L.warm_next >= 0) {
		/* (a lesson's own pieces closer together: it may be skipped or done at once) */
		wl_event_source_timer_update(L.warm_timer,
			L.warm_next >= WARM_LESSON && L.warm_next < WARM_CERT ? 20 : 40);
	}
	return 0;
}

static void warm_begin(struct desk_server *server, int first_piece, int after_ms)
{
	if (!L.warm_timer) {
		L.warm_timer = wl_event_loop_add_timer(wl_display_get_event_loop(desk_display(server)),
			warm_cb, server);
	}
	if (L.warm_timer) {
		L.warm_next = first_piece;
		L.warm_stage = 0;
		wl_event_source_timer_update(L.warm_timer, after_ms);
	}
}

/* once a second: the first run begun when the room is up; what can only be
 * looked at (a view turned to, the shoji) looked at */
static void lessons_say(struct desk_server *server)
{
	state_load();
	if (L.phase == PH_WAITING) {
		desk_lessons_facts(server, &L.f);
		if (!L.f.room_ready || !desk_on_desk(server) || L.f.locked) {
			L.ready_seen = 0;
			return;
		}
		double now = monotonic_sec();
		if (L.ready_seen <= 0) {
			L.ready_seen = now;
			warm_begin(server, WARM_FIRST, 30);
			return;
		}
		/* a breath after the lamp is up, before the scroll comes */
		if (now - L.ready_seen >= 1.5) {
			open_scroll(server, false);
		}
		return;
	}
	if (L.phase == PH_PAUSED && !S.tree && desk_on_desk(server)) {
		desk_lessons_facts(server, &L.f);
		if (L.f.room_ready) {
			paint(server);   /* paused at the last logout: rolled at the corner */
			reserve_update(server);
		}
	}
	if (L.phase == PH_OPEN) {
		step_check(server, NULL, false, NULL);
	}
	if (L.phase == PH_CERT && L.anim == AN_NONE) {
		desk_lessons_facts(server, &L.f);
		if (L.f.locked) {
			hide_cert();
		} else if (C.tree && !C.tree->node.enabled) {
			paint(server);
		}
	}
}

/* ================================================================
 * The hand and the keys
 * ================================================================ */

static void do_button(struct desk_server *server, enum btn b)
{
	struct shown s;
	switch (b) {
	case BT_PRIMARY:
		shown_for(server, L.cur, &s);
		if (s.primary) {
			lesson_mark(server, s.primary_mark);
		}
		break;
	case BT_SKIP:
		lesson_mark(server, MK_SKIPPED);
		break;
	case BT_LATER:
		if (L.phase == PH_OPEN && L.anim != AN_ROLLUP) {
			end_lessons(server, AF_PAUSE);
		}
		break;
	case BT_SKIP_ALL:
		if (L.phase == PH_OPEN && L.anim != AN_ROLLUP) {
			for (int i = 0; i < N_LESSONS; i++) {
				if (L.marks[i] == MK_NONE) {
					L.marks[i] = MK_SKIPPED;
				}
			}
			wlr_log(WLR_INFO, "lessons: all skipped");
			end_lessons(server, AF_END);
		}
		break;
	case BT_ROLLED:
		if (L.phase == PH_PAUSED) {
			open_scroll(server, false);
		}
		break;
	case BT_CERT:
		if (L.phase == PH_CERT && L.anim == AN_NONE) {
			anim_begin(server, AN_CERT_OUT, 0.30);
			state_save_soon(server);
		}
		break;
	default:
		break;
	}
}

static enum btn hit(struct desk_server *server)
{
	struct wlr_cursor *c = desk_cursor(server);
	double x = c->x, y = c->y;
	if (L.phase == PH_CERT && C.tree && C.tree->node.enabled) {
		return box_has(&L.cert, x, y) ? BT_CERT : BT_NONE;
	}
	if (desk_busy(server) || desk_window_under(server)) {
		return BT_NONE;
	}
	if (L.phase == PH_PAUSED) {
		return box_has(&L.rolled, x, y) ? BT_ROLLED : BT_NONE;
	}
	if (L.phase != PH_OPEN || L.anim != AN_NONE) {
		return L.phase == PH_OPEN && box_has(&L.scroll, x, y) ? BT_PAPER : BT_NONE;
	}
	for (int b = BT_PRIMARY; b <= BT_SKIP_ALL; b++) {
		if (box_has(&L.btn[b], x, y)) {
			return (enum btn)b;
		}
	}
	return box_has(&L.scroll, x, y) ? BT_PAPER : BT_NONE;
}

static bool lessons_hand_down(struct desk_server *server, uint32_t button)
{
	if (L.phase != PH_OPEN && L.phase != PH_PAUSED && L.phase != PH_CERT) {
		return false;
	}
	enum btn b = hit(server);
	if (b == BT_NONE) {
		return false;
	}
	if (button == BTN_LEFT) {
		if (b == BT_PAPER) {
			/* a hand on the scroll: the keys are the scroll's */
			desk_take_keys(server);
			paint(server);
		} else {
			do_button(server, b);
		}
	}
	return true;
}

static bool lessons_hand_here(struct desk_server *server)
{
	return hit(server) != BT_NONE;
}

static enum desk_thing_hold lessons_drag(struct desk_server *server)
{
	if (L.phase == PH_OFF || L.phase == PH_WAITING) {
		return THING_NOT_HELD;
	}
	enum btn b = hit(server);
	enum btn shown = b == BT_PAPER ? BT_NONE : b;
	if (shown != L.hover) {
		L.hover = shown;
		if (L.anim == AN_NONE || L.anim == AN_HOLD) {
			paint(server);
		}
		bool pointer = shown != BT_NONE;
		if (pointer != L.hand_shaped) {
			L.hand_shaped = pointer;
			desk_hand_shape(server, pointer ? "pointer" : "default");
		}
	}
	return THING_NOT_HELD;
}

static bool lessons_release(struct desk_server *server)
{
	/* a click may have pulled the cord, or turned to a view */
	if (L.phase == PH_OPEN) {
		step_check(server, NULL, false, NULL);
	}
	return false;
}

static bool lessons_key(struct desk_server *server, uint32_t keycode, xkb_keysym_t sym,
	uint32_t mods, bool released)
{
	if (L.phase == PH_OFF || L.phase == PH_WAITING) {
		return false;
	}
	if (released) {
		if (L.taken_key && keycode == L.taken_key) {
			L.taken_key = 0;
			return true;
		}
		return false;
	}
	/* Super+F1: the scroll's keys, or the rolled scroll opened */
	if (sym == XKB_KEY_F1 && (mods & WLR_MODIFIER_LOGO) && f1_ours(server)) {
		L.taken_key = keycode;
		if (L.phase == PH_PAUSED) {
			open_scroll(server, false);
		} else if (L.phase == PH_OPEN) {
			if (scroll_has_keys(server)) {
				focus_next(server);
			} else {
				desk_take_keys(server);
			}
			paint(server);
		}
		return true;
	}
	if (!scroll_has_keys(server) || (mods & (WLR_MODIFIER_LOGO | WLR_MODIFIER_CTRL
			| WLR_MODIFIER_ALT))) {
		return false;
	}
	enum btn b = BT_NONE;
	if (L.phase == PH_CERT) {
		if (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter || sym == XKB_KEY_Escape
			|| sym == XKB_KEY_space) {
			b = BT_CERT;
		}
	} else if (sym == XKB_KEY_Escape) {
		b = (mods & WLR_MODIFIER_SHIFT) ? BT_SKIP_ALL : BT_LATER;
	} else if (sym == XKB_KEY_Tab || sym == XKB_KEY_ISO_Left_Tab) {
		b = BT_SKIP;
	} else if (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) {
		b = BT_PRIMARY;
	}
	if (b == BT_NONE) {
		return false;
	}
	L.taken_key = keycode;
	do_button(server, b);
	return true;
}

static void lessons_keys_gone(struct desk_server *server)
{
	if (L.phase == PH_OPEN && L.anim == AN_NONE) {
		paint(server);
	}
}

static void lessons_screen_changed(struct desk_server *server)
{
	state_load();   /* (as soon as there is a screen: a first login is kept so at once) */
	if (L.phase == PH_OPEN || L.phase == PH_PAUSED || L.phase == PH_CERT) {
		desk_lessons_area_changed(server);
		paint(server);
	}
}

const struct desk_thing desk_thing_lessons = {
	.name = "lessons",
	.hand_down = lessons_hand_down,
	.hand_here = lessons_hand_here,
	.drag = lessons_drag,
	.release = lessons_release,
	.key = lessons_key,
	.keys_gone = lessons_keys_gone,
	.tick = lessons_tick,
	.say = lessons_say,
	.screen_changed = lessons_screen_changed,
};

/* ================================================================
 * From the desk
 * ================================================================ */

void desk_lessons_saw_action(struct desk_server *server, const struct tile_action *a, bool ok)
{
	if (L.phase == PH_OPEN && a) {
		step_check(server, a, ok, NULL);
	}
}

void desk_lessons_saw_window(struct desk_server *server, const char *app_id)
{
	/* a terminal opened before the scroll came counts for its first lesson */
	if (app_is_terminal(app_id)) {
		L.terminal_seen = true;
	}
	if (L.phase == PH_OPEN) {
		step_check(server, NULL, false, app_id ? app_id : "");
	}
}

void desk_lessons_saw(struct desk_server *server, enum desk_lesson_saw what)
{
	if (L.phase != PH_OPEN) {
		return;
	}
	if (what == LESSON_SAW_KEYS_SCROLL && L.cur == LS_KEYS) {
		L.keys_scroll_seen = true;
		step_check(server, NULL, false, NULL);
	} else if (what == LESSON_SAW_NOTE && L.cur == LS_PLACES) {
		L.steps |= 4u;
		step_check(server, NULL, false, NULL);
	}
}

void desk_lessons_reserve(const struct desk_server *server, struct wlr_box *area)
{
	(void)server;
	if (L.scroll.h <= 0) {
		return;
	}
	if (L.reserving == RESERVE_BOTTOM) {
		int bottom = (int)floor(L.scroll.y - 10 * L.u);
		if (area->y + area->height > bottom && bottom > area->y + 120) {
			area->height = bottom - area->y;
		}
	} else if (L.reserving == RESERVE_RIGHT) {
		int right = (int)floor(L.rolled.x - 8 * L.u);
		if (area->x + area->width > right && right > area->x + 200) {
			area->width = right - area->x;
		}
	}
}

void desk_lessons_replay(struct desk_server *server)
{
	state_load();
	hide_cert();
	if (L.phase == PH_CERT) {
		L.phase = PH_OFF;
	}
	L.anim = AN_NONE;
	/* a terminal opened earlier in this login counted for the first unroll
	 * only: a replay waits for one opened now */
	L.terminal_seen = false;
	open_scroll(server, true);
}

static void status(struct desk_server *server, FILE *out)
{
	static const char *const PH[] = { "off", "waiting", "open", "paused", "certificate" };
	fprintf(out, "{\"lessons\":\"%s\",\"lesson\":%d,\"title\":\"%s\",\"marks\":\"%s\","
		"\"steps\":%u,\"moving\":%s,\"menkyo\":\"%s\",\"keys\":%s}\n",
		PH[L.phase], L.cur + 1, L.cur < N_LESSONS ? LESSONS[L.cur].title : "", L.marks, L.steps,
		L.anim != AN_NONE ? "true" : "false", L.menkyo, scroll_has_keys(server) ? "true" : "false");
}

bool desk_lessons_ctl(struct desk_server *server, const char *args, FILE *out)
{
	state_load();
	while (*args == ' ') {
		args++;
	}
	if (!*args || !strcmp(args, "replay")) {
		desk_lessons_replay(server);
	} else if (!strcmp(args, "status")) {
		status(server, out);
		return true;
	} else if (!strcmp(args, "pause")) {
		if (L.phase != PH_OPEN) {
			fprintf(out, "error: the scroll is not open\n");
			return false;
		}
		do_button(server, BT_LATER);
	} else if (!strcmp(args, "resume")) {
		if (L.phase != PH_PAUSED && L.phase != PH_WAITING) {
			fprintf(out, "error: the scroll is not rolled up\n");
			return false;
		}
		open_scroll(server, false);
	} else if (!strcmp(args, "skip") || !strcmp(args, "skip-all") || !strcmp(args, "next")) {
		if (L.phase != PH_OPEN || L.anim != AN_NONE || L.stamped_this) {
			fprintf(out, "error: the scroll is not open and still\n");
			return false;
		}
		if (!strcmp(args, "next")) {
			struct shown s;
			shown_for(server, L.cur, &s);
			if (!s.primary) {
				fprintf(out, "error: this lesson waits to be done\n");
				return false;
			}
			do_button(server, BT_PRIMARY);
		} else {
			do_button(server, !strcmp(args, "skip") ? BT_SKIP : BT_SKIP_ALL);
		}
	} else if (!strcmp(args, "keys")) {
		/* as Super+F1 */
		if (L.phase == PH_OPEN) {
			desk_take_keys(server);
			paint(server);
		}
	} else if (!strcmp(args, "dismiss")) {
		/* the certificate rolled up, as a click on it */
		if (L.phase != PH_CERT || L.anim != AN_NONE) {
			fprintf(out, "error: no certificate is held up and still\n");
			return false;
		}
		do_button(server, BT_CERT);
	} else if (!strcmp(args, "certificate")) {
		if (!L.menkyo[0] || L.phase == PH_OPEN || L.phase == PH_CERT) {
			fprintf(out, "error: %s\n", L.menkyo[0] ? "a lesson is in hand"
				: "no menkyo has been given yet");
			return false;
		}
		desk_lessons_show_certificate(server);
	} else if (!strcmp(args, "finish")) {
		/* to the certificate at once: every lesson not yet sealed is marked
		 * skipped (略), so the menkyo says only what was really done */
		if (L.phase != PH_OPEN) {
			fprintf(out, "error: the scroll is not open\n");
			return false;
		}
		for (int i = 0; i < N_LESSONS; i++) {
			if (L.marks[i] == MK_NONE) {
				L.marks[i] = MK_SKIPPED;
			}
		}
		L.cur = N_LESSONS - 1;
		L.stamped_this = true;
		if (!L.menkyo[0]) {
			time_t t = time(NULL);
			struct tm tm;
			localtime_r(&t, &tm);
			strftime(L.menkyo, sizeof L.menkyo, "%Y-%m-%d", &tm);
		}
		/* as after the last lesson marked by hand: a beat while the certificate
		 * is made ready a piece at a time, then rolled up to it */
		L.anim = AN_HOLD;
		paint(server);
		warm_begin(server, WARM_CERT, 30);
		lessons_timer_arm(server, 650);
	} else {
		fprintf(out, "error: lessons [replay|status|pause|resume|skip|next|skip-all|keys|"
			"certificate|dismiss|finish]\n");
		return false;
	}
	status(server, out);
	return true;
}

bool desk_lessons_certificate_earned(char *day, size_t n)
{
	state_load();
	if (day && n) {
		char en[64], ja[96];
		if (L.menkyo[0]) {
			menkyo_dates(en, sizeof en, ja, sizeof ja);
			snprintf(day, n, "%s", en);
		} else {
			day[0] = '\0';
		}
	}
	return L.menkyo[0] != '\0';
}

void desk_lessons_draw_rolled_certificate(void *cairo_cr, double x, double y, double w, double h)
{
	cairo_t *cr = cairo_cr;
	double r = h / 2;
	/* a cylinder of washi lying along w, rods' ends showing, a cord round it */
	cairo_save(cr);
	cairo_pattern_t *g = cairo_pattern_create_linear(0, y, 0, y + h);
	const double *p = RONIN_NIGHT[INK_WASHI], *e = RONIN_NIGHT[INK_WASHI_EDGE];
	cairo_pattern_add_color_stop_rgb(g, 0.0, e[0] * 0.85, e[1] * 0.85, e[2] * 0.85);
	cairo_pattern_add_color_stop_rgb(g, 0.35, p[0], p[1], p[2]);
	cairo_pattern_add_color_stop_rgb(g, 1.0, e[0] * 0.75, e[1] * 0.75, e[2] * 0.75);
	cairo_rectangle(cr, x + r * 0.6, y, w - r * 1.2, h);
	cairo_set_source(cr, g);
	cairo_fill(cr);
	cairo_pattern_destroy(g);
	for (int k = 0; k < 2; k++) {
		double kx = k == 0 ? x : x + w - r * 0.6;
		rounded(cr, kx, y + h * 0.18, r * 0.6, h * 0.64, r * 0.18);
		lessons_ink(cr, INK_ROLLER, 1.0);
		cairo_fill(cr);
	}
	cairo_rectangle(cr, x + w * 0.42, y - 0.5, w * 0.035, h + 1);
	lessons_ink(cr, INK_SHU_DARK, 1.0);
	cairo_fill(cr);
	cairo_restore(cr);
}

void desk_lessons_show_certificate(struct desk_server *server)
{
	state_load();
	if (!L.menkyo[0]) {
		return;
	}
	if (L.phase == PH_OPEN || L.phase == PH_CERT || L.anim != AN_NONE) {
		return;   /* not over a lesson in hand */
	}
	L.cert_back = L.phase == PH_PAUSED ? PH_PAUSED : PH_OFF;
	hide_scroll();
	L.phase = PH_CERT;
	reserve_update(server);
	desk_take_keys(server);
	anim_begin(server, AN_CERT_IN, 0.62);
}

/* rr/themes: the desk in another theme -- every picture kept is in the old one's inks
 * (lessons_ink), so all of them are let go and the scroll drawn again */
void desk_lessons_theme_changed(struct desk_server *server)
{
	pics_drop();
	struct { cairo_surface_t **s; } kept[] = { { &g_washi[0].surf }, { &g_washi[1].surf },
		{ &g_base.surf }, { &g_slip.surf }, { &g_brush.surf }, { &g_cert_pic.surf } };
	for (size_t i = 0; i < sizeof kept / sizeof kept[0]; i++) {
		if (*kept[i].s) {
			cairo_surface_destroy(*kept[i].s);
			*kept[i].s = NULL;
		}
	}
	if (L.phase != PH_OFF) {
		paint(server);
	}
}

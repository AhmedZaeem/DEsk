/* Themes: the whole desk at a time of day, or of year (theme.c).
 *
 * A theme is a file, not code: <dir>/<id>/theme.ini, where <dir> is, the
 * first that has it,
 *   $DESK_THEME_PATH (colon separated; for trying one out),
 *   $XDG_DATA_HOME/desk/themes (~/.local/share/desk/themes: yours),
 *   $XDG_DATA_DIRS/desk/themes, and DEsk's own <datadir>/desk/themes.
 * docs/THEMES.md says what goes in one. shell.conf's `theme = <id>` picks
 * it; with no theme line the desk is Ronin Night's palette over whatever
 * desk_wood, desk_mat and ui_style say (the desk as it always was).
 *
 * One struct is what the drawing reads (desk_theme_now): the paper, the
 * inks, the seal's vermilion, the light through the window and the night,
 * the lock's hour and weather. It is swapped whole, never written in place,
 * so a thread drawing with it sees one theme or the other, not half of
 * each. */
#ifndef DESK_THEME_H
#define DESK_THEME_H

#include <stdbool.h>
#include <stddef.h>

#define DESK_THEME_ID 48
#define DESK_THEME_DEFAULT "ronin-night"
/* how long one theme takes to become another: the light (storm.h
 * DESK_STORM_LIGHT_S is the same), and a new wood coming in under the old */
#define DESK_THEME_CHANGE_S 1.2

struct desk_rgb {
	double r, g, b;
};

/* the lock's hour, and its weather: as it really is outside, or always one */
enum { DESK_THEME_REAL = -1 };
enum { DESK_THEME_SUN_MORNING = 0, DESK_THEME_SUN_NOON, DESK_THEME_SUN_DUSK,
	DESK_THEME_SUN_NIGHT };

struct desk_theme {
	char id[DESK_THEME_ID];      /* its folder's name: ronin-night */
	char name[64];               /* what it is called: Ronin Night */
	char name_ja[64];
	bool night;                  /* a scene at night (for whoever asks: GTK, the console) */
	char gtk[16];                /* "paper" or "ink": the GTK variant it wants (a hook:
	                              * desk-session and the GTK theme map it) */

	/* [Palette] */
	struct desk_rgb paper;       /* washi: every sheet's paper */
	struct desk_rgb ink;         /* printed: a sheet's heading */
	struct desk_rgb sumi;        /* brushed: the rule under a heading, the enso */
	struct desk_rgb accent;      /* the seal's shu, and the rule of the sheet with the keys */
	struct desk_rgb lacquer;     /* black urushi (the console's, for the console to read) */
	struct desk_rgb brass;       /* the plates and the fittings (likewise a hook) */
	struct desk_rgb glow;        /* an ember: the lock's lit letters */
	struct desk_rgb led;         /* the clock's lit segments (a red LED as made) */
	double notes;                /* how much colour the sticky-note pads have: 1 as
	                              * bought, 0 grey (Sumi's are nearly grey) */

	/* [Desk]: what it is made of, when the theme says (-1 / "": as shell.conf has it) */
	int wood, stain;             /* enum desk_wood, desk_stain */
	char mat[32];                /* a desk_mat preset, or #rrggbb */
	bool mat_tint;               /* and mat_colour over the preset's own */
	struct desk_rgb mat_colour;
	int style;                   /* ui_style: 0 desk, 1 redronin, -1 as shell.conf says */

	/* [Light]: the night over the desk and the window's light on it (storm.c) */
	double darkness;             /* against shell.conf's desk_night: 1 as it is, 0 day */
	struct desk_rgb shade;       /* the tint in the dark */
	struct desk_rgb lamp;        /* added in the lamp's pool */
	struct desk_rgb window;      /* the light through the shoji */
	double window_k;             /* how strong: 1 is Ronin Night's moon */
	bool day;                    /* the window's light is the sun's: there by day too */
	bool petals;                 /* props: a few sakura petals on the desk */
	bool snow;                   /* snow on the sill and the lattice, in the shadow */
	bool storm_off;              /* storm = no: no storm, no shoji, no cord (DEsk Classic) */

	/* [Lock] */
	int lock_sun;                /* DESK_THEME_REAL or DESK_THEME_SUN_* */
	int lock_weather;            /* DESK_THEME_REAL or DESK_WX_* (desk.h) */
	double lock_saturation;      /* 1 as traced, 0 grey */
	double lock_lamps;           /* the porch lamp and the lantern: 1 as their sensor
	                              * has them, 0 out (Yuki: the door by the moon) */
	double lock_moon;            /* the moon, 0 new .. 1 full; DESK_THEME_REAL as it is */
	bool lock_snow;              /* snow lying at the door, whatever the sky */

	/* [Fuzzel]: RRGGBBAA, as fuzzel has them; empty: made from the palette */
	char fz_background[10], fz_text[10], fz_match[10], fz_selection[10],
		fz_selection_text[10], fz_selection_match[10], fz_prompt[10], fz_placeholder[10],
		fz_input[10], fz_counter[10], fz_border[10];
};

/* Ronin Night, as the code has it: what a theme leaves out is this. */
void desk_theme_defaults(struct desk_theme *t);

/* "Ronin Night", "ronin_night", "RONIN-NIGHT": ronin-night. False for a name
 * that could not be a folder's (a slash, a dot first, empty). */
bool desk_theme_id_of(const char *name, char *id, size_t n);

/* Where its file is (the first directory that has it), or false. */
bool desk_theme_find(const char *id, char *path, size_t n);

/* Read a theme by id. Unknown, or unreadable: false, *t is Ronin Night and
 * why says so. Read but with lines that make no sense: true, those lines
 * left as Ronin Night's, and why says the first of them. why may be NULL. */
bool desk_theme_load(const char *name, struct desk_theme *t, char *why, size_t whyn);

/* The same from a file anywhere (the tests; desk-preview). */
bool desk_theme_load_file(const char *path, struct desk_theme *t, char *why, size_t whyn);

/* The themes there are, by id, each once (the first place's), sorted, at
 * most max; how many. */
int desk_theme_list(char ids[][DESK_THEME_ID], int max);

/* The theme the desk is drawn in now, and a number that changes when it does. */
const struct desk_theme *desk_theme_now(void);
void desk_theme_set(const struct desk_theme *t);
unsigned desk_theme_gen(void);
/* Whether one was asked for by name (shell.conf theme =): only then does it
 * say what the desk is made of and which ui_style it is in. */
bool desk_theme_explicit(void);
void desk_theme_set_explicit(bool on);

/* For the parts of the desk with palettes of their own (the Control Panel's cc_pal, the
 * study's tools, the dojo's lessons, the tanzaku): one of their Ronin Night colours moved
 * as far as the theme now is from Ronin Night in that part -- exactly the colour given
 * under Ronin Night, so each keeps its own tuning. Clamped to 0..1. */
enum desk_theme_part {
	DESK_THEME_PAPER, DESK_THEME_INK, DESK_THEME_SUMI, DESK_THEME_ACCENT,
	DESK_THEME_LACQUER, DESK_THEME_BRASS,
};
void desk_theme_shift(enum desk_theme_part part, const double in[3], double out[3]);
/* A colour's RRGGBBAA for fuzzel. */
void desk_theme_hex(struct desk_rgb c, double a, char out[10]);

/* $XDG_CONFIG_HOME/desk/theme/: written for the programs round the desk.
 *   fuzzel.ini  your desk/fuzzel.ini (or DEsk's own) included, and the
 *               theme's colours after it; give fuzzel --config this one
 *   theme.env   DESK_THEME=, DESK_THEME_GTK=, DESK_THEME_DARK=, and the
 *               palette as #rrggbb, for a shell to source (desk-session)
 * Only these files there are ever written; nobody's own fuzzel.ini is.
 * base_fuzzel: DEsk's own fuzzel.ini, or NULL. */
bool desk_theme_write_files(const struct desk_theme *t, const char *base_fuzzel);
/* That folder, made if it is not there; false with no home to put it in. */
bool desk_theme_dir(char *out, size_t n);
/* The theme last chosen (theme/chosen there): a theme's wood, mat and
 * style are written into shell.conf when it is chosen, and are shell.conf's
 * own after that, to change as you like. "" when none has been. */
void desk_theme_chosen(char *id, size_t n);
bool desk_theme_choose(const char *id);

#endif

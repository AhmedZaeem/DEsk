/* Themes: read from their files, and the one the desk is drawn in. See theme.h. */
#define _POSIX_C_SOURCE 200809L
#include "theme.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "desk.h"

/* ---- Ronin Night, as the code had it before there were themes ---- */

void desk_theme_defaults(struct desk_theme *t)
{
	memset(t, 0, sizeof *t);
	snprintf(t->id, sizeof t->id, "%s", DESK_THEME_DEFAULT);
	snprintf(t->name, sizeof t->name, "Ronin Night");
	snprintf(t->gtk, sizeof t->gtk, "paper");
	t->night = true;
	/* draw.c: paper_tile_make, the heading, sumi_rule, ronin_seal */
	t->paper = (struct desk_rgb){ 0.947, 0.933, 0.902 };
	t->ink = (struct desk_rgb){ 0.20, 0.16, 0.12 };
	t->sumi = (struct desk_rgb){ 0.11, 0.09, 0.08 };
	t->accent = (struct desk_rgb){ 0.78, 0.09, 0.08 };
	t->lacquer = (struct desk_rgb){ 0.039, 0.039, 0.051 };
	t->brass = (struct desk_rgb){ 0.69, 0.55, 0.34 };
	t->glow = (struct desk_rgb){ 1.0, 0.62, 0.20 };
	t->led = (struct desk_rgb){ 1.00, 0.22, 0.11 };   /* draw.c g_led_rgb, before */
	t->notes = 1.0;
	t->wood = t->stain = -1;
	t->style = -1;
	/* storm.glsl, before: the night, the lamp's pool, the moon */
	t->darkness = 1.0;
	t->shade = (struct desk_rgb){ 0.004, 0.007, 0.02 };
	t->lamp = (struct desk_rgb){ 0.05, 0.03, 0.012 };
	t->window = (struct desk_rgb){ 0.55, 0.68, 1.0 };
	t->window_k = 1.0;
	t->lock_sun = DESK_THEME_REAL;
	t->lock_weather = DESK_THEME_REAL;
	t->lock_saturation = 1.0;
	t->lock_lamps = 1.0;
	t->lock_moon = DESK_THEME_REAL;
}

bool desk_theme_id_of(const char *name, char *id, size_t n)
{
	if (!name || n < 2) {
		return false;
	}
	while (*name == ' ' || *name == '\t') {
		name++;
	}
	size_t k = 0;
	for (const char *p = name; *p && k + 1 < n; p++) {
		/* (a folder's name, and a word a shell can be given as it is:
		 * theme.env is sourced, so letters, digits and '-' only) */
		unsigned char c = (unsigned char)*p;
		if (c == ' ' || c == '_' || c == '-') {
			id[k++] = '-';
		} else if (isalnum(c) && c < 0x80) {
			id[k++] = (char)tolower(c);
		} else {
			return false;
		}
	}
	while (k > 0 && id[k - 1] == '-') {
		k--;
	}
	id[k] = '\0';
	return k > 0 && id[0] != '-';
}

/* ---- where they are ---- */

static int theme_dirs(char dirs[][512], int max)
{
	int n = 0;
	const char *tp = getenv("DESK_THEME_PATH");
	if (tp && *tp) {
		const char *p = tp;
		while (*p && n < max) {
			size_t len = strcspn(p, ":");
			if (len > 0 && len < 500) {
				snprintf(dirs[n++], 512, "%.*s", (int)len, p);
			}
			p += len + (p[len] == ':');
		}
	}
	const char *dh = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
	if (n < max && dh && *dh == '/') {
		snprintf(dirs[n++], 512, "%s/desk/themes", dh);
	} else if (n < max && home && *home) {
		snprintf(dirs[n++], 512, "%s/.local/share/desk/themes", home);
	}
	const char *dd = getenv("XDG_DATA_DIRS");
	if (!dd || !*dd) {
		dd = "/usr/local/share:/usr/share";
	}
	for (const char *p = dd; *p && n < max;) {
		size_t len = strcspn(p, ":");
		if (len > 0 && len < 480) {
			snprintf(dirs[n++], 512, "%.*s/desk/themes", (int)len, p);
		}
		p += len + (p[len] == ':');
	}
#ifdef DESK_DATADIR
	if (n < max) {
		snprintf(dirs[n++], 512, "%s/desk/themes", DESK_DATADIR);
	}
#endif
	return n;
}

bool desk_theme_find(const char *name, char *path, size_t n)
{
	char id[DESK_THEME_ID];
	if (!desk_theme_id_of(name, id, sizeof id)) {
		return false;
	}
	char dirs[16][512];
	int nd = theme_dirs(dirs, 16);
	for (int i = 0; i < nd; i++) {
		char p[1100];
		snprintf(p, sizeof p, "%.500s/%s/theme.ini", dirs[i], id);
		struct stat st;
		if (stat(p, &st) == 0 && S_ISREG(st.st_mode) && access(p, R_OK) == 0) {
			snprintf(path, n, "%s", p);
			return true;
		}
	}
	return false;
}

static int id_cmp(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

int desk_theme_list(char ids[][DESK_THEME_ID], int max)
{
	char dirs[16][512];
	int nd = theme_dirs(dirs, 16), n = 0;
	for (int i = 0; i < nd && n < max; i++) {
		DIR *d = opendir(dirs[i]);
		if (!d) {
			continue;
		}
		struct dirent *e;
		while ((e = readdir(d)) && n < max) {
			char id[DESK_THEME_ID];
			if (e->d_name[0] == '.' || !desk_theme_id_of(e->d_name, id, sizeof id)
				|| strcmp(id, e->d_name)) {
				continue;
			}
			char p[1100];
			snprintf(p, sizeof p, "%.500s/%.255s/theme.ini", dirs[i], e->d_name);
			if (access(p, R_OK) != 0) {
				continue;
			}
			bool have = false;
			for (int k = 0; k < n && !have; k++) {
				have = !strcmp(ids[k], id);
			}
			if (!have) {
				snprintf(ids[n++], DESK_THEME_ID, "%s", id);
			}
		}
		closedir(d);
	}
	qsort(ids, (size_t)n, DESK_THEME_ID, id_cmp);
	return n;
}

/* ---- reading one ---- */

struct rd {
	char *why;
	size_t whyn;
	bool bad;
	const char *path;
	int line;
};

static void say(struct rd *r, const char *fmt, ...)
{
	if (r->bad || !r->why || r->whyn == 0) {
		r->bad = true;
		return;
	}
	r->bad = true;
	char msg[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(msg, sizeof msg, fmt, ap);
	va_end(ap);
	snprintf(r->why, r->whyn, "%s:%d: %s", r->path, r->line, msg);
}

static bool yes_no(const char *v, bool *out)
{
	if (!strcasecmp(v, "yes") || !strcasecmp(v, "true") || !strcasecmp(v, "on") || !strcmp(v, "1")) {
		*out = true;
		return true;
	}
	if (!strcasecmp(v, "no") || !strcasecmp(v, "false") || !strcasecmp(v, "off") || !strcmp(v, "0")) {
		*out = false;
		return true;
	}
	return false;
}

/* #rrggbb, or three numbers 0..1 (for the dark tints, finer than 1/255) */
static bool colour_of(const char *v, struct desk_rgb *c)
{
	if (v[0] == '#') {
		if (strlen(v) != 7) {
			return false;
		}
		for (int i = 1; i < 7; i++) {
			if (!isxdigit((unsigned char)v[i])) {
				return false;
			}
		}
		unsigned x = (unsigned)strtoul(v + 1, NULL, 16);
		c->r = ((x >> 16) & 0xff) / 255.0;
		c->g = ((x >> 8) & 0xff) / 255.0;
		c->b = (x & 0xff) / 255.0;
		return true;
	}
	double a[3];
	const char *p = v;
	for (int i = 0; i < 3; i++) {
		char *end = NULL;
		errno = 0;
		a[i] = strtod(p, &end);
		if (end == p || errno || !(a[i] >= 0.0 && a[i] <= 1.0)) {   /* (and not NaN) */
			return false;
		}
		p = end;
		while (*p == ' ' || *p == '\t' || *p == ',') {
			p++;
		}
	}
	if (*p) {
		return false;
	}
	*c = (struct desk_rgb){ a[0], a[1], a[2] };
	return true;
}

static bool number_of(const char *v, double lo, double hi, double *out)
{
	char *end = NULL;
	errno = 0;
	double x = strtod(v, &end);
	if (end == v || *end || errno || !(x >= lo && x <= hi)) {   /* (and not NaN) */
		return false;
	}
	*out = x;
	return true;
}

/* RRGGBBAA, or RRGGBB (made opaque) */
static bool fz_of(const char *v, char out[10])
{
	if (v[0] == '#') {
		v++;
	}
	size_t len = strlen(v);
	if (len != 6 && len != 8) {
		return false;
	}
	for (size_t i = 0; i < len; i++) {
		if (!isxdigit((unsigned char)v[i])) {
			return false;
		}
	}
	snprintf(out, 10, "%s%s", v, len == 6 ? "ff" : "");
	for (int i = 0; out[i]; i++) {
		out[i] = (char)tolower((unsigned char)out[i]);
	}
	return true;
}

static void key_palette(struct rd *r, struct desk_theme *t, const char *k, const char *v)
{
	static const struct { const char *key; size_t off; } C[] = {
		{ "paper", offsetof(struct desk_theme, paper) },
		{ "ink", offsetof(struct desk_theme, ink) },
		{ "sumi", offsetof(struct desk_theme, sumi) },
		{ "accent", offsetof(struct desk_theme, accent) },
		{ "shu", offsetof(struct desk_theme, accent) },
		{ "lacquer", offsetof(struct desk_theme, lacquer) },
		{ "brass", offsetof(struct desk_theme, brass) },
		{ "glow", offsetof(struct desk_theme, glow) },
		{ "led", offsetof(struct desk_theme, led) },
	};
	if (!strcasecmp(k, "notes")) {
		if (!number_of(v, 0.0, 1.0, &t->notes)) {
			say(r, "notes is 0 to 1 (how much colour the pads have), not \"%s\"", v);
		}
		return;
	}
	for (size_t i = 0; i < sizeof C / sizeof C[0]; i++) {
		if (!strcasecmp(k, C[i].key)) {
			if (!colour_of(v, (struct desk_rgb *)((char *)t + C[i].off))) {
				say(r, "%s is #rrggbb or three numbers 0 to 1, not \"%s\"", k, v);
			}
			return;
		}
	}
	say(r, "no colour called %s in [Palette]", k);
}

static void key_desk(struct rd *r, struct desk_theme *t, const char *k, const char *v)
{
	if (!strcasecmp(k, "wood")) {
		if (!desk_wood_parse(v, &t->wood)) {
			say(r, "wood is walnut, oak, cherry, maple, ebony, negoro or hinoki, not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "stain")) {
		if (!desk_stain_parse(v, &t->stain)) {
			say(r, "stain is natural, honey, brown, dark or grey, not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "mat")) {
		struct desk_mat m;
		if (strcasecmp(v, "none") && !desk_mat_preset(v, &m)) {
			say(r, "mat is none, a mat's name or #rrggbb, not \"%s\"", v);
		} else {
			snprintf(t->mat, sizeof t->mat, "%s", v);
		}
	} else if (!strcasecmp(k, "mat_colour") || !strcasecmp(k, "mat_color")) {
		t->mat_tint = colour_of(v, &t->mat_colour);
		if (!t->mat_tint) {
			say(r, "mat_colour is #rrggbb, not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "style") || !strcasecmp(k, "ui_style")) {
		if (!strcasecmp(v, "redronin")) {
			t->style = 1;
		} else if (!strcasecmp(v, "desk")) {
			t->style = 0;
		} else {
			say(r, "style is desk or redronin, not \"%s\"", v);
		}
	} else {
		say(r, "no %s in [Desk]", k);
	}
}

static void key_light(struct rd *r, struct desk_theme *t, const char *k, const char *v)
{
	struct desk_rgb *c = !strcasecmp(k, "shade") ? &t->shade : !strcasecmp(k, "lamp") ? &t->lamp
		: !strcasecmp(k, "window") ? &t->window : NULL;
	bool *b = !strcasecmp(k, "petals") ? &t->petals : !strcasecmp(k, "snow") ? &t->snow
		: !strcasecmp(k, "day") ? &t->day : NULL;
	if (c) {
		if (!colour_of(v, c)) {
			say(r, "%s is #rrggbb or three numbers 0 to 1, not \"%s\"", k, v);
		}
	} else if (b) {
		if (!yes_no(v, b)) {
			say(r, "%s is yes or no, not \"%s\"", k, v);
		}
	} else if (!strcasecmp(k, "storm")) {
		bool on;
		if (!yes_no(v, &on)) {
			say(r, "storm is yes or no, not \"%s\"", v);
		} else {
			t->storm_off = !on;
		}
	} else if (!strcasecmp(k, "darkness")) {
		if (!number_of(v, 0.0, 2.0, &t->darkness)) {
			say(r, "darkness is 0 (day) to 2, not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "window_strength")) {
		if (!number_of(v, 0.0, 4.0, &t->window_k)) {
			say(r, "window_strength is 0 to 4, not \"%s\"", v);
		}
	} else {
		say(r, "no %s in [Light]", k);
	}
}

static void key_lock(struct rd *r, struct desk_theme *t, const char *k, const char *v)
{
	if (!strcasecmp(k, "sun")) {
		static const char *const S[] = { "morning", "noon", "dusk", "night" };
		t->lock_sun = -2;
		if (!strcasecmp(v, "real")) {
			t->lock_sun = DESK_THEME_REAL;
		}
		for (int i = 0; i < 4; i++) {
			if (!strcasecmp(v, S[i])) {
				t->lock_sun = i;
			}
		}
		if (t->lock_sun == -2) {
			t->lock_sun = DESK_THEME_REAL;
			say(r, "sun is real, morning, noon, dusk or night, not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "weather")) {
		static const char *const W[DESK_WX_N] = { "clear", "clouds", "overcast", "fog", "rain",
			"snow", "storm" };
		t->lock_weather = -2;
		if (!strcasecmp(v, "real")) {
			t->lock_weather = DESK_THEME_REAL;
		}
		for (int i = 0; i < DESK_WX_N; i++) {
			if (!strcasecmp(v, W[i])) {
				t->lock_weather = i;
			}
		}
		if (t->lock_weather == -2) {
			t->lock_weather = DESK_THEME_REAL;
			say(r, "weather is real, clear, clouds, overcast, fog, rain, snow or storm, not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "greeter_light") || !strcasecmp(k, "greeter_paper")
		|| !strcasecmp(k, "greeter_alert")) {
		/* (the login's colours: scripts/redronin-greeter.sh reads them) */
		struct desk_rgb c;
		if (!colour_of(v, &c)) {
			say(r, "%s is #rrggbb, not \"%s\"", k, v);
		}
	} else if (!strcasecmp(k, "saturation")) {
		if (!number_of(v, 0.0, 1.0, &t->lock_saturation)) {
			say(r, "saturation is 0 to 1, not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "lamps")) {
		if (!number_of(v, 0.0, 1.0, &t->lock_lamps)) {
			say(r, "lamps is 0 (out) to 1 (as their sensor has them), not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "moon")) {
		if (!strcasecmp(v, "real")) {
			t->lock_moon = DESK_THEME_REAL;
		} else if (!number_of(v, 0.0, 1.0, &t->lock_moon)) {
			say(r, "moon is real or 0 (new) to 1 (full), not \"%s\"", v);
		}
	} else if (!strcasecmp(k, "snow")) {
		if (!yes_no(v, &t->lock_snow)) {
			say(r, "snow is yes or no, not \"%s\"", v);
		}
	} else {
		say(r, "no %s in [Lock]", k);
	}
}

static void key_fuzzel(struct rd *r, struct desk_theme *t, const char *k, const char *v)
{
	static const struct { const char *key; size_t off; } F[] = {
		{ "background", offsetof(struct desk_theme, fz_background) },
		{ "text", offsetof(struct desk_theme, fz_text) },
		{ "match", offsetof(struct desk_theme, fz_match) },
		{ "selection", offsetof(struct desk_theme, fz_selection) },
		{ "selection-text", offsetof(struct desk_theme, fz_selection_text) },
		{ "selection-match", offsetof(struct desk_theme, fz_selection_match) },
		{ "prompt", offsetof(struct desk_theme, fz_prompt) },
		{ "placeholder", offsetof(struct desk_theme, fz_placeholder) },
		{ "input", offsetof(struct desk_theme, fz_input) },
		{ "counter", offsetof(struct desk_theme, fz_counter) },
		{ "border", offsetof(struct desk_theme, fz_border) },
	};
	for (size_t i = 0; i < sizeof F / sizeof F[0]; i++) {
		if (!strcasecmp(k, F[i].key)) {
			if (!fz_of(v, (char *)t + F[i].off)) {
				say(r, "%s is RRGGBBAA, not \"%s\"", k, v);
			}
			return;
		}
	}
	say(r, "no %s in [Fuzzel]", k);
}

static char *trim(char *s)
{
	while (*s == ' ' || *s == '\t') {
		s++;
	}
	size_t n = strlen(s);
	while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) {
		s[--n] = '\0';
	}
	return s;
}

#define THEME_FILE_MAX (64 * 1024)

bool desk_theme_load_file(const char *path, struct desk_theme *t, char *why, size_t whyn)
{
	desk_theme_defaults(t);
	if (why && whyn) {
		why[0] = '\0';
	}
	struct rd r = { why, whyn, false, path, 0 };
	FILE *f = fopen(path, "r");
	if (!f) {
		say(&r, "cannot be read (%s)", strerror(errno));
		return false;
	}
	struct stat st;
	if (fstat(fileno(f), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > THEME_FILE_MAX) {
		fclose(f);
		say(&r, "is not a theme file (not a file, or bigger than %d bytes)", THEME_FILE_MAX);
		return false;
	}
	enum { SEC_NONE, SEC_THEME, SEC_PALETTE, SEC_DESK, SEC_LIGHT, SEC_LOCK, SEC_FUZZEL, SEC_OTHER };
	int sec = SEC_NONE;
	char line[512];
	while (fgets(line, sizeof line, f)) {
		r.line++;
		if (!strchr(line, '\n') && !feof(f)) {
			/* a line longer than any a theme has: the rest of it let go */
			int c;
			while ((c = fgetc(f)) != EOF && c != '\n') {
			}
			say(&r, "a line too long to be one");
			continue;
		}
		char *s = trim(line);
		if (!*s || *s == '#' || *s == ';') {
			continue;
		}
		if (*s == '[') {
			char *e = strchr(s, ']');
			if (!e) {
				say(&r, "a section's name without its ]");
				sec = SEC_OTHER;
				continue;
			}
			*e = '\0';
			const char *n = s + 1;
			sec = !strcasecmp(n, "Theme") ? SEC_THEME : !strcasecmp(n, "Palette") ? SEC_PALETTE
				: !strcasecmp(n, "Desk") ? SEC_DESK : !strcasecmp(n, "Light") ? SEC_LIGHT
				: !strcasecmp(n, "Lock") ? SEC_LOCK : !strcasecmp(n, "Fuzzel") ? SEC_FUZZEL
				: SEC_OTHER;
			/* rr/term: [Terminal] is src/term.c's, read there */
			if (sec == SEC_OTHER && strcasecmp(n, "Terminal")) {
				say(&r, "no section called [%s]", n);
			}
			continue;
		}
		char *eq = strchr(s, '=');
		if (!eq) {
			say(&r, "not key = value");
			continue;
		}
		*eq = '\0';
		char *k = trim(s), *v = trim(eq + 1);
		/* a comment after the value */
		char *hash = strstr(v, " #");
		if (hash) {
			*hash = '\0';
			v = trim(v);
		}
		switch (sec) {
		case SEC_THEME:
			if (!strcasecmp(k, "Name")) {
				snprintf(t->name, sizeof t->name, "%s", v);
			} else if (!strcasecmp(k, "Name[ja]")) {
				snprintf(t->name_ja, sizeof t->name_ja, "%s", v);
			} else if (!strcasecmp(k, "Night")) {
				if (!yes_no(v, &t->night)) {
					say(&r, "Night is yes or no, not \"%s\"", v);
				}
			} else if (!strcasecmp(k, "Gtk")) {
				if (strcasecmp(v, "paper") && strcasecmp(v, "ink")) {
					say(&r, "Gtk is paper or ink, not \"%s\"", v);
				} else {
					snprintf(t->gtk, sizeof t->gtk, "%s", !strcasecmp(v, "ink") ? "ink" : "paper");
				}
			} else if (strncasecmp(k, "Name[", 5) && strcasecmp(k, "Comment")
				&& strncasecmp(k, "Comment[", 8) && strcasecmp(k, "Author")
				&& strcasecmp(k, "License")) {
				say(&r, "no %s in [Theme]", k);
			}
			break;
		case SEC_PALETTE:
			key_palette(&r, t, k, v);
			break;
		case SEC_DESK:
			key_desk(&r, t, k, v);
			break;
		case SEC_LIGHT:
			key_light(&r, t, k, v);
			break;
		case SEC_LOCK:
			key_lock(&r, t, k, v);
			break;
		case SEC_FUZZEL:
			key_fuzzel(&r, t, k, v);
			break;
		case SEC_OTHER:
			break;
		default:
			say(&r, "%s before any [section]", k);
			break;
		}
	}
	fclose(f);
	/* its id is its folder's */
	const char *end = strrchr(path, '/');
	if (end && end > path) {
		const char *start = end - 1;
		while (start > path && start[-1] != '/') {
			start--;
		}
		char folder[DESK_THEME_ID];
		snprintf(folder, sizeof folder, "%.*s", (int)(end - start), start);
		desk_theme_id_of(folder, t->id, sizeof t->id);
	}
	if (!t->name[0]) {
		snprintf(t->name, sizeof t->name, "%s", t->id);
	}
	return true;
}

bool desk_theme_load(const char *name, struct desk_theme *t, char *why, size_t whyn)
{
	char path[600];
	if (!desk_theme_find(name, path, sizeof path)) {
		desk_theme_defaults(t);
		if (why && whyn) {
			snprintf(why, whyn, "no theme called \"%s\" (looked in $DESK_THEME_PATH, "
				"$XDG_DATA_HOME/desk/themes, $XDG_DATA_DIRS/desk/themes)", name ? name : "");
		}
		return false;
	}
	if (!desk_theme_load_file(path, t, why, whyn)) {
		desk_theme_defaults(t);
		return false;
	}
	return true;
}

/* ---- the one drawn in ---- */

/* Each theme drawn in is a copy of its own that is never changed, nor let
 * go of, once it is set: a reader that holds desk_theme_now() for as long
 * as it likes -- a sheet being drawn on another thread, a trace -- never
 * sees one half copied over by the next. (Slots handed round in turn could
 * be written over under a reader slow enough.) A theme set again that is
 * the same as one kept already is that one, so going back and forth between
 * themes keeps no more than one copy of each. What that costs: a struct
 * desk_theme (some 720 bytes) for each distinct theme drawn in since the
 * desk started -- a theme's file edited by hand makes a new one each time
 * it is read changed -- and none of them is ever freed. */
static const struct desk_theme *_Atomic g_now;
static struct desk_theme **g_kept;
static size_t g_nkept;
static _Atomic unsigned g_gen = 1;
static _Atomic bool g_explicit;
static pthread_mutex_t g_set_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static struct desk_theme g_first;

static void first(void)
{
	desk_theme_defaults(&g_first);
	atomic_store(&g_now, &g_first);
}

const struct desk_theme *desk_theme_now(void)
{
	pthread_once(&g_once, first);
	return atomic_load(&g_now);
}

void desk_theme_set(const struct desk_theme *t)
{
	pthread_once(&g_once, first);
	pthread_mutex_lock(&g_set_lock);
	const struct desk_theme *use = NULL;
	if (memcmp(&g_first, t, sizeof *t) == 0) {
		use = &g_first;
	}
	for (size_t i = 0; !use && i < g_nkept; i++) {
		if (memcmp(g_kept[i], t, sizeof *t) == 0) {
			use = g_kept[i];
		}
	}
	if (!use) {
		struct desk_theme *c = malloc(sizeof *c);
		struct desk_theme **k = realloc(g_kept, (g_nkept + 1) * sizeof *k);
		if (k) {
			g_kept = k;
		}
		if (c && k) {
			memcpy(c, t, sizeof *c);
			g_kept[g_nkept++] = c;
			use = c;
		} else {
			free(c);   /* (out of memory: the theme stays as it was) */
		}
	}
	if (use) {
		atomic_store(&g_now, use);
		atomic_fetch_add(&g_gen, 1u);
	}
	pthread_mutex_unlock(&g_set_lock);
}

unsigned desk_theme_gen(void)
{
	return atomic_load(&g_gen);
}

bool desk_theme_explicit(void)
{
	return atomic_load(&g_explicit);
}

void desk_theme_set_explicit(bool on)
{
	atomic_store(&g_explicit, on);
}

/* ---- for the programs round the desk ---- */

static int to8(double v)
{
	v = !(v >= 0.0) ? 0.0 : v > 1.0 ? 1.0 : v;   /* (NaN: 0) */
	return (int)(v * 255.0 + 0.5);
}

void desk_theme_hex(struct desk_rgb c, double a, char out[10])
{
	snprintf(out, 10, "%02x%02x%02x%02x", to8(c.r), to8(c.g), to8(c.b), to8(a));
}

static struct desk_rgb mixc(struct desk_rgb a, struct desk_rgb b, double k)
{
	return (struct desk_rgb){ a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k };
}

static bool write_atomic(const char *path, const char *text)
{
	char tmp[700];
	snprintf(tmp, sizeof tmp, "%s.new", path);
	FILE *f = fopen(tmp, "w");
	if (!f) {
		return false;
	}
	bool ok = fputs(text, f) >= 0;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

bool desk_theme_dir(char *out, size_t n)
{
	char dir[512];
	const char *cfg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	if (cfg && *cfg == '/') {
		snprintf(dir, sizeof dir, "%s/desk", cfg);
	} else if (home && *home) {
		snprintf(dir, sizeof dir, "%s/.config/desk", home);
	} else {
		return false;
	}
	mkdir(dir, 0755);
	size_t dl = strlen(dir);
	snprintf(dir + dl, sizeof dir - dl, "/theme");
	if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
		return false;
	}
	return (size_t)snprintf(out, n, "%s", dir) < n;
}

void desk_theme_chosen(char *id, size_t n)
{
	char dir[512], path[600];
	id[0] = '\0';
	if (!desk_theme_dir(dir, sizeof dir)) {
		return;
	}
	snprintf(path, sizeof path, "%s/chosen", dir);
	FILE *f = fopen(path, "re");
	if (!f) {
		return;
	}
	char line[128];
	if (fgets(line, sizeof line, f) && !desk_theme_id_of(trim(line), id, n)) {
		id[0] = '\0';
	}
	fclose(f);
}

bool desk_theme_choose(const char *id)
{
	char dir[512], path[600], text[DESK_THEME_ID + 2];
	if (!desk_theme_dir(dir, sizeof dir)) {
		return false;
	}
	snprintf(path, sizeof path, "%s/chosen", dir);
	snprintf(text, sizeof text, "%s\n", id);
	return write_atomic(path, text);
}

bool desk_theme_write_files(const struct desk_theme *t, const char *base_fuzzel)
{
	char dir[512];
	if (!desk_theme_dir(dir, sizeof dir)) {
		return false;
	}
	size_t dl = strlen(dir) - strlen("/theme");

	/* fuzzel: the user's own desk/fuzzel.ini, else DEsk's, for the font and
	 * the shape; and the theme's colours over it */
	char own[600], text[4096];
	snprintf(own, sizeof own, "%.*s/fuzzel.ini", (int)dl, dir);
	const char *inc = access(own, R_OK) == 0 ? own
		: base_fuzzel && access(base_fuzzel, R_OK) == 0 ? base_fuzzel : NULL;
	char bg[10], tx[10], ma[10], se[10], st[10], sm[10], pr[10], ph[10], in[10], co[10], bo[10];
	struct desk_rgb faint = mixc(t->ink, t->paper, 0.45);
	desk_theme_hex(t->paper, 0.96, bg);
	desk_theme_hex(t->ink, 1.0, tx);
	desk_theme_hex(t->accent, 1.0, ma);
	desk_theme_hex(t->accent, 1.0, se);
	desk_theme_hex(t->paper, 1.0, st);
	desk_theme_hex(mixc(t->paper, (struct desk_rgb){ 1, 1, 1 }, 0.6), 1.0, sm);
	desk_theme_hex(t->accent, 1.0, pr);
	desk_theme_hex(faint, 1.0, ph);
	desk_theme_hex(t->ink, 1.0, in);
	desk_theme_hex(faint, 1.0, co);
	desk_theme_hex(mixc(t->sumi, t->accent, 0.35), 1.0, bo);
#define FZ(own_, made) ((own_)[0] ? (own_) : (made))
	int n = snprintf(text, sizeof text,
		"# Written by DEsk for the theme \"%s\" (%s): written again whenever the theme\n"
		"# changes, so edit desk/fuzzel.ini, not this. Give fuzzel --config this file.\n"
		"%s%s%s"
		"\n[colors]\n"
		"background=%s\ntext=%s\nmatch=%s\nselection=%s\nselection-text=%s\n"
		"selection-match=%s\nprompt=%s\nplaceholder=%s\ninput=%s\ncounter=%s\nborder=%s\n",
		t->name, t->id, inc ? "include=" : "# (no fuzzel.ini to include)", inc ? inc : "", "\n",
		FZ(t->fz_background, bg), FZ(t->fz_text, tx), FZ(t->fz_match, ma),
		FZ(t->fz_selection, se), FZ(t->fz_selection_text, st), FZ(t->fz_selection_match, sm),
		FZ(t->fz_prompt, pr), FZ(t->fz_placeholder, ph), FZ(t->fz_input, in),
		FZ(t->fz_counter, co), FZ(t->fz_border, bo));
#undef FZ
	char path[600];
	snprintf(path, sizeof path, "%s/fuzzel.ini", dir);
	bool ok = n > 0 && (size_t)n < sizeof text && write_atomic(path, text);

	/* for a shell: desk-session sources it before the desk starts (the GTK
	 * variant is wanted before any program is) */
	char pa[10], ik[10], ac[10], la[10], br[10];
	desk_theme_hex(t->paper, 1.0, pa);
	desk_theme_hex(t->ink, 1.0, ik);
	desk_theme_hex(t->accent, 1.0, ac);
	desk_theme_hex(t->lacquer, 1.0, la);
	desk_theme_hex(t->brass, 1.0, br);
	n = snprintf(text, sizeof text,
		"# Written by DEsk: the theme the desk is in. Written again when it changes.\n"
		"DESK_THEME='%s'\nDESK_THEME_GTK='%s'\nDESK_THEME_DARK=%d\nDESK_THEME_NIGHT=%d\n"
		"DESK_THEME_PAPER='#%.6s'\nDESK_THEME_INK='#%.6s'\nDESK_THEME_ACCENT='#%.6s'\n"
		"DESK_THEME_LACQUER='#%.6s'\nDESK_THEME_BRASS='#%.6s'\n",
		t->id, t->gtk, !strcmp(t->gtk, "ink"), t->night ? 1 : 0, pa, ik, ac, la, br);
	snprintf(path, sizeof path, "%s/theme.env", dir);
	ok = n > 0 && (size_t)n < sizeof text && write_atomic(path, text) && ok;
	return ok;
}

/* ---- the parts with palettes of their own (rr/integrate) ---- */
static const struct desk_rgb *theme_part(const struct desk_theme *t, enum desk_theme_part p)
{
	switch (p) {
	case DESK_THEME_PAPER: return &t->paper;
	case DESK_THEME_INK: return &t->ink;
	case DESK_THEME_SUMI: return &t->sumi;
	case DESK_THEME_ACCENT: return &t->accent;
	case DESK_THEME_LACQUER: return &t->lacquer;
	case DESK_THEME_BRASS: return &t->brass;
	}
	return &t->paper;
}

static struct desk_theme shift_rn;   /* Ronin Night as the code has it */
static pthread_once_t shift_once = PTHREAD_ONCE_INIT;
static void shift_rn_init(void)
{
	desk_theme_defaults(&shift_rn);
}

void desk_theme_shift(enum desk_theme_part part, const double in[3], double out[3])
{
	pthread_once(&shift_once, shift_rn_init);   /* (drawing threads ask too) */
	const struct desk_rgb *now = theme_part(desk_theme_now(), part), *was = theme_part(&shift_rn, part);
	double d[3] = { now->r - was->r, now->g - was->g, now->b - was->b };
	for (int i = 0; i < 3; i++) {
		double v = in[i] + d[i];
		out[i] = d[i] == 0.0 ? in[i] : v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v;
	}
}

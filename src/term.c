/* rr/term: the terminal's colours, font and settings (include/term.h,
 * docs/TERMINAL.md). The box round it is src/thing-terminal.c. */

#define _GNU_SOURCE
#include "term.h"

#include <ctype.h>
#include <dirent.h>
#include <fontconfig/fontconfig.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---- shell.conf ---- */

static int g_style = DESK_TERM_DESK;
static bool g_theme = true;

void desk_term_conf_reset(void)
{
	g_style = DESK_TERM_DESK;
	g_theme = true;
}

bool desk_term_conf_key(const char *key, const char *val, char *why, size_t whyn)
{
	if (why && whyn) {
		why[0] = '\0';
	}
	if (!strcmp(key, "terminal_style")) {
		if (!strcasecmp(val, "desk")) {
			g_style = DESK_TERM_DESK;
		} else if (!strcasecmp(val, "plain") || !strcasecmp(val, "paper")) {
			g_style = DESK_TERM_PLAIN;
		} else if (why) {
			snprintf(why, whyn, "terminal_style is desk or plain, not \"%s\"", val);
		}
		return true;
	}
	if (!strcmp(key, "terminal_theme")) {
		if (!strcasecmp(val, "yes") || !strcasecmp(val, "on") || !strcasecmp(val, "true")) {
			g_theme = true;
		} else if (!strcasecmp(val, "no") || !strcasecmp(val, "off") || !strcasecmp(val, "false")) {
			g_theme = false;
		} else if (why) {
			snprintf(why, whyn, "terminal_theme is yes or no, not \"%s\"", val);
		}
		return true;
	}
	return false;
}

enum desk_term_style desk_term_style(void)
{
	return g_style;
}

bool desk_term_theme_on(void)
{
	return g_theme;
}

bool desk_term_is_terminal(const char *id)
{
	if (!id || !*id) {
		return false;
	}
	/* a reverse-DNS id by its last part: org.wezfurlong.wezterm, org.gnome.Console */
	static const char *const exact[] = {
		"kitty", "foot", "footclient", "alacritty", "Alacritty", "wezterm",
		"org.wezfurlong.wezterm", "gnome-terminal", "gnome-terminal-server",
		"org.gnome.Terminal", "kgx", "org.gnome.Console", "org.gnome.Ptyxis", "ptyxis",
		"com.mitchellh.ghostty", "ghostty", "konsole", "org.kde.konsole", "xterm", "XTerm",
		"st", "st-256color", NULL,
	};
	for (const char *const *e = exact; *e; e++) {
		if (!strcmp(id, *e)) {
			return true;
		}
	}
	/* kitty --class kitty-float, foot --app-id foot-scratch: the desk's own binds do */
	static const char *const family[] = { "kitty-", "foot-", "alacritty-", "wezterm-", NULL };
	for (const char *const *f = family; *f; f++) {
		if (!strncmp(id, *f, strlen(*f))) {
			return true;
		}
	}
	return false;
}

/* ---- colour ---- */

static double lin(double c)
{
	return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static double lum(struct desk_rgb c)
{
	return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b);
}

double desk_term_contrast(struct desk_rgb a, struct desk_rgb b)
{
	double la = lum(a), lb = lum(b);
	return la > lb ? (la + 0.05) / (lb + 0.05) : (lb + 0.05) / (la + 0.05);
}

static struct desk_rgb mix(struct desk_rgb a, struct desk_rgb b, double k)
{
	return (struct desk_rgb){ a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k };
}

/* c, or c taken toward to until it reads at least this well on bg */
static struct desk_rgb readable(struct desk_rgb c, struct desk_rgb bg, struct desk_rgb to,
	double ratio)
{
	for (double k = 0.0; k <= 1.0001; k += 0.02) {
		struct desk_rgb m = mix(c, to, k);
		if (desk_term_contrast(m, bg) >= ratio) {
			return m;
		}
	}
	return to;
}

static bool hex_of(const char *v, struct desk_rgb *c)
{
	if (*v == '#') {
		v++;
	}
	if (strlen(v) < 6) {
		return false;
	}
	unsigned x[3];
	for (int i = 0; i < 3; i++) {
		char b[3] = { v[i * 2], v[i * 2 + 1], 0 };
		if (!isxdigit((unsigned char)b[0]) || !isxdigit((unsigned char)b[1])) {
			return false;
		}
		x[i] = (unsigned)strtoul(b, NULL, 16);
	}
	if (v[6] && !isspace((unsigned char)v[6]) && v[6] != '#') {
		return false;
	}
	*c = (struct desk_rgb){ x[0] / 255.0, x[1] / 255.0, x[2] / 255.0 };
	return true;
}

static void hex(struct desk_rgb c, char out[8])
{
	int v[3] = { (int)lround(fmin(fmax(c.r, 0), 1) * 255), (int)lround(fmin(fmax(c.g, 0), 1) * 255),
		(int)lround(fmin(fmax(c.b, 0), 1) * 255) };
	snprintf(out, 8, "#%02x%02x%02x", v[0], v[1], v[2]);
}

/* What a theme with no [Terminal] gets, before it is made to read on its own background:
 * Ronin Night's set on lacquer, Dojo Morning's on paper (themes/desk/.../theme.ini). */
static const char *const base_dark[16] = {
	"#2f2728", "#e66e55", "#739d5c", "#ba8936", "#6e91d9", "#bb7ead", "#449ea8", "#cabfc0",
	"#887f7f", "#ff9276", "#8ebd74", "#dca74c", "#88afff", "#de9acf", "#5bbec9", "#e8e0d2",
};
static const char *const base_light[16] = {
	"#2b231b", "#bc3c23", "#517326", "#965c00", "#4168b1", "#96537e", "#00757f", "#726d66",
	"#646059", "#a51000", "#385c00", "#7f4200", "#274f9d", "#7f3868", "#005b66", "#e0dad3",
};

/* the theme's file's [Terminal], over what is already in out; set[] says which were there */
enum { K_BG, K_FG, K_CURSOR, K_CURSOR_TEXT, K_SEL_BG, K_SEL_FG, K_URL, K_ANSI, K_N = K_ANSI + 16 };

static struct desk_rgb *slot(struct desk_term_colours *o, int k)
{
	switch (k) {
	case K_BG: return &o->background;
	case K_FG: return &o->foreground;
	case K_CURSOR: return &o->cursor;
	case K_CURSOR_TEXT: return &o->cursor_text;
	case K_SEL_BG: return &o->selection_bg;
	case K_SEL_FG: return &o->selection_fg;
	case K_URL: return &o->url;
	default: return &o->ansi[k - K_ANSI];
	}
}

static int key_index(const char *k)
{
	static const char *const names[] = { "background", "foreground", "cursor", "cursor_text",
		"selection_background", "selection_foreground", "url" };
	for (int i = 0; i < K_ANSI; i++) {
		if (!strcasecmp(k, names[i])) {
			return i;
		}
	}
	if (!strncasecmp(k, "color", 5) && isdigit((unsigned char)k[5])) {
		int n = atoi(k + 5);
		if (n >= 0 && n < 16) {
			return K_ANSI + n;
		}
	}
	return -1;
}

static char *trim(char *s)
{
	while (isspace((unsigned char)*s)) {
		s++;
	}
	char *e = s + strlen(s);
	while (e > s && isspace((unsigned char)e[-1])) {
		*--e = '\0';
	}
	return s;
}

static void read_section(const struct desk_theme *t, struct desk_term_colours *o, bool set[K_N],
	bool *dark_set)
{
	char path[1024];
	if (!t->id[0] || !desk_theme_find(t->id, path, sizeof path)) {
		return;
	}
	FILE *f = fopen(path, "re");
	if (!f) {
		return;
	}
	char line[512];
	bool in = false;
	while (fgets(line, sizeof line, f)) {
		char *s = trim(line);
		if (*s == '[') {
			in = !strncasecmp(s, "[Terminal]", 10);
			continue;
		}
		char *eq = strchr(s, '=');
		if (!in || !eq || *s == '#' || *s == ';') {
			continue;
		}
		*eq = '\0';
		char *k = trim(s), *v = trim(eq + 1);
		char *hash = strstr(v, " #");   /* (a comment after the value) */
		if (hash) {
			*hash = '\0';
			v = trim(v);
		}
		int i = key_index(k);
		if (i >= 0) {
			set[i] = hex_of(v, slot(o, i)) || set[i];
		} else if (!strcasecmp(k, "dark")) {
			o->dark = !strcasecmp(v, "yes") || !strcasecmp(v, "true");
			*dark_set = true;
		} else if (!strcasecmp(k, "opacity")) {
			double a = atof(v);
			o->opacity = a < 0.85 ? 0.85 : a > 1.0 ? 1.0 : a;
		}
	}
	fclose(f);
}

void desk_term_colours(const struct desk_theme *t, struct desk_term_colours *o)
{
	memset(o, 0, sizeof *o);
	o->opacity = 1.0;
	bool set[K_N] = { false }, dark_set = false;
	read_section(t, o, set, &dark_set);
	if (!dark_set) {
		o->dark = !strcmp(t->gtk, "ink") || t->night;
	}
	bool dk = o->dark;
	if (!set[K_BG]) {
		o->background = dk ? mix(t->lacquer, t->paper, 0.035) : t->paper;
	}
	if (!set[K_FG]) {
		o->foreground = dk ? mix(t->paper, (struct desk_rgb){ 1, 1, 1 }, 0.2) : t->ink;
	}
	struct desk_rgb bg = o->background, fg = o->foreground;
	for (int i = 0; i < 16; i++) {
		if (!set[K_ANSI + i]) {
			hex_of((dk ? base_dark : base_light)[i], &o->ansi[i]);
		}
	}
	if (!set[K_CURSOR]) {
		o->cursor = dk ? o->ansi[1] : t->accent;
	}
	if (!set[K_CURSOR_TEXT]) {
		o->cursor_text = bg;
	}
	if (!set[K_SEL_BG]) {
		o->selection_bg = mix(bg, dk ? o->ansi[1] : t->accent, dk ? 0.30 : 0.16);
	}
	if (!set[K_SEL_FG]) {
		o->selection_fg = fg;
	}
	if (!set[K_URL]) {
		o->url = o->ansi[dk ? 12 : 4];
	}

	/* and readable, whatever the file said */
	o->foreground = fg = readable(fg, bg, dk ? (struct desk_rgb){ 1, 1, 1 } : (struct desk_rgb){ 0, 0, 0 }, 7.0);
	for (int i = 0; i < 16; i++) {
		/* the colour that is the background's own (black on lacquer, white on paper) is
		 * for backgrounds, not text */
		/* the colour that is the background's own (black on lacquer, white on paper) is
		 * mostly a background, but text is printed in it too: 3:1, the rest 4.5:1 */
		bool own = (dk && i == 0) || (!dk && i == 15);
		o->ansi[i] = readable(o->ansi[i], bg, fg, own ? 3.0 : 4.5);
	}
	o->url = readable(o->url, bg, fg, 4.5);
	o->cursor = readable(o->cursor, bg, fg, 3.0);
	o->cursor_text = readable(o->cursor_text, o->cursor, dk ? bg : (struct desk_rgb){ 1, 1, 1 }, 4.5);
	o->selection_fg = readable(o->selection_fg, o->selection_bg, fg, 4.5);
	if (desk_term_contrast(o->selection_fg, o->selection_bg) < 4.5) {
		o->selection_bg = mix(bg, t->accent, 0.10);
		o->selection_fg = fg;
	}
}

/* ---- fonts ---- */

static bool installed(const char *family)
{
	FcPattern *p = FcPatternBuild(NULL, FC_FAMILY, FcTypeString, (const FcChar8 *)family, (char *)NULL);
	FcObjectSet *os = FcObjectSetBuild(FC_FAMILY, (char *)NULL);
	FcFontSet *fs = p && os ? FcFontList(NULL, p, os) : NULL;
	bool there = fs && fs->nfont > 0;
	if (fs) {
		FcFontSetDestroy(fs);
	}
	if (os) {
		FcObjectSetDestroy(os);
	}
	if (p) {
		FcPatternDestroy(p);
	}
	return there;
}

void desk_term_fonts(char *mono, size_t mn, char *cjk, size_t cn)
{
	static const char *const monos[] = {
		"JetBrains Mono", "JetBrainsMono Nerd Font Mono", "JetBrainsMono NFM", "IBM Plex Mono",
		"Source Code Pro", "Noto Sans Mono", "DejaVu Sans Mono", NULL,
	};
	static const char *const cjks[] = {
		"Noto Sans Mono CJK JP", "Noto Sans CJK JP", "Source Han Mono", "Sarasa Mono J",
		"IPAGothic", "Noto Sans Mono CJK SC", NULL,
	};
	/* asked of fontconfig once a run, not at every reading of shell.conf (a font installed
	 * since is taken at the next start) */
	static char got_mono[128], got_cjk[128];
	static bool asked;
	if (!asked) {
		FcInit();
		snprintf(got_mono, sizeof got_mono, "monospace");
		for (const char *const *m = monos; *m; m++) {
			if (installed(*m)) {
				snprintf(got_mono, sizeof got_mono, "%s", *m);
				break;
			}
		}
		for (const char *const *c = cjks; *c; c++) {
			if (installed(*c)) {
				snprintf(got_cjk, sizeof got_cjk, "%s", *c);
				break;
			}
		}
		asked = true;
	}
	snprintf(mono, mn, "%s", got_mono);
	snprintf(cjk, cn, "%s", got_cjk);
}

/* ---- kitty's files ---- */

static char g_conf[600];

const char *desk_term_kitty_conf(void)
{
	return g_theme && g_conf[0] && access(g_conf, R_OK) == 0 ? g_conf : NULL;
}

/* written only if it says something new: kitty is told only then */
static bool write_if_new(const char *path, const char *text)
{
	FILE *f = fopen(path, "re");
	if (f) {
		static char was[16384];
		size_t n = fread(was, 1, sizeof was - 1, f);
		was[n] = '\0';
		fclose(f);
		if (!strcmp(was, text)) {
			return false;
		}
	}
	char tmp[700];
	snprintf(tmp, sizeof tmp, "%s.new", path);
	f = fopen(tmp, "w");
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

bool desk_term_write_kitty(const struct desk_theme *t)
{
	char dir[512];
	if (!desk_theme_dir(dir, sizeof dir)) {
		g_conf[0] = '\0';
		return false;
	}
	snprintf(g_conf, sizeof g_conf, "%s/kitty.conf", dir);
	if (!g_theme) {
		return false;   /* (what is there stays, unread: desk-terminal goes by DESK_KITTY_CONF) */
	}
	struct desk_term_colours c;
	desk_term_colours(t, &c);
	char mono[128], cjk[128];
	desk_term_fonts(mono, sizeof mono, cjk, sizeof cjk);

	/* the look: before the user's own kitty.conf, which has the last word on it */
	char text[8192];
	int n = snprintf(text, sizeof text,
		"# Written by DEsk (rr/term): how a terminal looks on the desk, read BEFORE your own\n"
		"# kitty.conf, so anything set there wins. desk-terminal gives kitty this file, yours,\n"
		"# then kitty.conf here. Written again with the theme; edit your own, not this.\n"
		"font_family %s\n"
		"bold_font auto\nitalic_font auto\nbold_italic_font auto\n"
		"font_size 11.0\n"
		"modify_font cell_height 112%%\n"
		"%s%s%s"
		"window_padding_width 6 10\n"
		"placement_strategy top-left\n"
		"cursor_shape block\n"
		"cursor_blink_interval 0\n"
		"%s"
		"enable_audio_bell no\n"
		"visual_bell_duration 0\n"
		"tab_bar_edge top\n"
		"tab_bar_min_tabs 2\n"
		"tab_bar_style separator\n"
		"tab_separator \"\"\n"
		"tab_bar_margin_width 6\n"
		"tab_title_template \"  {index}  {title}  \"\n"
		"active_tab_font_style bold\n"
		"inactive_tab_font_style normal\n",
		mono,
		cjk[0] ? "symbol_map U+3000-U+30FF,U+3400-U+4DBF,U+4E00-U+9FFF,U+F900-U+FAFF,U+FF00-U+FFEF " : "",
		cjk, cjk[0] ? "\n" : "",
		g_style == DESK_TERM_DESK ? "hide_window_decorations yes\n" : "");
	char look[600];
	snprintf(look, sizeof look, "%s/kitty-look.conf", dir);
	bool fresh = n > 0 && (size_t)n < sizeof text && write_if_new(look, text);

	/* the colours: after it, the theme's */
	char bg[8], fg[8], cu[8], ct[8], sb[8], sf[8], ur[8], an[16][8], tb[8], ac[8], dim[8];
	hex(c.background, bg);
	hex(c.foreground, fg);
	hex(c.cursor, cu);
	hex(c.cursor_text, ct);
	hex(c.selection_bg, sb);
	hex(c.selection_fg, sf);
	hex(c.url, ur);
	for (int i = 0; i < 16; i++) {
		hex(c.ansi[i], an[i]);
	}
	/* the tab bar: a strip a shade into the box, the tab in front the screen's own */
	hex(mix(c.background, c.dark ? t->lacquer : t->ink, c.dark ? 0.55 : 0.07), tb);
	hex(c.dark ? c.ansi[1] : t->accent, ac);
	hex(c.ansi[8], dim);
	n = snprintf(text, sizeof text,
		"# Written by DEsk (rr/term) for the theme \"%s\" (%s): read AFTER your own kitty.conf,\n"
		"# so the desk's theme is what a terminal is in. Written again when the theme\n"
		"# changes, and kitty told to read it (terminal_theme = no in shell.conf: never).\n"
		"foreground %s\nbackground %s\nbackground_opacity %.2f\n"
		"cursor %s\ncursor_text_color %s\n"
		"selection_foreground %s\nselection_background %s\n"
		"url_color %s\nurl_style curly\n"
		"active_border_color %s\ninactive_border_color %s\nbell_border_color %s\n"
		"tab_bar_background %s\nactive_tab_background %s\nactive_tab_foreground %s\n"
		"inactive_tab_background %s\ninactive_tab_foreground %s\n"
		"mark1_background %s\nmark1_foreground %s\n",
		t->name, t->id, fg, bg, c.opacity, cu, ct, sf, sb, ur, ac, dim, an[1], tb, bg, fg, tb,
		dim, an[4], bg);
	for (int i = 0; i < 16 && n > 0 && (size_t)n < sizeof text; i++) {
		n += snprintf(text + n, sizeof text - n, "color%d %s\n", i, an[i]);
	}
	fresh = (n > 0 && (size_t)n < sizeof text && write_if_new(g_conf, text)) || fresh;
	return fresh;
}

int desk_term_tell_kitty(void)
{
	if (!g_theme || !g_conf[0]) {
		return 0;
	}
	DIR *d = opendir("/proc");
	if (!d) {
		return 0;
	}
	char eq[640];
	snprintf(eq, sizeof eq, "--config=%s", g_conf);
	int told = 0;
	uid_t me = getuid();
	struct dirent *e;
	while ((e = readdir(d))) {
		if (!isdigit((unsigned char)e->d_name[0])) {
			continue;
		}
		char p[300];
		struct stat st;
		snprintf(p, sizeof p, "/proc/%s", e->d_name);
		if (stat(p, &st) != 0 || st.st_uid != me) {
			continue;
		}
		snprintf(p, sizeof p, "/proc/%s/comm", e->d_name);
		FILE *f = fopen(p, "re");
		char comm[64] = "";
		if (!f) {
			continue;
		}
		bool got = fgets(comm, sizeof comm, f) != NULL;
		fclose(f);
		if (!got || strcmp(trim(comm), "kitty")) {
			continue;
		}
		snprintf(p, sizeof p, "/proc/%s/cmdline", e->d_name);
		f = fopen(p, "re");
		if (!f) {
			continue;
		}
		static char cmd[8192];
		size_t n = fread(cmd, 1, sizeof cmd - 1, f);
		fclose(f);
		cmd[n] = '\0';
		bool ours = false;
		for (size_t i = 0; i < n; i += strlen(cmd + i) + 1) {
			if (!strcmp(cmd + i, g_conf) || !strcmp(cmd + i, eq)) {
				ours = true;
				break;
			}
		}
		pid_t pid = (pid_t)atoi(e->d_name);
		if (ours && pid > 1 && kill(pid, SIGUSR1) == 0) {
			told++;
		}
	}
	closedir(d);
	return told;
}

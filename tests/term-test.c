/* rr/term: kitty's files for each of DEsk's themes, and their colours readable
 * (include/term.h). meson test term.
 *
 * With DESK_TERM_OUT set, each theme's two files are left in DESK_TERM_OUT/<id>/
 * for tests/redronin/term-host.sh to give a real kitty. */
#include "term.h"
#include "theme.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static const char *const OWN[] = { "ronin-night", "dojo-morning", "sakura", "yuki", "sumi",
	"desk-classic" };

/* every line a comment, or "key value" with a key kitty has and, for a colour, a colour */
static void parse(const char *path, const char *id)
{
	static const char *const keys[] = {
		"font_family", "bold_font", "italic_font", "bold_italic_font", "font_size", "modify_font",
		"symbol_map", "window_padding_width", "placement_strategy", "cursor_shape",
		"cursor_blink_interval", "hide_window_decorations", "enable_audio_bell",
		"visual_bell_duration", "tab_bar_edge", "tab_bar_min_tabs", "tab_bar_style",
		"tab_separator", "tab_bar_margin_width", "tab_title_template", "active_tab_font_style",
		"inactive_tab_font_style", "background_opacity", "url_style",
		NULL,
	};
	static const char *const colours[] = {
		"foreground", "background", "cursor", "cursor_text_color", "selection_foreground",
		"selection_background", "url_color", "active_border_color", "inactive_border_color",
		"bell_border_color", "tab_bar_background", "active_tab_background",
		"active_tab_foreground", "inactive_tab_background", "inactive_tab_foreground",
		"mark1_background", "mark1_foreground", NULL,
	};
	FILE *f = fopen(path, "r");
	CHECK(f, "%s: %s not written", id, path);
	if (!f) {
		return;
	}
	char line[1024];
	int n = 0, ln = 0;
	while (fgets(line, sizeof line, f)) {
		ln++;
		line[strcspn(line, "\n")] = '\0';
		if (!line[0] || line[0] == '#') {
			continue;
		}
		char *sp = strchr(line, ' ');
		CHECK(sp && sp[1], "%s: %s:%d has no value: %s", id, path, ln, line);
		if (!sp) {
			continue;
		}
		*sp = '\0';
		const char *v = sp + 1;
		bool known = false, colour = !strncmp(line, "color", 5) && isdigit((unsigned char)line[5])
			&& atoi(line + 5) < 16;
		for (int i = 0; keys[i]; i++) {
			known = known || !strcmp(line, keys[i]);
		}
		for (int i = 0; colours[i]; i++) {
			colour = colour || !strcmp(line, colours[i]);
		}
		CHECK(known || colour, "%s: %s:%d: no setting %s in kitty", id, path, ln, line);
		if (colour) {
			bool ok = v[0] == '#' && strlen(v) == 7;
			for (int i = 1; ok && i < 7; i++) {
				ok = isxdigit((unsigned char)v[i]);
			}
			CHECK(ok, "%s: %s:%d: %s is not #rrggbb: %s", id, path, ln, line, v);
		}
		n++;
	}
	fclose(f);
	CHECK(n > 10, "%s: %s says almost nothing", id, path);
}

static double dist(struct desk_rgb a, struct desk_rgb b)
{
	return sqrt((a.r - b.r) * (a.r - b.r) + (a.g - b.g) * (a.g - b.g) + (a.b - b.b) * (a.b - b.b));
}

int main(void)
{
	const char *src = getenv("DESK_THEMES_SRC");
	if (!src) {
		printf("DESK_THEMES_SRC is not set\n");
		return 1;
	}
	char tmp[] = "/tmp/desk-term-test-XXXXXX";
	if (!mkdtemp(tmp)) {
		return 1;
	}
	setenv("DESK_THEME_PATH", src, 1);
	setenv("XDG_DATA_HOME", tmp, 1);
	setenv("XDG_DATA_DIRS", tmp, 1);
	setenv("XDG_CONFIG_HOME", tmp, 1);   /* (nobody's own kitty, nor desk) */
	const char *keep = getenv("DESK_TERM_OUT");

	/* shell.conf's two keys */
	char why[200];
	desk_term_conf_reset();
	CHECK(desk_term_style() == DESK_TERM_DESK && desk_term_theme_on(), "the defaults are not desk, yes");
	CHECK(desk_term_conf_key("terminal_style", "plain", why, sizeof why) && !why[0]
		&& desk_term_style() == DESK_TERM_PLAIN, "terminal_style = plain");
	CHECK(desk_term_conf_key("terminal_style", "glass", why, sizeof why) && why[0]
		&& desk_term_style() == DESK_TERM_PLAIN, "terminal_style = glass is not refused");
	CHECK(desk_term_conf_key("terminal_theme", "no", why, sizeof why) && !why[0]
		&& !desk_term_theme_on(), "terminal_theme = no");
	CHECK(!desk_term_conf_key("tiling", "yes", why, sizeof why), "tiling is taken as a terminal key");
	CHECK(desk_term_is_terminal("kitty") && desk_term_is_terminal("foot")
		&& desk_term_is_terminal("kitty-float") && desk_term_is_terminal("org.gnome.Console")
		&& desk_term_is_terminal("Alacritty") && desk_term_is_terminal("org.wezfurlong.wezterm")
		&& !desk_term_is_terminal("firefox") && !desk_term_is_terminal("kittyhawk")
		&& !desk_term_is_terminal(NULL), "which programs are terminals");

	/* terminal_theme = no: nothing written */
	struct desk_theme t;
	desk_theme_load("ronin-night", &t, NULL, 0);
	CHECK(!desk_term_write_kitty(&t) && !desk_term_kitty_conf(), "terminal_theme = no wrote kitty's files");
	desk_term_conf_reset();

	char mono[128], cjk[128];
	desk_term_fonts(mono, sizeof mono, cjk, sizeof cjk);
	printf("font: %s, CJK: %s\n", mono, cjk[0] ? cjk : "(none)");

	for (size_t i = 0; i < sizeof OWN / sizeof OWN[0]; i++) {
		const char *id = OWN[i];
		CHECK(desk_theme_load(id, &t, why, sizeof why) && !why[0], "%s: %s", id, why);
		/* its own [Terminal], read */
		char path[1200], text[64];
		snprintf(path, sizeof path, "%s/%s/theme.ini", src, id);
		FILE *f = fopen(path, "r");
		bool has = false;
		while (f && fgets(text, sizeof text, f)) {
			has = has || !strncmp(text, "[Terminal]", 10);
		}
		if (f) {
			fclose(f);
		}
		CHECK(has, "%s has no [Terminal]", id);

		struct desk_term_colours c;
		desk_term_colours(&t, &c);
		double fg = desk_term_contrast(c.foreground, c.background);
		CHECK(fg >= 7.0, "%s: the foreground at %.2f:1", id, fg);
		double worst = 99;
		for (int k = 0; k < 16; k++) {
			bool own = (c.dark && k == 0) || (!c.dark && k == 15);   /* (the background's own) */
			double r = desk_term_contrast(c.ansi[k], c.background);
			worst = own ? worst : fmin(worst, r);
			CHECK(r >= (own ? 3.0 : 4.5), "%s: color%d at %.2f:1", id, k, r);
		}
		/* six hues, each its own, normal and bright */
		for (int a = 1; a < 7; a++) {
			for (int b = a + 1; b < 7; b++) {
				CHECK(dist(c.ansi[a], c.ansi[b]) > 0.12, "%s: color%d and color%d look alike", id, a, b);
				CHECK(dist(c.ansi[a + 8], c.ansi[b + 8]) > 0.12, "%s: color%d and color%d look alike",
					id, a + 8, b + 8);
			}
		}
		double sel = desk_term_contrast(c.selection_fg, c.selection_bg);
		CHECK(sel >= 4.5, "%s: the selection at %.2f:1", id, sel);
		CHECK(desk_term_contrast(c.url, c.background) >= 4.5, "%s: the url colour", id);
		CHECK(desk_term_contrast(c.cursor, c.background) >= 3.0, "%s: the cursor is hard to see", id);
		CHECK(desk_term_contrast(c.cursor_text, c.cursor) >= 4.5, "%s: the letter under the cursor", id);
		CHECK(c.dark == (!strcmp(id, "ronin-night") || !strcmp(id, "yuki") || !strcmp(id, "desk-classic")),
			"%s: lacquer or paper is not as made", id);
		printf("%s: %s, foreground %.1f:1, the least of the colours %.1f:1, selection %.1f:1\n", id,
			c.dark ? "lacquer" : "paper", fg, worst, sel);

		/* the files */
		bool fresh = desk_term_write_kitty(&t);
		CHECK(fresh || i > 0, "%s: nothing written", id);
		CHECK(!desk_term_write_kitty(&t), "%s: written again with nothing new (kitty told for nothing)", id);
		const char *kc = desk_term_kitty_conf();
		CHECK(kc != NULL, "%s: no kitty.conf", id);
		if (!kc) {
			continue;
		}
		char look[1200];
		snprintf(look, sizeof look, "%.*s/kitty-look.conf", (int)(strrchr(kc, '/') - kc), kc);
		parse(kc, id);
		parse(look, id);
		if (keep) {
			char cmd[4000];
			snprintf(cmd, sizeof cmd, "mkdir -p '%s/%s' && cp '%s' '%s' '%s/%s/'", keep, id, kc, look,
				keep, id);
			CHECK(system(cmd) == 0, "%s: could not keep its files", id);
		}
	}
	/* a theme of someone's own, with no [Terminal]: made from its palette, and readable */
	desk_theme_defaults(&t);
	snprintf(t.id, sizeof t.id, "nobodys-own");
	t.paper = (struct desk_rgb){ 0.80, 0.80, 0.70 };   /* a grey paper, hard to read on */
	t.ink = (struct desk_rgb){ 0.45, 0.40, 0.35 };
	t.night = false;
	struct desk_term_colours c;
	desk_term_colours(&t, &c);
	CHECK(desk_term_contrast(c.foreground, c.background) >= 7.0, "a theme's own: the foreground");
	for (int k = 0; k < 16; k++) {
		CHECK(desk_term_contrast(c.ansi[k], c.background) >= (k == 15 ? 3.0 : 4.5),
			"a theme's own: color%d", k);
	}

	char rm[200];
	snprintf(rm, sizeof rm, "rm -rf '%s'", tmp);
	if (system(rm) != 0) {
		printf("(could not remove %s)\n", tmp);
	}
	if (fails) {
		printf("%d failed\n", fails);
		return 1;
	}
	printf("ok\n");
	return 0;
}

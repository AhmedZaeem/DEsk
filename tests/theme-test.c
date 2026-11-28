/* The themes (theme.c): each of DEsk's own reads cleanly, Ronin Night's file
 * is the desk exactly as the code had it, a name nobody has is Ronin Night
 * with a reason, a broken file is read as far as it makes sense and does not
 * crash, and every pair of colours that text is set in reads (WCAG AA). */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "desk.h"
#include "theme.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char *const OWN[] = { "ronin-night", "dojo-morning", "sakura", "yuki", "sumi",
	"desk-classic" };

static double lin(double c)
{
	return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static double lum_rgb(double r, double g, double b)
{
	return 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b);
}

static double lum_hex(const char *h)
{
	unsigned v = 0;
	sscanf(h, "%6x", &v);
	return lum_rgb(((v >> 16) & 255) / 255.0, ((v >> 8) & 255) / 255.0, (v & 255) / 255.0);
}

static double contrast(double a, double b)
{
	double hi = a > b ? a : b, lo = a > b ? b : a;
	return (hi + 0.05) / (lo + 0.05);
}

static bool same(struct desk_rgb a, struct desk_rgb b)
{
	return fabs(a.r - b.r) < 1e-9 && fabs(a.g - b.g) < 1e-9 && fabs(a.b - b.b) < 1e-9;
}

int main(void)
{
	const char *src = getenv("DESK_THEMES_SRC");
	if (!src) {
		printf("DESK_THEMES_SRC is not set\n");
		return 1;
	}
	char tmp[] = "/tmp/desk-theme-test-XXXXXX";
	if (!mkdtemp(tmp)) {
		return 1;
	}
	char path[1200];
	setenv("DESK_THEME_PATH", src, 1);
	setenv("XDG_DATA_HOME", tmp, 1);   /* (nobody's own themes in the way) */
	setenv("XDG_DATA_DIRS", tmp, 1);

	/* every one of DEsk's own, cleanly */
	for (size_t i = 0; i < sizeof OWN / sizeof OWN[0]; i++) {
		struct desk_theme t;
		char why[512];
		bool ok = desk_theme_load(OWN[i], &t, why, sizeof why);
		CHECK(ok && !why[0], "%s does not read cleanly: %s", OWN[i], why);
		CHECK(!strcmp(t.id, OWN[i]), "%s is called %s", OWN[i], t.id);
		CHECK(t.name[0] && t.name_ja[0], "%s has no name", OWN[i]);
		CHECK(t.wood >= 0 && t.stain >= 0 && t.mat[0] && t.style >= 0,
			"%s does not say what the desk is made of", OWN[i]);
		/* the sheets: printed and brushed ink on the paper (AAA, 7:1) */
		double paper = lum_rgb(t.paper.r, t.paper.g, t.paper.b);
		CHECK(contrast(paper, lum_rgb(t.ink.r, t.ink.g, t.ink.b)) >= 7.0, "%s: ink on paper", OWN[i]);
		CHECK(contrast(paper, lum_rgb(t.sumi.r, t.sumi.g, t.sumi.b)) >= 7.0, "%s: sumi on paper", OWN[i]);
		CHECK(contrast(paper, lum_rgb(t.accent.r, t.accent.g, t.accent.b)) >= 4.5,
			"%s: the accent on paper", OWN[i]);
		/* fuzzel: every colour text is set in, on what it is set on (AA, 4.5:1) */
		const struct { const char *what, *fg, *bg; } P[] = {
			{ "text", t.fz_text, t.fz_background }, { "input", t.fz_input, t.fz_background },
			{ "prompt", t.fz_prompt, t.fz_background },
			{ "placeholder", t.fz_placeholder, t.fz_background },
			{ "counter", t.fz_counter, t.fz_background }, { "match", t.fz_match, t.fz_background },
			{ "selection-text", t.fz_selection_text, t.fz_selection },
			{ "selection-match", t.fz_selection_match, t.fz_selection },
		};
		for (size_t k = 0; k < sizeof P / sizeof P[0]; k++) {
			CHECK(P[k].fg[0] && P[k].bg[0], "%s: fuzzel %s not given", OWN[i], P[k].what);
			double c = contrast(lum_hex(P[k].fg), lum_hex(P[k].bg));
			CHECK(c >= 4.5, "%s: fuzzel %s is %.2f:1", OWN[i], P[k].what, c);
		}
		/* only DEsk Classic has no storm (upstream DEsk has none); and each
		 * says which GTK variant it wants (the hook for desk-session) */
		CHECK(t.storm_off == !strcmp(OWN[i], "desk-classic"), "%s: storm", OWN[i]);
		CHECK(!strcmp(t.gtk, "paper") || !strcmp(t.gtk, "ink"), "%s: gtk is %s", OWN[i], t.gtk);
		/* props only where they belong */
		CHECK(t.petals == !strcmp(OWN[i], "sakura") && t.snow == !strcmp(OWN[i], "yuki"),
			"%s: props", OWN[i]);
		/* Sumi: one colour, the seal's -- the clock's LED and the pads near grey */
		if (!strcmp(OWN[i], "sumi")) {
			double sat = fmax(t.led.r, fmax(t.led.g, t.led.b)) - fmin(t.led.r, fmin(t.led.g, t.led.b));
			CHECK(sat < 0.1 && t.notes <= 0.2, "sumi: the LED (%.2f) or the pads (%.2f) in colour",
				sat, t.notes);
		}
		/* Yuki's door by the moon: the lamps out, snow lying, a clear sky */
		if (!strcmp(OWN[i], "yuki")) {
			CHECK(t.lock_lamps < 0.5 && t.lock_snow && t.lock_moon == 1.0
				&& t.lock_weather == DESK_WX_CLEAR, "yuki: the door is not by the moon (lamps low, snow, clear)");
		}
	}

	/* Ronin Night's file is the desk as it was: the code's own values */
	{
		struct desk_theme f, d;
		desk_theme_load("Ronin Night", &f, NULL, 0);
		desk_theme_defaults(&d);
		CHECK(same(f.paper, d.paper) && same(f.ink, d.ink) && same(f.sumi, d.sumi)
			&& same(f.accent, d.accent) && same(f.glow, d.glow), "ronin-night's palette has moved");
		CHECK(same(f.shade, d.shade) && same(f.lamp, d.lamp) && same(f.window, d.window)
			&& f.darkness == d.darkness && f.window_k == d.window_k && !f.petals && !f.snow
			&& !f.day, "ronin-night's light has moved");
		CHECK(f.lock_sun == DESK_THEME_REAL && f.lock_weather == DESK_THEME_REAL
			&& f.lock_saturation == 1.0 && f.lock_lamps == 1.0 && !f.lock_snow
			&& f.lock_moon == DESK_THEME_REAL, "ronin-night's door has moved");
		CHECK(same(f.led, d.led) && f.notes == 1.0, "ronin-night's clock or pads have moved");
		CHECK(f.wood == DESK_WOOD_NEGORO && !strcmp(f.mat, "shitajiki") && f.style == 1,
			"ronin-night's desk is not negoro on shitajiki");
	}

	/* the list has them all */
	{
		char ids[32][DESK_THEME_ID];
		int n = desk_theme_list(ids, 32);
		int found = 0;
		for (size_t i = 0; i < sizeof OWN / sizeof OWN[0]; i++) {
			for (int k = 0; k < n; k++) {
				found += !strcmp(ids[k], OWN[i]);
			}
		}
		CHECK(found == 6, "the list has %d of the 6 (%d in all)", found, n);
	}

	/* names */
	{
		char id[DESK_THEME_ID];
		CHECK(desk_theme_id_of("  Dojo Morning ", id, sizeof id) && !strcmp(id, "dojo-morning"),
			"\"Dojo Morning\" is %s", id);
		CHECK(!desk_theme_id_of("../etc", id, sizeof id), "a path taken for a name");
		CHECK(!desk_theme_id_of(".hidden", id, sizeof id), "a dot file taken for a name");
		CHECK(!desk_theme_id_of("", id, sizeof id), "nothing taken for a name");
		/* (theme.env is sourced by a shell: nothing a shell would act on) */
		CHECK(!desk_theme_id_of("a$(touch x)", id, sizeof id), "a shell's word taken for a name");
		CHECK(!desk_theme_id_of("a'b", id, sizeof id) && !desk_theme_id_of("a;b", id, sizeof id)
			&& !desk_theme_id_of("a`b`", id, sizeof id), "a quote or ; taken for a name");
		CHECK(!desk_theme_id_of("-x", id, sizeof id), "a name that reads as an option");
	}

	/* a name nobody has: Ronin Night, and why */
	{
		struct desk_theme t, d;
		char why[512];
		CHECK(!desk_theme_load("no-such-theme", &t, why, sizeof why), "an unknown theme was found");
		desk_theme_defaults(&d);
		CHECK(!strcmp(t.id, DESK_THEME_DEFAULT) && same(t.paper, d.paper), "unknown: not Ronin Night");
		CHECK(strstr(why, "no-such-theme") != NULL, "unknown: no reason given (%s)", why);
		CHECK(!desk_theme_load("../../etc/passwd", &t, why, sizeof why), "a path was read as a theme");
	}

	/* a broken one: read as far as it makes sense, no crash */
	{
		snprintf(path, sizeof path, "%s/broken", tmp);
		mkdir(path, 0755);
		snprintf(path, sizeof path, "%s/broken/theme.ini", tmp);
		FILE *f = fopen(path, "w");
		fprintf(f, "paper = #ffffff\n[Theme\nName=Broken\n[Palette]\npaper = #12345\n"
			"ink = 2 2 2\naccent = #102030\nwhat\n[Nowhere]\nx=y\n[Light]\ndarkness = -4\n"
			"window_strength = lots\nshade = nan nan nan\nlamp = inf 0 0\n[Lock]\nsun = midnight\n"
			"saturation = nan\n[Fuzzel]\ntext = zz\n");
		char lng[3000];
		memset(lng, 'a', sizeof lng - 1);
		lng[sizeof lng - 1] = '\0';
		fprintf(f, "[Palette]\n%s\nglow = #ffaa00\n", lng);
		fputc(0, f);
		fprintf(f, "\xff\xfe\x01 = \x02\n");
		fclose(f);
		setenv("DESK_THEME_PATH", tmp, 1);
		struct desk_theme t, d;
		char why[512];
		bool ok = desk_theme_load("broken", &t, why, sizeof why);
		desk_theme_defaults(&d);
		CHECK(ok, "a broken theme was not read at all");
		CHECK(why[0] != '\0', "a broken theme said nothing was wrong");
		CHECK(same(t.paper, d.paper) && same(t.ink, d.ink), "a broken colour was taken");
		CHECK(fabs(t.accent.r - 0x10 / 255.0) < 1e-9, "a good colour after bad ones was lost");
		CHECK(fabs(t.glow.g - 0xaa / 255.0) < 1e-9, "the line after a too-long one was lost");
		CHECK(t.darkness == 1.0 && t.window_k == 1.0 && t.lock_sun == DESK_THEME_REAL,
			"a broken number was taken");
		CHECK(same(t.shade, d.shade) && same(t.lamp, d.lamp) && t.lock_saturation == d.lock_saturation,
			"NaN or infinity taken for a colour or a number");
		/* an empty file, and a folder where the file should be */
		snprintf(path, sizeof path, "%s/empty", tmp);
		mkdir(path, 0755);
		snprintf(path, sizeof path, "%s/empty/theme.ini", tmp);
		fclose(fopen(path, "w"));
		CHECK(desk_theme_load("empty", &t, why, sizeof why) && same(t.paper, d.paper),
			"an empty theme is not Ronin Night");
		snprintf(path, sizeof path, "%s/folder/theme.ini", tmp);
		mkdir(path, 0755);
		CHECK(!desk_theme_load("folder", &t, why, sizeof why), "a folder was read as a theme");
		setenv("DESK_THEME_PATH", src, 1);
	}

	/* the files for fuzzel and the shell: nobody's own fuzzel.ini touched */
	{
		char cfg[600], own[700];
		snprintf(cfg, sizeof cfg, "%s/config", tmp);
		mkdir(cfg, 0755);
		snprintf(own, sizeof own, "%s/desk", cfg);
		mkdir(own, 0755);
		snprintf(own, sizeof own, "%s/desk/fuzzel.ini", cfg);
		FILE *f = fopen(own, "w");
		fputs("[main]\nfont=Mine\n", f);
		fclose(f);
		setenv("XDG_CONFIG_HOME", cfg, 1);
		struct desk_theme t;
		desk_theme_load("sakura", &t, NULL, 0);
		CHECK(desk_theme_write_files(&t, NULL), "the theme's files were not written");
		char buf[4096] = "";
		snprintf(path, sizeof path, "%s/desk/theme/fuzzel.ini", cfg);
		f = fopen(path, "r");
		size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
		buf[n] = '\0';
		if (f) {
			fclose(f);
		}
		CHECK(strstr(buf, "include=") && strstr(buf, own) && strstr(buf, "selection=a8283fff"),
			"fuzzel.ini: %s", buf);
		f = fopen(own, "r");
		n = fread(buf, 1, sizeof buf - 1, f);
		buf[n] = '\0';
		fclose(f);
		CHECK(!strcmp(buf, "[main]\nfont=Mine\n"), "the user's own fuzzel.ini was changed");
		snprintf(path, sizeof path, "%s/desk/theme/theme.env", cfg);
		f = fopen(path, "r");
		n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
		buf[n] = '\0';
		if (f) {
			fclose(f);
		}
		CHECK(strstr(buf, "DESK_THEME='sakura'\n") && strstr(buf, "DESK_THEME_GTK='paper'\n"),
			"theme.env: %s", buf);
	}

	/* the one drawn in: swapped whole */
	{
		struct desk_theme t;
		desk_theme_load("yuki", &t, NULL, 0);
		unsigned g = desk_theme_gen();
		CHECK(!strcmp(desk_theme_now()->id, DESK_THEME_DEFAULT), "the first is not Ronin Night");
		desk_theme_set(&t);
		CHECK(desk_theme_gen() != g && !strcmp(desk_theme_now()->id, "yuki"), "set did not take");
	}

	char cmd[1200];
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", tmp);
	if (system(cmd) != 0) {
		printf("(could not clear %s)\n", tmp);
	}
	printf("%s: %d failed\n", fails ? "FAIL" : "PASS", fails);
	return fails ? 1 : 0;
}

/* meson test: the tanzaku -- their file read and written, damaged files
 * read as far as they make sense, editing, which way the writing runs, and
 * that a strip and the holder can be drawn (src/tanzaku.c, src/tanzaku-paint.c).
 * With TZ_PNG_DIR set, the pictures are written there to be looked at. */

#include "tanzaku.h"
#include "tanzaku-paint.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_failed;

#define CHECK(cond, ...) do { \
	if (!(cond)) { \
		g_failed++; \
		printf("FAIL %s:%d: ", __FILE__, __LINE__); \
		printf(__VA_ARGS__); \
		printf("\n"); \
	} \
} while (0)

static void file_round_trip(void)
{
	struct tz_strip s[3];
	memset(s, 0, sizeof s);
	s[0] = (struct tz_strip){ .id = 7, .colour = TZ_INDIGO, .writing = TZ_DOWN, .x = 812, .y = 140 };
	snprintf(s[0].screen, sizeof s[0].screen, "HDMI-A-1");
	snprintf(s[0].text, sizeof s[0].text, "雨の夜\n筆を洗う");
	s[1] = (struct tz_strip){ .id = 8, .colour = TZ_PERSIMMON, .writing = TZ_AUTO, .x = -20, .y = 3 };
	snprintf(s[1].text, sizeof s[1].text, "back\\slash and\ttab\nand = sign");
	s[2] = (struct tz_strip){ .id = 9, .colour = TZ_ROSE };   /* nothing written: not kept */
	char *f = tz_format(s, 3);
	CHECK(f != NULL, "format");
	struct tz_strip r[4];
	int n = tz_parse(f, r, 4);
	CHECK(n == 2, "two strips back, not %d", n);
	CHECK(r[0].id == 7 && r[0].colour == TZ_INDIGO && r[0].writing == TZ_DOWN, "first's id, dye, writing");
	CHECK(!strcmp(r[0].screen, "HDMI-A-1") && r[0].x == 812 && r[0].y == 140, "first's place");
	CHECK(!strcmp(r[0].text, s[0].text), "first's text: [%s]", r[0].text);
	CHECK(!strcmp(r[1].text, s[1].text), "second's text: [%s]", r[1].text);
	CHECK(r[1].x == -20 && r[1].colour == TZ_PERSIMMON && r[1].writing == TZ_AUTO, "second's place");
	free(f);
}

static void damaged_files(void)
{
	struct tz_strip r[4];
	/* nothing at all, rubbish, and keys before any [strip] */
	CHECK(tz_parse("", r, 4) == 0, "empty");
	CHECK(tz_parse(NULL, r, 4) == 0, "null");
	CHECK(tz_parse("\x01\x02garbage\n===\n[strp]\ntext = x\n", r, 4) == 0, "rubbish");
	/* bad numbers and dyes fall back; a strip cut off mid-way is still read */
	int n = tz_parse("[strip]\nx = banana\ny = 1e999\ncolour = plaid\nwriting = sideways\n"
		"text = cut off \\", r, 4);
	CHECK(n == 1, "half a strip: %d", n);
	CHECK(n == 1 && r[0].colour == TZ_CREAM && r[0].writing == TZ_AUTO && r[0].x == 0, "defaults");
	CHECK(n == 1 && !strcmp(r[0].text, "cut off \\"), "trailing backslash kept: [%s]", r[0].text);
	/* far too many: as many as there is room for */
	char big[8192] = "";
	for (int i = 0; i < 30; i++) {
		strcat(big, "[strip]\ntext = a\n");
	}
	CHECK(tz_parse(big, r, 4) == 4, "capped at max");
	/* a line far longer than any strip, and half a character at its end */
	char *huge = malloc(10000);
	strcpy(huge, "[strip]\ntext = ");
	size_t at = strlen(huge);
	for (int i = 0; i < 3000; i++) {
		memcpy(huge + at, "\xe9\x9b\xa8", 3);   /* 雨 */
		at += 3;
	}
	huge[at] = '\0';
	n = tz_parse(huge, r, 4);
	CHECK(n == 1 && strlen(r[0].text) < TZ_TEXT && strlen(r[0].text) % 3 == 0,
		"long line cut at a whole character (%zu)", n == 1 ? strlen(r[0].text) : 0);
	free(huge);
	/* control characters in the text are dropped, not kept */
	n = tz_parse("[strip]\ntext = a\x07" "b\n", r, 4);
	CHECK(n == 1 && !strcmp(r[0].text, "ab"), "control dropped: [%s]", r[0].text);
}

static void editing(void)
{
	char t[16] = "";
	int c = tz_insert(t, sizeof t, 0, "雨");
	CHECK(c == 3 && !strcmp(t, "雨"), "insert");
	c = tz_insert(t, sizeof t, 0, "ab");
	CHECK(c == 2 && !strcmp(t, "ab雨"), "insert before");
	CHECK(tz_utf8_next(t, 2) == 5 && tz_utf8_prev(t, 5) == 2, "a whole character at a time");
	c = tz_insert(t, sizeof t, 5, "四五六七八九十");   /* 21 bytes: only some fit */
	CHECK(strlen(t) < sizeof t && strlen(t) % 3 == 2, "full: cut at a whole character [%s]", t);
	c = tz_cut(t, 2, 5);
	CHECK(c == 2 && !strncmp(t, "ab", 2) && strncmp(t + 2, "雨", 3), "cut");
}

static void which_way(void)
{
	CHECK(tz_cjk_only("雨の夜、筆を洗う。"), "Japanese");
	CHECK(tz_cjk_only("三時に 2 回"), "Japanese with figures");
	CHECK(!tz_cjk_only("call the framer"), "English");
	CHECK(!tz_cjk_only("雨 rain"), "mixed");
	CHECK(!tz_cjk_only(""), "nothing written");
	struct tz_strip s = { .writing = TZ_AUTO };
	snprintf(s.text, sizeof s.text, "墨");
	CHECK(tz_vertical(&s), "auto: down for Japanese");
	s.writing = TZ_ACROSS;
	CHECK(!tz_vertical(&s), "across when asked");
	CHECK(tz_colour_parse("kaki") == TZ_PERSIMMON && tz_colour_parse("indigo") == TZ_INDIGO
		&& tz_colour_parse("plaid") == -1, "dyes by name");
}

/* the paper's colour where nothing is written, and the ink's where it is */
static void drawn(void)
{
	const char *dir = getenv("TZ_PNG_DIR");
	double k = 1.0;
	struct tz_strip s = { .id = 42, .colour = TZ_GREEN, .writing = TZ_AUTO };
	snprintf(s.text, sizeof s.text, "Thursday\ncall the framer about the scroll");
	double w, h;
	tz_size(&s, k, &w, &h);
	CHECK(w == TZ_W_PT && h >= TZ_H_PT && h <= TZ_H_MAX_PT, "size %gx%g", w, h);
	struct tz_look look = { .pinned = true, .caret = 3 };
	cairo_surface_t *face = tz_face(&s, k, 1.0, &look);
	CHECK(cairo_surface_status(face) == CAIRO_STATUS_SUCCESS, "face");
	cairo_surface_flush(face);
	/* a pixel in the blank foot of the strip is near the dye */
	unsigned char *px = cairo_image_surface_get_data(face);
	int stride = cairo_image_surface_get_stride(face);
	unsigned char *p = px + (int)(h - 8) * stride + (int)(w * 0.5) * 4;
	const struct tz_dye *d = tz_palette(TZ_GREEN);
	CHECK(abs(p[1] - (int)(d->paper[1] * 255)) < 40 && p[3] == 255, "paper green: %d %d %d %d", p[2], p[1],
		p[0], p[3]);
	int ox, oy, pw, ph;
	struct tz_look lifted = { .lift = 1.0, .curl = 0.8, .sway = 0.4, .caret = -1 };
	cairo_surface_t *pic = tz_picture(&s, face, k, 1.0, &lifted, &ox, &oy, &pw, &ph);
	CHECK(cairo_surface_status(pic) == CAIRO_STATUS_SUCCESS && pw > w && ph > h, "picture");
	cairo_surface_t *shadow = tz_shadow(&s, w, h, k, &lifted, &ox, &oy, &pw, &ph);
	CHECK(cairo_surface_status(shadow) == CAIRO_STATUS_SUCCESS
		&& cairo_image_surface_get_width(shadow) < pw, "shadow, small");
	cairo_surface_destroy(shadow);
	/* the caret moves a line down and back */
	int down = tz_caret_line(&s, k, 3, 1);
	CHECK(down > 9, "a line down from 3: %d", down);
	CHECK(tz_caret_line(&s, k, down, -1) <= 9, "and back up");
	CHECK(tz_caret_line(&s, k, 3, 2) == 8, "end of the first line: %d", tz_caret_line(&s, k, 3, 2));
	/* a hit at the top left of the writing is its start */
	CHECK(tz_hit(&s, k, 12, 34) == 0, "hit at the start: %d", tz_hit(&s, k, 12, 34));
	/* written down: a hit far down the first column is well into the text */
	struct tz_strip v = { .id = 5, .colour = TZ_INDIGO, .writing = TZ_AUTO };
	snprintf(v.text, sizeof v.text, "雨の夜は筆を洗い墨を磨る。灯を細くして紙を待つ");
	CHECK(tz_vertical(&v), "down");
	CHECK(tz_hit(&v, k, w - 20, 34) <= 3, "top right is the start: %d", tz_hit(&v, k, w - 20, 34));
	CHECK(tz_hit(&v, k, w - 20, 200) > 12, "down the column: %d", tz_hit(&v, k, w - 20, 200));
	cairo_surface_t *vface = tz_face(&v, k, 2.0, &(struct tz_look){ .pinned = true, .caret = -1 });
	cairo_surface_t *vpic = tz_picture(&v, vface, k, 2.0, &(struct tz_look){ .pinned = true, .caret = -1 },
		&ox, &oy, &pw, &ph);
	cairo_surface_t *holder = tz_holder_picture(k, 1.0, -1, &ox, &oy, &pw, &ph);
	CHECK(cairo_surface_status(holder) == CAIRO_STATUS_SUCCESS, "holder");
	CHECK(tz_holder_hit(k, 60, 17) == TZ_INDIGO && tz_holder_hit(k, 60, 60) == TZ_CREAM
		&& tz_holder_hit(k, 60, 180) == TZ_COLOURS && tz_holder_hit(k, -3, 5) == -1, "holder hits");
	/* too much to write on the longest strip does not fit */
	struct tz_strip full = { .id = 1, .writing = TZ_ACROSS };
	for (int i = 0; i < 60; i++) {
		strcat(full.text, "line\n");
	}
	CHECK(!tz_fits(&full, k), "sixty lines do not fit");
	printf("fonts: %s\n", tz_fonts());
	if (dir && *dir) {
		char path[512];
		snprintf(path, sizeof path, "%s/tz-face.png", dir);
		cairo_surface_write_to_png(face, path);
		snprintf(path, sizeof path, "%s/tz-lifted.png", dir);
		cairo_surface_write_to_png(pic, path);
		snprintf(path, sizeof path, "%s/tz-down.png", dir);
		cairo_surface_write_to_png(vpic, path);
		snprintf(path, sizeof path, "%s/tz-holder.png", dir);
		cairo_surface_write_to_png(holder, path);
	}
	cairo_surface_destroy(face);
	cairo_surface_destroy(pic);
	cairo_surface_destroy(vface);
	cairo_surface_destroy(vpic);
	cairo_surface_destroy(holder);
}

/* Written to a folder not there yet; a save on its own thread, and a waited-for one after it,
 * the later wins; a theme's dyes copied, not pointed at. */
static void saving(void)
{
	char dir[] = "/tmp/tanzaku-test-XXXXXX";
	if (!mkdtemp(dir)) {
		CHECK(0, "mkdtemp");
		return;
	}
	char dh[600];
	snprintf(dh, sizeof dh, "%s/a/b", dir);
	setenv("XDG_DATA_HOME", dh, 1);
	struct tz_strip s[2], r[4];
	memset(s, 0, sizeof s);
	s[0] = (struct tz_strip){ .id = 1, .colour = TZ_GREEN };
	snprintf(s[0].text, sizeof s[0].text, "older");
	s[1] = (struct tz_strip){ .id = 2, .colour = TZ_CREAM };
	snprintf(s[1].text, sizeof s[1].text, "newer");
	for (int i = 0; i < 50; i++) {
		tz_save_later(&s[0], 1);
	}
	CHECK(tz_save(&s[1], 1), "saved, the folders made");
	sleep(1);   /* (the threads done) */
	int n = tz_load(r, 4);
	CHECK(n == 1 && !strcmp(r[0].text, "newer"), "the later save kept: %d [%s]", n, n ? r[0].text : "");
	char path[700];
	snprintf(path, sizeof path, "%s/desk/tanzaku", dh);
	unlink(path);
	snprintf(path, sizeof path, "%s/desk", dh);
	rmdir(path);
	rmdir(dh);
	snprintf(path, sizeof path, "%s/a", dir);
	rmdir(path);
	rmdir(dir);

	struct tz_dye mine[TZ_COLOURS];
	for (int c = 0; c < TZ_COLOURS; c++) {
		mine[c] = *tz_palette(c);
	}
	mine[TZ_ROSE].paper[0] = 0.123;
	tz_palette_set(mine);
	mine[TZ_ROSE].paper[0] = 0.9;
	CHECK(tz_palette(TZ_ROSE)->paper[0] == 0.123, "a theme's dyes copied");
	tz_palette_set(NULL);
	CHECK(tz_palette(TZ_ROSE)->paper[0] != 0.123, "and Ronin Night's again");
}

/* room for so many characters in all (a stand-in for the strip's length) */
static bool measured(const struct tz_strip *s, void *data)
{
	(void)data;
	return tz_fits(s, 1.0);
}

static bool at_most(const struct tz_strip *s, void *data)
{
	int n = 0;
	for (int at = 0; s->text[at]; at = tz_utf8_next(s->text, at)) {
		n++;
	}
	return n <= *(int *)data;
}

/* a paste too long for the strip: as many whole characters of it as there is room for, never
 * stopping at a character boundary short of one that would fit */
static void fitting(void)
{
	struct tz_strip s = { .colour = TZ_INDIGO };
	snprintf(s.text, sizeof s.text, "雨の");
	int room = 3;
	CHECK(tz_fit_prefix(&s, 6, "夜a", at_most, &room) == 3, "\"夜a\" with room for one: \"夜\" (3 bytes), not %zu",
		tz_fit_prefix(&s, 6, "夜a", at_most, &room));
	room = 4;
	CHECK(tz_fit_prefix(&s, 6, "夜a", at_most, &room) == 4, "and both with room for two");
	room = 2;
	CHECK(tz_fit_prefix(&s, 6, "夜a", at_most, &room) == 0, "none with no room");
	room = 3;
	CHECK(tz_fit_prefix(&s, 0, "a夜", at_most, &room) == 1, "\"a\" of \"a夜\", at the start");
	for (int r = 2; r <= 12; r++) {
		size_t want = 0;
		const char *mix = "a夜bé筆c😀d";
		for (int at = 0, k = 2; mix[at] && k < r; k++) {
			at = tz_utf8_next(mix, at);
			want = (size_t)at;
		}
		CHECK(tz_fit_prefix(&s, 3, mix, at_most, &r) == want, "room %d: %zu bytes, not %zu", r, want,
			tz_fit_prefix(&s, 3, mix, at_most, &r));
	}
	/* and with the strip's own measure: what is kept fits, and one more character would not */
	struct tz_strip full = { .colour = TZ_CREAM, .writing = TZ_DOWN };
	char lots[1000] = "";
	for (int i = 0; i < 300; i++) {
		strcat(lots, "夜");
	}
	size_t got = tz_fit_prefix(&full, 0, lots, measured, NULL);
	struct tz_strip t = full;
	memcpy(t.text, lots, got);
	t.text[got] = '\0';
	CHECK(got > 0 && got < strlen(lots) && got % 3 == 0 && tz_fits(&t, 1.0), "the strip's own measure: %zu bytes",
		got);
	t.text[got] = lots[got];
	t.text[got + 1] = lots[got + 1];
	t.text[got + 2] = lots[got + 2];
	t.text[got + 3] = '\0';
	CHECK(!tz_fits(&t, 1.0), "and not a character more");
}

int main(void)
{
	file_round_trip();
	damaged_files();
	editing();
	which_way();
	drawn();
	saving();
	fitting();
	if (g_failed) {
		printf("%d failed\n", g_failed);
		return 1;
	}
	printf("all passed\n");
	return 0;
}

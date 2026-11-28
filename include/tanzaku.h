/* ================================================================
 * Tanzaku: tall strips of dyed washi pinned to the desk with an iron nail,
 * written on in ink (docs/TANZAKU.md).
 *
 * The strips themselves -- what is written, what colour, which way the
 * writing runs, where each is pinned -- and the file they are kept in are
 * here (src/tanzaku.c, plain C, tested by tests/tanzaku-test.c). How one
 * looks is src/tanzaku-paint.c (cairo and pango); how the hand and the
 * keys work them is src/thing-tanzaku.c, a thing with no window.
 * ================================================================ */

#ifndef DESK_TANZAKU_H
#define DESK_TANZAKU_H

#include <stdbool.h>
#include <stddef.h>

#define TZ_MAX 40            /* strips on the desk at once */
#define TZ_TEXT 1024         /* bytes written on one, NUL and all */
#define TZ_SCREEN 40         /* a screen's name */

/* The dyes, in the order they lie in the holder, bottom first. */
enum tz_colour {
	TZ_INDIGO,               /* ai: written in gofun white */
	TZ_PERSIMMON,            /* kaki */
	TZ_GREEN,                /* wakatake: young bamboo */
	TZ_ROSE,                 /* toki: the ibis's pale rose */
	TZ_CREAM,                /* kinari: undyed */
	TZ_COLOURS,
};

/* Which way the writing runs. Auto is across for anything with Latin
 * letters in it, and down for writing that is all Japanese or Chinese. */
enum tz_writing {
	TZ_AUTO,
	TZ_ACROSS,
	TZ_DOWN,
};

struct tz_strip {
	unsigned id;             /* its own: the seed of its fibres, edge and tilt */
	int colour;              /* enum tz_colour */
	int writing;             /* enum tz_writing */
	/* where it is pinned: on this screen, its top left this far (layout
	 * pixels) from the screen's top left. A screen that is not there now
	 * keeps the strip for when it comes back; meanwhile the strip lies on
	 * the desk's own screen (thing-tanzaku.c). */
	char screen[TZ_SCREEN];
	double x, y;
	char text[TZ_TEXT];
};

/* ---- the dyes ---------------------------------------------------- */

/* The colours of one dye, as the lamp shows it at night: the paper, its
 * fibres and deckle, the ink written on it. One accessor, so that a theme
 * (rr/themes) can give other values: see tz_palette_set. */
struct tz_dye {
	double paper[3];
	double fibre[3];         /* the long kozo fibres, lighter or darker than the paper */
	double edge[3];          /* the deckled edge, where the paper thins */
	double ink[3];
	double fleck;            /* gold leaf scattered on it: 0, none, to 1 */
};
const struct tz_dye *tz_palette(int colour);
/* A theme's own dyes, TZ_COLOURS of them (NULL: Ronin Night's again). */
void tz_palette_set(const struct tz_dye *dyes);
/* Changes with every tz_palette_set: a picture kept in the dyes of another is not reused (the
 * dyes are copied into the one array, so their address does not tell one set from another). */
unsigned tz_palette_gen(void);
const char *tz_colour_name(int colour);
/* "indigo", "persimmon", "green", "rose", "cream" (and "ai", "kaki"...): -1 if none. */
int tz_colour_parse(const char *s);

/* ---- the writing ------------------------------------------------- */

/* Is it written down the strip? */
bool tz_vertical(const struct tz_strip *s);
/* Is there writing in it, and is all of it Japanese, Chinese or Korean
 * (figures, marks and spaces aside)? */
bool tz_cjk_only(const char *text);

/* Editing, on bytes of UTF-8. A caret is a byte offset at the start of a
 * character. Each returns where the caret is after. */
int tz_utf8_next(const char *text, int at);
int tz_utf8_prev(const char *text, int at);
/* insert s at caret (stopping short of cap, and at a whole character);
 * the caret after what went in */
int tz_insert(char *text, size_t cap, int caret, const char *s);
/* the bytes from a to b gone; the caret at a */
int tz_cut(char *text, int a, int b);
/* How much of s (in bytes, to a whole character) can go in at caret and the strip still be fit()
 * for: the most there is, found by halving over the characters of it (so that a long paste is
 * measured a few times, not once a letter). 0 if not even its first character can. */
size_t tz_fit_prefix(const struct tz_strip *base, int caret, const char *s,
	bool (*fit)(const struct tz_strip *s, void *data), void *data);

/* ---- the file ---------------------------------------------------- */

/* $XDG_DATA_HOME/desk/tanzaku, or ~/.local/share/desk/tanzaku ("" if neither). */
void tz_file_path(char *out, size_t n);
/* Read from what the file says: up to max strips, as many as made sense
 * (a strip with no text is left out; a line that makes no sense is passed
 * over). */
int tz_parse(const char *buf, struct tz_strip *out, int max);
/* What the file is to say: malloc'd, the caller frees it. */
char *tz_format(const struct tz_strip *s, int n);
/* Read and written whole: written to a file beside it and renamed over it. */
int tz_load(struct tz_strip *out, int max);
bool tz_save(const struct tz_strip *s, int n);
/* The same, the writing (and its fsync) done on a thread of its own: the desk does not wait on
 * the disk. A tz_save after it wins, whichever reaches the file first. */
bool tz_save_later(const struct tz_strip *s, int n);

#endif

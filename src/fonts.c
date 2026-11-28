/* The faces DEsk sets its text in (fonts.h).
 *
 * The toy font API cairo has takes one family and gives every letter of a
 * string from that one face: there is no falling back to another face for
 * a letter it has not got. "sans-serif" under a Japanese locale is a
 * gothic whose Latin letters are all one width, as on a typewriter, and a
 * Latin face asked for Japanese draws boxes. So each role has two lists,
 * and a string is set in the Latin face only if that face has every one of
 * its letters; anything else -- Japanese, an arrow it lacks -- goes to the
 * second, which is chosen for having nearly everything.
 *
 * Chinese, Japanese and Korean share most of their characters but print
 * them differently, so the wide faces are chosen again for each: Noto's
 * and Source Han's own cut for the region, and the faces only one of them
 * has (a Japanese hand, a Korean gothic) only for that one. A Latin face
 * made in Japan (Klee One) has the Japanese shapes too: for Chinese and
 * Korean it sets only what has no such characters in it.
 *
 * And a string with letters neither face has -- Arabic, Hebrew, Thai,
 * Devanagari -- is set in a face fontconfig finds for them, the role's
 * wide face asked for with those letters wanted (desk_font_family_wide):
 * readable, if not joined up or set right to left, which the toy API
 * cannot do. */

#include "fonts.h"

#include <cairo-ft.h>
#include <fontconfig/fontconfig.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

struct role {
	const char *name;
	const char *const *latin;
	const char *const *wide;
};

/* Each list in order of preference, ending in a generic name fontconfig
 * always answers. The URW faces (fonts-urw-base35: Palatino, Helvetica,
 * Courier) and Noto CJK (fonts-noto-cjk) are what DEsk is drawn with;
 * the rest are near enough. */
#define WIDE_SANS "Noto Sans CJK JP", "Source Han Sans JP", "Noto Sans CJK SC", \
	"IPAexGothic", "IPAPGothic", "VL PGothic", "WenQuanYi Zen Hei", "WenQuanYi Micro Hei", \
	"NanumGothic", "UnDotum", "Droid Sans Fallback", "sans-serif"
#define WIDE_SERIF "Noto Serif CJK JP", "Source Han Serif JP", "Noto Serif CJK SC", \
	"IPAexMincho", "IPAPMincho", "AR PL UMing CN", "NanumMyeongjo", "UnBatang", \
	"Noto Sans CJK JP", "serif"

static const char *const UI_L[] = { "Noto Sans CJK JP", "Source Han Sans JP", "Noto Sans",
	"Source Sans 3", "Lato", "DejaVu Sans", "sans-serif", NULL };
static const char *const UI_W[] = { WIDE_SANS, NULL };
static const char *const PRINT_L[] = { "Noto Serif CJK JP", "Source Han Serif JP",
	"Noto Serif", "Source Serif 4", "C059", "DejaVu Serif", "serif", NULL };
static const char *const PRINT_W[] = { WIDE_SERIF, NULL };
static const char *const DISPLAY_L[] = { "P052", "TeX Gyre Pagella", "Palatino Linotype",
	"URW Palladio L", "C059", "Noto Serif", "DejaVu Serif", "serif", NULL };
static const char *const ENGRAVE_L[] = { "Nimbus Sans", "TeX Gyre Heros", "Liberation Sans",
	"Arimo", "Noto Sans", "DejaVu Sans", "sans-serif", NULL };
static const char *const TYPE_L[] = { "Nimbus Mono PS", "Courier Prime", "TeX Gyre Cursor",
	"Liberation Mono", "Noto Sans Mono", "DejaVu Sans Mono", "monospace", NULL };
static const char *const TYPE_W[] = { "Noto Sans Mono CJK JP", WIDE_SANS, NULL };
static const char *const SCREEN_L[] = { "DejaVu Sans Mono", "Liberation Mono", "Noto Sans Mono",
	"monospace", NULL };
static const char *const HAND_L[] = { "Klee One", "Caveat", "Kalam", "Patrick Hand",
	"Noto Serif CJK JP", "Source Han Serif JP", "Noto Serif", "serif", NULL };
static const char *const HAND_W[] = { "Klee One", "Zen Kurenaido", "Yomogi", "LXGW WenKai",
	"Nanum Pen Script", "Gaegu", WIDE_SERIF, NULL };

static const struct role ROLES[DESK_FONT_COUNT] = {
	[DESK_FONT_UI] = { "ui", UI_L, UI_W },
	[DESK_FONT_PRINT] = { "print", PRINT_L, PRINT_W },
	[DESK_FONT_DISPLAY] = { "display", DISPLAY_L, PRINT_W },
	[DESK_FONT_ENGRAVE] = { "engrave", ENGRAVE_L, UI_W },
	[DESK_FONT_TYPE] = { "type", TYPE_L, TYPE_W },
	[DESK_FONT_SCREEN] = { "screen", SCREEN_L, TYPE_W },
	[DESK_FONT_HAND] = { "hand", HAND_L, HAND_W },
};

/* the regions the wide faces are cut for */
enum { REG_JP, REG_SC, REG_KR, REGIONS };

/* faces made for one region's way of writing, and left out of the others'
 * wide lists */
static const struct {
	const char *face;
	int region;
} ONLY_FOR[] = {
	{ "IPAexGothic", REG_JP }, { "IPAPGothic", REG_JP }, { "VL PGothic", REG_JP },
	{ "IPAexMincho", REG_JP }, { "IPAPMincho", REG_JP }, { "Klee One", REG_JP },
	{ "Zen Kurenaido", REG_JP }, { "Yomogi", REG_JP },
	{ "WenQuanYi Zen Hei", REG_SC }, { "WenQuanYi Micro Hei", REG_SC },
	{ "AR PL UMing CN", REG_SC }, { "LXGW WenKai", REG_SC },
	{ "NanumGothic", REG_KR }, { "UnDotum", REG_KR }, { "NanumMyeongjo", REG_KR },
	{ "UnBatang", REG_KR }, { "Nanum Pen Script", REG_KR }, { "Gaegu", REG_KR },
};

/* a family's Japanese cut, and the same in each region's */
static const char *const CUTS[][REGIONS] = {
	{ "Noto Sans CJK JP", "Noto Sans CJK SC", "Noto Sans CJK KR" },
	{ "Noto Serif CJK JP", "Noto Serif CJK SC", "Noto Serif CJK KR" },
	{ "Noto Sans Mono CJK JP", "Noto Sans Mono CJK SC", "Noto Sans Mono CJK KR" },
	{ "Source Han Sans JP", "Source Han Sans SC", "Source Han Sans K" },
	{ "Source Han Serif JP", "Source Han Serif SC", "Source Han Serif K" },
};

struct chosen {
	const char *latin, *wide;
	FcCharSet *cs;          /* the letters the Latin face has */
	FcCharSet *wcs;         /* and the wide one */
};
static struct chosen g_chosen[REGIONS][DESK_FONT_COUNT];
static atomic_bool g_ready[REGIONS];
static pthread_mutex_t g_choosing = PTHREAD_MUTEX_INITIALIZER;
/* the region of the desk's language: Japanese's for any that is not
 * Chinese or Korean */
static atomic_int g_region = REG_JP;
/* text whose words are not known when its face is chosen: in the desk's
 * language, which may be one the Latin faces have no letters for */
static bool g_wide_default;

void desk_font_set_wide_default(bool wide)
{
	g_wide_default = wide;
}

void desk_font_set_region(enum desk_lang lang)
{
	atomic_store(&g_region, lang == DESK_LANG_ZH ? REG_SC : lang == DESK_LANG_KO ? REG_KR
		: REG_JP);
}

/* A family as it is for region r: its cut for there, or (in a wide list)
 * NULL if it is not for there at all. */
static const char *regional(const char *f, int r, bool wide)
{
	for (size_t i = 0; wide && i < sizeof ONLY_FOR / sizeof ONLY_FOR[0]; i++) {
		if (!strcmp(f, ONLY_FOR[i].face)) {
			return ONLY_FOR[i].region == r ? f : NULL;
		}
	}
	for (size_t i = 0; i < sizeof CUTS / sizeof CUTS[0]; i++) {
		if (!strcmp(f, CUTS[i][REG_JP])) {
			return CUTS[i][r];
		}
	}
	return f;
}

static bool generic(const char *f)
{
	return strcmp(f, "sans-serif") == 0 || strcmp(f, "serif") == 0
		|| strcmp(f, "monospace") == 0;
}

/* Is a face of this family installed? Not "what would fontconfig give for
 * it", which is always something. */
static bool installed(const char *family)
{
	FcPattern *p = FcPatternCreate();
	FcPatternAddString(p, FC_FAMILY, (const FcChar8 *)family);
	FcObjectSet *os = FcObjectSetBuild(FC_FAMILY, (char *)NULL);
	FcFontSet *fs = FcFontList(NULL, p, os);
	bool ok = fs && fs->nfont > 0;
	if (fs) {
		FcFontSetDestroy(fs);
	}
	FcObjectSetDestroy(os);
	FcPatternDestroy(p);
	return ok;
}

static const char *first_installed(const char *const *list, int r, bool wide)
{
	for (int i = 0; list[i]; i++) {
		const char *f = regional(list[i], r, wide);
		if (f && (generic(f) || installed(f))) {
			return f;
		}
	}
	return "sans-serif";
}

static FcCharSet *charset_of(const char *family)
{
	FcPattern *p = FcPatternCreate();
	FcPatternAddString(p, FC_FAMILY, (const FcChar8 *)family);
	FcConfigSubstitute(NULL, p, FcMatchPattern);
	FcDefaultSubstitute(p);
	FcResult r;
	FcPattern *m = FcFontMatch(NULL, p, &r);
	FcCharSet *cs = NULL, *got = NULL;
	if (m && FcPatternGetCharSet(m, FC_CHARSET, 0, &got) == FcResultMatch && got) {
		cs = FcCharSetCopy(got);
	}
	if (m) {
		FcPatternDestroy(m);
	}
	FcPatternDestroy(p);
	return cs;
}

/* The desk's region's faces, chosen the first time they are wanted. */
static const struct chosen *chosen(int r)
{
	if (!atomic_load(&g_ready[r])) {
		pthread_mutex_lock(&g_choosing);
		if (!atomic_load(&g_ready[r])) {
			FcInit();
			struct chosen *c = g_chosen[r];
			for (int i = 0; i < DESK_FONT_COUNT; i++) {
				c[i].latin = first_installed(ROLES[i].latin, r, false);
				c[i].wide = first_installed(ROLES[i].wide, r, true);
				c[i].cs = strcmp(c[i].latin, c[i].wide) == 0 ? NULL
					: charset_of(c[i].latin);
				c[i].wcs = charset_of(c[i].wide);
			}
			atomic_store(&g_ready[r], true);
		}
		pthread_mutex_unlock(&g_choosing);
	}
	return g_chosen[r];
}

/* the next letter of s, and where the one after it starts */
static unsigned next_letter(const unsigned char **s)
{
	const unsigned char *p = *s;
	unsigned c = p[0];
	int n = c < 0x80 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
	if (n) {
		c &= 0x3f >> n;
	}
	p++;
	for (int i = 0; i < n && (*p & 0xc0) == 0x80; i++, p++) {
		c = (c << 6) | (*p & 0x3f);
	}
	*s = p;
	return c;
}

/* What is in text but not for seeing: joiners and marks of direction,
 * variation selectors, tags -- no face need have them. */
static bool ignorable(unsigned c)
{
	return c < 0x20 || (c >= 0x200b && c <= 0x200f) || (c >= 0x202a && c <= 0x202e)
		|| (c >= 0x2060 && c <= 0x206f) || (c >= 0xfe00 && c <= 0xfe0f) || c == 0xfeff
		|| c >= 0xe0000;
}

/* The first letter of text a face has not got; 0 if it has them all. */
static unsigned first_missing(const FcCharSet *cs, const char *text)
{
	if (!cs || !text) {
		return 0;
	}
	for (const unsigned char *p = (const unsigned char *)text; *p;) {
		unsigned c = next_letter(&p);
		if (!ignorable(c) && !FcCharSetHasChar(cs, c)) {
			return c;
		}
	}
	return 0;
}

/* Faces found for letters the chosen ones have not got, by the role and
 * the block of 128 the first such letter is in (or that none was found). */
#define FALLBACKS 64
static struct {
	int region, role;
	unsigned block;
	bool none;
	char family[96];
} g_fall[FALLBACKS];
static int g_fall_n;

/* The language a letter is written in, for the scripts the wide faces
 * have not got: fontconfig keeps its best faces for each by language. */
static const char *lang_of(unsigned c)
{
	static const struct {
		unsigned from, to;
		const char *lang;
	} SCRIPTS[] = {
		{ 0x0530, 0x058f, "hy" }, { 0x0590, 0x05ff, "he" }, { 0x0600, 0x06ff, "ar" },
		{ 0x0700, 0x074f, "syr" }, { 0x0750, 0x077f, "ar" }, { 0x0780, 0x07bf, "dv" },
		{ 0x08a0, 0x08ff, "ar" }, { 0x0900, 0x097f, "hi" }, { 0x0980, 0x09ff, "bn" },
		{ 0x0a00, 0x0a7f, "pa" }, { 0x0a80, 0x0aff, "gu" }, { 0x0b00, 0x0b7f, "or" },
		{ 0x0b80, 0x0bff, "ta" }, { 0x0c00, 0x0c7f, "te" }, { 0x0c80, 0x0cff, "kn" },
		{ 0x0d00, 0x0d7f, "ml" }, { 0x0d80, 0x0dff, "si" }, { 0x0e00, 0x0e7f, "th" },
		{ 0x0e80, 0x0eff, "lo" }, { 0x0f00, 0x0fff, "bo" }, { 0x1000, 0x109f, "my" },
		{ 0x10a0, 0x10ff, "ka" }, { 0x1200, 0x139f, "am" }, { 0x1780, 0x17ff, "km" },
		{ 0x1800, 0x18af, "mn" }, { 0xfb1d, 0xfb4f, "he" }, { 0xfb50, 0xfdff, "ar" },
		{ 0xfe70, 0xfeff, "ar" },
	};
	for (size_t i = 0; i < sizeof SCRIPTS / sizeof SCRIPTS[0]; i++) {
		if (c >= SCRIPTS[i].from && c <= SCRIPTS[i].to) {
			return SCRIPTS[i].lang;
		}
	}
	return NULL;
}

/* A face's English name, else its first. */
static const char *english_family(FcPattern *font)
{
	FcChar8 *name = NULL, *lang = NULL, *first = NULL;
	for (int i = 0; FcPatternGetString(font, FC_FAMILY, i, &name) == FcResultMatch; i++) {
		if (!first) {
			first = name;
		}
		if (FcPatternGetString(font, FC_FAMILYLANG, i, &lang) == FcResultMatch
			&& strcmp((const char *)lang, "en") == 0) {
			return (const char *)name;
		}
	}
	return (const char *)first;
}

/* A face that has the letters of text, for its role (style: serif,
 * sans-serif, monospace) and the language of the letter missed, as
 * fontconfig orders them: those with the letter missed and as many of the
 * rest as there are first. Unifont -- every letter there is, drawn in
 * pixels -- only when nothing else has it. */
static bool fall_find(const char *style, const char *text, unsigned missed, char *out, size_t n)
{
	FcCharSet *want = FcCharSetCreate();
	if (!want) {
		return false;
	}
	for (const unsigned char *p = (const unsigned char *)text; *p;) {
		unsigned c = next_letter(&p);
		if (!ignorable(c)) {
			FcCharSetAddChar(want, c);
		}
	}
	FcPattern *pat = FcPatternCreate();
	FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)style);
	FcPatternAddCharSet(pat, FC_CHARSET, want);
	FcPatternAddBool(pat, FC_SCALABLE, FcTrue);
	const char *lang = lang_of(missed);
	if (lang) {
		FcPatternAddString(pat, FC_LANG, (const FcChar8 *)lang);
	}
	FcConfigSubstitute(NULL, pat, FcMatchPattern);
	FcDefaultSubstitute(pat);
	FcResult r;
	FcFontSet *fs = FcFontSort(NULL, pat, FcFalse, NULL, &r);
	const char *best = NULL, *last_resort = NULL;
	for (int i = 0; fs && i < fs->nfont && !best; i++) {
		FcCharSet *got = NULL;
		if (FcPatternGetCharSet(fs->fonts[i], FC_CHARSET, 0, &got) != FcResultMatch || !got
			|| !FcCharSetHasChar(got, missed)) {
			continue;
		}
		const char *family = english_family(fs->fonts[i]);
		if (!family) {
			continue;
		}
		if (strncmp(family, "Unifont", 7) == 0) {
			last_resort = last_resort ? last_resort : family;
		} else {
			best = family;
		}
	}
	bool ok = false;
	if (best || last_resort) {
		snprintf(out, n, "%s", best ? best : last_resort);
		ok = true;
	}
	if (fs) {
		FcFontSetDestroy(fs);
	}
	FcPatternDestroy(pat);
	FcCharSetDestroy(want);
	return ok;
}

/* the kind of face each role is, for finding another of the kind */
static const char *const STYLE[DESK_FONT_COUNT] = {
	[DESK_FONT_UI] = "sans-serif", [DESK_FONT_PRINT] = "serif", [DESK_FONT_DISPLAY] = "serif",
	[DESK_FONT_ENGRAVE] = "sans-serif", [DESK_FONT_TYPE] = "monospace",
	[DESK_FONT_SCREEN] = "monospace", [DESK_FONT_HAND] = "serif",
};

static const char *fall_back(int r, int f, unsigned missed, const char *text, const char *near)
{
	unsigned block = missed >> 7;
	const char *found = NULL;
	pthread_mutex_lock(&g_choosing);
	for (int i = 0; i < g_fall_n; i++) {
		if (g_fall[i].region == r && g_fall[i].role == f && g_fall[i].block == block) {
			found = g_fall[i].none ? near : g_fall[i].family;
			break;
		}
	}
	if (!found && g_fall_n < FALLBACKS) {
		int i = g_fall_n++;
		g_fall[i].region = r;
		g_fall[i].role = f;
		g_fall[i].block = block;
		g_fall[i].none = !fall_find(STYLE[f], text, missed, g_fall[i].family,
			sizeof g_fall[i].family);
		found = g_fall[i].none ? near : g_fall[i].family;
	}
	pthread_mutex_unlock(&g_choosing);
	return found ? found : near;
}

const char *desk_font_family_wide(enum desk_font f, const char *text)
{
	int r = atomic_load(&g_region);
	const struct chosen *ch = chosen(r);
	if (f < 0 || f >= DESK_FONT_COUNT) {
		f = DESK_FONT_UI;
	}
	unsigned missed = first_missing(ch[f].wcs, text);
	return missed ? fall_back(r, f, missed, text, ch[f].wide) : ch[f].wide;
}

const char *desk_font_family(enum desk_font f, const char *text)
{
	int r = atomic_load(&g_region);
	const struct chosen *ch = chosen(r);
	if (f < 0 || f >= DESK_FONT_COUNT) {
		f = DESK_FONT_UI;
	}
	if (!text) {
		return g_wide_default ? ch[f].wide : ch[f].latin;
	}
	if (!ch[f].cs) {
		return desk_font_family_wide(f, text);
	}
	for (const unsigned char *p = (const unsigned char *)text; *p;) {
		unsigned c = next_letter(&p);
		/* (from U+2E80 on: the CJK radicals, kana, hangul, ideographs) */
		if (c >= 0x20 && !ignorable(c)
			&& (!FcCharSetHasChar(ch[f].cs, c) || (r != REG_JP && c >= 0x2e80))) {
			return desk_font_family_wide(f, text);
		}
	}
	return ch[f].latin;
}

void desk_font_select(cairo_t *cr, enum desk_font f, const char *text, bool bold,
	bool italic)
{
	cairo_select_font_face(cr, desk_font_family(f, text),
		italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
		bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
}

void desk_font_describe(char *buf, size_t n)
{
	const struct chosen *ch = chosen(atomic_load(&g_region));
	size_t o = 0;
	buf[0] = '\0';
	for (int i = 0; i < DESK_FONT_COUNT && o < n; i++) {
		int k = snprintf(buf + o, n - o, "%s%s=%s/%s", i ? ", " : "", ROLES[i].name,
			ch[i].latin, ch[i].wide);
		if (k < 0) {
			break;
		}
		o += (size_t)k;
	}
}

/* ---- rr/shelf-perf: the faces text is set in, kept ----------------------
 *
 * cairo (1.18.6 here) finds a scaled font it has made again only if it was
 * the last one asked for, when it was asked for by a family name (the toy
 * API, cairo_select_font_face): its key is the face it was asked for by
 * and its hash the face that face resolves to, so the two never meet. Any
 * text set in one face and then another drew every one of its letters
 * from the outline again -- a page of the book of every program, which
 * changes face and size for each line, did 1,350 of them each time it was
 * drawn, a third of the 80 ms it took (2026-11-26, perf; a hand on one line
 * of it, 513 for a strip 59 pixels high).
 *
 * So the face is resolved here once, as cairo resolves it (_cairo_ft_
 * resolve_pattern: the size in pixels, fontconfig's rules, the surface's
 * and the context's font options, the best match) -- once, at one size
 * (KEPT_PX), where cairo keeps whichever size it resolved first
 * (_cairo_ft_font_face_get_implementation), which with two threads drawing
 * would be whichever got there first -- and the context handed that: a face
 * cairo looks up by itself, whose scaled fonts it finds again, glyphs and
 * all. The same file, the same options: the same pixels.
 * Called once the face, size and transform the text is set with are all
 * in place; nothing changes when the face is not a toy one. */
#define KEPT_FACES 192
/* the size every face is resolved at: one face for all the sizes it is set
 * at (so cairo finds its scaled fonts, glyphs and all, again), and which
 * one never hangs on which size, or which thread, asked for it first */
#define KEPT_PX 16.0

static struct kept_face {
	cairo_font_face_t *face;
	char family[96];
	int slant, weight, stype;
	unsigned long opts;
	unsigned long used;
} g_kept[KEPT_FACES];
static unsigned long g_kept_clock;
static pthread_mutex_t g_kept_lock = PTHREAD_MUTEX_INITIALIZER;

/* (under g_kept_lock) the one kept for this, or -1, and the place to keep
 * one in: an empty one, or the one asked for longest ago */
static int kept_find_locked(const char *family, int slant, int weight, int stype,
	unsigned long oh, int *slot)
{
	int at = -1;
	for (int i = 0; i < KEPT_FACES; i++) {
		struct kept_face *k = &g_kept[i];
		if (!k->face) {
			if (at < 0 || g_kept[at].face) {
				at = i;
			}
			continue;
		}
		if (k->slant == slant && k->weight == weight && k->opts == oh
			&& k->stype == stype && strcmp(k->family, family) == 0) {
			return i;
		}
		if (at < 0 || (g_kept[at].face && k->used < g_kept[at].used)) {
			at = i;
		}
	}
	*slot = at < 0 ? 0 : at;
	return -1;
}

/* (under g_kept_lock) a reference of the caller's own to the one kept at i */
static cairo_font_face_t *kept_take_locked(int i)
{
	g_kept[i].used = ++g_kept_clock;
	return cairo_font_face_reference(g_kept[i].face);
}

void desk_font_keep(cairo_t *cr)
{
	cairo_font_face_t *face = cairo_get_font_face(cr);
	if (cairo_font_face_status(face) != CAIRO_STATUS_SUCCESS
		|| cairo_font_face_get_type(face) != CAIRO_FONT_TYPE_TOY) {
		return;
	}
	const char *family = cairo_toy_font_face_get_family(face);
	int slant = cairo_toy_font_face_get_slant(face);
	int weight = cairo_toy_font_face_get_weight(face);
	if (!family || strlen(family) >= sizeof g_kept[0].family) {
		return;
	}
	/* the options it is resolved with: the surface's, under the context's */
	cairo_surface_t *target = cairo_get_target(cr);
	cairo_font_options_t *opt = cairo_font_options_create();
	cairo_font_options_t *own = cairo_font_options_create();
	cairo_surface_get_font_options(target, opt);
	cairo_get_font_options(cr, own);
	cairo_font_options_merge(opt, own);
	cairo_font_options_destroy(own);
	unsigned long oh = cairo_font_options_hash(opt);
	int stype = (int)cairo_surface_get_type(target);

	int slot = 0;
	pthread_mutex_lock(&g_kept_lock);
	int i = kept_find_locked(family, slant, weight, stype, oh, &slot);
	if (i >= 0) {
		cairo_font_face_t *f = kept_take_locked(i);
		pthread_mutex_unlock(&g_kept_lock);
		cairo_font_options_destroy(opt);
		cairo_set_font_face(cr, f);
		cairo_font_face_destroy(f);
		return;
	}
	pthread_mutex_unlock(&g_kept_lock);

	/* as cairo makes it from the toy face (_cairo_ft_font_face_create_for_
	 * toy) and resolves it for a size (_cairo_ft_resolve_pattern) */
	FcPattern *pat = FcPatternCreate();
	if (!pat) {
		cairo_font_options_destroy(opt);
		return;
	}
	FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)family);
	FcPatternAddInteger(pat, FC_SLANT, slant == CAIRO_FONT_SLANT_ITALIC ? FC_SLANT_ITALIC
		: slant == CAIRO_FONT_SLANT_OBLIQUE ? FC_SLANT_OBLIQUE : FC_SLANT_ROMAN);
	FcPatternAddInteger(pat, FC_WEIGHT,
		weight == CAIRO_FONT_WEIGHT_BOLD ? FC_WEIGHT_BOLD : FC_WEIGHT_MEDIUM);
	FcPatternAddDouble(pat, FC_PIXEL_SIZE, KEPT_PX);
	FcConfigSubstitute(NULL, pat, FcMatchPattern);
	cairo_ft_font_options_substitute(opt, pat);
	FcDefaultSubstitute(pat);
	FcResult res;
	FcPattern *match = FcFontMatch(NULL, pat, &res);
	FcPatternDestroy(pat);
	cairo_font_options_destroy(opt);
	if (!match) {
		return;
	}
	cairo_font_face_t *nf = cairo_ft_font_face_create_for_pattern(match);
	FcPatternDestroy(match);
	if (cairo_font_face_status(nf) != CAIRO_STATUS_SUCCESS) {
		cairo_font_face_destroy(nf);
		return;
	}
	/* Kept, and a reference of this call's own taken before the lock is
	 * let go: another thread may let the kept one go the moment it is.
	 * One put in meanwhile by another thread, for the same, is used and
	 * this one let go. */
	cairo_font_face_t *gone = NULL, *use;
	pthread_mutex_lock(&g_kept_lock);
	i = kept_find_locked(family, slant, weight, stype, oh, &slot);
	if (i >= 0) {
		use = kept_take_locked(i);
		gone = nf;
	} else {
		struct kept_face *k = &g_kept[slot];
		gone = k->face;
		*k = (struct kept_face){ .face = nf, .slant = slant, .weight = weight, .stype = stype,
.opts = oh, .used = ++g_kept_clock };
		snprintf(k->family, sizeof k->family, "%s", family);
		use = cairo_font_face_reference(nf);
	}
	pthread_mutex_unlock(&g_kept_lock);
	if (gone) {
		cairo_font_face_destroy(gone);
	}
	cairo_set_font_face(cr, use);
	cairo_font_face_destroy(use);
}
/* ---- end rr/shelf-perf ---- */

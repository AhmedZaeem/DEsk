/* Tanzaku: the strips, what is written on them, and their file (tanzaku.h). */

#include "tanzaku.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---- the dyes ------------------------------------------------------
 *
 * Ronin Night: the dyes as a paper lantern shows them, a little warm and
 * never bright. Every ink is at least 5:1 against its paper (WCAG AA for
 * text of any size): indigo 8.2, persimmon 5.4, green 8.3, rose 8.8,
 * cream 12.7. */

#define HEX(v) { ((v) >> 16 & 0xff) / 255.0, ((v) >> 8 & 0xff) / 255.0, ((v) & 0xff) / 255.0 }

static const struct tz_dye RONIN_NIGHT[TZ_COLOURS] = {
	[TZ_INDIGO] = { HEX(0x2f3e5a), HEX(0x62729a), HEX(0x26324a), HEX(0xe8e0cb), 1.0 },
	[TZ_PERSIMMON] = { HEX(0xc67a52), HEX(0xde9e78), HEX(0xa9603c), HEX(0x1f130d), 0.0 },
	[TZ_GREEN] = { HEX(0xa9bc8c), HEX(0xcad6b2), HEX(0x8fa274), HEX(0x1c1d16), 0.0 },
	[TZ_ROSE] = { HEX(0xddb0a3), HEX(0xf0d0c4), HEX(0xc4968a), HEX(0x26181a), 0.0 },
	[TZ_CREAM] = { HEX(0xe7dcc2), HEX(0xf8f1df), HEX(0xcbbd9e), HEX(0x1e1a16), 0.35 },
};

static const struct tz_dye *g_dyes = RONIN_NIGHT;

const struct tz_dye *tz_palette(int colour)
{
	if (colour < 0 || colour >= TZ_COLOURS) {
		colour = TZ_CREAM;
	}
	return &g_dyes[colour];
}

static unsigned g_palette_gen;

unsigned tz_palette_gen(void)
{
	return g_palette_gen;
}

void tz_palette_set(const struct tz_dye *dyes)
{
	/* copied: a theme may hand over an array of its own that does not last */
	static struct tz_dye theirs[TZ_COLOURS];
	g_palette_gen++;   /* (pictures kept in the old dyes are not taken for the new: tz_palette_gen) */
	if (dyes) {
		memcpy(theirs, dyes, sizeof theirs);
		g_dyes = theirs;
	} else {
		g_dyes = RONIN_NIGHT;
	}
}

static const char *const NAMES[TZ_COLOURS] = {
	[TZ_INDIGO] = "indigo", [TZ_PERSIMMON] = "persimmon", [TZ_GREEN] = "green",
	[TZ_ROSE] = "rose", [TZ_CREAM] = "cream",
};
/* and as the dyers call them */
static const char *const NAMES_JA[TZ_COLOURS] = {
	[TZ_INDIGO] = "ai", [TZ_PERSIMMON] = "kaki", [TZ_GREEN] = "wakatake",
	[TZ_ROSE] = "toki", [TZ_CREAM] = "kinari",
};

const char *tz_colour_name(int colour)
{
	return colour >= 0 && colour < TZ_COLOURS ? NAMES[colour] : "cream";
}

int tz_colour_parse(const char *s)
{
	if (!s) {
		return -1;
	}
	for (int i = 0; i < TZ_COLOURS; i++) {
		if (!strcmp(s, NAMES[i]) || !strcmp(s, NAMES_JA[i])) {
			return i;
		}
	}
	return -1;
}

/* ---- the writing ---------------------------------------------------- */

static uint32_t utf8_at(const char *s, int *len)
{
	const unsigned char *p = (const unsigned char *)s;
	if (p[0] < 0x80) {
		*len = p[0] ? 1 : 0;
		return p[0];
	}
	int n = p[0] >= 0xf0 ? 4 : p[0] >= 0xe0 ? 3 : p[0] >= 0xc0 ? 2 : 1;
	uint32_t c = n == 4 ? p[0] & 0x07u : n == 3 ? p[0] & 0x0fu : n == 2 ? p[0] & 0x1fu : 0xfffdu;
	for (int i = 1; i < n; i++) {
		if ((p[i] & 0xc0) != 0x80) {
			*len = i;
			return 0xfffd;
		}
		c = (c << 6) | (p[i] & 0x3fu);
	}
	*len = n;
	return c;
}

static bool is_cjk(uint32_t c)
{
	return (c >= 0x3040 && c <= 0x30ff)      /* kana */
		|| (c >= 0x3400 && c <= 0x4dbf)      /* CJK extension A */
		|| (c >= 0x4e00 && c <= 0x9fff)      /* CJK */
		|| (c >= 0xf900 && c <= 0xfaff)      /* compatibility ideographs */
		|| (c >= 0xac00 && c <= 0xd7af)      /* hangul */
		|| (c >= 0x1100 && c <= 0x11ff)
		|| (c >= 0x31f0 && c <= 0x31ff)      /* small kana */
		|| (c >= 0x20000 && c <= 0x3134f);
}

/* letters of a script written across: Latin, Greek, Cyrillic, Arabic... */
static bool is_across_letter(uint32_t c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xc0 && c <= 0x24f && c != 0xd7
		&& c != 0xf7) || (c >= 0x370 && c <= 0x1fff && !(c >= 0x1100 && c <= 0x11ff))
		|| (c >= 0xff21 && c <= 0xff3a) || (c >= 0xff41 && c <= 0xff5a);
}

bool tz_cjk_only(const char *text)
{
	bool cjk = false;
	for (int i = 0; text && text[i];) {
		int n;
		uint32_t c = utf8_at(text + i, &n);
		if (n <= 0) {
			break;
		}
		if (is_across_letter(c)) {
			return false;
		}
		cjk = cjk || is_cjk(c);
		i += n;
	}
	return cjk;
}

bool tz_vertical(const struct tz_strip *s)
{
	return s->writing == TZ_DOWN || (s->writing == TZ_AUTO && tz_cjk_only(s->text));
}

int tz_utf8_next(const char *text, int at)
{
	if (at < 0) {
		return 0;
	}
	if (!text[at]) {
		return at;
	}
	at++;
	while (text[at] && ((unsigned char)text[at] & 0xc0) == 0x80) {
		at++;
	}
	return at;
}

int tz_utf8_prev(const char *text, int at)
{
	if (at <= 0) {
		return 0;
	}
	at--;
	while (at > 0 && ((unsigned char)text[at] & 0xc0) == 0x80) {
		at--;
	}
	return at;
}

int tz_insert(char *text, size_t cap, int caret, const char *s)
{
	size_t len = strlen(text), add = strlen(s);
	if (caret < 0 || (size_t)caret > len) {
		caret = (int)len;
	}
	if (len + add + 1 > cap) {
		/* as much as fits, to a whole character */
		add = cap - len - 1;
		while (add > 0 && ((unsigned char)s[add] & 0xc0) == 0x80) {
			add--;
		}
	}
	if (add == 0) {
		return caret;
	}
	memmove(text + caret + add, text + caret, len - (size_t)caret + 1);
	memcpy(text + caret, s, add);
	return caret + (int)add;
}

size_t tz_fit_prefix(const struct tz_strip *base, int caret, const char *s,
	bool (*fit)(const struct tz_strip *s, void *data), void *data)
{
	/* where each character of it ends */
	int ends[TZ_TEXT];
	int n = 0;
	for (int at = 0; s[at] && n < TZ_TEXT;) {
		at = tz_utf8_next(s, at);
		ends[n++] = at;
	}
	struct tz_strip tmp, *t = &tmp;
	char part[TZ_TEXT];
	int lo = 0, hi = n;   /* lo characters fit; more than hi do not */
	while (lo < hi) {
		int mid = (lo + hi + 1) / 2;
		size_t len = (size_t)ends[mid - 1];
		if (len >= sizeof part) {
			hi = mid - 1;
			continue;
		}
		memcpy(part, s, len);
		part[len] = '\0';
		*t = *base;
		size_t before = strlen(t->text);
		tz_insert(t->text, sizeof t->text, caret, part);
		if (strlen(t->text) == before + len && fit(t, data)) {
			lo = mid;
		} else {
			hi = mid - 1;
		}
	}
	return lo ? (size_t)ends[lo - 1] : 0;
}

int tz_cut(char *text, int a, int b)
{
	int len = (int)strlen(text);
	if (a > b) {
		int t = a;
		a = b;
		b = t;
	}
	a = a < 0 ? 0 : a > len ? len : a;
	b = b < 0 ? 0 : b > len ? len : b;
	memmove(text + a, text + b, (size_t)(len - b) + 1);
	return a;
}

/* ---- the file ---------------------------------------------------------
 *
 * Plain text, a block to a strip:
 *
 *   [strip]
 *   id = 2718
 *   colour = indigo
 *   writing = down
 *   screen = HDMI-A-1
 *   x = 1212
 *   y = 388
 *   text = first line\nsecond line
 *
 * In text a newline is \n and a backslash \\. What is not understood is
 * passed over, so that a file damaged or written by a later desk is read
 * as far as it makes sense. */

void tz_file_path(char *out, size_t n)
{
	const char *dh = getenv("XDG_DATA_HOME");
	const char *home = getenv("HOME");
	if (dh && *dh) {
		snprintf(out, n, "%s/desk/tanzaku", dh);
	} else if (home && *home) {
		snprintf(out, n, "%s/.local/share/desk/tanzaku", home);
	} else if (n) {
		out[0] = '\0';
	}
}

static char *trim(char *s)
{
	while (*s == ' ' || *s == '\t') {
		s++;
	}
	size_t n = strlen(s);
	while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) {
		s[--n] = '\0';
	}
	return s;
}

static void unescape(const char *in, char *out, size_t cap)
{
	size_t o = 0;
	for (size_t i = 0; in[i] && o + 1 < cap; i++) {
		char c = in[i];
		if (c == '\\' && in[i + 1]) {
			i++;
			c = in[i] == 'n' ? '\n' : in[i] == 't' ? '\t' : in[i];
		}
		if ((unsigned char)c < 0x20 && c != '\n' && c != '\t') {
			continue;
		}
		out[o++] = c;
	}
	/* never half a character at the end */
	while (o > 0 && ((unsigned char)out[o - 1] & 0x80)) {
		size_t st = o - 1;
		while (st > 0 && ((unsigned char)out[st] & 0xc0) == 0x80) {
			st--;
		}
		unsigned char lead = (unsigned char)out[st];
		size_t want = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1;
		if (o - st == want) {
			break;
		}
		o = st;
	}
	out[o] = '\0';
}

static bool number(const char *s, double lo, double hi, double *out)
{
	char *end = NULL;
	errno = 0;
	double v = strtod(s, &end);
	if (end == s || errno || !isfinite(v)) {
		return false;
	}
	*out = v < lo ? lo : v > hi ? hi : v;
	return true;
}

/* a strip read is kept if it has something on it */
static bool keep(struct tz_strip *s, int *n, int max, bool open)
{
	if (!open || *n >= max || !s->text[0]) {
		return false;
	}
	(*n)++;
	return true;
}

int tz_parse(const char *buf, struct tz_strip *out, int max)
{
	int n = 0;
	bool open = false;
	struct tz_strip cur;
	memset(&cur, 0, sizeof cur);
	const char *p = buf ? buf : "";
	while (*p && n < max) {
		const char *nl = strchr(p, '\n');
		size_t len = nl ? (size_t)(nl - p) : strlen(p);
		char line[TZ_TEXT * 2 + 64];
		if (len >= sizeof line) {
			len = sizeof line - 1;   /* (too long to be ours: what fits is read) */
		}
		memcpy(line, p, len);
		line[len] = '\0';
		p = nl ? nl + 1 : p + strlen(p);
		char *l = trim(line);
		if (!*l || *l == '#') {
			continue;
		}
		if (!strcmp(l, "[strip]")) {
			if (keep(&cur, &n, max, open)) {
				out[n - 1] = cur;
			}
			memset(&cur, 0, sizeof cur);
			cur.colour = TZ_CREAM;
			cur.writing = TZ_AUTO;
			cur.id = (unsigned)(n * 7919 + 17);
			open = true;
			continue;
		}
		char *eq = strchr(l, '=');
		if (!open || !eq) {
			continue;
		}
		*eq = '\0';
		char *key = trim(l), *val = trim(eq + 1);
		double v;
		if (!strcmp(key, "id") && number(val, 0, 4294967295.0, &v)) {
			cur.id = (unsigned)v;
		} else if (!strcmp(key, "colour") || !strcmp(key, "color")) {
			int c = tz_colour_parse(val);
			cur.colour = c >= 0 ? c : TZ_CREAM;
		} else if (!strcmp(key, "writing")) {
			cur.writing = !strcmp(val, "down") ? TZ_DOWN : !strcmp(val, "across") ? TZ_ACROSS : TZ_AUTO;
		} else if (!strcmp(key, "screen")) {
			snprintf(cur.screen, sizeof cur.screen, "%s", val);
		} else if (!strcmp(key, "x") && number(val, -100000, 100000, &v)) {
			cur.x = v;
		} else if (!strcmp(key, "y") && number(val, -100000, 100000, &v)) {
			cur.y = v;
		} else if (!strcmp(key, "text")) {
			unescape(val, cur.text, sizeof cur.text);
		}
	}
	if (keep(&cur, &n, max, open)) {
		out[n - 1] = cur;
	}
	return n;
}

char *tz_format(const struct tz_strip *s, int n)
{
	char *out = NULL;
	size_t outn = 0;
	FILE *f = open_memstream(&out, &outn);
	if (!f) {
		return NULL;
	}
	fputs("# DEsk: the tanzaku pinned to the desk (docs/TANZAKU.md)\n", f);
	for (int i = 0; i < n; i++) {
		if (!s[i].text[0]) {
			continue;
		}
		fprintf(f, "\n[strip]\nid = %u\ncolour = %s\nwriting = %s\nscreen = %s\nx = %.0f\ny = %.0f\ntext = ",
			s[i].id, tz_colour_name(s[i].colour),
			s[i].writing == TZ_DOWN ? "down" : s[i].writing == TZ_ACROSS ? "across" : "auto",
			s[i].screen, s[i].x, s[i].y);
		for (const char *c = s[i].text; *c; c++) {
			if (*c == '\n') {
				fputs("\\n", f);
			} else if (*c == '\\') {
				fputs("\\\\", f);
			} else if (*c == '\t') {
				fputs("\\t", f);
			} else {
				fputc(*c, f);
			}
		}
		fputc('\n', f);
	}
	if (fclose(f) != 0) {
		free(out);
		return NULL;
	}
	return out;
}

int tz_load(struct tz_strip *out, int max)
{
	char path[512];
	tz_file_path(path, sizeof path);
	FILE *f = path[0] ? fopen(path, "re") : NULL;
	if (!f) {
		return 0;
	}
	/* (never more than a strip's worth a strip, and some to spare) */
	size_t cap = (size_t)max * (TZ_TEXT * 2 + 256) + 4096, used = 0;
	char *buf = malloc(cap + 1);
	if (!buf) {
		fclose(f);
		return 0;
	}
	size_t got;
	while (used < cap && (got = fread(buf + used, 1, cap - used, f)) > 0) {
		used += got;
	}
	fclose(f);
	buf[used] = '\0';
	/* a NUL in the middle ends it there, as it would any other reader */
	int n = tz_parse(buf, out, max);
	free(buf);
	return n;
}

/* One writer at a time, and never an older picture of the strips over a newer one: each save is
 * numbered as it is asked for (on the desk's own thread), and one that comes to the file after a
 * later one has been written is let go of. */
static pthread_mutex_t g_writing = PTHREAD_MUTEX_INITIALIZER;
static unsigned long g_asked, g_written;

/* (path is worked out by the caller, on the desk's own thread: the environment it is read from is
 * not to be read here, on a thread of its own, while the desk may be setting DISPLAY for X) */
static bool write_out(const char *path, const char *text, unsigned long gen)
{
	char tmp[540];
	if (!path[0]) {
		return false;
	}
	pthread_mutex_lock(&g_writing);
	if (gen <= g_written) {
		pthread_mutex_unlock(&g_writing);
		return true;   /* (a newer one is already there) */
	}
	/* the folders to it, as many as are not there yet (a new account has no ~/.local/share) */
	char dir[512];
	snprintf(dir, sizeof dir, "%s", path);
	for (char *p = dir + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			mkdir(dir, 0700);
			*p = '/';
		}
	}
	snprintf(tmp, sizeof tmp, "%s.%ld.tmp", path, (long)getpid());
	FILE *f = fopen(tmp, "we");
	bool ok = f != NULL;
	if (f) {
		ok = fputs(text, f) >= 0;
		ok = fflush(f) == 0 && ok;
		ok = fsync(fileno(f)) == 0 && ok;   /* on the disk before it takes the old one's name */
		ok = fclose(f) == 0 && ok;
	}
	if (!ok || rename(tmp, path) != 0) {
		fprintf(stderr, "desk: cannot keep the tanzaku in %s\n", path);
		unlink(tmp);
		pthread_mutex_unlock(&g_writing);
		return false;
	}
	/* and the new name itself kept */
	char *slash = strrchr(dir, '/');
	if (slash) {
		*slash = '\0';
		int fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
		if (fd >= 0) {
			fsync(fd);
			close(fd);
		}
	}
	g_written = gen;
	pthread_mutex_unlock(&g_writing);
	return true;
}

bool tz_save(const struct tz_strip *s, int n)
{
	char path[512];
	tz_file_path(path, sizeof path);
	char *text = tz_format(s, n);
	if (!text) {
		return false;
	}
	bool ok = write_out(path, text, ++g_asked);
	free(text);
	return ok;
}

struct later {
	char path[512];
	char *text;
	unsigned long gen;
};

static void *write_later(void *data)
{
	struct later *j = data;
	write_out(j->path, j->text, j->gen);
	free(j->text);
	free(j);
	return NULL;
}

bool tz_save_later(const struct tz_strip *s, int n)
{
	struct later *j = malloc(sizeof *j);
	if (!j) {
		return tz_save(s, n);
	}
	tz_file_path(j->path, sizeof j->path);   /* (here, not on the thread) */
	j->text = tz_format(s, n);
	if (!j->text) {
		free(j);
		return false;
	}
	j->gen = ++g_asked;
	pthread_t t;
	pthread_attr_t at;
	bool started = pthread_attr_init(&at) == 0;
	if (started) {
		pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
		started = pthread_create(&t, &at, write_later, j) == 0;
		pthread_attr_destroy(&at);
	}
	if (!started) {
		write_later(j);   /* (here and now, then) */
	}
	return true;
}

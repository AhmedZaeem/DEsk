/* rr/workstation: the parts of the editor's workstation that are plain C
 * (include/workstation.h, docs/redronin/WORKSTATION.md). */

#define _GNU_SOURCE
#include "workstation.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* ---- shell.conf ---------------------------------------------------- */

void ws_conf_defaults(struct ws_conf *c)
{
	memset(c, 0, sizeof *c);
	c->on = true;
	c->auto_enter = true;
	c->spawn_terminal = true;
	c->strips = true;
	c->incense = true;
	c->status = true;
	c->hush = true;
	c->incense_min = 25;
	snprintf(c->tag, sizeof c->tag, "work");
}

static bool yes_no(const char *v, bool *out)
{
	if (!strcasecmp(v, "yes") || !strcasecmp(v, "on") || !strcasecmp(v, "true") || !strcmp(v, "1")) {
		*out = true;
		return true;
	}
	if (!strcasecmp(v, "no") || !strcasecmp(v, "off") || !strcasecmp(v, "false") || !strcmp(v, "0")) {
		*out = false;
		return true;
	}
	return false;
}

static void put(char *dst, size_t n, const char *v)
{
	snprintf(dst, n, "%s", v);
}

bool ws_conf_key(struct ws_conf *c, const char *key, const char *val, char *why, size_t whyn)
{
	if (why && whyn) {
		why[0] = '\0';
	}
	static const struct { const char *key; size_t off; } FLAGS[] = {
		{ "workstation", offsetof(struct ws_conf, on) },
		{ "workstation_auto", offsetof(struct ws_conf, auto_enter) },
		{ "workstation_terminal_slot", offsetof(struct ws_conf, spawn_terminal) },
		{ "workstation_strips", offsetof(struct ws_conf, strips) },
		{ "workstation_incense", offsetof(struct ws_conf, incense) },
		{ "workstation_status", offsetof(struct ws_conf, status) },
		{ "workstation_hush", offsetof(struct ws_conf, hush) },
	};
	for (size_t i = 0; i < sizeof FLAGS / sizeof FLAGS[0]; i++) {
		if (!strcmp(key, FLAGS[i].key)) {
			bool *b = (bool *)((char *)c + FLAGS[i].off);
			if (!yes_no(val, b) && why && whyn) {
				snprintf(why, whyn, "%s is on or off, not \"%s\"", key, val);
			}
			return true;
		}
	}
	if (!strcmp(key, "editor")) {
		const char *v = val;
		if (!strcasecmp(v, "none") || !strcasecmp(v, "off") || !strcasecmp(v, "no")) {
			v = "";
		}
		if (strchr(v, '/') || strchr(v, ' ')) {
			if (why && whyn) {
				snprintf(why, whyn, "editor is a desktop file id or an app id (android-studio, "
					"code ...), not \"%s\": a command goes in workstation_editor_command", val);
			}
			return true;
		}
		put(c->editor, sizeof c->editor, v);
		return true;
	}
	if (!strcmp(key, "workstation_editor_command")) {
		put(c->editor_command, sizeof c->editor_command, val);
		return true;
	}
	if (!strcmp(key, "workstation_terminal")) {
		put(c->terminal, sizeof c->terminal, strcasecmp(val, "auto") ? val : "");
		return true;
	}
	if (!strcmp(key, "workstation_projects")) {
		put(c->projects, sizeof c->projects, val);
		return true;
	}
	if (!strcmp(key, "workstation_tag")) {
		const char *v = val[0] == '#' ? val + 1 : val;
		bool ok = v[0] != '\0' && strlen(v) < sizeof c->tag;
		for (const char *p = v; ok && *p; p++) {
			ok = !isspace((unsigned char)*p) && *p != ':';
		}
		if (ok) {
			put(c->tag, sizeof c->tag, v);
		} else if (why && whyn) {
			snprintf(why, whyn, "workstation_tag is one word (work), not \"%s\"", val);
		}
		return true;
	}
	if (!strcmp(key, "workstation_incense_minutes")) {
		char *end = NULL;
		long m = strtol(val, &end, 10);
		if (end && end != val && !*end && m >= 5 && m <= 120) {
			c->incense_min = (int)m;
		} else if (why && whyn) {
			snprintf(why, whyn, "workstation_incense_minutes is 5 to 120, not \"%s\"", val);
		}
		return true;
	}
	return false;
}

bool ws_conf_active(const struct ws_conf *c)
{
	return c->on && c->editor[0];
}

/* ---- which windows are the editor's -------------------------------- */

/* the ids an editor's windows go by, besides its own name */
static const struct { const char *editor; const char *ids; const char *label; } EDITORS[] = {
	{ "android-studio", "jetbrains-studio android-studio android-studio-canary "
		"android-studio-beta jetbrains-studio-canary", "Android Studio" },
	{ "jetbrains-studio", "jetbrains-studio android-studio", "Android Studio" },
	{ "intellij-idea", "jetbrains-idea jetbrains-idea-ce idea", "IntelliJ IDEA" },
	{ "idea", "jetbrains-idea jetbrains-idea-ce", "IntelliJ IDEA" },
	{ "pycharm", "jetbrains-pycharm jetbrains-pycharm-ce", "PyCharm" },
	{ "clion", "jetbrains-clion", "CLion" },
	{ "code", "code code-oss code-url-handler visual-studio-code", "VS Code" },
	{ "visual-studio-code", "code code-oss", "VS Code" },
	{ "code-oss", "code-oss code", "Code - OSS" },
	{ "codium", "vscodium codium", "VSCodium" },
	{ "vscodium", "vscodium codium", "VSCodium" },
	{ "cursor", "cursor cursor-url-handler", "Cursor" },
	{ "zed", "dev.zed.zed dev.zed.zed-preview zed zeditor", "Zed" },
	{ "dev.zed.zed", "dev.zed.zed zed", "Zed" },
	{ "kate", "org.kde.kate kate", "Kate" },
	{ "org.kde.kate", "org.kde.kate kate", "Kate" },
	{ "gedit", "org.gnome.gedit gedit", "gedit" },
	{ "org.gnome.gedit", "org.gnome.gedit gedit", "gedit" },
	{ "gnome-text-editor", "org.gnome.texteditor gnome-text-editor", "Text Editor" },
	{ "sublime_text", "sublime_text sublime-text", "Sublime Text" },
	{ "emacs", "emacs", "Emacs" },
	{ "geany", "geany", "Geany" },
	{ "lapce", "dev.lapce.lapce lapce", "Lapce" },
};

/* the editor without .desktop, lower case, into out */
static void editor_stem(const char *editor, char *out, size_t n)
{
	snprintf(out, n, "%s", editor ? editor : "");
	size_t l = strlen(out);
	if (l > 8 && !strcasecmp(out + l - 8, ".desktop")) {
		out[l - 8] = '\0';
	}
	for (char *p = out; *p; p++) {
		*p = (char)tolower((unsigned char)*p);
	}
}

static bool word_in(const char *list, const char *w)
{
	size_t n = strlen(w);
	for (const char *p = list; n && (p = strcasestr(p, w));) {
		bool start = p == list || p[-1] == ' ';
		bool end = p[n] == '\0' || p[n] == ' ';
		if (start && end) {
			return true;
		}
		p += n;
	}
	return false;
}

bool ws_editor_matches(const char *editor, const char *also_class, const char *program_id)
{
	if (!editor || !editor[0] || !program_id || !program_id[0]) {
		return false;
	}
	char stem[WS_NAME], id[WS_NAME];
	editor_stem(editor, stem, sizeof stem);
	editor_stem(program_id, id, sizeof id);
	if (!strcmp(stem, id) || (also_class && also_class[0] && !strcasecmp(also_class, program_id))) {
		return true;
	}
	for (size_t i = 0; i < sizeof EDITORS / sizeof EDITORS[0]; i++) {
		if (!strcmp(stem, EDITORS[i].editor) && word_in(EDITORS[i].ids, id)) {
			return true;
		}
	}
	return false;
}

const char *ws_editor_label(const char *editor)
{
	static char stem[WS_NAME];
	editor_stem(editor, stem, sizeof stem);
	for (size_t i = 0; i < sizeof EDITORS / sizeof EDITORS[0]; i++) {
		if (!strcmp(stem, EDITORS[i].editor)) {
			return EDITORS[i].label;
		}
	}
	snprintf(stem, sizeof stem, "%s", editor ? editor : "");
	return stem;
}

/* ---- the project a title names ------------------------------------- */

static bool is_dir(const char *p)
{
	struct stat st;
	return p[0] && stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static void trim(char *s)
{
	char *a = s;
	while (*a == ' ' || *a == '\t') {
		a++;
	}
	memmove(s, a, strlen(a) + 1);
	size_t n = strlen(s);
	while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) {
		s[--n] = '\0';
	}
}

/* the title cut into its parts: at " - ", " – ", " — ", "[", "]", "(", ")", " | " */
static int title_parts(const char *title, char parts[][WS_PATH], int max)
{
	static const char *const CUTS[] = { " - ", " \xe2\x80\x93 ", " \xe2\x80\x94 ", " | ", "[", "]",
		"(", ")", " \xc2\xb7 " };
	int n = 0;
	const char *p = title;
	while (*p && n < max) {
		const char *best = NULL;
		size_t blen = 0;
		for (size_t i = 0; i < sizeof CUTS / sizeof CUTS[0]; i++) {
			const char *q = strstr(p, CUTS[i]);
			if (q && (!best || q < best)) {
				best = q;
				blen = strlen(CUTS[i]);
			}
		}
		size_t len = best ? (size_t)(best - p) : strlen(p);
		if (len >= WS_PATH) {
			len = WS_PATH - 1;
		}
		memcpy(parts[n], p, len);
		parts[n][len] = '\0';
		trim(parts[n]);
		if (parts[n][0]) {
			n++;
		}
		if (!best) {
			break;
		}
		p = best + blen;
	}
	return n;
}

bool ws_project_from_title(const char *title, const char *home, const char *extra, char *out,
	size_t n)
{
	out[0] = '\0';
	if (!title || !title[0]) {
		return false;
	}
	char parts[12][WS_PATH];
	int k = title_parts(title, parts, 12);
	char path[WS_PATH * 2];
	/* a path first: "proj [~/src/proj]", "file.c (~/src/proj) - gedit" */
	for (int i = 0; i < k; i++) {
		const char *p = parts[i];
		if (p[0] == '~' && p[1] == '/' && home && home[0]) {
			snprintf(path, sizeof path, "%s%s", home, p + 1);
		} else if (p[0] == '/') {
			snprintf(path, sizeof path, "%s", p);
		} else {
			continue;
		}
		/* a file's path: the folder it is in */
		if (!is_dir(path)) {
			char *slash = strrchr(path, '/');
			if (slash && slash != path) {
				*slash = '\0';
			}
		}
		if (is_dir(path) && strlen(path) < n) {
			snprintf(out, n, "%s", path);
			return true;
		}
	}
	if (!home || !home[0]) {
		return false;
	}
	/* then a word that is a project's folder: in the order the parts come (JetBrains puts
	 * the project first, VS Code the file, then the folder) */
	static const char *const ROOTS[] = { "Projects", "projects", "AndroidStudioProjects",
		"StudioProjects", "IdeaProjects", "src", "code", "dev", "work", "git", "repos", "Code",
		"Documents", "" };
	for (int i = 0; i < k; i++) {
		const char *w = parts[i];
		if (strchr(w, '/') || !strcmp(w, ".") || !strcmp(w, "..") || w[0] == '.') {
			continue;
		}
		/* extra folders first: what the user said */
		if (extra && extra[0]) {
			const char *e = extra;
			while (*e) {
				const char *c = strchr(e, ':');
				size_t len = c ? (size_t)(c - e) : strlen(e);
				char root[WS_PATH];
				if (len > 0 && len < sizeof root) {
					memcpy(root, e, len);
					root[len] = '\0';
					if (root[0] == '~' && root[1] == '/') {
						char r2[WS_PATH];
						snprintf(r2, sizeof r2, "%s%s", home, root + 1);
						snprintf(root, sizeof root, "%s", r2);
					}
					snprintf(path, sizeof path, "%s/%s", root, w);
					if (is_dir(path) && strlen(path) < n) {
						snprintf(out, n, "%s", path);
						return true;
					}
				}
				e += len + (c ? 1 : 0);
			}
		}
		for (size_t r = 0; r < sizeof ROOTS / sizeof ROOTS[0]; r++) {
			if (ROOTS[r][0]) {
				snprintf(path, sizeof path, "%s/%s/%s", home, ROOTS[r], w);
			} else {
				snprintf(path, sizeof path, "%s/%s", home, w);
			}
			if (is_dir(path) && strlen(path) < n) {
				snprintf(out, n, "%s", path);
				return true;
			}
		}
	}
	return false;
}

/* ---- git, read and not run ------------------------------------------ */

/* is a under b (b itself not), path by path */
static bool under(const char *a, const char *b)
{
	size_t n = strlen(b);
	while (n > 1 && b[n - 1] == '/') {
		n--;
	}
	return n > 0 && !strncmp(a, b, n) && a[n] == '/' && a[n + 1] != '\0';
}

static bool same_dir(const char *a, const char *b)
{
	size_t na = strlen(a), nb = strlen(b);
	while (na > 1 && a[na - 1] == '/') {
		na--;
	}
	while (nb > 1 && b[nb - 1] == '/') {
		nb--;
	}
	return na == nb && !strncmp(a, b, na);
}

bool ws_git_root(const char *dir, const char *home, char *out, size_t n)
{
	char at[WS_PATH], probe[WS_PATH + 8];
	snprintf(at, sizeof at, "%s", dir ? dir : "");
	for (int up = 0; at[0] && up < 8; up++) {
		if (home && home[0] && (same_dir(at, home) || under(home, at))) {
			break;   /* home, or over it: no further */
		}
		snprintf(probe, sizeof probe, "%s/.git", at);
		struct stat st;
		if (stat(probe, &st) == 0) {
			if (strlen(at) >= n) {
				return false;
			}
			snprintf(out, n, "%s", at);
			return true;
		}
		char *slash = strrchr(at, '/');
		if (!slash || slash == at) {
			break;
		}
		*slash = '\0';
	}
	out[0] = '\0';
	return false;
}

static bool read_line(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");
	if (!f) {
		return false;
	}
	bool ok = fgets(out, (int)n, f) != NULL;
	fclose(f);
	if (ok) {
		out[strcspn(out, "\r\n")] = '\0';
	}
	return ok;
}

bool ws_git_branch(const char *root, char *out, size_t n)
{
	out[0] = '\0';
	char gitdir[WS_PATH], path[WS_PATH + 16], line[WS_PATH];
	snprintf(path, sizeof path, "%s/.git", root);
	struct stat st;
	if (stat(path, &st) != 0) {
		return false;
	}
	if (S_ISDIR(st.st_mode)) {
		snprintf(gitdir, sizeof gitdir, "%s", path);
	} else {
		/* a worktree's or a submodule's: "gitdir: PATH" */
		if (!read_line(path, line, sizeof line) || strncmp(line, "gitdir: ", 8)) {
			return false;
		}
		if (line[8] == '/') {
			snprintf(gitdir, sizeof gitdir, "%s", line + 8);
		} else {
			snprintf(gitdir, sizeof gitdir, "%s/%s", root, line + 8);
		}
	}
	snprintf(path, sizeof path, "%s/HEAD", gitdir);
	if (!read_line(path, line, sizeof line)) {
		return false;
	}
	if (!strncmp(line, "ref: refs/heads/", 16)) {
		snprintf(out, n, "%s", line + 16);
	} else if (!strncmp(line, "ref: ", 5)) {
		snprintf(out, n, "%s", line + 5);
	} else if (strlen(line) >= 7) {
		snprintf(out, n, "%.7s", line);
	} else {
		return false;
	}
	return out[0] != '\0';
}

bool ws_git_trusted(const char *root, const char *home, const char *extra)
{
	if (!root || !root[0]) {
		return false;
	}
	bool inside = home && home[0] && under(root, home);
	for (const char *e = extra; !inside && e && *e;) {
		const char *c = strchr(e, ':');
		size_t len = c ? (size_t)(c - e) : strlen(e);
		char d[WS_PATH];
		if (len > 0 && len < sizeof d) {
			memcpy(d, e, len);
			d[len] = '\0';
			if (d[0] == '~' && d[1] == '/' && home) {
				char d2[WS_PATH];
				snprintf(d2, sizeof d2, "%s%s", home, d + 1);
				snprintf(d, sizeof d, "%s", d2);
			}
			inside = d[0] == '/' && (under(root, d) || same_dir(root, d));
		}
		e += len + (c ? 1 : 0);
	}
	if (!inside) {
		return false;
	}
	/* its config, wherever .git says it is */
	char path[WS_PATH + 32], line[WS_PATH], gitdir[WS_PATH + 16];
	snprintf(path, sizeof path, "%s/.git", root);
	struct stat st;
	if (stat(path, &st) != 0) {
		return false;
	}
	if (S_ISDIR(st.st_mode)) {
		snprintf(gitdir, sizeof gitdir, "%s", path);
	} else {
		FILE *f = fopen(path, "r");
		bool ok = f && fgets(line, sizeof line, f) && !strncmp(line, "gitdir: ", 8);
		if (f) {
			fclose(f);
		}
		if (!ok) {
			return false;
		}
		line[strcspn(line, "\r\n")] = '\0';
		if (line[8] == '/') {
			snprintf(gitdir, sizeof gitdir, "%s", line + 8);
		} else {
			snprintf(gitdir, sizeof gitdir, "%s/%s", root, line + 8);
		}
	}
	static const char *const BAD[] = { "fsmonitor", "hookspath", "[filter", "[include",
		"untrackedcache", "[core \"", "worktree", "attributesfile", "excludesfile",
		"sshcommand", "askpass", "[credential", "[url", "gitproxy" };
	const char *names[] = { "config", "config.worktree" };
	for (size_t k = 0; k < 2; k++) {
		snprintf(path, sizeof path, "%s/%s", gitdir, names[k]);
		FILE *f = fopen(path, "r");
		if (!f) {
			continue;
		}
		bool bad = false;
		while (!bad && fgets(line, sizeof line, f)) {
			for (char *p = line; *p; p++) {
				*p = (char)tolower((unsigned char)*p);
			}
			char *p = line;
			while (*p == ' ' || *p == '\t') {
				p++;
			}
			for (size_t i = 0; !bad && i < sizeof BAD / sizeof BAD[0]; i++) {
				bad = strstr(p, BAD[i]) != NULL;
			}
		}
		fclose(f);
		if (bad) {
			return false;
		}
	}
	return true;
}

void ws_git_status_parse(const char *buf, size_t n, bool *dirty, int *ahead, int *behind)
{
	*dirty = false;
	*ahead = *behind = 0;
	size_t i = 0;
	while (i < n) {
		const char *rec = buf + i;
		size_t len = strnlen(rec, n - i);
		if (len > 0) {
			if (rec[0] == '#') {
				int a, b;
				if (sscanf(rec, "# branch.ab +%d -%d", &a, &b) == 2) {
					*ahead = a;
					*behind = b;
				}
			} else {
				*dirty = true;
			}
		}
		i += len + 1;
	}
}

/* ---- the strips that are work --------------------------------------- */

bool ws_strip_is_work(const char *text, const char *tag, char *out, size_t n)
{
	if (out && n) {
		out[0] = '\0';
	}
	if (!text || !tag || !tag[0]) {
		return false;
	}
	size_t tl = strlen(tag);
	char buf[2048];
	snprintf(buf, sizeof buf, "%s", text);
	bool work = false;
	/* "work: ..." at the start */
	const char *s = buf;
	while (*s == ' ' || *s == '\n' || *s == '\t') {
		s++;
	}
	if (!strncasecmp(s, tag, tl) && s[tl] == ':') {
		work = true;
		memmove(buf, s + tl + 1, strlen(s + tl + 1) + 1);
	}
	/* "#work" anywhere, a word of its own */
	for (char *p = buf; (p = strchr(p, '#'));) {
		bool start = p == buf || isspace((unsigned char)p[-1]);
		char after = p[1 + tl];
		bool end = after == '\0' || isspace((unsigned char)after) || after == ',' || after == '.';
		if (start && end && !strncasecmp(p + 1, tag, tl)) {
			work = true;
			memmove(p, p + 1 + tl, strlen(p + 1 + tl) + 1);
		} else {
			p++;
		}
	}
	if (!work) {
		return false;
	}
	if (out && n) {
		/* spaces tidied: runs of white space one space, none at the ends */
		size_t o = 0;
		bool space = true;
		for (const char *p = buf; *p && o + 1 < n; p++) {
			if (isspace((unsigned char)*p)) {
				if (!space) {
					out[o++] = ' ';
				}
				space = true;
			} else {
				out[o++] = *p;
				space = false;
			}
		}
		while (o > 0 && out[o - 1] == ' ') {
			o--;
		}
		out[o] = '\0';
	}
	return true;
}

void ws_elapsed(long secs, char *out, size_t n)
{
	if (secs < 0) {
		secs = 0;
	}
	if (secs >= 3600) {
		snprintf(out, n, "%ld:%02ld:%02ld", secs / 3600, secs / 60 % 60, secs % 60);
	} else {
		snprintf(out, n, "%ld:%02ld", secs / 60, secs % 60);
	}
}

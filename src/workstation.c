/* rr/workstation: the parts of the editor's workstation that are plain C
 * (include/workstation.h, docs/redronin/WORKSTATION.md). */

#define _GNU_SOURCE
#include "workstation.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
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

/* ---- whether git may be asked about a work tree at all ----
 *
 * `git status` runs what a repository's config tells it to -- a clean filter chosen by its own
 * .gitattributes, an fsmonitor, hooks -- so before it is asked, every config file git would read
 * for this work tree is read by `git config --file F --no-includes --name-only --list` (which
 * parses and runs nothing), and every key in them must be one of a few that do nothing but say
 * where things are. Anything else, a config that cannot be read or is unreasonably big, an
 * attributes file that names a filter: git is not asked. */

#define WS_CONF_MAX (64 * 1024)

static bool inert_key(const char *k)
{
	static const char *const EXACT[] = { "core.repositoryformatversion", "core.filemode", "core.bare",
		"core.logallrefupdates", "core.ignorecase", "core.precomposeunicode", "core.symlinks" };
	for (size_t i = 0; i < sizeof EXACT / sizeof EXACT[0]; i++) {
		if (!strcmp(k, EXACT[i])) {
			return true;
		}
	}
	static const char *const PREFIX[] = { "user.", "pull.", "init." };
	for (size_t i = 0; i < sizeof PREFIX / sizeof PREFIX[0]; i++) {
		if (!strncmp(k, PREFIX[i], strlen(PREFIX[i])) && !strchr(k + strlen(PREFIX[i]), '.')) {
			return true;
		}
	}
	/* remote.NAME.url / .fetch, branch.NAME.remote / .merge (NAME may have dots of its own) */
	size_t n = strlen(k);
	if (!strncmp(k, "remote.", 7) && ((n > 11 && !strcmp(k + n - 4, ".url"))
			|| (n > 13 && !strcmp(k + n - 6, ".fetch")))) {
		return true;
	}
	if (!strncmp(k, "branch.", 7) && ((n > 14 && !strcmp(k + n - 7, ".remote"))
			|| (n > 13 && !strcmp(k + n - 6, ".merge")))) {
		return true;
	}
	return false;
}

/* the keys of one config file, every one inert? (false if it cannot be read or listed) */
static bool config_inert(const char *file, const char *git, const char *path_env)
{
	struct stat st;
	if (lstat(file, &st) != 0) {
		return errno == ENOENT;   /* (not there: nothing in it) */
	}
	if (!S_ISREG(st.st_mode) || st.st_size > WS_CONF_MAX || access(file, R_OK) != 0) {
		return false;
	}
	int fds[2];
	if (pipe2(fds, O_CLOEXEC) != 0) {
		return false;
	}
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
	posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
	posix_spawn_file_actions_addclosefrom_np(&fa, 3);
#endif
	char *argv[] = { (char *)"git", (char *)"config", (char *)"--file", (char *)file,
		(char *)"--no-includes", (char *)"--name-only", (char *)"--list", NULL };
	char e_path[1024];
	snprintf(e_path, sizeof e_path, "PATH=%s", path_env && path_env[0] ? path_env : "/usr/local/bin:/usr/bin:/bin");
	char *envp[] = { e_path, (char *)"HOME=/nonexistent", (char *)"LC_ALL=C",
		(char *)"GIT_CONFIG_NOSYSTEM=1", (char *)"GIT_CONFIG_GLOBAL=/dev/null",
		(char *)"GIT_TERMINAL_PROMPT=0", NULL };
	pid_t pid = 0;
	int e = posix_spawn(&pid, git, &fa, NULL, argv, envp);   /* (an absolute path: no search) */
	posix_spawn_file_actions_destroy(&fa);
	close(fds[1]);
	if (e != 0) {
		close(fds[0]);
		return false;
	}
	char *out = malloc(WS_CONF_MAX + 1);
	size_t got = 0;
	bool ok = out != NULL;
	struct pollfd pfd = { fds[0], POLLIN, 0 };
	while (ok) {
		int r = poll(&pfd, 1, 2000);
		if (r <= 0) {
			ok = false;   /* (2 s for a file of 64 KiB: something is wrong) */
			break;
		}
		ssize_t k = read(fds[0], out + got, WS_CONF_MAX - got);
		if (k < 0 && errno == EINTR) {
			continue;
		}
		if (k <= 0) {
			break;
		}
		got += (size_t)k;
		ok = got < WS_CONF_MAX;
	}
	close(fds[0]);
	if (!ok) {
		kill(pid, SIGKILL);
	}
	int status = 0;
	while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
		;
	}
	ok = ok && WIFEXITED(status) && WEXITSTATUS(status) == 0;
	if (ok) {
		out[got] = '\0';
		for (char *line = out, *nl; ok && *line; line = nl + 1) {
			nl = strchr(line, '\n');
			if (!nl) {
				nl = line + strlen(line) - 1;
				ok = inert_key(line);
				break;
			}
			*nl = '\0';
			ok = !line[0] || inert_key(line);
		}
	}
	free(out);
	return ok;
}

/* does this attributes file name a filter (or can it not be read)? */
static bool attributes_filter(const char *file)
{
	struct stat st;
	if (stat(file, &st) != 0) {
		return errno != ENOENT;
	}
	FILE *f = fopen(file, "r");
	if (!f) {
		return true;
	}
	/* read whole (no line can straddle a read), at most 256 KiB */
	char *buf = malloc(256 * 1024 + 1);
	size_t n = buf ? fread(buf, 1, 256 * 1024, f) : 0;
	bool more = buf && !feof(f);
	fclose(f);
	if (!buf) {
		return true;
	}
	buf[n] = '\0';
	for (size_t i = 0; i < n; i++) {
		buf[i] = (char)tolower((unsigned char)buf[i]);
	}
	bool bad = more || memchr(buf, '\0', n) != NULL || strstr(buf, "filter") != NULL;
	free(buf);
	return bad;
}

/* the gitdir a work tree's .git names (it, if a folder), and its commondir */
static bool git_dirs(const char *root, char *gitdir, size_t gn, char *common, size_t cn)
{
	char path[WS_PATH + 32], line[WS_PATH];
	snprintf(path, sizeof path, "%s/.git", root);
	struct stat st;
	if (lstat(path, &st) != 0) {
		return false;
	}
	if (S_ISDIR(st.st_mode)) {
		snprintf(gitdir, gn, "%s", path);
	} else if (S_ISREG(st.st_mode)) {
		if (!read_line(path, line, sizeof line) || strncmp(line, "gitdir: ", 8)) {
			return false;
		}
		if (line[8] == '/') {
			snprintf(gitdir, gn, "%s", line + 8);
		} else {
			snprintf(gitdir, gn, "%s/%s", root, line + 8);
		}
	} else {
		return false;
	}
	snprintf(path, sizeof path, "%s/commondir", gitdir);
	if (read_line(path, line, sizeof line) && line[0]) {
		if (line[0] == '/') {
			snprintf(common, cn, "%s", line);
		} else {
			snprintf(common, cn, "%s/%s", gitdir, line);
		}
	} else {
		snprintf(common, cn, "%s", gitdir);
	}
	return true;
}

bool ws_find_program(const char *name, const char *path_env, char *out, size_t n)
{
	const char *p = path_env && path_env[0] ? path_env : "/usr/local/bin:/usr/bin:/bin";
	while (*p) {
		const char *c = strchr(p, ':');
		size_t len = c ? (size_t)(c - p) : strlen(p);
		if (len > 0 && p[0] == '/' && (size_t)snprintf(out, n, "%.*s/%s", (int)len, p, name) < n
				&& access(out, X_OK) == 0) {
			return true;
		}
		p += len + (c ? 1 : 0);
	}
	if (n) {
		out[0] = '\0';
	}
	return false;
}

bool ws_git_trusted(const char *root, const char *home, const char *extra)
{
	char git[WS_PATH];
	const char *path = getenv("PATH");
	return ws_find_program("git", path, git, sizeof git)
		&& ws_git_trusted_with(root, home, extra, git, path);
}

bool ws_git_trusted_with(const char *root, const char *home, const char *extra, const char *git,
	const char *path_env)
{
	if (!root || !root[0] || !git || git[0] != '/') {
		return false;
	}
	/* where it really is, links and all, against where home and the project folders really are */
	char real[PATH_MAX], rh[PATH_MAX];
	if (!realpath(root, real)) {
		return false;
	}
	bool inside = home && home[0] && realpath(home, rh) && under(real, rh);
	for (const char *e = extra; !inside && e && *e;) {
		const char *c = strchr(e, ':');
		size_t len = c ? (size_t)(c - e) : strlen(e);
		char d[WS_PATH], rd[PATH_MAX];
		if (len > 0 && len < sizeof d) {
			memcpy(d, e, len);
			d[len] = '\0';
			if (d[0] == '~' && d[1] == '/' && home) {
				char d2[WS_PATH];
				snprintf(d2, sizeof d2, "%s%s", home, d + 1);
				snprintf(d, sizeof d, "%s", d2);
			}
			inside = d[0] == '/' && realpath(d, rd) && (under(real, rd) || same_dir(real, rd));
		}
		e += len + (c ? 1 : 0);
	}
	if (!inside) {
		return false;
	}
	char gitdir[WS_PATH + 16], common[WS_PATH * 2 + 16], f[WS_PATH * 2 + 48];
	if (!git_dirs(real, gitdir, sizeof gitdir, common, sizeof common)) {
		return false;
	}
	const char *dirs[2] = { gitdir, common };
	for (int d = 0; d < 2; d++) {
		if (d == 1 && !strcmp(gitdir, common)) {
			break;
		}
		static const char *const NAMES[] = { "config", "config.worktree" };
		for (size_t i = 0; i < 2; i++) {
			snprintf(f, sizeof f, "%s/%s", dirs[d], NAMES[i]);
			if (!config_inert(f, git, path_env)) {
				return false;
			}
		}
		snprintf(f, sizeof f, "%s/info/attributes", dirs[d]);
		if (attributes_filter(f)) {
			return false;
		}
	}
	/* (and the attributes at its top; those further down are its own to name) */
	snprintf(f, sizeof f, "%s/.gitattributes", real);
	return !attributes_filter(f);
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

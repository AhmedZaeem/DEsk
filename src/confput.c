/* One line of shell.conf set, safely (confput.h says how). */

#define _GNU_SOURCE
#include "confput.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static void say(char *why, size_t n, const char *what, const char *path)
{
	if (why && n) {
		snprintf(why, n, "%s %s: %s", what, path, strerror(errno));
	}
}

/* Is this line the key's? Leading blanks, then the key, then blanks and '=' (not a comment). */
static bool line_has_key(const char *line, const char *key)
{
	while (*line == ' ' || *line == '\t') {
		line++;
	}
	if (*line == '#') {
		return false;
	}
	size_t k = strlen(key);
	if (strncmp(line, key, k) != 0) {
		return false;
	}
	line += k;
	while (*line == ' ' || *line == '\t') {
		line++;
	}
	return *line == '=';
}

/* The file to write: the path itself, or what it links to (relative to its directory). */
static void target_of(const char *path, char *out, size_t n)
{
	snprintf(out, n, "%s", path);
	struct stat st;
	for (int hops = 0; hops < 8 && lstat(out, &st) == 0 && S_ISLNK(st.st_mode); hops++) {
		char to[PATH_MAX];
		ssize_t k = readlink(out, to, sizeof to - 1);
		if (k <= 0) {
			return;
		}
		to[k] = '\0';
		if (to[0] == '/') {
			snprintf(out, n, "%s", to);
		} else {
			char dir[PATH_MAX];
			snprintf(dir, sizeof dir, "%s", out);
			char *slash = strrchr(dir, '/');
			if (slash) {
				slash[1] = '\0';
			} else {
				dir[0] = '\0';
			}
			snprintf(out, n, "%s%s", dir, to);
		}
	}
}

static void dirs_for(const char *path)
{
	char dir[PATH_MAX];
	snprintf(dir, sizeof dir, "%s", path);
	for (char *p = dir + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			mkdir(dir, 0755);
			*p = '/';
		}
	}
}

bool desk_conf_put(const char *path, const char *key, const char *value, const char *header,
	char *why, size_t whyn)
{
	if (!path || !path[0] || !key || !key[0] || strchr(key, '\n') || (value && strchr(value, '\n'))) {
		return false;
	}
	char file[PATH_MAX], lock[PATH_MAX + 8], tmp[PATH_MAX + 16];
	target_of(path, file, sizeof file);
	dirs_for(file);
	snprintf(lock, sizeof lock, "%s.lock", file);
	int lfd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (lfd < 0) {
		say(why, whyn, "cannot lock", lock);
		return false;
	}
	while (flock(lfd, LOCK_EX) != 0) {
		if (errno != EINTR) {
			say(why, whyn, "cannot lock", lock);
			close(lfd);
			return false;
		}
	}
	bool ok = false;
	FILE *in = fopen(file, "re");
	mode_t mode = 0644;
	struct stat st;
	if (in && fstat(fileno(in), &st) == 0) {
		mode = st.st_mode & 07777;
	}
	snprintf(tmp, sizeof tmp, "%s.XXXXXX", file);
	int tfd = mkostemp(tmp, O_CLOEXEC);
	FILE *out = tfd >= 0 ? fdopen(tfd, "w") : NULL;
	if (!out) {
		say(why, whyn, "cannot write beside", file);
		if (tfd >= 0) {
			close(tfd);
			unlink(tmp);
		}
		goto done;
	}
	fchmod(tfd, mode);
	bool put = false;
	if (in) {
		char *line = NULL;
		size_t cap = 0;
		ssize_t len;
		while ((len = getline(&line, &cap, in)) > 0) {
			if (line_has_key(line, key)) {
				if (!put) {
					fprintf(out, "%s = %s\n", key, value ? value : "");
					put = true;
				}
				continue;
			}
			fwrite(line, 1, (size_t)len, out);
			if (line[len - 1] != '\n') {
				fputc('\n', out);
			}
		}
		free(line);
	} else if (header) {
		fprintf(out, "%s\n", header);
	}
	if (!put) {
		fprintf(out, "%s = %s\n", key, value ? value : "");
	}
	ok = fflush(out) == 0 && !ferror(out) && fsync(tfd) == 0;
	ok = fclose(out) == 0 && ok;
	if (ok && rename(tmp, file) != 0) {
		say(why, whyn, "cannot put in place", file);
		ok = false;
	}
	if (!ok) {
		unlink(tmp);
	}
done:
	if (in) {
		fclose(in);
	}
	flock(lfd, LOCK_UN);
	close(lfd);
	return ok;
}

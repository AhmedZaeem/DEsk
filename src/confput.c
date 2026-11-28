/* One line of shell.conf set, safely (confput.h says how). */

#define _GNU_SOURCE
#include "confput.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void say(char *why, size_t n, const char *what, const char *path, int err)
{
	if (why && n) {
		snprintf(why, n, "%s %s: %s", what, path, strerror(err));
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

/* The file to write: the path itself, or what it links to (relative to its directory), a few
 * links deep at most. linked: it was a link. False: links without end. */
static bool target_of(const char *path, char *out, size_t n, bool *linked)
{
	*linked = false;
	snprintf(out, n, "%s", path);
	struct stat st;
	for (int hops = 0; lstat(out, &st) == 0 && S_ISLNK(st.st_mode); hops++) {
		if (hops >= 8) {
			return false;
		}
		*linked = true;
		char to[PATH_MAX];
		ssize_t k = readlink(out, to, sizeof to - 1);
		if (k <= 0) {
			return false;
		}
		to[k] = '\0';
		char next[PATH_MAX];
		if (to[0] == '/') {
			snprintf(next, sizeof next, "%s", to);
		} else {
			char dir[PATH_MAX];
			snprintf(dir, sizeof dir, "%s", out);
			char *slash = strrchr(dir, '/');
			if (slash) {
				slash[1] = '\0';
			} else {
				dir[0] = '\0';
			}
			if ((size_t)snprintf(next, sizeof next, "%s%s", dir, to) >= sizeof next) {
				return false;
			}
		}
		snprintf(out, n, "%s", next);
	}
	return true;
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

/* new files of a writer that died part way, FILE.~XXXXXX (the '~' so that nothing of anybody's,
 * such as a shell.conf.backup, is ever taken for one): under the lock, nobody's */
static void clear_strays(const char *file)
{
	char dir[PATH_MAX];
	snprintf(dir, sizeof dir, "%s", file);
	char *slash = strrchr(dir, '/');
	const char *base = slash ? slash + 1 : file;
	if (slash) {
		*slash = '\0';
	} else {
		snprintf(dir, sizeof dir, ".");
	}
	size_t bl = strlen(base);
	DIR *d = opendir(dir[0] ? dir : "/");
	if (!d) {
		return;
	}
	struct dirent *e;
	while ((e = readdir(d))) {
		if (strncmp(e->d_name, base, bl) || e->d_name[bl] != '.' || e->d_name[bl + 1] != '~'
			|| strlen(e->d_name + bl + 2) != 6) {
			continue;
		}
		unlinkat(dirfd(d), e->d_name, 0);
	}
	closedir(d);
}

static void sync_dir(const char *file)
{
	char dir[PATH_MAX];
	snprintf(dir, sizeof dir, "%s", file);
	char *slash = strrchr(dir, '/');
	if (slash) {
		*slash = '\0';
	} else {
		snprintf(dir, sizeof dir, ".");
	}
	int dfd = open(dir[0] ? dir : "/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (dfd >= 0) {
		fsync(dfd);
		close(dfd);
	}
}

static bool lock_take(int fd, int lock_ms)
{
	if (lock_ms < 0) {
		while (flock(fd, LOCK_EX) != 0) {
			if (errno != EINTR) {
				return false;
			}
		}
		return true;
	}
	for (int waited = 0;; waited += 10) {
		if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
			return true;
		}
		if ((errno != EWOULDBLOCK && errno != EINTR) || waited >= lock_ms) {
			return false;
		}
		struct timespec ts = { 0, 10 * 1000000L };
		nanosleep(&ts, NULL);
	}
}

int desk_conf_put(const char *path, const char *key, const char *value, const char *header,
	int lock_ms, char *why, size_t whyn)
{
	if (why && whyn) {
		why[0] = '\0';
	}
	if (!path || !path[0] || !key || !key[0] || strchr(key, '\n') || (value && strchr(value, '\n'))) {
		return DESK_CONF_FAIL;
	}
	char file[PATH_MAX], lock[PATH_MAX + 8], tmp[PATH_MAX + 16];
	bool linked;
	if (!target_of(path, file, sizeof file, &linked)) {
		if (why && whyn) {
			snprintf(why, whyn, "%s: links lead nowhere, or round and round", path);
		}
		return DESK_CONF_FAIL;
	}
	if (!linked) {
		dirs_for(file);   /* (never through a link that points nowhere) */
	}
	snprintf(lock, sizeof lock, "%s.lock", file);
	int lfd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (lfd < 0) {
		say(why, whyn, "cannot lock", lock, errno);
		return DESK_CONF_FAIL;
	}
	if (!lock_take(lfd, lock_ms)) {
		int e = errno;
		close(lfd);
		if (e == EWOULDBLOCK || e == EINTR) {
			if (why && whyn) {
				snprintf(why, whyn, "%s is being written by another program: later", file);
			}
			return DESK_CONF_BUSY;
		}
		say(why, whyn, "cannot lock", lock, e);
		return DESK_CONF_FAIL;
	}
	int ret = DESK_CONF_FAIL;
	clear_strays(file);
	FILE *in = fopen(file, "re");
	if (!in && errno != ENOENT) {
		/* there, and not to be read: never written over (every bind in it would be lost) */
		say(why, whyn, "cannot read", file, errno);
		goto done;
	}
	mode_t mode = 0644;
	struct stat st;
	if (in && fstat(fileno(in), &st) == 0) {
		mode = st.st_mode & 07777;
	}
	snprintf(tmp, sizeof tmp, "%s.~XXXXXX", file);
	int tfd = mkostemp(tmp, O_CLOEXEC);
	FILE *out = tfd >= 0 ? fdopen(tfd, "w") : NULL;
	if (!out) {
		say(why, whyn, "cannot write beside", file, errno);
		if (tfd >= 0) {
			close(tfd);
			unlink(tmp);
		}
		goto done;
	}
	if (fchmod(tfd, mode) != 0) {
		say(why, whyn, "cannot keep the mode of", file, errno);
		fclose(out);
		unlink(tmp);
		goto done;
	}
	bool put = false, ok = true;
	if (in) {
		char *line = NULL;
		size_t cap = 0;
		ssize_t len;
		errno = 0;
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
		if (ferror(in)) {
			ok = false;   /* read part way: the rest is not lost by writing what was read */
			say(why, whyn, "cannot read all of", file, errno ? errno : EIO);
		}
		free(line);
	} else if (header) {
		fprintf(out, "%s\n", header);
	}
	if (!put) {
		fprintf(out, "%s = %s\n", key, value ? value : "");
	}
	ok = ok && fflush(out) == 0 && !ferror(out) && fsync(tfd) == 0;
	ok = fclose(out) == 0 && ok;
	if (ok && rename(tmp, file) != 0) {
		say(why, whyn, "cannot put in place", file, errno);
		ok = false;
	}
	if (!ok) {
		unlink(tmp);
		goto done;
	}
	sync_dir(file);
	ret = DESK_CONF_OK;
done:
	if (in) {
		fclose(in);
	}
	flock(lfd, LOCK_UN);
	close(lfd);
	return ret;
}

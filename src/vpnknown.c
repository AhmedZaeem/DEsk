/* The VPN and WireGuard tunnels this machine has been seen to use (vpnknown.h says how). */

#define _GNU_SOURCE
#include "vpnknown.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

bool vpn_known_path(char *out, size_t n)
{
	const char *st = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
	int k = st && *st == '/' ? snprintf(out, n, "%s/desk/vpn-profiles", st)
		: home && *home ? snprintf(out, n, "%s/.local/state/desk/vpn-profiles", home) : -1;
	return k > 0 && (size_t)k < n;
}

bool vpn_known_uuid_ok(const char *u)
{
	size_t n = u ? strlen(u) : 0;
	if (n < 8 || n > 36) {
		return false;
	}
	for (size_t i = 0; i < n; i++) {
		if (!isxdigit((unsigned char)u[i]) && u[i] != '-') {
			return false;
		}
	}
	return true;
}

void vpn_known_clean(char *s)
{
	for (; s && *s; s++) {
		if ((unsigned char)*s < 0x20 || *s == 0x7f) {
			*s = ' ';
		}
	}
}

static bool kind_ok(const char *k)
{
	return k && (!strcmp(k, "vpn") || !strcmp(k, "wireguard"));
}

void vpn_known_free(struct vpn_known_rec *r, int n)
{
	for (int i = 0; i < n; i++) {
		free(r[i].more);
		r[i].more = NULL;
	}
}

static int load_from(FILE *f, struct vpn_known_rec *r, int max)
{
	int n = 0;
	char *line = NULL;
	size_t cap = 0;
	ssize_t len;
	while ((len = getline(&line, &cap, f)) > 0) {
		line[strcspn(line, "\n")] = '\0';
		if (!line[0] || line[0] == '#') {
			continue;
		}
		char *fld[4] = { NULL }, *rest = NULL;
		char *p = line;
		for (int k = 0; k < 4 && p; k++) {
			fld[k] = p;
			p = strchr(p, '\t');
			if (p) {
				*p++ = '\0';
			}
		}
		rest = p;
		if (!fld[2] || !vpn_known_uuid_ok(fld[0]) || !kind_ok(fld[1])) {
			continue;
		}
		bool dup = false;
		for (int i = 0; i < n && !dup; i++) {
			dup = !strcmp(r[i].uuid, fld[0]);
		}
		if (dup) {
			continue;   /* (edited by hand: the first line for a uuid is the one) */
		}
		if (n == max) {
			/* more than are kept: the least lately seen (the first) make room */
			free(r[0].more);
			memmove(r, r + 1, sizeof r[0] * (size_t)(max - 1));
			n--;
		}
		struct vpn_known_rec *v = &r[n++];
		memset(v, 0, sizeof *v);
		snprintf(v->uuid, sizeof v->uuid, "%s", fld[0]);
		snprintf(v->kind, sizeof v->kind, "%s", fld[1]);
		snprintf(v->name, sizeof v->name, "%s", fld[2]);
		snprintf(v->file, sizeof v->file, "%s", fld[3] ? fld[3] : "");
		vpn_known_clean(v->name);
		vpn_known_clean(v->file);
		if (rest && *rest) {
			v->more = strdup(rest);
		}
	}
	free(line);
	return n;
}

int vpn_known_load(struct vpn_known_rec *r, int max)
{
	char path[1024];
	if (!vpn_known_path(path, sizeof path)) {
		return 0;
	}
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	FILE *f = fd >= 0 ? fdopen(fd, "r") : NULL;
	if (!f) {
		if (fd >= 0) {
			close(fd);
		}
		return 0;
	}
	int n = load_from(f, r, max);
	fclose(f);
	return n;
}

/* the folder: made if it is not there, and used only if it is a real folder of this user's that
 * nobody else may write in */
static bool dir_ok(const char *dir)
{
	struct stat sb;
	if (lstat(dir, &sb) < 0) {
		if (errno != ENOENT || mkdir(dir, 0700) < 0 || lstat(dir, &sb) < 0) {
			return false;
		}
	}
	return S_ISDIR(sb.st_mode) && sb.st_uid == getuid() && !(sb.st_mode & 022);
}

static bool save(const char *path, const char *dir, const struct vpn_known_rec *r, int n)
{
	char tmp[1100];
	snprintf(tmp, sizeof tmp, "%s.part", path);
	unlink(tmp);   /* (one left by a save that died part way: only ever under the lock) */
	int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
	FILE *f = fd >= 0 ? fdopen(fd, "w") : NULL;
	if (!f) {
		if (fd >= 0) {
			close(fd);
			unlink(tmp);
		}
		return false;
	}
	for (int i = 0; i < n; i++) {
		char name[64], kind[16], file[512];
		snprintf(name, sizeof name, "%s", r[i].name);
		snprintf(kind, sizeof kind, "%s", r[i].kind);
		snprintf(file, sizeof file, "%s", r[i].file);
		vpn_known_clean(name);
		vpn_known_clean(kind);
		vpn_known_clean(file);
		fprintf(f, "%s\t%s\t%s", r[i].uuid, kind, name);
		if (file[0] || r[i].more) {
			fprintf(f, "\t%s", file);
		}
		if (r[i].more) {
			fprintf(f, "\t%s", r[i].more);
		}
		fputc('\n', f);
	}
	bool ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) < 0) {
		unlink(tmp);
		return false;
	}
	int dfd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (dfd >= 0) {
		fsync(dfd);
		close(dfd);
	}
	return true;
}

/* the lock: waited for (lock_ms < 0), or tried for lock_ms at most */
static bool lock_take(int fd, int lock_ms)
{
	for (int waited = 0;; waited += 10) {
		if (flock(fd, lock_ms < 0 ? LOCK_EX : LOCK_EX | LOCK_NB) == 0) {
			return true;
		}
		if ((errno != EWOULDBLOCK && errno != EINTR) || (lock_ms >= 0 && waited >= lock_ms)) {
			return false;
		}
		if (lock_ms >= 0) {
			usleep(10000);
		}
	}
}

static bool same_list(const struct vpn_known_rec *a, int na, const struct vpn_known_rec *b, int nb)
{
	if (na != nb) {
		return false;
	}
	for (int i = 0; i < na; i++) {
		if (strcmp(a[i].uuid, b[i].uuid) || strcmp(a[i].kind, b[i].kind)
			|| strcmp(a[i].name, b[i].name) || strcmp(a[i].file, b[i].file)) {
			return false;
		}
	}
	return true;
}

bool vpn_known_update(const struct vpn_known_up *up, int nup, const char *const *gone, int ngone,
	struct vpn_known_rec *out, int max, int *nout, int lock_ms)
{
	*nout = 0;
	char path[1024], dir[1024], lock[1100];
	if (!vpn_known_path(path, sizeof path)) {
		return false;
	}
	snprintf(dir, sizeof dir, "%s", path);
	char *slash = strrchr(dir, '/');
	if (!slash || slash == dir) {
		return false;
	}
	*slash = '\0';
	/* (the folder's parent, $XDG_STATE_HOME, made if need be: only the last is checked) */
	char parent[1024];
	snprintf(parent, sizeof parent, "%s", dir);
	char *ps = strrchr(parent, '/');
	if (ps && ps != parent) {
		*ps = '\0';
		mkdir(parent, 0700);
	}
	struct vpn_known_rec r[VPN_KNOWN_CAP];
	int n = 0;
	bool ok = false;   /* (set before every way to give: the goto below skips its setting) */
	if (!dir_ok(dir)) {
		n = vpn_known_load(r, VPN_KNOWN_CAP);   /* (not kept: the list as it is read) */
		goto give;
	}
	snprintf(lock, sizeof lock, "%s.lock", path);
	int lfd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (lfd >= 0 && !lock_take(lfd, lock_ms)) {
		/* another is writing it: nothing kept this time (the next look keeps it) */
		close(lfd);
		n = vpn_known_load(r, VPN_KNOWN_CAP);
		for (int i = 0; i < n; i++) {
			if (i < max) {
				out[i] = r[i];
			} else {
				free(r[i].more);
			}
		}
		*nout = n < max ? n : max;
		return false;
	}
	n = vpn_known_load(r, VPN_KNOWN_CAP);
	/* the list as read, to tell whether anything changed at all */
	struct vpn_known_rec before[VPN_KNOWN_CAP];
	int nbefore = n;
	memcpy(before, r, sizeof r[0] * (size_t)n);
	/* where the ones up already lie last of all (after every one that is not up), they stay
	 * where they are: seen up and up still, nothing to move -- so two up at once are not swapped
	 * and written again at every look */
	int tail = n;
	while (tail > 0) {
		bool is_up = false;
		for (int q = 0; q < nup && !is_up; q++) {
			is_up = up[q].uuid && !strcmp(up[q].uuid, r[tail - 1].uuid);
		}
		if (!is_up) {
			break;
		}
		tail--;
	}
	bool changed = false;
	for (int u = 0; u < nup; u++) {
		if (!vpn_known_uuid_ok(up[u].uuid) || !kind_ok(up[u].kind)) {
			continue;
		}
		int k = 0;
		while (k < n && strcmp(r[k].uuid, up[u].uuid)) {
			k++;
		}
		if (k < n && k >= tail) {
			/* up, and already among the last: only what it says brought up to date */
			char name[64], file[512];
			snprintf(name, sizeof name, "%s", up[u].name ? up[u].name : "");
			snprintf(file, sizeof file, "%s", up[u].file ? up[u].file : "");
			vpn_known_clean(name);
			vpn_known_clean(file);
			snprintf(r[k].kind, sizeof r[k].kind, "%s", up[u].kind);
			if (name[0]) {
				snprintf(r[k].name, sizeof r[k].name, "%s", name);
			}
			if (file[0]) {
				snprintf(r[k].file, sizeof r[k].file, "%s", file);
			}
			continue;
		}
		struct vpn_known_rec v;
		if (k < n) {
			v = r[k];
			memmove(r + k, r + k + 1, sizeof r[0] * (size_t)(n - k - 1));
			n--;
			tail--;   /* (one fewer before the ones up) */
		} else {
			memset(&v, 0, sizeof v);
			snprintf(v.uuid, sizeof v.uuid, "%s", up[u].uuid);
			changed = true;
			if (n == VPN_KNOWN_CAP) {
				/* full: the least lately seen that is not up now goes; all up, none is learnt */
				int old = -1;
				for (int j = 0; j < n && old < 0; j++) {
					bool is_up = false;
					for (int q = 0; q < nup && !is_up; q++) {
						is_up = up[q].uuid && !strcmp(up[q].uuid, r[j].uuid);
					}
					if (!is_up) {
						old = j;
					}
				}
				if (old < 0) {
					continue;
				}
				free(r[old].more);
				memmove(r + old, r + old + 1, sizeof r[0] * (size_t)(n - old - 1));
				n--;
				tail -= old < tail;
			}
		}
		char name[64], file[512];
		snprintf(name, sizeof name, "%s", up[u].name ? up[u].name : "");
		snprintf(file, sizeof file, "%s", up[u].file ? up[u].file : "");
		vpn_known_clean(name);
		vpn_known_clean(file);
		if (strcmp(v.kind, up[u].kind) || (name[0] && strcmp(v.name, name))
			|| (file[0] && strcmp(v.file, file)) || k != n) {
			changed = true;   /* (or only made the latest seen: the order is kept too) */
		}
		snprintf(v.kind, sizeof v.kind, "%s", up[u].kind);
		if (name[0]) {
			snprintf(v.name, sizeof v.name, "%s", name);
		}
		if (file[0]) {
			snprintf(v.file, sizeof v.file, "%s", file);
		}
		r[n++] = v;   /* the latest seen: last */
	}
	for (int g = 0; g < ngone; g++) {
		bool is_up = false;
		for (int q = 0; q < nup && !is_up; q++) {
			is_up = up[q].uuid && gone[g] && !strcmp(up[q].uuid, gone[g]);
		}
		for (int k = 0; k < n && !is_up && gone[g]; k++) {
			if (!strcmp(r[k].uuid, gone[g])) {
				free(r[k].more);
				memmove(r + k, r + k + 1, sizeof r[0] * (size_t)(n - k - 1));
				n--;
				changed = true;
				break;
			}
		}
	}
	ok = true;
	(void)changed;
	if (!same_list(before, nbefore, r, n)) {
		ok = save(path, dir, r, n);
	}
	if (lfd >= 0) {
		flock(lfd, LOCK_UN);
		close(lfd);
	}
give:
	for (int i = 0; i < n; i++) {
		if (i < max) {
			out[i] = r[i];
		} else {
			free(r[i].more);
		}
	}
	*nout = n < max ? n : max;
	return ok && dir_ok(dir);
}

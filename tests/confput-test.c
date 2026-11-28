/* rr/settings: shell.conf written by two programs at once (Settings and the desk), as
 * desk_conf_put does it (confput.h): two writers hammering the same file, each setting keys of
 * its own over and over, lose nothing of each other's, never leave a line half written, keep a
 * long line whole, and write through a symlink to its file. */
#define _GNU_SOURCE
#include "confput.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
	else { printf("PASS: " __VA_ARGS__); printf("\n"); } } while (0)

#define ROUNDS 300
#define KEYS 6

static void writer(const char *path, char who)
{
	for (int r = 0; r < ROUNDS; r++) {
		char key[16], val[32];
		snprintf(key, sizeof key, "%c_key_%d", who, r % KEYS);
		snprintf(val, sizeof val, "%d", r);
		if (desk_conf_put(path, key, val, "# test", -1, NULL, 0) != DESK_CONF_OK) {
			_exit(1);
		}
	}
	_exit(0);
}

int main(void)
{
	char dir[] = "/tmp/confput-XXXXXX";
	if (!mkdtemp(dir)) {
		return 1;
	}
	char real[256], link[256];
	snprintf(real, sizeof real, "%s/real.conf", dir);
	snprintf(link, sizeof link, "%s/shell.conf", dir);
	FILE *f = fopen(real, "w");
	char longval[3000];
	memset(longval, 'x', sizeof longval - 1);
	longval[sizeof longval - 1] = '\0';
	fprintf(f, "# a comment\nbind = SUPER+Y exec %s\nkeep = me\n", longval);
	fclose(f);
	chmod(real, 0600);
	if (symlink("real.conf", link) != 0) {
		return 1;
	}
	pid_t a = fork();
	if (a == 0) {
		writer(link, 'a');
	}
	pid_t b = fork();
	if (b == 0) {
		writer(link, 'b');
	}
	int sa = 1, sb = 1;
	waitpid(a, &sa, 0);
	waitpid(b, &sb, 0);
	CHECK(WIFEXITED(sa) && WEXITSTATUS(sa) == 0 && WIFEXITED(sb) && WEXITSTATUS(sb) == 0,
		"both writers wrote every time");
	struct stat st;
	CHECK(lstat(link, &st) == 0 && S_ISLNK(st.st_mode), "shell.conf is still a symlink");
	CHECK(stat(real, &st) == 0 && (st.st_mode & 0777) == 0600, "its file keeps its mode");
	f = fopen(real, "r");
	char *line = NULL;
	size_t cap = 0;
	int seen[2][KEYS] = { { 0 } }, bad = 0, longs = 0, keeps = 0;
	while (getline(&line, &cap, f) > 0) {
		char who;
		int k, v;
		if (sscanf(line, "%c_key_%d = %d", &who, &k, &v) == 3 && (who == 'a' || who == 'b')
			&& k >= 0 && k < KEYS) {
			seen[who == 'b'][k]++;
			/* the last value each key was set to: the last round of its own */
			int last = ROUNDS - KEYS + k;
			bad += v != last;
		} else if (!strncmp(line, "bind = SUPER+Y exec ", 20)) {
			longs += strlen(line) == 20 + sizeof longval - 1 + 1;
		} else if (!strcmp(line, "keep = me\n")) {
			keeps++;
		} else if (line[0] != '#') {
			bad++;
		}
	}
	free(line);
	fclose(f);
	int once = 1;
	for (int w = 0; w < 2; w++) {
		for (int k = 0; k < KEYS; k++) {
			once &= seen[w][k] == 1;
		}
	}
	CHECK(once, "every key of both writers there, once each");
	CHECK(bad == 0, "every value the last written, no torn line (%d wrong)", bad);
	CHECK(longs == 1 && keeps == 1, "the long bind line (3000 characters) and the rest kept whole");
	char leftover[300];
	snprintf(leftover, sizeof leftover, "ls %s | grep -v -e '^real.conf$' -e '^shell.conf$' "
		"-e '^real.conf.lock$' | grep -q .", dir);
	CHECK(system(leftover) != 0, "no temporary file left behind");
	unlink(link);
	symlink("real.conf", link);
	/* a file there but not to be read: never written over */
	char locked[256];
	snprintf(locked, sizeof locked, "%s/unreadable.conf", dir);
	f = fopen(locked, "w");
	fprintf(f, "bind = SUPER+Y exec true\nkeep = me\n");
	fclose(f);
	chmod(locked, 0);
	if (geteuid() != 0) {
		CHECK(desk_conf_put(locked, "theme", "sakura", "# test", -1, NULL, 0) == DESK_CONF_FAIL,
			"a shell.conf that cannot be read (mode 000) is not written");
		chmod(locked, 0600);
		f = fopen(locked, "r");
		char buf[200] = "";
		size_t got = fread(buf, 1, sizeof buf - 1, f);
		fclose(f);
		buf[got] = '\0';
		CHECK(!strcmp(buf, "bind = SUPER+Y exec true\nkeep = me\n"), "and every line of it is as it was");
	}
	/* no file descriptor left to read it with (EMFILE): not written over either */
	chmod(locked, 0600);
	pid_t c = fork();
	if (c == 0) {
		struct rlimit rl = { 64, 64 };
		setrlimit(RLIMIT_NOFILE, &rl);
		int last = -1, fd;
		while ((fd = open("/dev/null", O_RDONLY)) >= 0) {
			last = fd;
		}
		close(last);   /* one left: the lock takes it, and the file itself finds none */
		int r = desk_conf_put(locked, "theme", "sakura", "# test", -1, NULL, 0);
		_exit(r == DESK_CONF_FAIL ? 0 : 1);
	}
	int sc = 1;
	waitpid(c, &sc, 0);
	f = fopen(locked, "r");
	char buf2[200] = "";
	size_t got2 = fread(buf2, 1, sizeof buf2 - 1, f);
	fclose(f);
	buf2[got2] = '\0';
	CHECK(WIFEXITED(sc) && WEXITSTATUS(sc) == 0 && !strcmp(buf2, "bind = SUPER+Y exec true\nkeep = me\n"),
		"out of file descriptors (EMFILE): it fails, and the file is as it was");
	/* the lock held elsewhere: the desk's way (a short wait) is told busy, and nothing is written */
	char lk[300];
	snprintf(lk, sizeof lk, "%s.lock", real);
	int hold = open(lk, O_RDWR | O_CREAT, 0600);
	flock(hold, LOCK_EX);
	CHECK(desk_conf_put(link, "theme", "yuki", "# test", 50, NULL, 0) == DESK_CONF_BUSY,
		"with the lock held elsewhere, a writer that may not wait is told to try later");
	flock(hold, LOCK_UN);
	close(hold);
	CHECK(desk_conf_put(link, "theme", "yuki", "# test", 50, NULL, 0) == DESK_CONF_OK,
		"and once it is let go, writes");
	/* a stray new file of a writer that died: cleared; a shell.conf.backup of the user's: not */
	char stray[300], backup[300];
	snprintf(stray, sizeof stray, "%s.~abc123", real);
	snprintf(backup, sizeof backup, "%s.backup", real);
	fclose(fopen(stray, "w"));
	fclose(fopen(backup, "w"));
	desk_conf_put(link, "theme", "sumi", "# test", -1, NULL, 0);
	CHECK(access(stray, F_OK) != 0 && access(backup, F_OK) == 0,
		"a stray half-written file is cleared, a backup of the user's is not");
	/* a link that points nowhere: no folder is made for it */
	char dangling[300], far[300];
	snprintf(dangling, sizeof dangling, "%s/dangling.conf", dir);
	snprintf(far, sizeof far, "%s/nowhere/deeper/x.conf", dir);
	symlink(far, dangling);
	desk_conf_put(dangling, "theme", "sumi", "# test", -1, NULL, 0);
	char nowhere[300];
	snprintf(nowhere, sizeof nowhere, "%s/nowhere", dir);
	CHECK(access(nowhere, F_OK) != 0, "no folder made through a link that points nowhere");
	char rm[300];
	snprintf(rm, sizeof rm, "rm -rf %s", dir);
	system(rm);
	return fails ? 1 : 0;
}

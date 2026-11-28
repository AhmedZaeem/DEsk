/* rr/settings: shell.conf written by two programs at once (Settings and the desk), as
 * desk_conf_put does it (confput.h): two writers hammering the same file, each setting keys of
 * its own over and over, lose nothing of each other's, never leave a line half written, keep a
 * long line whole, and write through a symlink to its file. */
#define _GNU_SOURCE
#include "confput.h"

#include <stdio.h>
#include <stdlib.h>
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
		if (!desk_conf_put(path, key, val, "# test", NULL, 0)) {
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
	char rm[300];
	snprintf(rm, sizeof rm, "rm -rf %s", dir);
	system(rm);
	return fails ? 1 : 0;
}

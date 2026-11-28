/* rr/settings: the list of tunnels the Control Panel and Settings keep together (vpnknown.h):
 * a polluted file read safely (a forged line, a bad uuid, a 10000-character line, a legacy line
 * of three fields, one with more after the file); names with tabs and line breaks never forge a
 * line; the cap of 12 never pushes out a tunnel that is up; a tunnel whose profile is gone is
 * forgotten; and two programs learning tunnels at once lose none of each other's. */
#define _GNU_SOURCE
#include "vpnknown.h"

#include <fcntl.h>
#include <stdio.h>
#include <sys/file.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
	else { printf("PASS: " __VA_ARGS__); printf("\n"); } } while (0)

static char g_path[512];

static void uuid_of(char *out, int who, int k)
{
	sprintf(out, "%08x-0000-4000-8000-%012d", who, k);
}

static int count_lines(void)
{
	FILE *f = fopen(g_path, "r");
	if (!f) {
		return -1;
	}
	int n = 0, c;
	while ((c = fgetc(f)) != EOF) {
		n += c == '\n';
	}
	fclose(f);
	return n;
}

int main(void)
{
	char dir[] = "/tmp/vpnknown-XXXXXX";
	if (!mkdtemp(dir)) {
		return 1;
	}
	setenv("XDG_STATE_HOME", dir, 1);
	char d2[600];
	snprintf(d2, sizeof d2, "%s/desk", dir);
	mkdir(d2, 0700);
	vpn_known_path(g_path, sizeof g_path);

	/* a polluted file */
	FILE *f = fopen(g_path, "w");
	fprintf(f, "# a comment\n");
	fprintf(f, "not-a-uuid\tvpn\tBad\n");
	fprintf(f, "11111111-0000-4000-8000-000000000001\tvpn\tLegacy three\n");
	fprintf(f, "22222222-0000-4000-8000-000000000002\twireguard\tWith file\t/etc/x.nmconnection\textra\tmore\n");
	fprintf(f, "33333333-0000-4000-8000-000000000003\ttrojan\tBad kind\n");
	fprintf(f, "44444444-0000-4000-8000-000000000004\tvpn\t");
	for (int i = 0; i < 10000; i++) {
		fputc('L', f);
	}
	fprintf(f, "\n");
	fclose(f);
	chmod(g_path, 0600);
	struct vpn_known_rec r[VPN_KNOWN_CAP];
	int n = vpn_known_load(r, VPN_KNOWN_CAP);
	CHECK(n == 3, "a polluted file: the three good lines read, the rest dropped (%d)", n);
	CHECK(n == 3 && !strcmp(r[0].name, "Legacy three") && !r[0].file[0],
		"a legacy line of three fields is read");
	CHECK(n == 3 && !strcmp(r[1].file, "/etc/x.nmconnection") && r[1].more
		&& !strcmp(r[1].more, "extra\tmore"), "a file and what follows it are kept");
	CHECK(n == 3 && strlen(r[2].name) == 63, "a 10000-character name is cut, not overrun");
	vpn_known_free(r, n);

	/* a forged name: a tab and a line break in an Id never make a line */
	struct vpn_known_up up = { "55555555-0000-4000-8000-000000000005", "vpn",
		"Evil\t\n66666666-0000-4000-8000-000000000006\twireguard\tForged", "" };
	int nout = 0;
	CHECK(vpn_known_update(&up, 1, NULL, 0, r, VPN_KNOWN_CAP, &nout, -1), "learnt and kept");
	vpn_known_free(r, nout);
	n = vpn_known_load(r, VPN_KNOWN_CAP);
	bool forged = false;
	for (int i = 0; i < n; i++) {
		forged |= !strncmp(r[i].uuid, "66666666", 8);
	}
	CHECK(!forged && count_lines() == 4, "a name with a tab and a line break forges no line");
	CHECK(r[1].more && !strcmp(r[1].more, "extra\tmore"), "the extra fields survive a write");
	vpn_known_free(r, n);
	struct stat st;
	CHECK(stat(g_path, &st) == 0 && (st.st_mode & 0777) == 0600, "the file is 0600");

	/* gone: forgotten */
	const char *gone[] = { "11111111-0000-4000-8000-000000000001" };
	vpn_known_update(NULL, 0, gone, 1, r, VPN_KNOWN_CAP, &nout, -1);
	bool still = false;
	for (int i = 0; i < nout; i++) {
		still |= !strcmp(r[i].uuid, gone[0]);
	}
	CHECK(!still && nout == 3, "a tunnel whose profile is gone is forgotten");
	vpn_known_free(r, nout);

	/* the cap: twelve up at once fill it; a thirteenth is not learnt over any that is up */
	struct vpn_known_up ups[13];
	char ids[13][40];
	for (int k = 0; k < 13; k++) {
		uuid_of(ids[k], 0xc, k);
		ups[k] = (struct vpn_known_up){ ids[k], "wireguard", "Up", "" };
	}
	vpn_known_update(ups, 12, NULL, 0, r, VPN_KNOWN_CAP, &nout, -1);
	vpn_known_free(r, nout);
	vpn_known_update(ups, 13, NULL, 0, r, VPN_KNOWN_CAP, &nout, -1);
	bool all12 = nout == 12;
	for (int k = 0; k < 12 && all12; k++) {
		bool there = false;
		for (int i = 0; i < nout; i++) {
			there |= !strcmp(r[i].uuid, ids[k]);
		}
		all12 &= there;
	}
	CHECK(all12, "full of tunnels that are up: none of them pushed out (%d kept)", nout);
	vpn_known_free(r, nout);
	/* with only one up, a new one pushes out the least lately seen */
	vpn_known_update(&ups[12], 1, NULL, 0, r, VPN_KNOWN_CAP, &nout, -1);
	bool first_gone = true, new_in = false;
	for (int i = 0; i < nout; i++) {
		first_gone &= strcmp(r[i].uuid, ids[0]) != 0;
		new_in |= !strcmp(r[i].uuid, ids[12]);
	}
	CHECK(nout == 12 && first_gone && new_in, "a new one pushes out the least lately seen");
	vpn_known_free(r, nout);

	/* two programs learning at once: each its own six, over and over */
	unlink(g_path);
	pid_t p[2];
	for (int w = 0; w < 2; w++) {
		p[w] = fork();
		if (p[w] == 0) {
			for (int round = 0; round < 200; round++) {
				char u[40];
				uuid_of(u, 0xa0 + w, round % 6);
				struct vpn_known_up one = { u, w ? "vpn" : "wireguard", w ? "B" : "A", "" };
				struct vpn_known_rec rr[VPN_KNOWN_CAP];
				int nn = 0;
				vpn_known_update(&one, 1, NULL, 0, rr, VPN_KNOWN_CAP, &nn, -1);
				vpn_known_free(rr, nn);
			}
			_exit(0);
		}
	}
	waitpid(p[0], NULL, 0);
	waitpid(p[1], NULL, 0);
	n = vpn_known_load(r, VPN_KNOWN_CAP);
	int a = 0, b = 0;
	for (int i = 0; i < n; i++) {
		a += !strcmp(r[i].name, "A");
		b += !strcmp(r[i].name, "B");
	}
	CHECK(n == 12 && a == 6 && b == 6, "two programs at once: all twelve kept (%d and %d)", a, b);
	vpn_known_free(r, n);

	/* two up at every look: the file is not written again (its inode and mtime kept) */
	unlink(g_path);
	struct vpn_known_up two[2] = { { ids[0], "vpn", "One", "" }, { ids[1], "wireguard", "Two", "" } };
	vpn_known_update(two, 2, NULL, 0, r, VPN_KNOWN_CAP, &nout, -1);
	vpn_known_free(r, nout);
	struct stat s0, s1;
	stat(g_path, &s0);
	usleep(20000);
	for (int i = 0; i < 5; i++) {
		vpn_known_update(two, 2, NULL, 0, r, VPN_KNOWN_CAP, &nout, -1);
		vpn_known_free(r, nout);
		struct vpn_known_up swapped[2] = { two[1], two[0] };
		vpn_known_update(swapped, 2, NULL, 0, r, VPN_KNOWN_CAP, &nout, -1);
		vpn_known_free(r, nout);
	}
	stat(g_path, &s1);
	CHECK(s0.st_ino == s1.st_ino && s0.st_mtim.tv_sec == s1.st_mtim.tv_sec
		&& s0.st_mtim.tv_nsec == s1.st_mtim.tv_nsec,
		"two tunnels up, looked at again and again (either order): the file is not written again");
	/* the lock held by another: a writer that may not wait keeps nothing, and says so */
	char lk[600];
	snprintf(lk, sizeof lk, "%s.lock", g_path);
	int hold = open(lk, O_RDWR | O_CREAT, 0600);
	flock(hold, LOCK_EX);
	struct vpn_known_up three = { ids[2], "vpn", "Three", "" };
	bool kept = vpn_known_update(&three, 1, NULL, 0, r, VPN_KNOWN_CAP, &nout, 50);
	vpn_known_free(r, nout);
	flock(hold, LOCK_UN);
	close(hold);
	n = vpn_known_load(r, VPN_KNOWN_CAP);
	bool has3 = false;
	for (int i = 0; i < n; i++) {
		has3 |= !strcmp(r[i].uuid, ids[2]);
	}
	vpn_known_free(r, n);
	CHECK(!kept && !has3, "with the lock held elsewhere, the desk's way waits no more than it may");
	char rm[300];
	snprintf(rm, sizeof rm, "rm -rf %s", dir);
	system(rm);
	return fails ? 1 : 0;
}

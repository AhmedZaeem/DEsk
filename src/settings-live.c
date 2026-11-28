/* Settings (rr/settings): what the machine has now, asked for by the Settings program
 * itself (settings-live.h says what, and what is never asked). */

#define _GNU_SOURCE
#include "settings-live.h"
#include "sysbus.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

/* ---- a program run and waited for --------------------------------------------------------- */

int live_run(char *const argv[], char *out, int n, int timeout_ms)
{
	if (out && n > 0) {
		out[0] = '\0';
	}
	int fds[2];
	if (pipe2(fds, O_CLOEXEC) < 0) {
		return -1;
	}
	pid_t pid = fork();
	if (pid < 0) {
		close(fds[0]);
		close(fds[1]);
		return -1;
	}
	if (pid == 0) {
		dup2(fds[1], 1);
		int dn = open("/dev/null", O_RDWR);
		if (dn >= 0) {
			dup2(dn, 0);
			dup2(dn, 2);
		}
		execvp(argv[0], argv);
		_exit(127);
	}
	close(fds[1]);
	int got = 0;
	struct timespec t0;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (;;) {
		struct timespec t;
		clock_gettime(CLOCK_MONOTONIC, &t);
		int left = timeout_ms - (int)((t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000);
		if (left <= 0) {
			kill(pid, SIGKILL);
			break;
		}
		struct pollfd p = { fds[0], POLLIN, 0 };
		if (poll(&p, 1, left) <= 0) {
			continue;
		}
		char buf[4096];
		ssize_t r = read(fds[0], buf, sizeof buf);
		if (r <= 0) {
			break;
		}
		if (out && got < n - 1) {
			int k = (int)r < n - 1 - got ? (int)r : n - 1 - got;
			memcpy(out + got, buf, (size_t)k);
			got += k;
			out[got] = '\0';
		}
	}
	close(fds[0]);
	int status = 0;
	if (waitpid(pid, &status, 0) < 0) {
		return -1;
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* ---- the system bus ---------------------------------------------------------------------- */

#ifdef DESK_HAVE_POST
#include <systemd/sd-bus.h>

#define NM "org.freedesktop.NetworkManager"
#define NM_PATH "/org/freedesktop/NetworkManager"
#define NM_DEV NM ".Device"
#define NM_WIFI NM ".Device.Wireless"
#define NM_AP NM ".AccessPoint"
#define NM_ACTIVE NM ".Connection.Active"
#define NM_CONN NM ".Settings.Connection"
#define BZ "org.bluez"

static sd_bus *g_bus;
static bool g_bus_tried;

static sd_bus *bus(void)
{
	if (g_bus) {
		return g_bus;
	}
	if (g_bus_tried) {
		return NULL;
	}
	g_bus_tried = true;
	/* a desk under test (DESK_TEST_NO_POWER) with no test bus: not the machine's own either */
	if (getenv("DESK_TEST_NO_POWER") && *getenv("DESK_TEST_NO_POWER")
		&& !desk_sysbus_test_address()) {
		return NULL;
	}
	if (desk_sysbus_connect(&g_bus, false) < 0) {
		g_bus = NULL;
		return NULL;
	}
	/* a service that does not answer is not waited on for long */
	sd_bus_set_method_call_timeout(g_bus, 1500000);
	return g_bus;
}

/* a property that is a list of paths */
static int prop_paths(const char *svc, const char *path, const char *iface, const char *prop,
	char (*out)[128], int max)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int n = 0;
	if (sd_bus_get_property(bus(), svc, path, iface, prop, &err, &reply, "ao") >= 0
		&& sd_bus_message_enter_container(reply, 'a', "o") >= 0) {
		const char *o;
		while (n < max && sd_bus_message_read(reply, "o", &o) > 0) {
			snprintf(out[n++], 128, "%s", o);
		}
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
	return n;
}

static int call_paths(const char *path, const char *iface, const char *method, char (*out)[128],
	int max)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int n = 0;
	if (sd_bus_call_method(bus(), NM, path, iface, method, &err, &reply, "") >= 0
		&& sd_bus_message_enter_container(reply, 'a', "o") >= 0) {
		const char *o;
		while (n < max && sd_bus_message_read(reply, "o", &o) > 0) {
			snprintf(out[n++], 128, "%s", o);
		}
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
	return n;
}

static bool prop_str(const char *svc, const char *path, const char *iface, const char *prop,
	char *out, size_t n)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	char *s = NULL;
	int r = sd_bus_get_property_string(bus(), svc, path, iface, prop, &err, &s);
	sd_bus_error_free(&err);
	if (r >= 0 && s) {
		snprintf(out, n, "%s", s);
	}
	free(s);
	return r >= 0;
}

static bool prop_path(const char *svc, const char *path, const char *iface, const char *prop,
	char *out, size_t n)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	const char *o = NULL;
	int r = sd_bus_get_property(bus(), svc, path, iface, prop, &err, &reply, "o");
	if (r >= 0) {
		r = sd_bus_message_read(reply, "o", &o);
	}
	if (r >= 0 && o) {
		snprintf(out, n, "%s", o);
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
	return r >= 0;
}

static bool prop_trivial(const char *svc, const char *path, const char *iface, const char *prop,
	char type, void *out)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = sd_bus_get_property_trivial(bus(), svc, path, iface, prop, &err, type, out);
	sd_bus_error_free(&err);
	return r >= 0;
}

static void said_from(sd_bus_error *err, char *said, int n)
{
	if (said && n > 0) {
		snprintf(said, (size_t)n, "%s", err->message ? err->message : err->name ? err->name
			: "it did not answer");
	}
}

/* the SSID in a Wi-Fi profile's settings (a{sa{sv}}), the reply to GetSettings */
static void ssid_of(sd_bus_message *m, char *out, size_t n)
{
	out[0] = '\0';
	if (sd_bus_message_enter_container(m, 'a', "{sa{sv}}") < 0) {
		return;
	}
	while (sd_bus_message_enter_container(m, 'e', "sa{sv}") > 0) {
		const char *grp = NULL;
		sd_bus_message_read(m, "s", &grp);
		sd_bus_message_enter_container(m, 'a', "{sv}");
		while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
			const char *k = NULL, *sig = NULL;
			char t;
			sd_bus_message_read(m, "s", &k);
			sd_bus_message_peek_type(m, &t, &sig);
			if (grp && k && !strcmp(grp, "802-11-wireless") && !strcmp(k, "ssid") && sig
				&& !strcmp(sig, "ay")) {
				const void *p;
				size_t len;
				sd_bus_message_enter_container(m, 'v', "ay");
				if (sd_bus_message_read_array(m, 'y', &p, &len) >= 0) {
					len = len < n - 1 ? len : n - 1;
					memcpy(out, p, len);
					out[len] = '\0';
				}
				sd_bus_message_exit_container(m);
			} else {
				sd_bus_message_skip(m, "v");
			}
			sd_bus_message_exit_container(m);
		}
		sd_bus_message_exit_container(m);
		sd_bus_message_exit_container(m);
	}
	sd_bus_message_exit_container(m);
}

/* An access point's name, strength and lock. */
static bool ap_read(const char *path, struct live_ap *a)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int r = sd_bus_get_property(bus(), NM, path, NM_AP, "Ssid", &err, &reply, "ay");
	if (r >= 0) {
		const void *p;
		size_t len;
		if (sd_bus_message_read_array(reply, 'y', &p, &len) >= 0) {
			len = len < sizeof a->ssid - 1 ? len : sizeof a->ssid - 1;
			memcpy(a->ssid, p, len);
			a->ssid[len] = '\0';
		}
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
	if (r < 0 || !a->ssid[0]) {
		return false;
	}
	uint8_t strength = 0;
	uint32_t flags = 0, wpa = 0, rsn = 0;
	prop_trivial(NM, path, NM_AP, "Strength", 'y', &strength);
	prop_trivial(NM, path, NM_AP, "Flags", 'u', &flags);
	prop_trivial(NM, path, NM_AP, "WpaFlags", 'u', &wpa);
	prop_trivial(NM, path, NM_AP, "RsnFlags", 'u', &rsn);
	a->strength = strength;
	a->secured = (flags & 1u) || wpa || rsn;
	snprintf(a->ap, sizeof a->ap, "%s", path);
	return true;
}

static int ap_cmp(const void *x, const void *y)
{
	const struct live_ap *a = x, *b = y;
	if (a->active != b->active) {
		return a->active ? -1 : 1;
	}
	if (a->strength != b->strength) {
		return b->strength - a->strength;
	}
	return strcmp(a->ssid, b->ssid);
}

static int vpn_cmp(const void *x, const void *y)
{
	const struct live_vpn *a = x, *b = y;
	if (a->on != b->on) {
		return a->on ? -1 : 1;
	}
	return strcasecmp(a->name, b->name);
}

/* ---- the tunnels this machine has been seen to use ----
 *
 * $XDG_STATE_HOME/desk/vpn-profiles (~/.local/state/desk/vpn-profiles), shared with the
 * Control Panel's VPN drawer (rr/console2): one line to each, "UUID<tab>KIND<tab>NAME", KIND
 * vpn or wireguard -- and here a fourth, the file NetworkManager keeps it in, by which it is
 * known again while it is off. Written whole, 0600, to a new file made with O_EXCL and
 * O_NOFOLLOW, synced, and put in place; lines with more after the name are kept as they are. */

static bool vpn_known_path(char *out, size_t n)
{
	const char *st = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
	if (st && *st == '/') {
		return (size_t)snprintf(out, n, "%s/desk/vpn-profiles", st) < n;
	}
	return home && *home && (size_t)snprintf(out, n, "%s/.local/state/desk/vpn-profiles", home) < n;
}

int vpn_known_read(struct vpn_rec *r, int max)
{
	char path[600];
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
	int n = 0;
	char *line = NULL;
	size_t cap = 0;
	while (n < max && getline(&line, &cap, f) > 0) {
		line[strcspn(line, "\r\n")] = '\0';
		if (!line[0] || line[0] == '#') {
			continue;
		}
		char *fld[4] = { NULL };
		char *p = line;
		for (int k = 0; k < 4 && p; k++) {
			fld[k] = p;
			p = strchr(p, '\t');
			if (p) {
				*p++ = '\0';
			}
		}
		if (!fld[0] || !fld[1] || !fld[2] || (strcmp(fld[1], "vpn") && strcmp(fld[1], "wireguard"))) {
			continue;
		}
		memset(&r[n], 0, sizeof r[n]);
		snprintf(r[n].uuid, sizeof r[n].uuid, "%s", fld[0]);
		snprintf(r[n].kind, sizeof r[n].kind, "%s", fld[1]);
		snprintf(r[n].name, sizeof r[n].name, "%s", fld[2]);
		snprintf(r[n].file, sizeof r[n].file, "%s", fld[3] ? fld[3] : "");
		n++;
	}
	free(line);
	fclose(f);
	return n;
}

bool vpn_known_write(const struct vpn_rec *r, int n)
{
	char path[600], tmp[700];
	if (!vpn_known_path(path, sizeof path)) {
		return false;
	}
	char dir[600];
	snprintf(dir, sizeof dir, "%s", path);
	for (char *p = dir + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			mkdir(dir, 0700);
			*p = '/';
		}
	}
	snprintf(tmp, sizeof tmp, "%s.%ld.new", path, (long)getpid());
	unlink(tmp);
	int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0) {
		return false;
	}
	FILE *f = fdopen(fd, "w");
	if (!f) {
		close(fd);
		unlink(tmp);
		return false;
	}
	fprintf(f, "# The VPN and WireGuard profiles this machine has been seen to use: "
		"UUID, kind, name (and where NetworkManager keeps it). Names only, never settings.\n");
	for (int i = 0; i < n; i++) {
		fprintf(f, "%s\t%s\t%s\t%s\n", r[i].uuid, r[i].kind, r[i].name, r[i].file);
	}
	bool ok = fflush(f) == 0 && fsync(fd) == 0;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return false;
	}
	return true;
}

bool live_net_read(struct live_net *net)
{
	memset(net, 0, sizeof *net);
	if (!bus()) {
		return false;
	}
	int on = 0;
	if (!prop_trivial(NM, NM_PATH, NM, "WirelessEnabled", 'b', &on)) {
		return false;
	}
	net->present = true;
	net->enabled = on != 0;

	/* every device's own profiles: the ones that are for a device, not a VPN */
	static char devs[16][128], avail[16][64][128];
	int nav[16] = { 0 };
	int nd = call_paths(NM_PATH, NM, "GetDevices", devs, 16);
	int wifi = -1;
	for (int d = 0; d < nd; d++) {
		uint32_t type = 0;
		prop_trivial(NM, devs[d], NM_DEV, "DeviceType", 'u', &type);
		nav[d] = prop_paths(NM, devs[d], NM_DEV, "AvailableConnections", avail[d], 64);
		if (type == 2 && wifi < 0) {   /* NM_DEVICE_TYPE_WIFI */
			wifi = d;
		}
	}

	/* what is on now */
	static char act[16][128];
	int na = prop_paths(NM, NM_PATH, NM, "ActiveConnections", act, 16);
	static char act_conn[16][128];
	char act_type[16][32], act_id[16][96];
	uint32_t act_state[16];
	for (int i = 0; i < na; i++) {
		act_conn[i][0] = act_type[i][0] = act_id[i][0] = '\0';
		act_state[i] = 0;
		prop_path(NM, act[i], NM_ACTIVE, "Connection", act_conn[i], sizeof act_conn[i]);
		prop_str(NM, act[i], NM_ACTIVE, "Type", act_type[i], sizeof act_type[i]);
		prop_str(NM, act[i], NM_ACTIVE, "Id", act_id[i], sizeof act_id[i]);
		prop_trivial(NM, act[i], NM_ACTIVE, "State", 'u', &act_state[i]);
	}

	if (wifi >= 0) {
		net->have_wifi = true;
		snprintf(net->dev, sizeof net->dev, "%s", devs[wifi]);
		char active_ap[128] = "";
		prop_path(NM, devs[wifi], NM_WIFI, "ActiveAccessPoint", active_ap, sizeof active_ap);
		/* the saved networks in reach: the wireless device's own profiles, which can only
		 * be Wi-Fi ones -- the only profiles whose settings are ever asked for here */
		char saved_ssid[64][64];
		for (int c = 0; c < nav[wifi]; c++) {
			saved_ssid[c][0] = '\0';
			sd_bus_error err = SD_BUS_ERROR_NULL;
			sd_bus_message *reply = NULL;
			if (sd_bus_call_method(bus(), NM, avail[wifi][c], NM_CONN, "GetSettings", &err,
					&reply, "") >= 0) {
				ssid_of(reply, saved_ssid[c], sizeof saved_ssid[c]);
			}
			sd_bus_error_free(&err);
			sd_bus_message_unref(reply);
		}
		static char aps[64][128];
		int nap = call_paths(devs[wifi], NM_WIFI, "GetAllAccessPoints", aps, 64);
		struct live_ap all[64];
		int n = 0;
		for (int i = 0; i < nap; i++) {
			struct live_ap a;
			memset(&a, 0, sizeof a);
			if (!ap_read(aps[i], &a)) {
				continue;   /* hidden, or gone since */
			}
			a.active = active_ap[0] && !strcmp(aps[i], active_ap);
			int k = 0;
			while (k < n && strcmp(all[k].ssid, a.ssid)) {
				k++;
			}
			if (k < n) {
				/* the same network from another access point: the stronger, or the one in use */
				if ((a.strength > all[k].strength && !all[k].active) || a.active) {
					bool was = all[k].active;
					all[k] = a;
					all[k].active |= was;
				}
				continue;
			}
			all[n++] = a;
		}
		for (int k = 0; k < n; k++) {
			for (int c = 0; c < nav[wifi]; c++) {
				if (saved_ssid[c][0] && !strcmp(saved_ssid[c], all[k].ssid)) {
					all[k].saved = true;
					snprintf(all[k].conn, sizeof all[k].conn, "%s", avail[wifi][c]);
				}
			}
		}
		qsort(all, (size_t)n, sizeof all[0], ap_cmp);
		net->n = n < LIVE_APS ? n : LIVE_APS;
		memcpy(net->ap, all, sizeof all[0] * (size_t)net->n);
	}

	/* The VPN and WireGuard profiles: only those proven to be tunnels -- seen on once, with
	 * their ActiveConnection's Type vpn or wireguard, and kept in the list of them
	 * (vpn_known); never guessed from what no device claims, and never by their settings. */
	struct vpn_rec known[VPN_KNOWN_MAX];
	int nk = vpn_known_read(known, VPN_KNOWN_MAX);
	bool changed = false;
	char act_uuid[16][64], act_file[16][512];
	for (int i = 0; i < na; i++) {
		act_uuid[i][0] = act_file[i][0] = '\0';
		if (strcmp(act_type[i], "vpn") && strcmp(act_type[i], "wireguard")) {
			continue;
		}
		prop_str(NM, act[i], NM_ACTIVE, "Uuid", act_uuid[i], sizeof act_uuid[i]);
		prop_str(NM, act_conn[i], NM_CONN, "Filename", act_file[i], sizeof act_file[i]);
		int k = 0;
		while (k < nk && strcmp(known[k].uuid, act_uuid[i])) {
			k++;
		}
		if (k == nk && nk < VPN_KNOWN_MAX && act_uuid[i][0]) {
			memset(&known[nk], 0, sizeof known[nk]);
			nk++;
		}
		if (k < nk && (strcmp(known[k].uuid, act_uuid[i]) || strcmp(known[k].name, act_id[i])
				|| strcmp(known[k].file, act_file[i]) || strcmp(known[k].kind, act_type[i]))) {
			snprintf(known[k].uuid, sizeof known[k].uuid, "%s", act_uuid[i]);
			snprintf(known[k].kind, sizeof known[k].kind, "%s", act_type[i]);
			snprintf(known[k].name, sizeof known[k].name, "%s", act_id[i]);
			snprintf(known[k].file, sizeof known[k].file, "%s", act_file[i]);
			changed = true;
		}
	}
	if (changed) {
		vpn_known_write(known, nk);
	}
	net->vpn_known = nk;
	static char conns[96][128];
	int nc = nk ? call_paths(NM_PATH "/Settings", NM ".Settings", "ListConnections", conns, 96) : 0;
	for (int c = 0; c < nc && net->nvpn < LIVE_VPNS; c++) {
		char file[512] = "";
		prop_str(NM, conns[c], NM_CONN, "Filename", file, sizeof file);
		int a = -1;
		for (int i = 0; i < na; i++) {
			if (!strcmp(act_conn[i], conns[c]) && act_uuid[i][0]) {
				a = i;
			}
		}
		int k = -1;
		for (int j = 0; j < nk && k < 0; j++) {
			if ((a >= 0 && !strcmp(known[j].uuid, act_uuid[a]))
				|| (file[0] && !strcmp(known[j].file, file))) {
				k = j;
			}
		}
		if (k < 0) {
			continue;   /* not a tunnel this machine has been seen to use */
		}
		struct live_vpn v;
		memset(&v, 0, sizeof v);
		snprintf(v.conn, sizeof v.conn, "%s", conns[c]);
		snprintf(v.name, sizeof v.name, "%s", known[k].name);
		v.wireguard = !strcmp(known[k].kind, "wireguard");
		if (a >= 0) {
			snprintf(v.active, sizeof v.active, "%s", act[a]);
			v.on = act_state[a] == 2;     /* NM_ACTIVE_CONNECTION_STATE_ACTIVATED */
			v.coming = act_state[a] == 1;
		}
		net->vpn[net->nvpn++] = v;
	}
	qsort(net->vpn, (size_t)net->nvpn, sizeof net->vpn[0], vpn_cmp);
	return true;
}

bool live_net_wifi_enable(bool on)
{
	if (!bus()) {
		return false;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = sd_bus_set_property(bus(), NM, NM_PATH, NM, "WirelessEnabled", &err, "b", (int)on);
	sd_bus_error_free(&err);
	return r >= 0;
}

bool live_net_wifi_join(const struct live_net *net, int i, char *said, int saidn)
{
	if (!bus() || i < 0 || i >= net->n || !net->dev[0]) {
		return false;
	}
	const struct live_ap *a = &net->ap[i];
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int r;
	if (a->conn[0]) {
		r = sd_bus_call_method(bus(), NM, NM_PATH, NM, "ActivateConnection", &err, &reply, "ooo",
			a->conn, net->dev, a->ap);
	} else if (!a->secured) {
		/* an open network: only its name, NetworkManager makes the rest */
		sd_bus_message *m = NULL;
		r = sd_bus_message_new_method_call(bus(), &m, NM, NM_PATH, NM, "AddAndActivateConnection");
		if (r >= 0) {
			sd_bus_message_open_container(m, 'a', "{sa{sv}}");
			sd_bus_message_open_container(m, 'e', "sa{sv}");
			sd_bus_message_append(m, "s", "802-11-wireless");
			sd_bus_message_open_container(m, 'a', "{sv}");
			sd_bus_message_open_container(m, 'e', "sv");
			sd_bus_message_append(m, "s", "ssid");
			sd_bus_message_open_container(m, 'v', "ay");
			sd_bus_message_append_array(m, 'y', a->ssid, strlen(a->ssid));
			sd_bus_message_close_container(m);
			sd_bus_message_close_container(m);
			sd_bus_message_close_container(m);
			sd_bus_message_close_container(m);
			sd_bus_message_close_container(m);
			sd_bus_message_append(m, "oo", net->dev, a->ap);
			r = sd_bus_call(bus(), m, 0, &err, &reply);
			sd_bus_message_unref(m);
		}
	} else {
		return false;   /* a password to ask for: not here (the Control Panel's slip) */
	}
	if (r < 0) {
		said_from(&err, said, saidn);
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
	return r >= 0;
}

bool live_net_wifi_leave(const struct live_net *net)
{
	if (!bus() || !net->dev[0]) {
		return false;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = sd_bus_call_method(bus(), NM, net->dev, NM_DEV, "Disconnect", &err, NULL, "");
	sd_bus_error_free(&err);
	return r >= 0;
}

bool live_net_vpn_switch(const struct live_net *net, int i, bool on, char *said, int saidn)
{
	if (!bus() || i < 0 || i >= net->nvpn) {
		return false;
	}
	const struct live_vpn *v = &net->vpn[i];
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int r;
	if (on) {
		r = sd_bus_call_method(bus(), NM, NM_PATH, NM, "ActivateConnection", &err, &reply, "ooo",
			v->conn, "/", "/");
	} else if (v->active[0]) {
		r = sd_bus_call_method(bus(), NM, NM_PATH, NM, "DeactivateConnection", &err, &reply, "o",
			v->active);
	} else {
		return false;
	}
	if (r < 0) {
		said_from(&err, said, saidn);
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
	return r >= 0;
}

/* ---- BlueZ ------------------------------------------------------------------------------- */

static int bt_cmp(const void *x, const void *y)
{
	const struct live_bt_dev *a = x, *b = y;
	int ra = a->connected ? 0 : a->paired ? 1 : 2, rb = b->connected ? 0 : b->paired ? 1 : 2;
	return ra != rb ? ra - rb : strcasecmp(a->name, b->name);
}

bool live_bt_read(struct live_bt *b)
{
	memset(b, 0, sizeof *b);
	if (!bus()) {
		return false;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *m = NULL;
	if (sd_bus_call_method(bus(), BZ, "/", "org.freedesktop.DBus.ObjectManager",
			"GetManagedObjects", &err, &m, "") < 0) {
		sd_bus_error_free(&err);
		return false;
	}
	struct live_bt_dev all[64];
	int n = 0;
	if (sd_bus_message_enter_container(m, 'a', "{oa{sa{sv}}}") >= 0) {
		while (sd_bus_message_enter_container(m, 'e', "oa{sa{sv}}") > 0) {
			const char *path = NULL;
			sd_bus_message_read(m, "o", &path);
			struct live_bt_dev d;
			memset(&d, 0, sizeof d);
			d.battery = -1;
			bool is_dev = false, is_adp = false, adp_on = false;
			sd_bus_message_enter_container(m, 'a', "{sa{sv}}");
			while (sd_bus_message_enter_container(m, 'e', "sa{sv}") > 0) {
				const char *iface = NULL;
				sd_bus_message_read(m, "s", &iface);
				bool dev = iface && !strcmp(iface, BZ ".Device1");
				bool adp = iface && !strcmp(iface, BZ ".Adapter1");
				bool bat = iface && !strcmp(iface, BZ ".Battery1");
				is_dev |= dev;
				is_adp |= adp;
				sd_bus_message_enter_container(m, 'a', "{sv}");
				while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
					const char *k = NULL, *sig = NULL;
					char t;
					sd_bus_message_read(m, "s", &k);
					sd_bus_message_peek_type(m, &t, &sig);
					bool done = false;
					if (k && sig && sd_bus_message_enter_container(m, 'v', sig) >= 0) {
						if (dev && !strcmp(sig, "s") && (!strcmp(k, "Alias")
								|| (!strcmp(k, "Name") && !d.name[0]))) {
							const char *s = NULL;
							sd_bus_message_read(m, "s", &s);
							snprintf(d.name, sizeof d.name, "%s", s ? s : "");
							done = true;
						} else if ((dev || adp) && !strcmp(sig, "b")) {
							int v = 0;
							sd_bus_message_read(m, "b", &v);
							if (dev && !strcmp(k, "Paired")) {
								d.paired = v;
							} else if (dev && !strcmp(k, "Connected")) {
								d.connected = v;
							} else if (adp && !strcmp(k, "Powered")) {
								adp_on = v;
							}
							done = true;
						} else if (bat && !strcmp(k, "Percentage") && !strcmp(sig, "y")) {
							uint8_t v = 0;
							sd_bus_message_read(m, "y", &v);
							d.battery = v;
							done = true;
						}
						if (!done) {
							sd_bus_message_skip(m, sig);
						}
						sd_bus_message_exit_container(m);
					}
					sd_bus_message_exit_container(m);
				}
				sd_bus_message_exit_container(m);
				sd_bus_message_exit_container(m);
			}
			sd_bus_message_exit_container(m);
			sd_bus_message_exit_container(m);
			if (is_adp && !b->adapter[0] && path) {
				snprintf(b->adapter, sizeof b->adapter, "%s", path);
				b->powered = adp_on;
				b->present = true;
			}
			if (is_dev && path && n < 64) {
				snprintf(d.path, sizeof d.path, "%s", path);
				if (!d.name[0]) {
					snprintf(d.name, sizeof d.name, "%s", "A device with no name");
				}
				all[n++] = d;
			}
		}
	}
	sd_bus_message_unref(m);
	sd_bus_error_free(&err);
	qsort(all, (size_t)n, sizeof all[0], bt_cmp);
	b->n = n < LIVE_BTS ? n : LIVE_BTS;
	memcpy(b->dev, all, sizeof all[0] * (size_t)b->n);
	return b->present;
}

bool live_bt_power(const struct live_bt *b, bool on)
{
	if (!bus() || !b->adapter[0]) {
		return false;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = sd_bus_set_property(bus(), BZ, b->adapter, BZ ".Adapter1", "Powered", &err, "b",
		(int)on);
	sd_bus_error_free(&err);
	return r >= 0;
}

bool live_bt_connect(const char *path, bool on, char *said, int saidn)
{
	if (!bus()) {
		return false;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	/* connecting takes a while: longer than anything else here is waited on */
	sd_bus_message *m = NULL, *reply = NULL;
	int r = sd_bus_message_new_method_call(bus(), &m, BZ, path, BZ ".Device1",
		on ? "Connect" : "Disconnect");
	if (r >= 0) {
		r = sd_bus_call(bus(), m, 8000000, &err, &reply);
	}
	if (r < 0) {
		said_from(&err, said, saidn);
	}
	sd_bus_message_unref(m);
	sd_bus_message_unref(reply);
	sd_bus_error_free(&err);
	return r >= 0;
}

#else   /* no libsystemd: nothing to ask */

bool live_net_read(struct live_net *n)
{
	memset(n, 0, sizeof *n);
	return false;
}
bool live_net_wifi_enable(bool on)
{
	(void)on;
	return false;
}
bool live_net_wifi_join(const struct live_net *n, int i, char *said, int saidn)
{
	(void)n, (void)i, (void)said, (void)saidn;
	return false;
}
bool live_net_wifi_leave(const struct live_net *n)
{
	(void)n;
	return false;
}
bool live_net_vpn_switch(const struct live_net *n, int i, bool on, char *said, int saidn)
{
	(void)n, (void)i, (void)on, (void)said, (void)saidn;
	return false;
}
bool live_bt_read(struct live_bt *b)
{
	memset(b, 0, sizeof *b);
	return false;
}
bool live_bt_power(const struct live_bt *b, bool on)
{
	(void)b, (void)on;
	return false;
}
bool live_bt_connect(const char *path, bool on, char *said, int saidn)
{
	(void)path, (void)on, (void)said, (void)saidn;
	return false;
}
#endif

/* ---- PipeWire, through wpctl -------------------------------------------------------------- */

/* One line of `wpctl status`'s Sinks or Sources:
 *   " │  *   47. Built-in Audio Analog Stereo        [vol: 0.40 MUTED]" */
static bool node_line(const char *line, struct live_pw_node *nd)
{
	const char *p = line;
	bool star = false;
	while (*p && !isdigit((unsigned char)*p)) {
		if (*p == '*') {
			star = true;
		}
		p++;
	}
	if (!*p) {
		return false;
	}
	char *end;
	long id = strtol(p, &end, 10);
	if (*end != '.') {
		return false;
	}
	p = end + 1;
	while (*p == ' ') {
		p++;
	}
	const char *vol = strstr(p, "[vol:");
	size_t len = vol ? (size_t)(vol - p) : strlen(p);
	while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\n')) {
		len--;
	}
	memset(nd, 0, sizeof *nd);
	nd->id = (int)id;
	nd->is_default = star;
	snprintf(nd->name, sizeof nd->name, "%.*s", (int)(len < sizeof nd->name ? len
		: sizeof nd->name - 1), p);
	nd->volume = vol ? strtod(vol + 5, NULL) : -1.0;
	nd->muted = vol && strstr(vol, "MUTED");
	return nd->name[0] != '\0';
}

bool live_sound_read(struct live_sound *s)
{
	memset(s, 0, sizeof *s);
	static char out[32768];
	char *argv[] = { "wpctl", "status", NULL };
	if (live_run(argv, out, sizeof out, 2000) != 0 || !strstr(out, "Audio")) {
		return false;
	}
	s->present = true;
	/* only the Audio part: Video has sinks and sources of its own */
	char *audio = strstr(out, "Audio\n");
	if (!audio) {
		audio = strstr(out, "Audio");
	}
	char *video = audio ? strstr(audio, "\nVideo") : NULL;
	if (video) {
		*video = '\0';
	}
	int part = 0;   /* 1 sinks, 2 sources */
	for (char *line = audio; line && *line;) {
		char *nl = strchr(line, '\n');
		if (nl) {
			*nl = '\0';
		}
		if (strstr(line, "Sinks:")) {
			part = 1;
		} else if (strstr(line, "Sources:")) {
			part = 2;
		} else if (strstr(line, ":") && !strstr(line, "[vol:") && strstr(line, "\xe2\x94\x80")) {
			part = 0;   /* "├─ Filters:", "└─ Streams:", "├─ Devices:" */
		} else if (part) {
			struct live_pw_node nd;
			if (node_line(line, &nd)) {
				if (part == 1 && s->nsink < LIVE_PW) {
					s->sink[s->nsink++] = nd;
				} else if (part == 2 && s->nsource < LIVE_PW) {
					s->source[s->nsource++] = nd;
				}
			}
		}
		line = nl ? nl + 1 : NULL;
	}
	return true;
}

bool live_sound_default(int id)
{
	char ids[16];
	snprintf(ids, sizeof ids, "%d", id);
	char *argv[] = { "wpctl", "set-default", ids, NULL };
	return live_run(argv, NULL, 0, 2000) == 0;
}

bool live_sound_volume(bool source, double v, bool mute)
{
	char *node = source ? "@DEFAULT_AUDIO_SOURCE@" : "@DEFAULT_AUDIO_SINK@";
	char *m_argv[] = { "wpctl", "set-mute", node, mute ? "1" : "0", NULL };
	bool ok = live_run(m_argv, NULL, 0, 2000) == 0;
	if (!mute) {
		char vol[16];
		snprintf(vol, sizeof vol, "%.2f", v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v);
		char *v_argv[] = { "wpctl", "set-volume", node, vol, NULL };
		ok = live_run(v_argv, NULL, 0, 2000) == 0 && ok;
	}
	return ok;
}

/* ---- the keys ---------------------------------------------------------------------------- */

/* "SUPER+3 workspace 3": the combination, a run of digits at its end, and the action with the
 * same digits at its end (10 for 0) */
static bool numbered(const char *keys, const char *act, char *kpre, size_t kn, char *apre,
	size_t an, int *num)
{
	size_t kl = strlen(keys), al = strlen(act);
	if (kl < 2 || !isdigit((unsigned char)keys[kl - 1]) || keys[kl - 2] != '+') {
		return false;
	}
	size_t ae = al;
	while (ae > 0 && isdigit((unsigned char)act[ae - 1])) {
		ae--;
	}
	if (ae == al || ae == 0 || act[ae - 1] != ' ') {
		return false;
	}
	int kd = keys[kl - 1] - '0', ad = atoi(act + ae);
	if (ad != (kd == 0 ? 10 : kd)) {
		return false;
	}
	snprintf(kpre, kn, "%.*s", (int)(kl - 1), keys);
	snprintf(apre, an, "%.*s", (int)(ae - 1), act);
	*num = ad;
	return true;
}

bool live_binds(const char *desk, char *out, int n)
{
	out[0] = '\0';
	if (!desk || !*desk) {
		return false;
	}
	static char raw[65536];
	char *argv[] = { (char *)desk, "--ctl", "binds", NULL };
	if (live_run(argv, raw, sizeof raw, 3000) != 0 || !raw[0]) {
		return false;
	}
	/* each line "KEYS ACTION...": the first word the keys */
	int got = 0;
	char run_k[64] = "", run_a[96] = "";
	int run_lo = 0, run_hi = 0;
	for (char *line = raw; line && *line;) {
		char *nl = strchr(line, '\n');
		if (nl) {
			*nl = '\0';
		}
		char *sp = strchr(line, ' ');
		char keys[96], act[256];
		bool ok = sp != NULL;
		if (ok) {
			snprintf(keys, sizeof keys, "%.*s", (int)(sp - line), line);
			while (*sp == ' ') {
				sp++;
			}
			snprintf(act, sizeof act, "%s", sp);
		}
		char kp[64], ap[96];
		int num = 0;
		bool numb = ok && numbered(keys, act, kp, sizeof kp, ap, sizeof ap, &num);
		bool cont = numb && run_k[0] && !strcmp(kp, run_k) && !strcmp(ap, run_a) && num == run_hi + 1;
		/* a run of numbered ones ends: written as one line */
		if (run_k[0] && !cont) {
			int w;
			if (run_hi > run_lo) {
				w = snprintf(out + got, (size_t)(n - got), "%s%d \xe2\x80\xa6 %d\t%s %d \xe2\x80\xa6 %d\n",
					run_k, run_lo % 10, run_hi % 10, run_a, run_lo, run_hi);
			} else {
				w = snprintf(out + got, (size_t)(n - got), "%s%d\t%s %d\n", run_k, run_lo % 10,
					run_a, run_lo);
			}
			got += w > 0 && w < n - got ? w : 0;
			run_k[0] = '\0';
		}
		if (cont) {
			run_hi = num;
		} else if (numb) {
			snprintf(run_k, sizeof run_k, "%s", kp);
			snprintf(run_a, sizeof run_a, "%s", ap);
			run_lo = run_hi = num;
		} else if (ok) {
			int w = snprintf(out + got, (size_t)(n - got), "%s\t%s\n", keys, act);
			got += w > 0 && w < n - got ? w : 0;
		}
		line = nl ? nl + 1 : NULL;
	}
	if (run_k[0]) {
		int w = snprintf(out + got, (size_t)(n - got), "%s%d \xe2\x80\xa6 %d\t%s %d \xe2\x80\xa6 %d\n",
			run_k, run_lo % 10, run_hi % 10, run_a, run_lo, run_hi);
		got += w > 0 && w < n - got ? w : 0;
	}
	while (got > 0 && out[got - 1] == '\n') {
		out[--got] = '\0';
	}
	return got > 0;
}

/* ---- the lid ----------------------------------------------------------------------------- */

static void lid_file(const char *path, char vals[3][32])
{
	FILE *f = fopen(path, "re");
	if (!f) {
		return;
	}
	static const char *const KEYS[3] = { "HandleLidSwitch", "HandleLidSwitchExternalPower",
		"HandleLidSwitchDocked" };
	char line[256];
	while (fgets(line, sizeof line, f)) {
		char *p = line;
		while (*p == ' ' || *p == '\t') {
			p++;
		}
		for (int k = 0; k < 3; k++) {
			size_t kl = strlen(KEYS[k]);
			if (!strncmp(p, KEYS[k], kl) && (p[kl] == '=' || p[kl] == ' ')) {
				char *eq = strchr(p, '=');
				if (eq) {
					eq++;
					while (*eq == ' ') {
						eq++;
					}
					eq[strcspn(eq, " \t\r\n#")] = '\0';
					snprintf(vals[k], 32, "%s", eq);
				}
			}
		}
	}
	fclose(f);
}

static const char *lid_word(const char *v)
{
	static const char *const W[][2] = {
		{ "suspend", "the machine sleeps" }, { "ignore", "nothing happens" },
		{ "lock", "the screen locks" }, { "hibernate", "the machine hibernates" },
		{ "hybrid-sleep", "the machine sleeps, kept on disk too" },
		{ "suspend-then-hibernate", "the machine sleeps, then hibernates" },
		{ "poweroff", "the machine shuts down" },
	};
	for (size_t i = 0; i < sizeof W / sizeof W[0]; i++) {
		if (!strcmp(v, W[i][0])) {
			return W[i][1];
		}
	}
	return v;
}

void live_lid(char *out, int n)
{
	/* systemd's defaults, then the file, then its drop-ins in order */
	char vals[3][32] = { "suspend", "", "ignore" };
	lid_file("/usr/lib/systemd/logind.conf", vals);
	lid_file("/etc/systemd/logind.conf", vals);
	glob_t g;
	if (glob("/etc/systemd/logind.conf.d/*.conf", 0, NULL, &g) == 0) {
		for (size_t i = 0; i < g.gl_pathc; i++) {
			lid_file(g.gl_pathv[i], vals);
		}
		globfree(&g);
	}
	const char *plugged = vals[1][0] ? vals[1] : vals[0];
	/* a table (KEY\tWHAT a line), as the leaf prints it */
	char a[64], b[64], c[64];
	snprintf(a, sizeof a, "%s", lid_word(vals[0]));
	snprintf(b, sizeof b, "%s", lid_word(plugged));
	snprintf(c, sizeof c, "%s", lid_word(vals[2][0] ? vals[2] : "ignore"));
	snprintf(out, (size_t)n, "Lid closed on battery\t%s\nLid closed, plugged in\t%s\n"
		"Lid closed, another screen in use\t%s\nSet in\tlogind.conf (root's: "
		"/etc/systemd/logind.conf)", a, b, c);
}

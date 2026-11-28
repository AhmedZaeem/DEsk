/* NetworkManager, for the Control Panel's Wi-Fi drawer (Red Ronin, rr/console). See netman.h.
 *
 * Everything said on the bus is said on this file's own thread, with plain blocking calls: a
 * slow NetworkManager holds up the drawer's next picture, never a frame. The thread wakes when
 * NetworkManager says something (any signal from it marks the picture stale), when it is handed
 * something to do, and every few seconds while the drawer is out. */

#define _DEFAULT_SOURCE
#include "netman.h"
#include "sysbus.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wlr/util/log.h>

#ifdef DESK_HAVE_POST
#include <systemd/sd-bus.h>

#define NM "org.freedesktop.NetworkManager"
#define NM_PATH "/org/freedesktop/NetworkManager"
#define NM_DEV NM ".Device"
#define NM_WIFI NM ".Device.Wireless"
#define NM_AP NM ".AccessPoint"
#define NM_SETTINGS_PATH NM_PATH "/Settings"
#define NM_SETTINGS NM ".Settings"
#define NM_CONN NM ".Settings.Connection"
#define NM_ACTIVE NM ".Connection.Active"
#define PROPS "org.freedesktop.DBus.Properties"

#define CALL_USEC (8ull * 1000000ull)
/* how often the picture is made again while the drawer is out, whatever was said */
#define WATCH_S 8.0
/* and never more often than this, however much NetworkManager says */
#define SETTLE_S 0.4
/* rr/console2: the VPN tag is on the cabinet whether a drawer is out or not, so its picture is
 * made again whenever NetworkManager says anything (settled), and at least this often */
#define VPN_POLL_S 15.0

struct sd_bus *desk_sysbus_open(void)
{
	/* the test bus outside a desktop session, else the system bus (sysbus.c) */
	sd_bus *bus = NULL;
	return desk_sysbus_connect(&bus, false) < 0 ? NULL : bus;
}

enum cmd_kind { CMD_SCAN = 1, CMD_CONNECT, CMD_FORGET, CMD_DISCONNECT, CMD_VPN_UP, CMD_VPN_DOWN };
struct cmd {
	enum cmd_kind kind;
	char ssid[64];     /* (CMD_VPN_*: the profile's uuid) */
	char psk[128];
	bool has_psk;
};

/* what the thread alone knows: where on the bus each network is */
struct ap_where {
	char ssid[64];
	char ap[128];
	char conn[128];    /* the saved connection, or "" */
};

/* rr/console2: a VPN profile the thread knows -- remembered (uuid, kind, name), and where it is
 * on the bus now: its profile, and its active connection while it is up */
struct vpn_known {
	char uuid[40];
	char id[64];
	bool wireguard;
	char conn[128];
	char active[128];
	uint32_t state;    /* NM_ACTIVE_CONNECTION_STATE_*, while active[0] */
	unsigned seen;     /* when it was last seen up, in g.vpn_clock's ticks: the least recent
	                    * is the one forgotten to make room */
};

static struct {
	pthread_t th;
	bool started, quit;
	pthread_mutex_t mu;
	int wake_fd, tell_fd;
	struct wl_event_source *src;
	void (*changed)(void *);
	void *data;
	/* under mu */
	struct nm_state pub;
	bool have;
	bool watch;
	struct cmd q[8];
	int qn;
	/* the thread's own */
	sd_bus *bus;
	bool dirty;
	char dev[128];
	struct ap_where where[NM_APS_MAX];
	int nwhere;
	struct nm_state st;
	double scan_until, busy_until;
	char busy_ssid[64];
	/* rr/console2: the VPN profiles */
	struct vpn_known vpn[NM_VPNS_MAX];
	int nvpn;
	bool vpn_loaded, vpn_dirty;
	double vpn_last;
	unsigned vpn_clock;
} g = { .mu = PTHREAD_MUTEX_INITIALIZER, .wake_fd = -1, .tell_fd = -1 };

static double now_s(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static void poke(int fd)
{
	uint64_t one = 1;
	if (fd >= 0 && write(fd, &one, sizeof one) < 0 && errno != EAGAIN) {
		wlr_log(WLR_DEBUG, "netman: poke: %s", strerror(errno));
	}
}

static void publish(void)
{
	pthread_mutex_lock(&g.mu);
	unsigned serial = g.pub.serial + 1;
	g.pub = g.st;
	g.pub.serial = serial;
	g.have = true;
	pthread_mutex_unlock(&g.mu);
	poke(g.tell_fd);
}

static void say(const char *fmt, const char *what)
{
	snprintf(g.st.said, sizeof g.st.said, fmt, what ? what : "");
}

/* ---- reading what NetworkManager has ------------------------------------------------------ */

/* Walk an a{sv} the message is at, handing each value (entered) to fn. */
typedef bool (*prop_fn)(sd_bus_message *m, const char *key, const char *sig, void *data);
static int walk_asv(sd_bus_message *m, prop_fn fn, void *data)
{
	int r = sd_bus_message_enter_container(m, 'a', "{sv}");
	if (r < 0) {
		return r;
	}
	while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0) {
		const char *key = NULL, *sig = NULL;
		char type;
		if (sd_bus_message_read(m, "s", &key) < 0
			|| sd_bus_message_peek_type(m, &type, &sig) < 0 || type != 'v') {
			return -EINVAL;
		}
		if (sd_bus_message_enter_container(m, 'v', sig) < 0) {
			return -EINVAL;
		}
		/* what fn does not read is passed over: sd-bus will not leave a variant half read */
		if (!fn(m, key, sig, data) && sd_bus_message_skip(m, sig) < 0) {
			return -EINVAL;
		}
		if (sd_bus_message_exit_container(m) < 0 || sd_bus_message_exit_container(m) < 0) {
			return -EINVAL;
		}
	}
	return sd_bus_message_exit_container(m);
}

static bool get_all(const char *path, const char *iface, prop_fn fn, void *data)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int r = sd_bus_call_method(g.bus, NM, path, PROPS, "GetAll", &err, &reply, "s", iface);
	if (r >= 0) {
		r = walk_asv(reply, fn, data);
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
	return r >= 0;
}

struct ap_props {
	char ssid[64];
	int strength;
	uint32_t flags, wpa, rsn;
};

static void read_ssid(sd_bus_message *m, char *out, size_t n)
{
	const void *p = NULL;
	size_t len = 0;
	out[0] = '\0';
	if (sd_bus_message_read_array(m, 'y', &p, &len) >= 0 && p) {
		len = len < n - 1 ? len : n - 1;
		memcpy(out, p, len);
		out[len] = '\0';
		/* nothing that would end it early, or move the pen */
		for (size_t i = 0; i < len; i++) {
			if ((unsigned char)out[i] < 0x20) {
				out[i] = ' ';
			}
		}
	}
}

static bool ap_prop(sd_bus_message *m, const char *key, const char *sig, void *data)
{
	struct ap_props *a = data;
	if (!strcmp(key, "Ssid") && !strcmp(sig, "ay")) {
		read_ssid(m, a->ssid, sizeof a->ssid);
	} else if (!strcmp(key, "Strength") && !strcmp(sig, "y")) {
		uint8_t s = 0;
		sd_bus_message_read(m, "y", &s);
		a->strength = s;
	} else if (!strcmp(key, "Flags") && !strcmp(sig, "u")) {
		sd_bus_message_read(m, "u", &a->flags);
	} else if (!strcmp(key, "WpaFlags") && !strcmp(sig, "u")) {
		sd_bus_message_read(m, "u", &a->wpa);
	} else if (!strcmp(key, "RsnFlags") && !strcmp(sig, "u")) {
		sd_bus_message_read(m, "u", &a->rsn);
	} else {
		return false;
	}
	return true;
}

struct conn_props {
	char group[48];
	char type[48];
	char ssid[64];
};

static bool conn_prop(sd_bus_message *m, const char *key, const char *sig, void *data)
{
	struct conn_props *c = data;
	if (!strcmp(c->group, "connection") && !strcmp(key, "type") && !strcmp(sig, "s")) {
		const char *s = NULL;
		if (sd_bus_message_read(m, "s", &s) >= 0 && s) {
			snprintf(c->type, sizeof c->type, "%s", s);
		}
	} else if (!strcmp(c->group, "802-11-wireless") && !strcmp(key, "ssid")
		&& !strcmp(sig, "ay")) {
		read_ssid(m, c->ssid, sizeof c->ssid);
	} else {
		return false;
	}
	return true;
}

/* the SSID of a saved connection, or "" for one that is not wireless */
static void saved_ssid(const char *path, char *out, size_t n)
{
	out[0] = '\0';
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	if (sd_bus_call_method(g.bus, NM, path, NM_CONN, "GetSettings", &err, &reply, "") < 0) {
		sd_bus_error_free(&err);
		return;
	}
	struct conn_props c = { 0 };
	if (sd_bus_message_enter_container(reply, 'a', "{sa{sv}}") >= 0) {
		while (sd_bus_message_enter_container(reply, 'e', "sa{sv}") > 0) {
			const char *grp = NULL;
			if (sd_bus_message_read(reply, "s", &grp) < 0) {
				break;
			}
			snprintf(c.group, sizeof c.group, "%s", grp ? grp : "");
			if (walk_asv(reply, conn_prop, &c) < 0
				|| sd_bus_message_exit_container(reply) < 0) {
				break;
			}
		}
	}
	if (!strcmp(c.type, "802-11-wireless")) {
		snprintf(out, n, "%s", c.ssid);
	}
	sd_bus_message_unref(reply);
}

static bool get_bool(const char *path, const char *iface, const char *name, bool *out)
{
	int v = 0;
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = sd_bus_get_property_trivial(g.bus, NM, path, iface, name, &err, 'b', &v);
	sd_bus_error_free(&err);
	if (r >= 0) {
		*out = v != 0;
	}
	return r >= 0;
}

static bool get_u32(const char *path, const char *iface, const char *name, uint32_t *out)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = sd_bus_get_property_trivial(g.bus, NM, path, iface, name, &err, 'u', out);
	sd_bus_error_free(&err);
	return r >= 0;
}

static bool get_path(const char *path, const char *iface, const char *name, char *out,
	size_t n)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	const char *o = NULL;
	int r = sd_bus_get_property(g.bus, NM, path, iface, name, &err, &reply, "o");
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

/* call a method returning ao, and hand back up to max of the paths */
static int list_paths(const char *path, const char *iface, const char *method,
	char (*out)[128], int max)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int n = 0;
	if (sd_bus_call_method(g.bus, NM, path, iface, method, &err, &reply, "") >= 0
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

/* a property that is an ao: up to max of its paths */
static int get_paths(const char *path, const char *iface, const char *name, char (*out)[128],
	int max)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int n = 0;
	if (sd_bus_get_property(g.bus, NM, path, iface, name, &err, &reply, "ao") >= 0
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

static bool get_str(const char *path, const char *iface, const char *name, char *out, size_t n)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	char *v = NULL;
	int r = sd_bus_get_property_string(g.bus, NM, path, iface, name, &err, &v);
	sd_bus_error_free(&err);
	if (r >= 0 && v) {
		snprintf(out, n, "%s", v);
	}
	free(v);
	return r >= 0;
}

static int ap_order(const void *a, const void *b)
{
	const struct nm_ap *x = a, *y = b;
	if (x->active != y->active) {
		return x->active ? -1 : 1;
	}
	if (x->strength != y->strength) {
		return y->strength - x->strength;
	}
	return strcmp(x->ssid, y->ssid);
}

static void refresh(void)
{
	struct nm_state *st = &g.st;
	st->present = false;
	st->have_wifi = false;
	st->n = 0;
	g.nwhere = 0;
	g.dev[0] = '\0';
	if (!get_bool(NM_PATH, NM, "WirelessEnabled", &st->enabled)) {
		say("%s", "NetworkManager is not running");
		publish();
		return;
	}
	st->present = true;
	char devs[16][128];
	int nd = list_paths(NM_PATH, NM, "GetDevices", devs, 16);
	uint32_t state = 0;
	for (int i = 0; i < nd; i++) {
		uint32_t type = 0;
		if (get_u32(devs[i], NM_DEV, "DeviceType", &type) && type == 2) {
			snprintf(g.dev, sizeof g.dev, "%s", devs[i]);
			get_u32(devs[i], NM_DEV, "State", &state);
			break;
		}
	}
	if (!g.dev[0]) {
		publish();
		return;
	}
	st->have_wifi = true;
	char active[128] = "";
	get_path(g.dev, NM_WIFI, "ActiveAccessPoint", active, sizeof active);

	/* the saved ones, by SSID. rr/console2: only the profiles NetworkManager says this
	 * wireless device could use (its AvailableConnections) are read for their SSID -- never
	 * every profile there is (Settings.ListConnections), which would read the settings of a
	 * VPN's profile too, and nothing of a VPN's is read here but its name */
	static char conns[64][128];
	char conn_ssid[64][64];
	int nc = get_paths(g.dev, NM_DEV, "AvailableConnections", conns, 64);
	for (int i = 0; i < nc; i++) {
		saved_ssid(conns[i], conn_ssid[i], sizeof conn_ssid[i]);
	}

	static char aps[96][128];
	int na = list_paths(g.dev, NM_WIFI, "GetAllAccessPoints", aps, 96);
	for (int i = 0; i < na; i++) {
		struct ap_props a = { .strength = 0 };
		if (!get_all(aps[i], NM_AP, ap_prop, &a) || !a.ssid[0]) {
			continue;   /* gone since, or hidden */
		}
		bool is_active = !strcmp(aps[i], active);
		/* the same network from several access points: the strongest */
		int k = 0;
		while (k < st->n && strcmp(st->ap[k].ssid, a.ssid)) {
			k++;
		}
		if (k == st->n) {
			if (st->n >= NM_APS_MAX) {
				/* full, in a crowded block: the weakest goes to make room, never the
				 * one in use -- and the one in use always gets in */
				int weak = -1;
				for (int j = 0; j < st->n; j++) {
					if (!st->ap[j].active && (weak < 0
							|| st->ap[j].strength < st->ap[weak].strength)) {
						weak = j;
					}
				}
				if (weak < 0 || (!is_active && a.strength <= st->ap[weak].strength)) {
					continue;
				}
				k = weak;
			} else {
				st->n++;
			}
			memset(&st->ap[k], 0, sizeof st->ap[k]);
			memset(&g.where[k], 0, sizeof g.where[k]);
			snprintf(st->ap[k].ssid, sizeof st->ap[k].ssid, "%s", a.ssid);
			snprintf(g.where[k].ssid, sizeof g.where[k].ssid, "%s", a.ssid);
			st->ap[k].strength = -1;
		}
		struct nm_ap *ap = &st->ap[k];
		if (a.strength > ap->strength || is_active) {
			if (!ap->active) {
				ap->strength = a.strength;
				snprintf(g.where[k].ap, sizeof g.where[k].ap, "%s", aps[i]);
			}
		}
		ap->active |= is_active;
		ap->secured = (a.flags & 0x1) || a.wpa || a.rsn;
		/* NM_802_11_AP_SEC_KEY_MGMT_802_1X */
		ap->enterprise = ((a.wpa | a.rsn) & 0x200) != 0;
	}
	g.nwhere = st->n;
	for (int k = 0; k < st->n; k++) {
		for (int i = 0; i < nc; i++) {
			if (!strcmp(conn_ssid[i], st->ap[k].ssid)) {
				st->ap[k].saved = true;
				snprintf(g.where[k].conn, sizeof g.where[k].conn, "%s", conns[i]);
				break;
			}
		}
	}
	/* sorted with where they are, which goes along by SSID */
	qsort(st->ap, st->n, sizeof st->ap[0], ap_order);
	struct ap_where w[NM_APS_MAX];
	for (int k = 0; k < st->n; k++) {
		for (int j = 0; j < g.nwhere; j++) {
			if (!strcmp(g.where[j].ssid, st->ap[k].ssid)) {
				w[k] = g.where[j];
				break;
			}
		}
	}
	memcpy(g.where, w, sizeof w[0] * st->n);

	double now = now_s();
	st->scanning = now < g.scan_until;
	/* NM_DEVICE_STATE_PREPARE (40) .. SECONDARIES (90): on its way */
	bool joining = state >= 40 && state <= 90;
	if (g.busy_ssid[0]) {
		if (state == 100 && st->n && st->ap[0].active
			&& !strcmp(st->ap[0].ssid, g.busy_ssid)) {
			say("%s", "");
			g.busy_ssid[0] = '\0';
		} else if (state == 120 || (!joining && now > g.busy_until)) {
			say("could not join %s", g.busy_ssid);
			g.busy_ssid[0] = '\0';
		}
	}
	st->busy = joining || (g.busy_ssid[0] && now < g.busy_until);
	snprintf(st->joining, sizeof st->joining, "%s", g.busy_ssid);
	publish();
}

/* ---- rr/console2: the VPN profiles ---------------------------------------------------------
 *
 * What NetworkManager says of a VPN without being asked for its settings: an active connection's
 * Id, Uuid, Type and State. One seen up is remembered by uuid, kind and name, one a line,
 * "uuid<TAB>vpn|wireguard<TAB>name", in $XDG_STATE_HOME/desk/vpn-profiles (0600); one
 * remembered is offered while NetworkManager has a profile with its uuid. Nothing is logged of
 * any of it but how many there are. */

static bool vpn_file(char *out, size_t n)
{
	const char *st = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
	int k = st && *st ? snprintf(out, n, "%s/desk/vpn-profiles", st)
		: home && *home ? snprintf(out, n, "%s/.local/state/desk/vpn-profiles", home) : -1;
	return k > 0 && (size_t)k < n;
}

static bool uuid_ok(const char *u)
{
	size_t n = strlen(u);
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

/* a name as it may be shown and kept: no tab, no line, nothing that moves the pen */
static void clean_name(char *s)
{
	for (; *s; s++) {
		if ((unsigned char)*s < 0x20 || *s == 0x7f) {
			*s = ' ';
		}
	}
}

static void vpn_load(void)
{
	g.vpn_loaded = true;
	g.nvpn = 0;
	char path[1024];
	if (!vpn_file(path, sizeof path)) {
		return;
	}
	FILE *f = fopen(path, "r");
	if (!f) {
		return;
	}
	char line[256];
	while (g.nvpn < NM_VPNS_MAX && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\n")] = '\0';
		char *t1 = strchr(line, '\t');
		char *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
		if (!t2) {
			continue;
		}
		*t1 = *t2 = '\0';
		if (!uuid_ok(line) || (strcmp(t1 + 1, "vpn") && strcmp(t1 + 1, "wireguard"))) {
			continue;
		}
		bool dup = false;
		for (int i = 0; i < g.nvpn && !dup; i++) {
			dup = !strcmp(g.vpn[i].uuid, line);
		}
		if (dup) {
			continue;   /* (a file edited by hand: the first line for a uuid is the one) */
		}
		struct vpn_known *v = &g.vpn[g.nvpn++];
		memset(v, 0, sizeof *v);
		snprintf(v->uuid, sizeof v->uuid, "%s", line);
		snprintf(v->id, sizeof v->id, "%s", t2 + 1);
		clean_name(v->id);
		v->wireguard = !strcmp(t1 + 1, "wireguard");
		v->seen = ++g.vpn_clock;   /* (kept least recent first) */
	}
	fclose(f);
}

static int vpn_seen_order(const void *a, const void *b)
{
	const struct vpn_known *x = a, *y = b;
	return x->seen < y->seen ? -1 : x->seen > y->seen;
}

/* the folder the file goes in: made if it is not there (its parent must be), and used only if
 * it is a real folder of this user's, not a link, and nobody else may write in it */
static bool vpn_dir_ok(const char *dir)
{
	struct stat sb;
	if (lstat(dir, &sb) < 0) {
		if (errno != ENOENT || mkdir(dir, 0700) < 0 || lstat(dir, &sb) < 0) {
			return false;
		}
	}
	return S_ISDIR(sb.st_mode) && sb.st_uid == getuid() && !(sb.st_mode & 022);
}

static void vpn_save(void)
{
	char path[1024], tmp[1100], dir[1024];
	if (!vpn_file(path, sizeof path)) {
		return;
	}
	snprintf(dir, sizeof dir, "%s", path);
	char *slash = strrchr(dir, '/');
	if (!slash || slash == dir) {
		return;
	}
	*slash = '\0';
	if (!vpn_dir_ok(dir)) {
		wlr_log(WLR_INFO, "netman: the VPN profiles are not kept: no folder of the user's for them");
		return;
	}
	snprintf(tmp, sizeof tmp, "%s.part", path);
	unlink(tmp);   /* (one left by a save that died part way) */
	int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
	FILE *f = fd >= 0 ? fdopen(fd, "w") : NULL;
	if (!f) {
		if (fd >= 0) {
			close(fd);
			unlink(tmp);
		}
		return;
	}
	/* least recently seen first, as vpn_load reads them back */
	struct vpn_known by[NM_VPNS_MAX];
	memcpy(by, g.vpn, sizeof by[0] * (size_t)g.nvpn);
	qsort(by, (size_t)g.nvpn, sizeof by[0], vpn_seen_order);
	for (int i = 0; i < g.nvpn; i++) {
		fprintf(f, "%s\t%s\t%s\n", by[i].uuid, by[i].wireguard ? "wireguard" : "vpn", by[i].id);
	}
	bool ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) < 0) {
		unlink(tmp);
		return;
	}
	int dfd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (dfd >= 0) {
		fsync(dfd);
		close(dfd);
	}
}

static int vpn_order(const void *a, const void *b)
{
	const struct nm_vpn *x = a, *y = b;
	int c = strcasecmp(x->id, y->id);
	return c ? c : strcmp(x->uuid, y->uuid);
}

static void refresh_vpn(void)
{
	if (!g.vpn_loaded) {
		vpn_load();
	}
	for (int i = 0; i < g.nvpn; i++) {
		g.vpn[i].conn[0] = g.vpn[i].active[0] = '\0';
		g.vpn[i].state = 0;
	}
	bool learnt = false;
	/* the active ones: each says what it is */
	char act[32][128];
	int na = get_paths(NM_PATH, NM, "ActiveConnections", act, 32);
	for (int i = 0; i < na; i++) {
		char type[32] = "", uuid[40] = "", id[64] = "", conn[128] = "";
		bool is_vpn = false;
		uint32_t state = 0;
		if (!get_str(act[i], NM_ACTIVE, "Type", type, sizeof type)) {
			continue;
		}
		get_bool(act[i], NM_ACTIVE, "Vpn", &is_vpn);
		bool wg = !strcmp(type, "wireguard");
		if (!wg && !is_vpn && strcmp(type, "vpn")) {
			continue;   /* not a VPN: nothing more of it is read */
		}
		if (!get_str(act[i], NM_ACTIVE, "Uuid", uuid, sizeof uuid) || !uuid_ok(uuid)) {
			continue;
		}
		get_str(act[i], NM_ACTIVE, "Id", id, sizeof id);
		clean_name(id);
		get_u32(act[i], NM_ACTIVE, "State", &state);
		get_path(act[i], NM_ACTIVE, "Connection", conn, sizeof conn);
		int k = 0;
		while (k < g.nvpn && strcmp(g.vpn[k].uuid, uuid)) {
			k++;
		}
		if (k == g.nvpn) {
			if (g.nvpn == NM_VPNS_MAX) {
				/* full: the one seen up least lately goes -- never one that is up now (seen
				 * this time round), and if every one is, this one is not remembered */
				int old = -1;
				for (int j = 0; j < g.nvpn; j++) {
					if (!g.vpn[j].active[0] && (old < 0 || g.vpn[j].seen < g.vpn[old].seen)) {
						old = j;
					}
				}
				if (old < 0) {
					continue;
				}
				k = old;
			} else {
				g.nvpn++;
			}
			memset(&g.vpn[k], 0, sizeof g.vpn[k]);
			snprintf(g.vpn[k].uuid, sizeof g.vpn[k].uuid, "%s", uuid);
			learnt = true;
		}
		struct vpn_known *v = &g.vpn[k];
		if (id[0] && strcmp(v->id, id)) {
			snprintf(v->id, sizeof v->id, "%s", id);
			learnt = true;
		}
		if (v->wireguard != wg) {
			v->wireguard = wg;
			learnt = true;
		}
		snprintf(v->active, sizeof v->active, "%s", act[i]);
		snprintf(v->conn, sizeof v->conn, "%s", conn);
		v->state = state;
		v->seen = ++g.vpn_clock;
	}
	if (learnt) {
		vpn_save();
	}
	/* the rest: is the profile still there? */
	for (int i = 0; i < g.nvpn; i++) {
		struct vpn_known *v = &g.vpn[i];
		if (v->conn[0]) {
			continue;
		}
		sd_bus_error err = SD_BUS_ERROR_NULL;
		sd_bus_message *reply = NULL;
		const char *o = NULL;
		if (sd_bus_call_method(g.bus, NM, NM_SETTINGS_PATH, NM_SETTINGS, "GetConnectionByUuid",
				&err, &reply, "s", v->uuid) >= 0 && sd_bus_message_read(reply, "o", &o) >= 0
			&& o) {
			snprintf(v->conn, sizeof v->conn, "%s", o);
		}
		sd_bus_error_free(&err);
		sd_bus_message_unref(reply);
	}
	struct nm_state *st = &g.st;
	int before = st->nvpn;
	st->nvpn = 0;
	for (int i = 0; i < g.nvpn && st->nvpn < NM_VPNS_MAX; i++) {
		const struct vpn_known *v = &g.vpn[i];
		if (!v->conn[0]) {
			continue;   /* no such profile (now): not offered */
		}
		struct nm_vpn *o = &st->vpn[st->nvpn++];
		memset(o, 0, sizeof *o);
		snprintf(o->id, sizeof o->id, "%s", v->id[0] ? v->id : "VPN");
		snprintf(o->uuid, sizeof o->uuid, "%s", v->uuid);
		o->wireguard = v->wireguard;
		/* NM_ACTIVE_CONNECTION_STATE_ACTIVATING 1, ACTIVATED 2, DEACTIVATING 3 */
		o->active = v->active[0] && v->state == 2;
		o->busy = v->active[0] && (v->state == 1 || v->state == 3);
	}
	qsort(st->vpn, st->nvpn, sizeof st->vpn[0], vpn_order);
	if (st->nvpn != before) {
		wlr_log(WLR_INFO, "netman: %d VPN profile%s to offer", st->nvpn, st->nvpn == 1 ? "" : "s");
	}
	g.vpn_last = now_s();
	g.vpn_dirty = false;
}

/* what the VPN tag would show, to tell when it has changed */
static unsigned vpn_sig(void)
{
	unsigned h = 2166136261u ^ (unsigned)g.st.nvpn;
	for (int i = 0; i < g.st.nvpn; i++) {
		const struct nm_vpn *v = &g.st.vpn[i];
		for (const char *p = v->uuid; *p; p++) {
			h = (h ^ (unsigned char)*p) * 16777619u;
		}
		for (const char *p = v->id; *p; p++) {
			h = (h ^ (unsigned char)*p) * 16777619u;
		}
		h = (h ^ (v->active ? 1u : 0u) ^ (v->busy ? 2u : 0u)) * 16777619u;
	}
	for (const char *p = g.st.vpn_said; *p; p++) {
		h = (h ^ (unsigned char)*p) * 16777619u;
	}
	return h;
}

static const struct vpn_known *vpn_of(const char *uuid)
{
	for (int i = 0; i < g.nvpn; i++) {
		if (!strcmp(g.vpn[i].uuid, uuid)) {
			return &g.vpn[i];
		}
	}
	return NULL;
}

static void do_vpn(const struct cmd *c)
{
	const struct vpn_known *v = vpn_of(c->ssid);
	if (!v || !v->conn[0]) {
		g.st.vpn_refused++;
		snprintf(g.st.vpn_said, sizeof g.st.vpn_said, "%s", "that VPN is not there now");
		return;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = 0;
	if (c->kind == CMD_VPN_UP) {
		if (v->active[0]) {
			return;   /* up already, or on its way */
		}
		/* the profile as it is saved, NetworkManager choosing the device it goes over */
		r = sd_bus_call_method(g.bus, NM, NM_PATH, NM, "ActivateConnection", &err, NULL, "ooo",
			v->conn, "/", "/");
	} else {
		if (!v->active[0]) {
			return;
		}
		r = sd_bus_call_method(g.bus, NM, NM_PATH, NM, "DeactivateConnection", &err, NULL, "o",
			v->active);
	}
	const char *what = c->kind == CMD_VPN_UP ? "could not bring the VPN up"
		: "could not take the VPN down";
	if (r < 0) {
		wlr_log(WLR_ERROR, "netman: %s: %s", what, err.message ? err.message : strerror(-r));
		g.st.vpn_refused++;
		snprintf(g.st.vpn_said, sizeof g.st.vpn_said, "%s", c->kind == CMD_VPN_UP
			? (err.name && strstr(err.name, "NoSecrets") ? "it needs its password: settings"
				: "could not bring it up") : "could not take it down");
	} else {
		wlr_log(WLR_INFO, "netman: a VPN asked %s", c->kind == CMD_VPN_UP ? "up" : "down");
		g.st.vpn_said[0] = '\0';
	}
	sd_bus_error_free(&err);
	g.vpn_dirty = true;
}

/* ---- doing what it is asked ---------------------------------------------------------------- */

static const struct ap_where *where_of(const char *ssid)
{
	for (int k = 0; k < g.nwhere; k++) {
		if (!strcmp(g.where[k].ssid, ssid)) {
			return &g.where[k];
		}
	}
	return NULL;
}

static void complain(const char *what, sd_bus_error *err, int r)
{
	wlr_log(WLR_ERROR, "netman: %s: %s", what,
		err && err->message ? err->message : strerror(-r));
	snprintf(g.st.said, sizeof g.st.said, "%s: %s", what,
		err && err->message ? err->message : strerror(-r));
}

/* {"802-11-wireless": {"ssid": ay}, "802-11-wireless-security": {...}} */
static int append_settings(sd_bus_message *m, const char *ssid, const char *psk)
{
	int r = sd_bus_message_open_container(m, 'a', "{sa{sv}}");
	r = r < 0 ? r : sd_bus_message_open_container(m, 'e', "sa{sv}");
	r = r < 0 ? r : sd_bus_message_append(m, "s", "802-11-wireless");
	r = r < 0 ? r : sd_bus_message_open_container(m, 'a', "{sv}");
	r = r < 0 ? r : sd_bus_message_open_container(m, 'e', "sv");
	r = r < 0 ? r : sd_bus_message_append(m, "s", "ssid");
	r = r < 0 ? r : sd_bus_message_open_container(m, 'v', "ay");
	r = r < 0 ? r : sd_bus_message_append_array(m, 'y', ssid, strlen(ssid));
	r = r < 0 ? r : sd_bus_message_close_container(m);
	r = r < 0 ? r : sd_bus_message_close_container(m);
	r = r < 0 ? r : sd_bus_message_close_container(m);
	r = r < 0 ? r : sd_bus_message_close_container(m);
	if (psk) {
		r = r < 0 ? r : sd_bus_message_open_container(m, 'e', "sa{sv}");
		r = r < 0 ? r : sd_bus_message_append(m, "s", "802-11-wireless-security");
		r = r < 0 ? r : sd_bus_message_append(m, "a{sv}", 2, "key-mgmt", "s", "wpa-psk",
			"psk", "s", psk);
		r = r < 0 ? r : sd_bus_message_close_container(m);
	}
	return r < 0 ? r : sd_bus_message_close_container(m);
}

static void do_connect(const struct cmd *c)
{
	const struct ap_where *w = where_of(c->ssid);
	if (!w || !g.dev[0]) {
		say("%s is out of reach", c->ssid);
		return;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int r;
	if (w->conn[0] && c->has_psk) {
		/* a new key for a saved one: the old one goes, the new one is made */
		sd_bus_call_method(g.bus, NM, w->conn, NM_CONN, "Delete", NULL, NULL, "");
	}
	if (w->conn[0] && !c->has_psk) {
		r = sd_bus_call_method(g.bus, NM, NM_PATH, NM, "ActivateConnection", &err, &reply,
			"ooo", w->conn, g.dev, w->ap[0] ? w->ap : "/");
	} else {
		sd_bus_message *m = NULL;
		r = sd_bus_message_new_method_call(g.bus, &m, NM, NM_PATH, NM,
			"AddAndActivateConnection");
		r = r < 0 ? r : append_settings(m, c->ssid, c->has_psk ? c->psk : NULL);
		r = r < 0 ? r : sd_bus_message_append(m, "oo", g.dev, w->ap[0] ? w->ap : "/");
		r = r < 0 ? r : sd_bus_call(g.bus, m, CALL_USEC, &err, &reply);
		sd_bus_message_unref(m);
	}
	if (r < 0) {
		complain("could not join", &err, r);
	} else {
		wlr_log(WLR_INFO, "netman: joining a network%s", c->has_psk ? " with a new key" : "");
		snprintf(g.busy_ssid, sizeof g.busy_ssid, "%s", c->ssid);
		g.busy_until = now_s() + 30.0;
		say("%s", "");
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
}

static void run(struct cmd *c)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = 0;
	switch (c->kind) {
	case CMD_SCAN:
		if (g.dev[0]) {
			r = sd_bus_call_method(g.bus, NM, g.dev, NM_WIFI, "RequestScan", &err, NULL,
				"a{sv}", 0);
			if (r >= 0) {
				g.scan_until = now_s() + 4.0;
			} else if (!sd_bus_error_has_name(&err, NM ".Device.NotAllowed")) {
				/* (asked again too soon: it is scanning already) */
				complain("could not look round", &err, r);
			}
		}
		break;
	case CMD_CONNECT:
		do_connect(c);
		break;
	case CMD_FORGET: {
		const struct ap_where *w = where_of(c->ssid);
		if (w && w->conn[0]) {
			r = sd_bus_call_method(g.bus, NM, w->conn, NM_CONN, "Delete", &err, NULL, "");
			if (r < 0) {
				complain("could not forget it", &err, r);
			} else {
				wlr_log(WLR_INFO, "netman: a saved network forgotten");
			}
		}
		break;
	}
	case CMD_VPN_UP:
	case CMD_VPN_DOWN:
		do_vpn(c);
		break;
	case CMD_DISCONNECT:
		if (g.dev[0]) {
			r = sd_bus_call_method(g.bus, NM, g.dev, NM_DEV, "Disconnect", &err, NULL, "");
			if (r < 0) {
				complain("could not leave it", &err, r);
			}
		}
		break;
	}
	sd_bus_error_free(&err);
	/* the key, once used, is not kept */
	explicit_bzero(c->psk, sizeof c->psk);
	g.dirty = true;
}

static bool is_active_conns(sd_bus_message *m, const char *key, const char *sig, void *data)
{
	(void)m;
	(void)sig;
	if (!strcmp(key, "ActiveConnections")) {
		*(bool *)data = true;
	}
	return false;   /* (passed over, whatever it is) */
}

/* Anything NetworkManager says makes the networks' picture stale; only what touches the
 * active connections makes the VPNs' (an access point's strength changes every few seconds,
 * and the 15 s look round covers the rest) */
static int on_signal(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	g.dirty = true;
	const char *iface = sd_bus_message_get_interface(m);
	const char *member = sd_bus_message_get_member(m);
	if (!iface || !member) {
		return 0;
	}
	if (!strcmp(iface, NM_ACTIVE) && !strcmp(member, "StateChanged")) {
		g.vpn_dirty = true;
	} else if (!strcmp(iface, PROPS) && !strcmp(member, "PropertiesChanged")) {
		const char *path = sd_bus_message_get_path(m), *of = NULL;
		bool hit = false;
		if (path && !strcmp(path, NM_PATH) && sd_bus_message_read(m, "s", &of) >= 0 && of
			&& !strcmp(of, NM)) {
			walk_asv(m, is_active_conns, &hit);
		}
		g.vpn_dirty |= hit;
	}
	return 0;
}

static void *thread_main(void *arg)
{
	(void)arg;
	g.bus = desk_sysbus_open();
	if (!g.bus) {
		wlr_log(WLR_INFO, "netman: no system bus: the Wi-Fi drawer will say so");
		say("%s", "no system bus");
		publish();
		return NULL;
	}
	sd_bus_add_match(g.bus, NULL, "type='signal',sender='" NM "'", on_signal, NULL);
	g.dirty = true;
	double last = -1e9;
	bool first = true;
	while (true) {
		struct cmd todo[8];
		int nt = 0;
		bool watch;
		pthread_mutex_lock(&g.mu);
		if (g.quit) {
			pthread_mutex_unlock(&g.mu);
			break;
		}
		nt = g.qn;
		memcpy(todo, g.q, sizeof todo[0] * nt);
		explicit_bzero(g.q, sizeof g.q);
		g.qn = 0;
		watch = g.watch;
		pthread_mutex_unlock(&g.mu);
		for (int i = 0; i < nt; i++) {
			if (first) {
				refresh();   /* where things are, before doing anything to them */
				refresh_vpn();
				first = false;
			}
			run(&todo[i]);
		}
		explicit_bzero(todo, sizeof todo);
		double now = now_s();
		bool busy = g.st.busy || g.st.scanning;
		if (first || ((watch || busy) && (g.dirty || now - last > WATCH_S)
				&& now - last >= SETTLE_S)) {
			refresh();
			g.dirty = false;
			last = now_s();
			now = last;
		}
		/* rr/console2: the VPN tag's picture, drawer or no drawer */
		bool vpn_busy = false;
		for (int i = 0; i < g.st.nvpn; i++) {
			vpn_busy |= g.st.vpn[i].busy;
		}
		double vpn_every = vpn_busy ? 1.0 : VPN_POLL_S;
		if (first || ((g.vpn_dirty || now - g.vpn_last > vpn_every)
				&& now - g.vpn_last >= SETTLE_S)) {
			unsigned had = vpn_sig();
			refresh_vpn();
			now = now_s();
			if (vpn_sig() != had) {
				publish();   /* (after the networks' own picture, if one was made just now) */
			}
		}
		first = false;
		int timeout = -1;
		if (watch || busy) {
			double next = g.dirty ? last + SETTLE_S : last + (busy ? 1.0 : WATCH_S);
			timeout = (int)((next - now) * 1000.0) + 1;
			timeout = timeout < 1 ? 1 : timeout;
		}
		{
			double next = g.vpn_dirty ? g.vpn_last + SETTLE_S : g.vpn_last + vpn_every;
			int t = (int)((next - now) * 1000.0) + 1;
			t = t < 1 ? 1 : t;
			timeout = timeout < 0 || t < timeout ? t : timeout;
		}
		struct pollfd pf[2] = {
			{ .fd = sd_bus_get_fd(g.bus), .events = (short)sd_bus_get_events(g.bus) },
			{ .fd = g.wake_fd, .events = POLLIN },
		};
		uint64_t usec;
		if (sd_bus_get_timeout(g.bus, &usec) >= 0 && usec != UINT64_MAX) {
			struct timespec ts;
			clock_gettime(CLOCK_MONOTONIC, &ts);
			uint64_t nowu = (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
			int t = usec > nowu ? (int)((usec - nowu) / 1000u) + 1 : 0;
			timeout = timeout < 0 || t < timeout ? t : timeout;
		}
		poll(pf, 2, timeout);
		if (pf[1].revents & POLLIN) {
			uint64_t v;
			if (read(g.wake_fd, &v, sizeof v) < 0) {
				(void)0;
			}
		}
		while (sd_bus_process(g.bus, NULL) > 0) {
			;
		}
	}
	sd_bus_flush_close_unref(g.bus);
	g.bus = NULL;
	return NULL;
}

static int told(int fd, uint32_t mask, void *data)
{
	(void)mask;
	(void)data;
	uint64_t v;
	if (read(fd, &v, sizeof v) < 0) {
		return 0;
	}
	if (g.changed) {
		g.changed(g.data);
	}
	return 0;
}

bool netman_start(struct wl_event_loop *loop, void (*changed)(void *data), void *data)
{
	if (g.started) {
		return true;
	}
	g.wake_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
	g.tell_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
	if (g.wake_fd < 0 || g.tell_fd < 0) {
		return false;
	}
	g.changed = changed;
	g.data = data;
	g.src = wl_event_loop_add_fd(loop, g.tell_fd, WL_EVENT_READABLE, told, NULL);
	if (pthread_create(&g.th, NULL, thread_main, NULL) != 0) {
		return false;
	}
	g.started = true;
	return true;
}

void netman_stop(void)
{
	if (!g.started) {
		return;
	}
	pthread_mutex_lock(&g.mu);
	g.quit = true;
	pthread_mutex_unlock(&g.mu);
	poke(g.wake_fd);
	pthread_join(g.th, NULL);
	if (g.src) {
		wl_event_source_remove(g.src);
	}
	close(g.wake_fd);
	close(g.tell_fd);
	g.started = false;
}

static void queue(const struct cmd *c)
{
	if (!g.started) {
		return;
	}
	pthread_mutex_lock(&g.mu);
	if (g.qn < (int)(sizeof g.q / sizeof g.q[0])) {
		g.q[g.qn++] = *c;
	}
	pthread_mutex_unlock(&g.mu);
	poke(g.wake_fd);
}

void netman_watch(bool open)
{
	pthread_mutex_lock(&g.mu);
	g.watch = open;
	pthread_mutex_unlock(&g.mu);
	if (open) {
		netman_rescan();
	} else {
		poke(g.wake_fd);
	}
}

void netman_rescan(void)
{
	struct cmd c = { .kind = CMD_SCAN };
	queue(&c);
}

bool netman_snapshot(struct nm_state *out)
{
	pthread_mutex_lock(&g.mu);
	bool have = g.have;
	if (have) {
		*out = g.pub;
	}
	pthread_mutex_unlock(&g.mu);
	return have;
}

int netman_connect(const char *ssid, const char *psk)
{
	struct nm_state st;
	if (!ssid || !netman_snapshot(&st)) {
		return NETMAN_UNKNOWN;
	}
	const struct nm_ap *ap = NULL;
	for (int i = 0; i < st.n && !ap; i++) {
		if (!strcmp(st.ap[i].ssid, ssid)) {
			ap = &st.ap[i];
		}
	}
	if (!ap) {
		return NETMAN_UNKNOWN;
	}
	if (ap->enterprise && !ap->saved) {
		return NETMAN_NO_ENTERPRISE;
	}
	if (ap->secured && !ap->saved && !(psk && *psk)) {
		return NETMAN_NEEDS_KEY;
	}
	struct cmd c = { .kind = CMD_CONNECT, .has_psk = psk && *psk };
	snprintf(c.ssid, sizeof c.ssid, "%s", ssid);
	if (c.has_psk) {
		snprintf(c.psk, sizeof c.psk, "%s", psk);
	}
	queue(&c);
	explicit_bzero(c.psk, sizeof c.psk);
	return NETMAN_QUEUED;
}

void netman_forget(const char *ssid)
{
	struct cmd c = { .kind = CMD_FORGET };
	snprintf(c.ssid, sizeof c.ssid, "%s", ssid ? ssid : "");
	queue(&c);
}

void netman_disconnect(void)
{
	struct cmd c = { .kind = CMD_DISCONNECT };
	queue(&c);
}

void netman_vpn_set(const char *uuid, bool up)
{
	if (!uuid || !*uuid) {
		return;
	}
	struct cmd c = { .kind = up ? CMD_VPN_UP : CMD_VPN_DOWN };
	snprintf(c.ssid, sizeof c.ssid, "%s", uuid);
	queue(&c);
}

#else /* no libsystemd: the drawer says there is no NetworkManager to ask */

struct sd_bus *desk_sysbus_open(void)
{
	return NULL;
}

bool netman_start(struct wl_event_loop *loop, void (*changed)(void *data), void *data)
{
	(void)loop;
	(void)changed;
	(void)data;
	return false;
}

void netman_stop(void)
{
}

void netman_watch(bool open)
{
	(void)open;
}

void netman_rescan(void)
{
}

bool netman_snapshot(struct nm_state *out)
{
	(void)out;
	return false;
}

int netman_connect(const char *ssid, const char *psk)
{
	(void)ssid;
	(void)psk;
	return NETMAN_UNKNOWN;
}

void netman_forget(const char *ssid)
{
	(void)ssid;
}

void netman_disconnect(void)
{
}

void netman_vpn_set(const char *uuid, bool up)
{
	(void)uuid;
	(void)up;
}
#endif

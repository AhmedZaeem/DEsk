/* BlueZ, for the Control Panel's Bluetooth drawer (Red Ronin, rr/console). See bluez.h.
 *
 * The same shape as netman.c: a thread with its own bus connection and a picture of the
 * devices copied out under a lock. Pair, Connect and Disconnect can take many seconds, and
 * BlueZ calls back into the agent here in the middle of a Pair, so those three are asked
 * without waiting (their answers come through the thread's loop); the rest are plain calls. */

#define _DEFAULT_SOURCE
#include "bluez.h"
#include "netman.h"

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wlr/util/log.h>

#ifdef DESK_HAVE_POST
#include <systemd/sd-bus.h>

#define BZ "org.bluez"
#define BZ_ADAPTER BZ ".Adapter1"
#define BZ_DEVICE BZ ".Device1"
#define BZ_BATTERY BZ ".Battery1"
#define BZ_AGENT_MGR BZ ".AgentManager1"
#define AGENT_PATH "/org/desk/bluez_agent"
#define WATCH_S 6.0
#define SETTLE_S 0.4
/* a Pair waits on the other device too, and on whoever is holding it (sd-bus would give up
 * at 25 s, while BlueZ was still pairing) */
#define SLOW_USEC (90ull * 1000000ull)
#define SEEN_MAX 160

enum cmd_kind { CMD_ACTIVATE = 1, CMD_REMOVE, CMD_DISCOVER, CMD_UNDISCOVER, CMD_YES, CMD_NO };
struct cmd {
	enum cmd_kind kind;
	char path[96];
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
	struct bz_state pub;
	bool have, watch;
	struct cmd q[8];
	int qn;
	/* the thread's */
	sd_bus *bus;
	bool dirty;
	char adapter[64];
	char owner[64];         /* BlueZ's unique name: the only caller the agent answers;
	                         * forgotten whenever BlueZ goes, looked up again after */
	struct bz_state st;
	char pairing[96];       /* the device a Pair was asked of here, until it answers */
	unsigned passkey;
	bool show_passkey;
	sd_bus_message *asking; /* RequestConfirmation, held until the hand answers it */
	char busy[4][96];       /* devices with a slow call out */
	bool discovering_asked;
	bool agent_on;          /* registered, and the default: only while the drawer is out
	                         * (or a pairing asked from it is still going) */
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
		wlr_log(WLR_DEBUG, "bluez: poke: %s", strerror(errno));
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

static void said(const char *what, const sd_bus_error *err)
{
	snprintf(g.st.said, sizeof g.st.said, "%s%s%s", what, err && err->message ? ": " : "",
		err && err->message ? err->message : "");
	if (err) {
		wlr_log(WLR_ERROR, "bluez: %s", g.st.said);
	}
}

static bool busy_has(const char *path)
{
	for (int i = 0; i < 4; i++) {
		if (!strcmp(g.busy[i], path)) {
			return true;
		}
	}
	return false;
}

static void busy_set(const char *path, bool on)
{
	for (int i = 0; i < 4; i++) {
		if (on ? !g.busy[i][0] : !strcmp(g.busy[i], path)) {
			if (on) {
				snprintf(g.busy[i], sizeof g.busy[i], "%s", path);
			} else {
				g.busy[i][0] = '\0';
			}
			return;
		}
	}
}

/* ---- the picture: GetManagedObjects ------------------------------------------------------- */

static int icon_of(const char *icon)
{
	static const struct { const char *name; int icon; } T[] = {
		{ "audio-headset", BZ_ICON_HEADPHONES }, { "audio-headphones", BZ_ICON_HEADPHONES },
		{ "audio-card", BZ_ICON_SPEAKER }, { "phone", BZ_ICON_PHONE },
		{ "computer", BZ_ICON_COMPUTER }, { "input-keyboard", BZ_ICON_KEYBOARD },
		{ "input-mouse", BZ_ICON_MOUSE }, { "input-tablet", BZ_ICON_MOUSE },
		{ "input-gaming", BZ_ICON_GAMEPAD }, { "watch", BZ_ICON_WATCH },
	};
	for (size_t i = 0; icon && i < sizeof T / sizeof T[0]; i++) {
		if (!strcmp(icon, T[i].name)) {
			return T[i].icon;
		}
	}
	return BZ_ICON_OTHER;
}

struct obj {
	bool adapter, device, has_name;
	char name[64], alias[64], icon[32], adapter_of[64];
	int powered, discovering, paired, connected, trusted;
	int battery;
};

static int read_props(sd_bus_message *m, const char *iface, struct obj *o)
{
	int r = sd_bus_message_enter_container(m, 'a', "{sv}");
	if (r < 0) {
		return r;
	}
	while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0) {
		const char *key = NULL, *sig = NULL;
		char type;
		if (sd_bus_message_read(m, "s", &key) < 0
			|| sd_bus_message_peek_type(m, &type, &sig) < 0
			|| sd_bus_message_enter_container(m, 'v', sig) < 0) {
			return -EINVAL;
		}
		bool took = true;
		const char *s = NULL;
		int b = 0;
		uint8_t y = 0;
		if (!strcmp(sig, "s") && (!strcmp(key, "Name") || !strcmp(key, "Alias")
				|| !strcmp(key, "Icon"))) {
			sd_bus_message_read(m, "s", &s);
			s = s ? s : "";
			if (!strcmp(key, "Name")) {
				snprintf(o->name, sizeof o->name, "%s", s);
				o->has_name = true;
			} else if (!strcmp(key, "Alias")) {
				snprintf(o->alias, sizeof o->alias, "%s", s);
			} else {
				snprintf(o->icon, sizeof o->icon, "%s", s);
			}
		} else if (!strcmp(sig, "o") && !strcmp(key, "Adapter")) {
			sd_bus_message_read(m, "o", &s);
			snprintf(o->adapter_of, sizeof o->adapter_of, "%s", s ? s : "");
		} else if (!strcmp(sig, "b")) {
			sd_bus_message_read(m, "b", &b);
			if (!strcmp(key, "Powered")) {
				o->powered = b;
			} else if (!strcmp(key, "Discovering")) {
				o->discovering = b;
			} else if (!strcmp(key, "Paired")) {
				o->paired = b;
			} else if (!strcmp(key, "Connected")) {
				o->connected = b;
			} else if (!strcmp(key, "Trusted")) {
				o->trusted = b;
			}
		} else if (!strcmp(sig, "y") && !strcmp(iface, BZ_BATTERY)
			&& !strcmp(key, "Percentage")) {
			sd_bus_message_read(m, "y", &y);
			o->battery = y;
		} else {
			took = false;
		}
		if ((!took && sd_bus_message_skip(m, sig) < 0)
			|| sd_bus_message_exit_container(m) < 0 || sd_bus_message_exit_container(m) < 0) {
			return -EINVAL;
		}
	}
	return sd_bus_message_exit_container(m);
}

static int dev_order(const void *a, const void *b)
{
	const struct bz_dev *x = a, *y = b;
	int rx = x->connected ? 0 : x->paired ? 1 : 2;
	int ry = y->connected ? 0 : y->paired ? 1 : 2;
	if (rx != ry) {
		return rx - ry;
	}
	return strcasecmp(x->name, y->name);
}

static void bluez_gone(void);

static void refresh(void)
{
	struct bz_state *st = &g.st;
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	/* everything seen, sorted, and only then cut to what the drawer holds: in a crowded
	 * room the user's own earbuds must not lose their place to a stranger's watch */
	static struct bz_dev seen[SEEN_MAX];
	int ns = 0;
	st->n = 0;
	st->present = false;
	if (sd_bus_call_method(g.bus, BZ, "/", "org.freedesktop.DBus.ObjectManager",
			"GetManagedObjects", &err, &reply, "") < 0) {
		snprintf(st->said, sizeof st->said, "%s", "BlueZ is not running");
		sd_bus_error_free(&err);
		g.adapter[0] = '\0';
		bluez_gone();
		publish();
		return;
	}
	char adapter[64] = "";
	if (sd_bus_message_enter_container(reply, 'a', "{oa{sa{sv}}}") >= 0) {
		while (sd_bus_message_enter_container(reply, 'e', "oa{sa{sv}}") > 0) {
			const char *path = NULL;
			struct obj o = { .battery = -1 };
			bool bad = sd_bus_message_read(reply, "o", &path) < 0
				|| sd_bus_message_enter_container(reply, 'a', "{sa{sv}}") < 0;
			while (!bad && sd_bus_message_enter_container(reply, 'e', "sa{sv}") > 0) {
				const char *iface = NULL;
				if (sd_bus_message_read(reply, "s", &iface) < 0) {
					bad = true;
					break;
				}
				o.adapter |= !strcmp(iface, BZ_ADAPTER);
				o.device |= !strcmp(iface, BZ_DEVICE);
				if (read_props(reply, iface, &o) < 0
					|| sd_bus_message_exit_container(reply) < 0) {
					bad = true;
				}
			}
			if (bad || sd_bus_message_exit_container(reply) < 0
				|| sd_bus_message_exit_container(reply) < 0) {
				break;
			}
			if (o.adapter && !adapter[0]) {
				snprintf(adapter, sizeof adapter, "%s", path);
				st->powered = o.powered;
				st->discovering = o.discovering;
			}
			if (o.device && ns < SEEN_MAX && (o.paired || o.has_name)) {
				struct bz_dev *d = &seen[ns++];
				memset(d, 0, sizeof *d);
				snprintf(d->path, sizeof d->path, "%s", path);
				snprintf(d->name, sizeof d->name, "%s", o.alias[0] ? o.alias : o.name);
				d->icon = icon_of(o.icon);
				d->paired = o.paired;
				d->connected = o.connected;
				d->trusted = o.trusted;
				d->battery = o.battery;
				d->busy = busy_has(path);
				if (!strcmp(path, g.pairing) && g.show_passkey) {
					d->passkey = g.passkey;
					d->show_passkey = true;
					d->asking = g.asking != NULL;
				}
			}
		}
	}
	sd_bus_message_unref(reply);
	snprintf(g.adapter, sizeof g.adapter, "%s", adapter);
	st->present = adapter[0] != '\0';
	if (!st->present) {
		snprintf(st->said, sizeof st->said, "%s", "no Bluetooth adapter");
	}
	qsort(seen, ns, sizeof seen[0], dev_order);
	st->n = ns < BZ_DEVS_MAX ? ns : BZ_DEVS_MAX;
	memcpy(st->dev, seen, sizeof seen[0] * (size_t)st->n);
	publish();
}

/* ---- the agent ------------------------------------------------------------------------------ */

static bool from_bluez(sd_bus_message *m)
{
	const char *s = sd_bus_message_get_sender(m);
	if (!g.owner[0]) {
		const char *o = NULL;
		sd_bus_message *r = NULL;
		if (sd_bus_call_method(g.bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
				"org.freedesktop.DBus", "GetNameOwner", NULL, &r, "s", BZ) >= 0
			&& sd_bus_message_read(r, "s", &o) >= 0 && o) {
			snprintf(g.owner, sizeof g.owner, "%s", o);
		}
		sd_bus_message_unref(r);
	}
	return s && g.owner[0] && !strcmp(s, g.owner);
}

static int reject(sd_bus_message *m, const char *why)
{
	wlr_log(WLR_INFO, "bluez agent: refused (%s)", why);
	return sd_bus_reply_method_errorf(m, "org.bluez.Error.Rejected", "%s", why);
}

/* the number on both ends, answered: yes, no, or (BlueZ gave up on it) not at all */
static void answer(int yes)
{
	if (!g.asking) {
		return;
	}
	if (yes > 0) {
		wlr_log(WLR_INFO, "bluez agent: the numbers matched; the pairing goes on");
		sd_bus_reply_method_return(g.asking, "");
	} else if (yes == 0) {
		reject(g.asking, "the numbers were not the same");
	}
	sd_bus_message_unref(g.asking);
	g.asking = NULL;
	g.dirty = true;
}

/* BlueZ went away (or never came): the name it had, the agent it held, the discovery it ran
 * are all gone with it, and are asked for again when it is back */
static void bluez_gone(void)
{
	g.owner[0] = '\0';
	g.agent_on = false;
	g.discovering_asked = false;
	answer(-1);
	g.show_passkey = false;
}

static int on_owner(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *name = NULL, *was = NULL, *now = NULL;
	if (sd_bus_message_read(m, "sss", &name, &was, &now) >= 0 && name && !strcmp(name, BZ)) {
		wlr_log(WLR_INFO, "bluez: BlueZ %s", now && now[0] ? "is (back) on the bus" : "went");
		bluez_gone();
		g.dirty = true;
	}
	return 0;
}

/* is this the device the drawer asked to pair? */
static bool ours(sd_bus_message *m, const char **dev)
{
	*dev = NULL;
	if (!from_bluez(m) || sd_bus_message_read(m, "o", dev) < 0 || !*dev) {
		return false;
	}
	return g.pairing[0] && !strcmp(*dev, g.pairing);
}

static int ag_confirm(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *dev;
	uint32_t key = 0;
	if (!ours(m, &dev) || sd_bus_message_read(m, "u", &key) < 0) {
		return reject(m, "not a pairing asked for here");
	}
	/* The number goes up in the drawer beside the one the device shows, and the answer
	 * waits for the hand: 合 when they are the same, 違 when they are not. Saying yes
	 * here unasked would throw away what the number is for (a relay in the middle). */
	answer(0);
	g.passkey = key;
	g.show_passkey = true;
	g.asking = sd_bus_message_ref(m);
	g.dirty = true;
	wlr_log(WLR_INFO, "bluez agent: a number to compare, put to the drawer");
	return 1;
}

static int ag_authorize(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *dev;
	if (!ours(m, &dev)) {
		return reject(m, "not a pairing asked for here");
	}
	return sd_bus_reply_method_return(m, "");
}

static int ag_pin(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *dev;
	if (!ours(m, &dev)) {
		return reject(m, "not a pairing asked for here");
	}
	/* an old headset's fixed PIN: the one nearly all of them have */
	return sd_bus_reply_method_return(m, "s", "0000");
}

static int ag_passkey(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	/* a number to be typed from the other device: no keypad here (yet) */
	return reject(m, "typing a passkey in is not offered");
}

static int ag_display(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *dev;
	uint32_t key = 0;
	if (ours(m, &dev) && sd_bus_message_read(m, "u", &key) >= 0) {
		g.passkey = key;
		g.show_passkey = true;
		g.dirty = true;
	}
	return sd_bus_reply_method_return(m, "");
}

static int ag_display_pin(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *dev, *pin = NULL;
	if (ours(m, &dev) && sd_bus_message_read(m, "s", &pin) >= 0 && pin) {
		g.passkey = (unsigned)strtoul(pin, NULL, 10);
		g.show_passkey = true;
		g.dirty = true;
	}
	return sd_bus_reply_method_return(m, "");
}

static int ag_service(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *dev = NULL;
	if (!from_bluez(m) || sd_bus_message_read(m, "o", &dev) < 0 || !dev) {
		return reject(m, "not from BlueZ");
	}
	/* a service of a device that has been paired with and trusted */
	for (int i = 0; i < g.st.n; i++) {
		if (!strcmp(g.st.dev[i].path, dev) && g.st.dev[i].paired) {
			return sd_bus_reply_method_return(m, "");
		}
	}
	if (g.pairing[0] && !strcmp(dev, g.pairing)) {
		return sd_bus_reply_method_return(m, "");
	}
	return reject(m, "a service of a device not paired here");
}

static int ag_nothing(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	answer(-1);   /* Cancel: BlueZ has given up asking */
	g.show_passkey = false;
	g.dirty = true;
	return sd_bus_reply_method_return(m, "");
}

static const sd_bus_vtable AGENT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("Release", "", "", ag_nothing, 0),
	SD_BUS_METHOD("Cancel", "", "", ag_nothing, 0),
	SD_BUS_METHOD("RequestPinCode", "o", "s", ag_pin, 0),
	SD_BUS_METHOD("DisplayPinCode", "os", "", ag_display_pin, 0),
	SD_BUS_METHOD("RequestPasskey", "o", "u", ag_passkey, 0),
	SD_BUS_METHOD("DisplayPasskey", "ouq", "", ag_display, 0),
	SD_BUS_METHOD("RequestConfirmation", "ou", "", ag_confirm, 0),
	SD_BUS_METHOD("RequestAuthorization", "o", "", ag_authorize, 0),
	SD_BUS_METHOD("AuthorizeService", "os", "", ag_service, 0),
	SD_BUS_VTABLE_END
};

/* The agent is there only while the drawer is out, or a pairing asked from it is still
 * going: registered and made the default as it comes out, unregistered as it goes back --
 * which hands the default back to blueman's applet, or bluetoothctl's, or whoever had it, so
 * a phone pairing with the laptop later asks them, not a drawer that is shut. */
static void agent_sync(bool want)
{
	if (!g.adapter[0]) {
		return;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	if (want && !g.agent_on) {
		/* DisplayYesNo: a number can be shown and agreed to, nothing typed */
		if (sd_bus_call_method(g.bus, BZ, "/org/bluez", BZ_AGENT_MGR, "RegisterAgent", &err,
				NULL, "os", AGENT_PATH, "DisplayYesNo") < 0
			&& !sd_bus_error_has_name(&err, "org.bluez.Error.AlreadyExists")) {
			wlr_log(WLR_INFO, "bluez: no agent registered: %s", err.message ? err.message : "?");
		} else {
			g.agent_on = true;
			sd_bus_call_method(g.bus, BZ, "/org/bluez", BZ_AGENT_MGR, "RequestDefaultAgent",
				NULL, NULL, "o", AGENT_PATH);
			wlr_log(WLR_INFO, "bluez: the drawer's pairing agent is registered");
		}
	} else if (!want && g.agent_on) {
		answer(0);
		sd_bus_call_method(g.bus, BZ, "/org/bluez", BZ_AGENT_MGR, "UnregisterAgent", NULL,
			NULL, "o", AGENT_PATH);
		g.agent_on = false;
		wlr_log(WLR_INFO, "bluez: the drawer's pairing agent is let go");
	}
	sd_bus_error_free(&err);
}

/* looking round while the drawer is out (and BlueZ is there, powered) */
static void discovery_sync(bool want)
{
	if (want && g.adapter[0] && g.st.powered && !g.discovering_asked) {
		if (sd_bus_call_method(g.bus, BZ, g.adapter, BZ_ADAPTER, "StartDiscovery", NULL, NULL,
				"") >= 0) {
			g.discovering_asked = true;
		}
	} else if (!want && g.discovering_asked) {
		if (g.adapter[0]) {
			sd_bus_call_method(g.bus, BZ, g.adapter, BZ_ADAPTER, "StopDiscovery", NULL, NULL,
				"");
		}
		g.discovering_asked = false;
	}
}

/* ---- the slow calls -------------------------------------------------------------------------- */

static int connected_cb(sd_bus_message *m, void *data, sd_bus_error *e)
{
	(void)e;
	char *path = data;
	const sd_bus_error *err = sd_bus_message_get_error(m);
	busy_set(path, false);
	if (err) {
		said("could not connect", err);
	} else {
		g.st.said[0] = '\0';
	}
	free(path);
	g.dirty = true;
	return 0;
}

static void call_slow(const char *path, const char *method, sd_bus_message_handler_t cb)
{
	char *p = strdup(path);
	if (!p) {
		return;
	}
	busy_set(path, true);
	sd_bus_message *call = NULL;
	if (sd_bus_message_new_method_call(g.bus, &call, BZ, path, BZ_DEVICE, method) < 0
		|| sd_bus_call_async(g.bus, NULL, call, cb, p, SLOW_USEC) < 0) {
		busy_set(path, false);
		free(p);
		said("BlueZ would not take it", NULL);
	}
	sd_bus_message_unref(call);
	g.dirty = true;
}

static int paired_cb(sd_bus_message *m, void *data, sd_bus_error *e)
{
	(void)e;
	char *path = data;
	const sd_bus_error *err = sd_bus_message_get_error(m);
	busy_set(path, false);
	g.pairing[0] = '\0';
	g.show_passkey = false;
	answer(-1);
	if (err) {
		said("could not pair", err);
	} else {
		wlr_log(WLR_INFO, "bluez: paired; trusted, and connecting");
		sd_bus_set_property(g.bus, BZ, path, BZ_DEVICE, "Trusted", NULL, "b", 1);
		call_slow(path, "Connect", connected_cb);
	}
	free(path);
	g.dirty = true;
	return 0;
}

static void activate(const char *path)
{
	const struct bz_dev *d = NULL;
	for (int i = 0; i < g.st.n && !d; i++) {
		if (!strcmp(g.st.dev[i].path, path)) {
			d = &g.st.dev[i];
		}
	}
	if (!d || busy_has(path)) {
		return;
	}
	g.st.said[0] = '\0';
	if (!d->paired) {
		snprintf(g.pairing, sizeof g.pairing, "%s", path);
		g.show_passkey = false;
		/* (discovery slows a pairing down, and is put back on with the drawer next time) */
		call_slow(path, "Pair", paired_cb);
	} else if (!d->connected) {
		call_slow(path, "Connect", connected_cb);
	} else {
		call_slow(path, "Disconnect", connected_cb);
	}
}

static void run(const struct cmd *c)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	switch (c->kind) {
	case CMD_ACTIVATE:
		activate(c->path);
		break;
	case CMD_REMOVE:
		if (g.adapter[0] && sd_bus_call_method(g.bus, BZ, g.adapter, BZ_ADAPTER,
				"RemoveDevice", &err, NULL, "o", c->path) < 0) {
			said("could not remove it", &err);
		}
		break;
	case CMD_DISCOVER:
	case CMD_UNDISCOVER:
		break;   /* the loop brings the agent and discovery round to g.watch */
	case CMD_YES:
	case CMD_NO:
		if (g.asking && !strcmp(c->path, g.pairing)) {
			answer(c->kind == CMD_YES);
		}
		break;
	}
	sd_bus_error_free(&err);
	g.dirty = true;
}

static int on_signal(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)m;
	(void)data;
	(void)err;
	g.dirty = true;
	return 0;
}

static void *thread_main(void *arg)
{
	(void)arg;
	g.bus = desk_sysbus_open();
	if (!g.bus) {
		snprintf(g.st.said, sizeof g.st.said, "%s", "no system bus");
		publish();
		return NULL;
	}
	sd_bus_add_object_vtable(g.bus, NULL, AGENT_PATH, BZ ".Agent1", AGENT, NULL);
	sd_bus_add_match(g.bus, NULL, "type='signal',sender='" BZ "'", on_signal, NULL);
	sd_bus_add_match(g.bus, NULL, "type='signal',sender='org.freedesktop.DBus',"
		"interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='" BZ "'", on_owner,
		NULL);
	refresh();
	g.dirty = false;
	double last = now_s();
	while (true) {
		struct cmd todo[8];
		pthread_mutex_lock(&g.mu);
		if (g.quit) {
			pthread_mutex_unlock(&g.mu);
			break;
		}
		int nt = g.qn;
		memcpy(todo, g.q, sizeof todo[0] * nt);
		g.qn = 0;
		bool watch = g.watch;
		pthread_mutex_unlock(&g.mu);
		/* shut: a number still waiting on the hand is a no */
		if (!watch) {
			answer(0);
		}
		for (int i = 0; i < nt; i++) {
			run(&todo[i]);
		}
		bool busy = g.pairing[0] || g.busy[0][0] || g.busy[1][0] || g.busy[2][0]
			|| g.busy[3][0];
		agent_sync(watch || g.pairing[0]);
		discovery_sync(watch);
		double now = now_s();
		if ((watch || busy || nt) && (g.dirty || now - last > WATCH_S)
			&& now - last >= SETTLE_S) {
			refresh();
			agent_sync(watch || g.pairing[0]);   /* BlueZ may have come (back) */
			discovery_sync(watch);
			g.dirty = false;
			last = now_s();
			now = last;
		}
		int timeout = -1;
		if (watch || busy) {
			double next = g.dirty ? last + SETTLE_S : last + WATCH_S;
			timeout = (int)((next - now) * 1000.0) + 1;
			timeout = timeout < 1 ? 1 : timeout;
		}
		uint64_t usec;
		if (sd_bus_get_timeout(g.bus, &usec) >= 0 && usec != UINT64_MAX) {
			struct timespec ts;
			clock_gettime(CLOCK_MONOTONIC, &ts);
			uint64_t nowu = (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
			int t = usec > nowu ? (int)((usec - nowu) / 1000u) + 1 : 0;
			timeout = timeout < 0 || t < timeout ? t : timeout;
		}
		struct pollfd pf[2] = {
			{ .fd = sd_bus_get_fd(g.bus), .events = (short)sd_bus_get_events(g.bus) },
			{ .fd = g.wake_fd, .events = POLLIN },
		};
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
	discovery_sync(false);
	agent_sync(false);
	answer(0);
	sd_bus_flush_close_unref(g.bus);
	g.bus = NULL;
	return NULL;
}

static int told(int fd, uint32_t mask, void *data)
{
	(void)mask;
	(void)data;
	uint64_t v;
	if (read(fd, &v, sizeof v) >= 0 && g.changed) {
		g.changed(g.data);
	}
	return 0;
}

bool bluez_start(struct wl_event_loop *loop, void (*changed)(void *data), void *data)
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

void bluez_stop(void)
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

static void queue(enum cmd_kind kind, const char *path)
{
	if (!g.started) {
		return;
	}
	pthread_mutex_lock(&g.mu);
	if (g.qn < (int)(sizeof g.q / sizeof g.q[0])) {
		g.q[g.qn].kind = kind;
		snprintf(g.q[g.qn].path, sizeof g.q[g.qn].path, "%s", path ? path : "");
		g.qn++;
	}
	pthread_mutex_unlock(&g.mu);
	poke(g.wake_fd);
}

void bluez_watch(bool open)
{
	pthread_mutex_lock(&g.mu);
	g.watch = open;
	pthread_mutex_unlock(&g.mu);
	queue(open ? CMD_DISCOVER : CMD_UNDISCOVER, NULL);
}

bool bluez_snapshot(struct bz_state *out)
{
	pthread_mutex_lock(&g.mu);
	bool have = g.have;
	if (have) {
		*out = g.pub;
	}
	pthread_mutex_unlock(&g.mu);
	return have;
}

void bluez_activate(const char *path)
{
	queue(CMD_ACTIVATE, path);
}

void bluez_remove(const char *path)
{
	queue(CMD_REMOVE, path);
}

void bluez_confirm(const char *path, bool same)
{
	queue(same ? CMD_YES : CMD_NO, path);
}

#else

bool bluez_start(struct wl_event_loop *loop, void (*changed)(void *data), void *data)
{
	(void)loop;
	(void)changed;
	(void)data;
	return false;
}

void bluez_stop(void)
{
}

void bluez_watch(bool open)
{
	(void)open;
}

bool bluez_snapshot(struct bz_state *out)
{
	(void)out;
	return false;
}

void bluez_activate(const char *path)
{
	(void)path;
}

void bluez_remove(const char *path)
{
	(void)path;
}

void bluez_confirm(const char *path, bool same)
{
	(void)path;
	(void)same;
}
#endif

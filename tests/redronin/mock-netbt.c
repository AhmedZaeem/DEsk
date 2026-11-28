/* A stand-in NetworkManager and BlueZ for the Control Panel's drawers (Red Ronin, rr/console),
 * on a private bus: tests/redronin/headless.sh starts a dbus-daemon, this on it, and DEsk with
 * DESK_SYSTEM_BUS_ADDRESS pointing there, then reads what DEsk asked of it from the log this
 * writes (one line a call; never a key's text, only its length).
 *
 *   desk-mock-netbt LOG       (the bus from DESK_SYSTEM_BUS_ADDRESS)
 *
 * Only as much of either service as the drawers use: four networks, one saved; three devices,
 * one connected with a battery, one paired, one to pair -- which calls back to the agent
 * DEsk registered for the number, as BlueZ does.
 *
 * rr/console2: VPN profiles, from MOCK_VPNS="Name:vpn|wireguard[:up],..." (none without it),
 * each a Settings.Connection whose GetSettings and GetSecrets are logged (DEsk must call
 * neither on a VPN), brought up and down by ActivateConnection / DeactivateConnection, each up
 * one an active connection on NetworkManager's ActiveConnections.
 *
 * rr/settings: each profile says the file it is kept in (Filename, Flags), as the Settings
 * program names a known tunnel by it while it is off; a WireGuard one that is up has a
 * device of its own (type 29), as NetworkManager's has; the Wi-Fi radio and the Bluetooth
 * adapter can be switched (and the switch is written down). */

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <systemd/sd-bus.h>

#define NM "org.freedesktop.NetworkManager"
#define NM_PATH "/org/freedesktop/NetworkManager"
#define DEV_PATH NM_PATH "/Devices/1"
#define SET_PATH NM_PATH "/Settings"
#define BZ "org.bluez"
#define HCI "/org/bluez/hci0"

static sd_bus *bus;
static FILE *logf;

static void note(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vfprintf(logf, fmt, ap);
	va_end(ap);
	fputc('\n', logf);
	fflush(logf);
}

/* ---- NetworkManager -------------------------------------------------------------------------- */

struct ap {
	const char *ssid;
	uint8_t strength;
	uint32_t flags, wpa, rsn;
	char path[64];
};
static struct ap APS[] = {
	{ "Kurosawa-5G", 82, 1, 0, 0x188, "" },
	{ "Edo Teahouse", 54, 0, 0, 0, "" },
	{ "Hanami", 31, 1, 0x188, 0, "" },
	{ "Yoshiwara", 12, 1, 0, 0x188, "" },
};
#define NAPS (int)(sizeof APS / sizeof APS[0])

struct conn {
	bool used;
	char ssid[64];
	char path[64];
	sd_bus_slot *slot;
};
static struct conn CONNS[8];
static int next_conn = 1;
static char active_ap[64] = "/";
static uint32_t dev_state = 30;   /* disconnected */
static bool wifi_enabled = true;

/* rr/console2: the VPN profiles */
struct vpnp {
	char id[64], uuid[40], type[16];
	char path[64], apath[64];
	bool up;
	sd_bus_slot *aslot;
};
static struct vpnp VPNS[6];
static int nvpns;
#define WIFI_ACTIVE NM_PATH "/ActiveConnection/1"

static int ap_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	(void)b;
	(void)path;
	(void)iface;
	(void)err;
	struct ap *a = data;
	if (!strcmp(prop, "Ssid")) {
		return sd_bus_message_append_array(reply, 'y', a->ssid, strlen(a->ssid));
	}
	if (!strcmp(prop, "Strength")) {
		return sd_bus_message_append(reply, "y", a->strength);
	}
	if (!strcmp(prop, "Flags")) {
		return sd_bus_message_append(reply, "u", a->flags);
	}
	if (!strcmp(prop, "WpaFlags")) {
		return sd_bus_message_append(reply, "u", a->wpa);
	}
	return sd_bus_message_append(reply, "u", a->rsn);
}

static const sd_bus_vtable AP_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_PROPERTY("Ssid", "ay", ap_prop, 0, 0),
	SD_BUS_PROPERTY("Strength", "y", ap_prop, 0, 0),
	SD_BUS_PROPERTY("Flags", "u", ap_prop, 0, 0),
	SD_BUS_PROPERTY("WpaFlags", "u", ap_prop, 0, 0),
	SD_BUS_PROPERTY("RsnFlags", "u", ap_prop, 0, 0),
	SD_BUS_VTABLE_END
};

static int conn_settings(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)err;
	struct conn *c = data;
	note("NM GetSettings type=802-11-wireless");
	sd_bus_message *r = NULL;
	sd_bus_message_new_method_return(m, &r);
	sd_bus_message_open_container(r, 'a', "{sa{sv}}");
	sd_bus_message_open_container(r, 'e', "sa{sv}");
	sd_bus_message_append(r, "s", "connection");
	sd_bus_message_append(r, "a{sv}", 2, "type", "s", "802-11-wireless", "id", "s", c->ssid);
	sd_bus_message_close_container(r);
	sd_bus_message_open_container(r, 'e', "sa{sv}");
	sd_bus_message_append(r, "s", "802-11-wireless");
	sd_bus_message_open_container(r, 'a', "{sv}");
	sd_bus_message_open_container(r, 'e', "sv");
	sd_bus_message_append(r, "s", "ssid");
	sd_bus_message_open_container(r, 'v', "ay");
	sd_bus_message_append_array(r, 'y', c->ssid, strlen(c->ssid));
	sd_bus_message_close_container(r);
	sd_bus_message_close_container(r);
	sd_bus_message_close_container(r);
	sd_bus_message_close_container(r);
	sd_bus_message_close_container(r);
	int ret = sd_bus_send(NULL, r, NULL);
	sd_bus_message_unref(r);
	return ret;
}

static void dev_changed(void)
{
	sd_bus_emit_properties_changed(bus, DEV_PATH, NM ".Device.Wireless", "ActiveAccessPoint",
		NULL);
	sd_bus_emit_properties_changed(bus, DEV_PATH, NM ".Device", "State", NULL);
}

static int conn_delete(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)err;
	struct conn *c = data;
	note("NM Delete ssid=%s", c->ssid);
	c->used = false;
	sd_bus_slot_unref(c->slot);
	c->slot = NULL;
	sd_bus_emit_signal(bus, SET_PATH, NM ".Settings", "ConnectionRemoved", "o", c->path);
	return sd_bus_reply_method_return(m, "");
}

static int conn_secrets(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	note("NM GetSecrets");
	return sd_bus_reply_method_return(m, "a{sa{sv}}", 0);
}

/* rr/settings: the file a profile is kept in, and its flags (none) */
static int file_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err, const char *name)
{
	(void)b, (void)path, (void)iface, (void)data, (void)err;
	if (!strcmp(prop, "Flags")) {
		return sd_bus_message_append(reply, "u", 0u);
	}
	char file[160];
	snprintf(file, sizeof file, "/etc/NetworkManager/system-connections/%s.nmconnection", name);
	return sd_bus_message_append(reply, "s", file);
}

static int conn_file(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	return file_prop(b, path, iface, prop, reply, data, err, ((struct conn *)data)->ssid);
}

static const sd_bus_vtable CONN_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("GetSettings", "", "a{sa{sv}}", conn_settings, 0),
	SD_BUS_METHOD("GetSecrets", "s", "a{sa{sv}}", conn_secrets, 0),
	SD_BUS_METHOD("Delete", "", "", conn_delete, 0),
	SD_BUS_PROPERTY("Filename", "s", conn_file, 0, 0),
	SD_BUS_PROPERTY("Flags", "u", conn_file, 0, 0),
	SD_BUS_VTABLE_END
};

static struct conn *conn_add(const char *ssid)
{
	for (int i = 0; i < 8; i++) {
		if (!CONNS[i].used) {
			struct conn *c = &CONNS[i];
			c->used = true;
			snprintf(c->ssid, sizeof c->ssid, "%s", ssid);
			snprintf(c->path, sizeof c->path, SET_PATH "/%d", next_conn++);
			sd_bus_add_object_vtable(bus, &c->slot, c->path, NM ".Settings.Connection", CONN_VT,
				c);
			return c;
		}
	}
	return NULL;
}

/* a VPN profile's settings: what DEsk must never ask for. Logged, and refused. */
static int vpn_settings(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)m;
	struct vpnp *v = data;
	note("NM GetSettings type=%s", v->type);
	return sd_bus_error_set(err, SD_BUS_ERROR_ACCESS_DENIED, "the mock does not say");
}

static int vpn_secrets(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)m;
	struct vpnp *v = data;
	note("NM GetSecrets type=%s", v->type);
	return sd_bus_error_set(err, SD_BUS_ERROR_ACCESS_DENIED, "the mock does not say");
}

static int vpn_file(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err);

static const sd_bus_vtable VPN_CONN_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("GetSettings", "", "a{sa{sv}}", vpn_settings, 0),
	SD_BUS_METHOD("GetSecrets", "s", "a{sa{sv}}", vpn_secrets, 0),
	SD_BUS_PROPERTY("Filename", "s", vpn_file, 0, 0),
	SD_BUS_PROPERTY("Flags", "u", vpn_file, 0, 0),
	SD_BUS_VTABLE_END
};

static int vpn_file(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	return file_prop(b, path, iface, prop, reply, data, err, ((struct vpnp *)data)->id);
}

/* an active connection's properties: a VPN's, or the Wi-Fi one's (data NULL) */
static int act_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	(void)b;
	(void)path;
	(void)iface;
	(void)err;
	struct vpnp *v = data;
	if (!strcmp(prop, "Id")) {
		return sd_bus_message_append(reply, "s", v ? v->id : "wifi");
	}
	if (!strcmp(prop, "Uuid")) {
		return sd_bus_message_append(reply, "s", v ? v->uuid
			: "00000000-0000-4000-8000-000000000001");
	}
	if (!strcmp(prop, "Type")) {
		return sd_bus_message_append(reply, "s", v ? v->type : "802-11-wireless");
	}
	if (!strcmp(prop, "Vpn")) {
		return sd_bus_message_append(reply, "b", v && !strcmp(v->type, "vpn"));
	}
	if (!strcmp(prop, "State")) {
		return sd_bus_message_append(reply, "u", 2u);
	}
	return sd_bus_message_append(reply, "o", v ? v->path : SET_PATH "/1");
}

static const sd_bus_vtable ACT_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_PROPERTY("Id", "s", act_prop, 0, 0),
	SD_BUS_PROPERTY("Uuid", "s", act_prop, 0, 0),
	SD_BUS_PROPERTY("Type", "s", act_prop, 0, 0),
	SD_BUS_PROPERTY("Vpn", "b", act_prop, 0, 0),
	SD_BUS_PROPERTY("State", "u", act_prop, 0, 0),
	SD_BUS_PROPERTY("Connection", "o", act_prop, 0, 0),
	SD_BUS_VTABLE_END
};

static void vpn_up(struct vpnp *v, bool up)
{
	if (v->up == up) {
		return;
	}
	v->up = up;
	if (up) {
		sd_bus_add_object_vtable(bus, &v->aslot, v->apath, NM ".Connection.Active", ACT_VT, v);
	} else {
		sd_bus_slot_unref(v->aslot);
		v->aslot = NULL;
	}
	sd_bus_emit_properties_changed(bus, NM_PATH, NM, "ActiveConnections", NULL);
}

/* MOCK_VPNS="Name:vpn|wireguard[:up],..." */
static void vpns_from_env(void)
{
	const char *e = getenv("MOCK_VPNS");
	char buf[512];
	snprintf(buf, sizeof buf, "%s", e ? e : "");
	char *save = NULL;
	for (char *tok = strtok_r(buf, ",", &save); tok && nvpns < 6;
		tok = strtok_r(NULL, ",", &save)) {
		char *type = strchr(tok, ':');
		if (!type) {
			continue;
		}
		*type++ = '\0';
		char *up = strchr(type, ':');
		if (up) {
			*up++ = '\0';
		}
		struct vpnp *v = &VPNS[nvpns];
		snprintf(v->id, sizeof v->id, "%s", tok);
		snprintf(v->type, sizeof v->type, "%s", type);
		uint32_t h = 2166136261u;
		for (const char *p = tok; *p; p++) {
			h = (h ^ (unsigned char)*p) * 16777619u;
		}
		snprintf(v->uuid, sizeof v->uuid, "%08x-7e57-4000-8000-%012x", h, nvpns + 1);
		snprintf(v->path, sizeof v->path, SET_PATH "/%d", 100 + nvpns);
		snprintf(v->apath, sizeof v->apath, NM_PATH "/ActiveConnection/%d", 100 + nvpns);
		sd_bus_add_object_vtable(bus, NULL, v->path, NM ".Settings.Connection", VPN_CONN_VT, v);
		nvpns++;
		if (up && !strcmp(up, "up")) {
			vpn_up(v, true);
		}
		note("MOCK vpn profile %s type=%s uuid=%s%s", v->id, v->type, v->uuid,
			v->up ? " up" : "");
	}
}

static int by_uuid(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	const char *u = NULL;
	if (sd_bus_message_read(m, "s", &u) < 0) {
		return sd_bus_error_set(err, SD_BUS_ERROR_INVALID_ARGS, "s");
	}
	for (int i = 0; i < nvpns; i++) {
		if (!strcmp(VPNS[i].uuid, u)) {
			return sd_bus_reply_method_return(m, "o", VPNS[i].path);
		}
	}
	return sd_bus_error_set(err, NM ".Settings.InvalidConnection", "no connection with the UUID");
}

static int list_conns(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	sd_bus_message *r = NULL;
	sd_bus_message_new_method_return(m, &r);
	sd_bus_message_open_container(r, 'a', "o");
	for (int i = 0; i < 8; i++) {
		if (CONNS[i].used) {
			sd_bus_message_append(r, "o", CONNS[i].path);
		}
	}
	for (int i = 0; i < nvpns; i++) {
		sd_bus_message_append(r, "o", VPNS[i].path);
	}
	sd_bus_message_close_container(r);
	int ret = sd_bus_send(NULL, r, NULL);
	sd_bus_message_unref(r);
	return ret;
}

static const sd_bus_vtable SET_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("ListConnections", "", "ao", list_conns, 0),
	SD_BUS_METHOD("GetConnectionByUuid", "s", "o", by_uuid, 0),
	SD_BUS_VTABLE_END
};

static void join(const char *ssid)
{
	for (int i = 0; i < NAPS; i++) {
		if (!strcmp(APS[i].ssid, ssid)) {
			snprintf(active_ap, sizeof active_ap, "%s", APS[i].path);
		}
	}
	dev_state = 100;
	dev_changed();
}

/* rr/settings: a WireGuard tunnel that is up has a device of its own (type 29), whose
 * AvailableConnections hold its profile, as NetworkManager's has */
#define WG_DEV_PATH NM_PATH "/Devices/9"

static bool wg_up(void)
{
	for (int i = 0; i < nvpns; i++) {
		if (VPNS[i].up && !strcmp(VPNS[i].type, "wireguard")) {
			return true;
		}
	}
	return false;
}

static int wg_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	(void)b, (void)path, (void)iface, (void)data, (void)err;
	if (!strcmp(prop, "DeviceType")) {
		return sd_bus_message_append(reply, "u", 29u);
	}
	if (!strcmp(prop, "AvailableConnections")) {
		sd_bus_message_open_container(reply, 'a', "o");
		for (int i = 0; i < nvpns; i++) {
			if (!strcmp(VPNS[i].type, "wireguard")) {
				sd_bus_message_append(reply, "o", VPNS[i].path);
			}
		}
		return sd_bus_message_close_container(reply);
	}
	return sd_bus_message_append(reply, "u", 100u);
}

static const sd_bus_vtable WG_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_PROPERTY("DeviceType", "u", wg_prop, 0, 0),
	SD_BUS_PROPERTY("State", "u", wg_prop, 0, 0),
	SD_BUS_PROPERTY("AvailableConnections", "ao", wg_prop, 0, 0),
	SD_BUS_VTABLE_END
};

static int get_devices(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	if (wg_up()) {
		return sd_bus_reply_method_return(m, "ao", 2, DEV_PATH, WG_DEV_PATH);
	}
	return sd_bus_reply_method_return(m, "ao", 1, DEV_PATH);
}

static int activate(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	const char *c, *d, *ap;
	if (sd_bus_message_read(m, "ooo", &c, &d, &ap) < 0) {
		return sd_bus_error_set(err, SD_BUS_ERROR_INVALID_ARGS, "ooo");
	}
	for (int i = 0; i < nvpns; i++) {
		if (!strcmp(VPNS[i].path, c)) {
			note("NM ActivateConnection vpn=%s device=%s", VPNS[i].id, d);
			vpn_up(&VPNS[i], true);
			return sd_bus_reply_method_return(m, "o", VPNS[i].apath);
		}
	}
	for (int i = 0; i < 8; i++) {
		if (CONNS[i].used && !strcmp(CONNS[i].path, c)) {
			note("NM ActivateConnection ssid=%s", CONNS[i].ssid);
			join(CONNS[i].ssid);
			return sd_bus_reply_method_return(m, "o", NM_PATH "/ActiveConnection/1");
		}
	}
	return sd_bus_error_set(err, NM ".Error.UnknownConnection", "no such connection");
}

/* the settings DEsk sends: the SSID, and the key's length if there is one */
static int add_activate(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	char ssid[64] = "", mgmt[32] = "";
	size_t psk_len = 0;
	if (sd_bus_message_enter_container(m, 'a', "{sa{sv}}") < 0) {
		return sd_bus_error_set(err, SD_BUS_ERROR_INVALID_ARGS, "a{sa{sv}}");
	}
	while (sd_bus_message_enter_container(m, 'e', "sa{sv}") > 0) {
		const char *grp;
		sd_bus_message_read(m, "s", &grp);
		sd_bus_message_enter_container(m, 'a', "{sv}");
		while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
			const char *k, *sig;
			char t;
			sd_bus_message_read(m, "s", &k);
			sd_bus_message_peek_type(m, &t, &sig);
			sd_bus_message_enter_container(m, 'v', sig);
			if (!strcmp(k, "ssid") && !strcmp(sig, "ay")) {
				const void *p;
				size_t n;
				sd_bus_message_read_array(m, 'y', &p, &n);
				n = n < sizeof ssid - 1 ? n : sizeof ssid - 1;
				memcpy(ssid, p, n);
				ssid[n] = '\0';
			} else if (!strcmp(k, "psk") && !strcmp(sig, "s")) {
				const char *s;
				sd_bus_message_read(m, "s", &s);
				psk_len = strlen(s);
			} else if (!strcmp(k, "key-mgmt") && !strcmp(sig, "s")) {
				const char *s;
				sd_bus_message_read(m, "s", &s);
				snprintf(mgmt, sizeof mgmt, "%s", s);
			} else {
				sd_bus_message_skip(m, sig);
			}
			sd_bus_message_exit_container(m);
			sd_bus_message_exit_container(m);
		}
		sd_bus_message_exit_container(m);
		sd_bus_message_exit_container(m);
	}
	sd_bus_message_exit_container(m);
	const char *dev, *ap;
	sd_bus_message_read(m, "oo", &dev, &ap);
	note("NM AddAndActivateConnection ssid=%s key-mgmt=%s psk_len=%zu", ssid,
		mgmt[0] ? mgmt : "none", psk_len);
	struct conn *c = conn_add(ssid);
	sd_bus_emit_signal(bus, SET_PATH, NM ".Settings", "NewConnection", "o",
		c ? c->path : "/");
	join(ssid);
	return sd_bus_reply_method_return(m, "oo", c ? c->path : "/",
		NM_PATH "/ActiveConnection/1");
}

static int deactivate(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	const char *a = NULL;
	if (sd_bus_message_read(m, "o", &a) < 0) {
		return sd_bus_error_set(err, SD_BUS_ERROR_INVALID_ARGS, "o");
	}
	for (int i = 0; i < nvpns; i++) {
		if (VPNS[i].up && !strcmp(VPNS[i].apath, a)) {
			note("NM DeactivateConnection vpn=%s", VPNS[i].id);
			vpn_up(&VPNS[i], false);
			return sd_bus_reply_method_return(m, "");
		}
	}
	note("NM DeactivateConnection other=%s", a);
	return sd_bus_error_set(err, NM ".Error.ConnectionNotActive", "not active");
}

static int nm_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	(void)b;
	(void)path;
	(void)iface;
	(void)data;
	(void)err;
	if (!strcmp(prop, "ActiveConnections")) {
		int r = sd_bus_message_open_container(reply, 'a', "o");
		if (dev_state == 100) {
			sd_bus_message_append(reply, "o", WIFI_ACTIVE);
		}
		for (int i = 0; i < nvpns; i++) {
			if (VPNS[i].up) {
				sd_bus_message_append(reply, "o", VPNS[i].apath);
			}
		}
		return r < 0 ? r : sd_bus_message_close_container(reply);
	}
	return sd_bus_message_append(reply, "b", wifi_enabled);
}

/* rr/settings: the radio switched */
static int nm_set(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *value, void *data, sd_bus_error *err)
{
	(void)b, (void)path, (void)iface, (void)prop, (void)data, (void)err;
	int v = 0;
	sd_bus_message_read(value, "b", &v);
	wifi_enabled = v;
	note("NM WirelessEnabled %d", v);
	return 0;
}

static const sd_bus_vtable NM_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_WRITABLE_PROPERTY("WirelessEnabled", "b", nm_prop, nm_set, 0,
		SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_PROPERTY("ActiveConnections", "ao", nm_prop, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_METHOD("DeactivateConnection", "o", "", deactivate, 0),
	SD_BUS_METHOD("GetDevices", "", "ao", get_devices, 0),
	SD_BUS_METHOD("ActivateConnection", "ooo", "o", activate, 0),
	SD_BUS_METHOD("AddAndActivateConnection", "a{sa{sv}}oo", "oo", add_activate, 0),
	SD_BUS_VTABLE_END
};

static int dev_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	(void)b;
	(void)path;
	(void)iface;
	(void)data;
	(void)err;
	if (!strcmp(prop, "DeviceType")) {
		return sd_bus_message_append(reply, "u", 2u);
	}
	if (!strcmp(prop, "AvailableConnections")) {
		/* the saved Wi-Fi profiles: never a VPN's */
		int r = sd_bus_message_open_container(reply, 'a', "o");
		for (int i = 0; i < 8 && r >= 0; i++) {
			if (CONNS[i].used) {
				r = sd_bus_message_append(reply, "o", CONNS[i].path);
			}
		}
		return r < 0 ? r : sd_bus_message_close_container(reply);
	}
	return sd_bus_message_append(reply, "u", dev_state);
}

static int dev_disconnect(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	note("NM Disconnect");
	snprintf(active_ap, sizeof active_ap, "/");
	dev_state = 30;
	dev_changed();
	return sd_bus_reply_method_return(m, "");
}

static const sd_bus_vtable DEV_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_PROPERTY("DeviceType", "u", dev_prop, 0, 0),
	SD_BUS_PROPERTY("State", "u", dev_prop, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_PROPERTY("AvailableConnections", "ao", dev_prop, 0, 0),
	SD_BUS_METHOD("Disconnect", "", "", dev_disconnect, 0),
	SD_BUS_VTABLE_END
};

static int all_aps(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	sd_bus_message *r = NULL;
	sd_bus_message_new_method_return(m, &r);
	sd_bus_message_open_container(r, 'a', "o");
	for (int i = 0; i < NAPS; i++) {
		sd_bus_message_append(r, "o", APS[i].path);
	}
	sd_bus_message_close_container(r);
	int ret = sd_bus_send(NULL, r, NULL);
	sd_bus_message_unref(r);
	return ret;
}

static int request_scan(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	note("NM RequestScan");
	return sd_bus_reply_method_return(m, "");
}

static int wifi_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	(void)b;
	(void)path;
	(void)iface;
	(void)prop;
	(void)data;
	(void)err;
	return sd_bus_message_append(reply, "o", active_ap);
}

static const sd_bus_vtable WIFI_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_PROPERTY("ActiveAccessPoint", "o", wifi_prop, 0,
		SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_METHOD("GetAllAccessPoints", "", "ao", all_aps, 0),
	SD_BUS_METHOD("RequestScan", "a{sv}", "", request_scan, 0),
	SD_BUS_VTABLE_END
};

/* ---- BlueZ ------------------------------------------------------------------------------------ */

struct bdev {
	const char *name, *icon, *addr;
	int paired, connected, trusted;
	int battery;   /* -1 none */
	char path[64];
	sd_bus_slot *slot, *bslot;
	bool gone;
};
static struct bdev DEVS[] = {
	{ "Kiseru Earbuds", "audio-headset", "AA:00:00:00:00:01", 1, 1, 1, 74, "", NULL, NULL, false },
	{ "Tanto Keyboard", "input-keyboard", "AA:00:00:00:00:02", 1, 0, 1, -1, "", NULL, NULL, false },
	{ "Shamisen Speaker", "audio-card", "AA:00:00:00:00:03", 0, 0, 0, -1, "", NULL, NULL, false },
};
#define NDEVS (int)(sizeof DEVS / sizeof DEVS[0])
static char agent_owner[64], agent_path[128];
static int discovering;
static int adp_powered = 1;

static int bdev_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	(void)b;
	(void)path;
	(void)iface;
	(void)err;
	struct bdev *d = data;
	if (!strcmp(prop, "Name") || !strcmp(prop, "Alias")) {
		return sd_bus_message_append(reply, "s", d->name);
	}
	if (!strcmp(prop, "Icon")) {
		return sd_bus_message_append(reply, "s", d->icon);
	}
	if (!strcmp(prop, "Address")) {
		return sd_bus_message_append(reply, "s", d->addr);
	}
	if (!strcmp(prop, "Adapter")) {
		return sd_bus_message_append(reply, "o", HCI);
	}
	if (!strcmp(prop, "Paired")) {
		return sd_bus_message_append(reply, "b", d->paired);
	}
	if (!strcmp(prop, "Connected")) {
		return sd_bus_message_append(reply, "b", d->connected);
	}
	if (!strcmp(prop, "Trusted")) {
		return sd_bus_message_append(reply, "b", d->trusted);
	}
	return sd_bus_message_append(reply, "y", (uint8_t)d->battery);
}

static int bdev_set_trusted(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *value, void *data, sd_bus_error *err)
{
	(void)b;
	(void)path;
	(void)iface;
	(void)prop;
	(void)err;
	struct bdev *d = data;
	int v = 0;
	sd_bus_message_read(value, "b", &v);
	d->trusted = v;
	note("BZ Trusted name=%s %d", d->name, v);
	return 0;
}

static void bdev_changed(struct bdev *d)
{
	sd_bus_emit_properties_changed(bus, d->path, BZ ".Device1", "Paired", "Connected", NULL);
}

static int bdev_connect(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)err;
	struct bdev *d = data;
	bool on = !strcmp(sd_bus_message_get_member(m), "Connect");
	note("BZ %s name=%s", on ? "Connect" : "Disconnect", d->name);
	d->connected = on;
	bdev_changed(d);
	return sd_bus_reply_method_return(m, "");
}

/* Pair: as BlueZ does, the agent is asked to confirm a number, and the pairing is made once
 * it says yes. */
struct pairing {
	sd_bus_message *call;
	struct bdev *d;
};

static int confirmed(sd_bus_message *r, void *data, sd_bus_error *e)
{
	(void)e;
	struct pairing *pp = data;
	sd_bus_message *call = pp->call;
	struct bdev *d = pp->d;
	free(pp);
	const sd_bus_error *err = sd_bus_message_get_error(r);
	if (err) {
		note("BZ Pair name=%s agent-refused %s", d->name, err->name);
		sd_bus_reply_method_errorf(call, "org.bluez.Error.AuthenticationRejected", "refused");
	} else {
		note("BZ Pair name=%s agent-confirmed", d->name);
		d->paired = 1;
		bdev_changed(d);
		sd_bus_reply_method_return(call, "");
	}
	sd_bus_message_unref(call);
	return 0;
}

static int bdev_pair(sd_bus_message *m, void *data, sd_bus_error *err)
{
	struct bdev *d = data;
	if (!agent_owner[0]) {
		note("BZ Pair name=%s no-agent", d->name);
		return sd_bus_error_set(err, "org.bluez.Error.AuthenticationFailed", "no agent");
	}
	struct pairing *pp = malloc(sizeof *pp);
	if (!pp) {
		return -1;
	}
	pp->call = sd_bus_message_ref(m);
	pp->d = d;
	if (sd_bus_call_method_async(bus, NULL, agent_owner, agent_path, BZ ".Agent1",
			"RequestConfirmation", confirmed, pp, "ou", d->path, 482913u) < 0) {
		sd_bus_message_unref(m);
		free(pp);
		return sd_bus_error_set(err, "org.bluez.Error.Failed", "agent call");
	}
	return 1;
}

static const sd_bus_vtable BDEV_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_PROPERTY("Name", "s", bdev_prop, 0, 0),
	SD_BUS_PROPERTY("Alias", "s", bdev_prop, 0, 0),
	SD_BUS_PROPERTY("Icon", "s", bdev_prop, 0, 0),
	SD_BUS_PROPERTY("Address", "s", bdev_prop, 0, 0),
	SD_BUS_PROPERTY("Adapter", "o", bdev_prop, 0, 0),
	SD_BUS_PROPERTY("Paired", "b", bdev_prop, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_PROPERTY("Connected", "b", bdev_prop, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_WRITABLE_PROPERTY("Trusted", "b", bdev_prop, bdev_set_trusted, 0,
		SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_METHOD("Pair", "", "", bdev_pair, 0),
	SD_BUS_METHOD("Connect", "", "", bdev_connect, 0),
	SD_BUS_METHOD("Disconnect", "", "", bdev_connect, 0),
	SD_BUS_VTABLE_END
};

static const sd_bus_vtable BATT_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_PROPERTY("Percentage", "y", bdev_prop, 0, 0),
	SD_BUS_VTABLE_END
};

static int adp_prop(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *reply, void *data, sd_bus_error *err)
{
	(void)b;
	(void)path;
	(void)iface;
	(void)data;
	(void)err;
	if (!strcmp(prop, "Address")) {
		return sd_bus_message_append(reply, "s", "AA:00:00:00:00:00");
	}
	return sd_bus_message_append(reply, "b", !strcmp(prop, "Powered") ? adp_powered : discovering);
}

static int adp_set(sd_bus *b, const char *path, const char *iface, const char *prop,
	sd_bus_message *value, void *data, sd_bus_error *err)
{
	(void)b, (void)path, (void)iface, (void)prop, (void)data, (void)err;
	sd_bus_message_read(value, "b", &adp_powered);
	note("BZ Powered %d", adp_powered);
	return 0;
}

static int adp_discovery(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	discovering = !strcmp(sd_bus_message_get_member(m), "StartDiscovery");
	note("BZ %s", sd_bus_message_get_member(m));
	sd_bus_emit_properties_changed(bus, HCI, BZ ".Adapter1", "Discovering", NULL);
	return sd_bus_reply_method_return(m, "");
}

static int adp_remove(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	const char *p;
	sd_bus_message_read(m, "o", &p);
	for (int i = 0; i < NDEVS; i++) {
		if (!DEVS[i].gone && !strcmp(DEVS[i].path, p)) {
			note("BZ RemoveDevice name=%s", DEVS[i].name);
			DEVS[i].gone = true;
			sd_bus_slot_unref(DEVS[i].slot);
			sd_bus_slot_unref(DEVS[i].bslot);
			DEVS[i].slot = DEVS[i].bslot = NULL;
			sd_bus_emit_interfaces_removed(bus, p, BZ ".Device1", NULL);
			return sd_bus_reply_method_return(m, "");
		}
	}
	return sd_bus_error_set(err, "org.bluez.Error.DoesNotExist", "no such device");
}

static const sd_bus_vtable ADP_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_PROPERTY("Address", "s", adp_prop, 0, 0),
	SD_BUS_WRITABLE_PROPERTY("Powered", "b", adp_prop, adp_set, 0, 0),
	SD_BUS_PROPERTY("Discovering", "b", adp_prop, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
	SD_BUS_METHOD("StartDiscovery", "", "", adp_discovery, 0),
	SD_BUS_METHOD("StopDiscovery", "", "", adp_discovery, 0),
	SD_BUS_METHOD("RemoveDevice", "o", "", adp_remove, 0),
	SD_BUS_VTABLE_END
};

static int agent_mgr(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *member = sd_bus_message_get_member(m), *path = NULL, *cap = "";
	if (!strcmp(member, "RegisterAgent")) {
		sd_bus_message_read(m, "os", &path, &cap);
		snprintf(agent_owner, sizeof agent_owner, "%s", sd_bus_message_get_sender(m));
		snprintf(agent_path, sizeof agent_path, "%s", path);
		note("BZ RegisterAgent capability=%s", cap);
	} else {
		if (!strcmp(member, "UnregisterAgent")) {
			agent_owner[0] = '\0';   /* as BlueZ: an agent let go is asked nothing more */
		}
		note("BZ %s", member);
	}
	return sd_bus_reply_method_return(m, "");
}

static const sd_bus_vtable AGM_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("RegisterAgent", "os", "", agent_mgr, 0),
	SD_BUS_METHOD("UnregisterAgent", "o", "", agent_mgr, 0),
	SD_BUS_METHOD("RequestDefaultAgent", "o", "", agent_mgr, 0),
	SD_BUS_VTABLE_END
};

/* ---- org.freedesktop.login1: a desk under test asks this, never the machine's own logind
 * (power.c desk_system_bus_open). What it asks for is only written down. */
static int login1_power(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	int interactive = 0;
	sd_bus_message_read(m, "b", &interactive);
	note("LOGIN1 %s", sd_bus_message_get_member(m));
	return sd_bus_reply_method_return(m, "");
}

static int login1_brightness(sd_bus_message *m, void *data, sd_bus_error *err)
{
	(void)data;
	(void)err;
	const char *sub = "", *name = "";
	uint32_t v = 0;
	sd_bus_message_read(m, "ssu", &sub, &name, &v);
	note("LOGIN1 SetBrightness %s %s %u", sub, name, v);
	return sd_bus_reply_method_return(m, "");
}

static const sd_bus_vtable LOGIN1_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("PowerOff", "b", "", login1_power, 0),
	SD_BUS_METHOD("Reboot", "b", "", login1_power, 0),
	SD_BUS_METHOD("Suspend", "b", "", login1_power, 0),
	SD_BUS_VTABLE_END
};

static const sd_bus_vtable LOGIN1_SESSION_VT[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("SetBrightness", "ssu", "", login1_brightness, 0),
	SD_BUS_VTABLE_END
};

int main(int argc, char **argv)
{
	const char *addr = getenv("DESK_SYSTEM_BUS_ADDRESS");
	if (argc < 2 || !addr) {
		fprintf(stderr, "usage: DESK_SYSTEM_BUS_ADDRESS=... %s LOG\n", argv[0]);
		return 2;
	}
	logf = fopen(argv[1], "a");
	if (!logf || sd_bus_new(&bus) < 0) {
		return 1;
	}
	sd_bus_set_address(bus, addr);
	sd_bus_set_bus_client(bus, 1);
	if (sd_bus_start(bus) < 0) {
		fprintf(stderr, "mock-netbt: no bus at %s\n", addr);
		return 1;
	}
	sd_bus_add_object_manager(bus, NULL, "/");
	sd_bus_add_object_vtable(bus, NULL, NM_PATH, NM, NM_VT, NULL);
	sd_bus_add_object_vtable(bus, NULL, DEV_PATH, NM ".Device", DEV_VT, NULL);
	sd_bus_add_object_vtable(bus, NULL, DEV_PATH, NM ".Device.Wireless", WIFI_VT, NULL);
	sd_bus_add_object_vtable(bus, NULL, WG_DEV_PATH, NM ".Device", WG_VT, NULL);
	sd_bus_add_object_vtable(bus, NULL, SET_PATH, NM ".Settings", SET_VT, NULL);
	for (int i = 0; i < NAPS; i++) {
		snprintf(APS[i].path, sizeof APS[i].path, NM_PATH "/AccessPoint/%d", i + 1);
		sd_bus_add_object_vtable(bus, NULL, APS[i].path, NM ".AccessPoint", AP_VT, &APS[i]);
	}
	conn_add("Hanami");
	/* the Wi-Fi one's active connection, for ActiveConnections while it is up */
	sd_bus_add_object_vtable(bus, NULL, WIFI_ACTIVE, NM ".Connection.Active", ACT_VT, NULL);
	sd_bus_add_object_vtable(bus, NULL, "/org/bluez", BZ ".AgentManager1", AGM_VT, NULL);
	sd_bus_add_object_vtable(bus, NULL, HCI, BZ ".Adapter1", ADP_VT, NULL);
	for (int i = 0; i < NDEVS; i++) {
		snprintf(DEVS[i].path, sizeof DEVS[i].path, HCI "/dev_AA_00_00_00_00_0%d", i + 1);
		sd_bus_add_object_vtable(bus, &DEVS[i].slot, DEVS[i].path, BZ ".Device1", BDEV_VT,
			&DEVS[i]);
		if (DEVS[i].battery >= 0) {
			sd_bus_add_object_vtable(bus, &DEVS[i].bslot, DEVS[i].path, BZ ".Battery1",
				BATT_VT, &DEVS[i]);
		}
	}
	sd_bus_add_object_vtable(bus, NULL, "/org/freedesktop/login1", "org.freedesktop.login1.Manager",
		LOGIN1_VT, NULL);
	sd_bus_add_object_vtable(bus, NULL, "/org/freedesktop/login1/session/auto",
		"org.freedesktop.login1.Session", LOGIN1_SESSION_VT, NULL);
	if (sd_bus_request_name(bus, NM, 0) < 0 || sd_bus_request_name(bus, BZ, 0) < 0
		|| sd_bus_request_name(bus, "org.freedesktop.login1", 0) < 0) {
		fprintf(stderr, "mock-netbt: could not take the names\n");
		return 1;
	}
	vpns_from_env();
	/* (so a DEsk already running looks again: a NetworkManager come back says so) */
	sd_bus_emit_properties_changed(bus, NM_PATH, NM, "ActiveConnections", NULL);
	note("MOCK ready");
	for (;;) {
		int r = sd_bus_process(bus, NULL);
		if (r < 0) {
			break;
		}
		if (r == 0 && sd_bus_wait(bus, UINT64_MAX) < 0) {
			break;
		}
	}
	return 0;
}

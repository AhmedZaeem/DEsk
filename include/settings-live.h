/* Settings (rr/settings): what the machine has now, for its leaves -- the networks and the
 * VPN profiles NetworkManager keeps, BlueZ's devices, PipeWire's speakers and microphones,
 * the keys the desk has bound, and what the lid does.
 *
 * Settings is a program of its own, not the compositor, so it asks for itself: over the
 * system bus with sd-bus (src/sysbus.c's bus: in a test, DESK_SYSTEM_BUS_ADDRESS's private
 * one), through wpctl for PipeWire, through `desk --ctl binds` for the keys. Every call is
 * short and made only while its leaf is open; each has a timeout, so a service that does
 * not answer leaves its leaf saying so rather than the window waiting on it.
 *
 * Privacy (the owner, 2026-11-28): a VPN or WireGuard profile is named and switched, never
 * read. Nothing here calls GetSettings or GetSecrets on any profile that is not one of a
 * wireless device's own AvailableConnections (which can only be Wi-Fi ones), so a VPN's
 * gateway, user and keys are never asked for. Only profiles proven to be tunnels are listed:
 * ones seen on with an ActiveConnection of Type vpn or wireguard, named by its Id and kept in
 * $XDG_STATE_HOME/desk/vpn-profiles, known again while off by the file NetworkManager keeps
 * them in (the Filename property).
 * Nothing about any profile is printed. */
#ifndef DESK_SETTINGS_LIVE_H
#define DESK_SETTINGS_LIVE_H

#include <stdbool.h>

#define LIVE_APS 10
#define LIVE_VPNS 8
#define LIVE_BTS 10
#define LIVE_PW 12

struct live_ap {
	char ssid[64];
	int strength;
	bool secured, active, saved;
	char ap[128], conn[128];   /* its access point; its saved profile, if any */
};

struct live_vpn {
	char name[96];
	char conn[128];            /* its profile */
	char active[128];          /* its ActiveConnection while it is on, else "" */
	bool on, coming;           /* on; on its way on */
	bool wireguard;            /* known only while it is on (its ActiveConnection's Type) */
};

/* a tunnel this machine has been seen to use (vpn-profiles; settings-live.c) */
#define VPN_KNOWN_MAX 32
struct vpn_rec {
	char uuid[64], kind[16], name[96], file[512];
};
int vpn_known_read(struct vpn_rec *r, int max);
bool vpn_known_write(const struct vpn_rec *r, int n);

struct live_net {
	bool present;              /* NetworkManager answered */
	int vpn_known;             /* how many tunnels are known (0: none seen on yet) */
	bool have_wifi, enabled;
	char dev[128];
	int n;
	struct live_ap ap[LIVE_APS];
	int nvpn;
	struct live_vpn vpn[LIVE_VPNS];
	char said[128];            /* what it said to the last thing asked, or "" */
};

struct live_bt_dev {
	char path[128], name[64];
	bool paired, connected;
	int battery;               /* -1: none */
};

struct live_bt {
	bool present, powered;
	char adapter[128];
	int n;
	struct live_bt_dev dev[LIVE_BTS];
	char said[128];
};

struct live_pw_node {
	int id;
	char name[96];
	bool is_default;
	double volume;             /* 0..1.5; -1 not known */
	bool muted;
};

struct live_sound {
	bool present;              /* wpctl answered */
	int nsink, nsource;
	struct live_pw_node sink[LIVE_PW], source[LIVE_PW];
};

/* NetworkManager */
bool live_net_read(struct live_net *n);
bool live_net_wifi_enable(bool on);
bool live_net_wifi_join(const struct live_net *n, int i, char *said, int saidn);
bool live_net_wifi_leave(const struct live_net *n);
bool live_net_vpn_switch(const struct live_net *n, int i, bool on, char *said, int saidn);

/* BlueZ */
bool live_bt_read(struct live_bt *b);
bool live_bt_power(const struct live_bt *b, bool on);
bool live_bt_connect(const char *path, bool on, char *said, int saidn);

/* PipeWire, through wpctl */
bool live_sound_read(struct live_sound *s);
bool live_sound_default(int id);
bool live_sound_volume(bool source, double v, bool mute);

/* `desk --ctl binds`, as lines "KEYS\tACTION\n" (the workspace rows run together); the
 * desk program to ask is found as settings.c finds programs. False with nothing. */
bool live_binds(const char *desk, char *out, int n);

/* What closing the lid does, as logind is set (HandleLidSwitch and its companions in
 * logind.conf and logind.conf.d), in words; "" when it is not said anywhere. */
void live_lid(char *out, int n);

/* A program run and waited for (at most timeout_ms), its output (stdout) in out. */
int live_run(char *const argv[], char *out, int n, int timeout_ms);

#endif

/* The Control Panel's Wi-Fi drawer (Red Ronin, rr/console): the networks NetworkManager can
 * see, and what it is asked to do with them, over the system bus.
 *
 * The bus is spoken on a thread of its own, so the compositor never waits on NetworkManager:
 * the thread keeps a picture of the networks (netman_snapshot copies it out), and is handed
 * what to do next (rescan, connect, forget). When the picture changes, the thread wakes the
 * compositor's event loop and `changed` is called there.
 *
 * DESK_SYSTEM_BUS_ADDRESS, when set, is the bus used instead of the system bus (the headless
 * tests run a mock NetworkManager and BlueZ on a private bus); it is read only here and in
 * bluez.c. */
#ifndef DESK_NETMAN_H
#define DESK_NETMAN_H

#include <stdbool.h>

struct wl_event_loop;

#define NM_APS_MAX 40

struct nm_ap {
	char ssid[64];        /* as UTF-8 as it came; a hidden network has none and is left out */
	int strength;         /* 0..100 */
	bool secured;         /* asks for a key */
	bool enterprise;      /* 802.1X: a password slip is not enough */
	bool active;          /* the one the machine is on */
	bool saved;           /* NetworkManager has a connection for it */
};

/* rr/console2: a VPN or WireGuard profile, as far as the cabinet's VPN tag knows it -- its
 * name, its uuid, its kind and whether it is up. Nothing else of a VPN profile is ever asked
 * for: never its settings (GetSettings), never its secrets. NetworkManager says what a profile
 * is only through GetSettings, so a VPN profile is known once it has been seen up (an active
 * connection says its own Id, Uuid and Type) and remembered by uuid in
 * $XDG_STATE_HOME/desk/vpn-profiles; one remembered is offered while NetworkManager still has
 * a profile with that uuid (GetConnectionByUuid). */
#define NM_VPNS_MAX 12
struct nm_vpn {
	char id[64];
	char uuid[40];
	bool wireguard;       /* type "wireguard"; else "vpn" */
	bool active;          /* up */
	bool busy;            /* coming up or going down */
};

struct nm_state {
	bool present;         /* NetworkManager answered */
	bool have_wifi;       /* it has a wireless device */
	bool enabled;         /* WirelessEnabled */
	bool scanning;        /* a rescan asked for and not yet back */
	bool busy;            /* a connection being made */
	int n;
	struct nm_ap ap[NM_APS_MAX];   /* strongest first, the active one at the top */
	char said[96];        /* the last thing it said back that is worth showing, or "" */
	char joining[64];     /* the network a connection is being made to, or "" */
	int nvpn;             /* rr/console2: the VPN profiles there are, by name */
	struct nm_vpn vpn[NM_VPNS_MAX];
	char vpn_said[96];    /* the last thing a VPN's coming up or down said back, or "" */
	unsigned vpn_refused; /* goes up each time NetworkManager refuses a VPN up or down */
	unsigned serial;      /* goes up with every new picture */
};

/* Open the bus and start the thread. False (and the drawer says so) without a bus. */
bool netman_start(struct wl_event_loop *loop, void (*changed)(void *data), void *data);
void netman_stop(void);
/* The drawer is out (watch: kept up to date, and a scan asked for) or put away. */
void netman_watch(bool open);
void netman_rescan(void);
/* What there is now. False before the first picture. */
bool netman_snapshot(struct nm_state *out);
/* Join a network. psk may be NULL: a saved network, or an open one. Returns
 * NETMAN_NEEDS_KEY without doing anything when it is secured, unsaved and no key came. */
enum { NETMAN_QUEUED = 0, NETMAN_NEEDS_KEY, NETMAN_UNKNOWN, NETMAN_NO_ENTERPRISE };
int netman_connect(const char *ssid, const char *psk);
void netman_forget(const char *ssid);
void netman_disconnect(void);
/* rr/console2: bring the VPN profile with that uuid up (ActivateConnection) or down
 * (DeactivateConnection). Only a profile in the last picture. */
void netman_vpn_set(const char *uuid, bool up);

/* The system bus, or DESK_SYSTEM_BUS_ADDRESS's. Shared with bluez.c; NULL without one. */
struct sd_bus;
struct sd_bus *desk_sysbus_open(void);

#endif

/* The Control Panel's Bluetooth drawer (Red Ronin, rr/console): the devices BlueZ knows and
 * can see, over the system bus (or DESK_SYSTEM_BUS_ADDRESS's: see netman.h).
 *
 * As netman.c, on a thread of its own, which is also where the pairing agent answers BlueZ.
 * The agent is registered only while the drawer is out (or a pairing it asked for is still
 * going), so another desktop's agent keeps the default the rest of the time. A pairing the
 * drawer asked for goes ahead on just-works; one that shows a number on both ends waits for
 * the hand to say whether the numbers are the same (bluez_confirm). A pairing nobody here
 * asked for is refused. */
#ifndef DESK_BLUEZ_H
#define DESK_BLUEZ_H

#include <stdbool.h>

struct wl_event_loop;

#define BZ_DEVS_MAX 32

/* what kind of thing a device is, from BlueZ's Icon */
enum { BZ_ICON_OTHER = 0, BZ_ICON_HEADPHONES, BZ_ICON_SPEAKER, BZ_ICON_PHONE, BZ_ICON_COMPUTER,
	BZ_ICON_KEYBOARD, BZ_ICON_MOUSE, BZ_ICON_GAMEPAD, BZ_ICON_WATCH };

struct bz_dev {
	char path[96];
	char name[64];
	int icon;             /* BZ_ICON_* */
	bool paired, connected, trusted;
	bool busy;            /* pairing, connecting or letting go */
	int battery;          /* 0..100, or -1 */
	unsigned passkey;     /* shown while a pairing asks the two ends to agree on it */
	bool show_passkey;
	bool asking;          /* and the pairing waits on bluez_confirm: are they the same? */
};

struct bz_state {
	bool present;         /* BlueZ answered, and has an adapter */
	bool powered, discovering;
	int n;
	struct bz_dev dev[BZ_DEVS_MAX];   /* connected, then paired, then the rest by name */
	char said[96];
	unsigned serial;
};

bool bluez_start(struct wl_event_loop *loop, void (*changed)(void *data), void *data);
void bluez_stop(void);
/* The drawer is out: kept up to date, and looking for devices (discovery) while it is. */
void bluez_watch(bool open);
bool bluez_snapshot(struct bz_state *out);
/* The one thing to do with a device: pair (and trust and connect) one that is not paired,
 * connect a paired one, let go of a connected one. */
void bluez_activate(const char *path);
void bluez_remove(const char *path);
/* The number shown on both ends while pairing (bz_dev.asking): the same, or not. A drawer
 * put back with it unanswered says not. */
void bluez_confirm(const char *path, bool same);

#endif

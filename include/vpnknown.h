/* The VPN and WireGuard tunnels this machine has been seen to use (Red Ronin): one list, kept by
 * the Control Panel's VPN drawer (netman.c, rr/console2) and the Settings program
 * (settings-live.c, rr/settings) alike, in $XDG_STATE_HOME/desk/vpn-profiles
 * (~/.local/state/desk/vpn-profiles).
 *
 * One line to a tunnel, least lately seen first:
 *     UUID <tab> vpn|wireguard <tab> NAME [<tab> FILE [<tab> anything more ...]]
 * FILE is where NetworkManager keeps its profile (its Filename), when that was known; a line of
 * three fields is as good. What follows FILE is kept as it was. A line whose uuid is not one, or
 * whose kind is neither, is dropped; no name, kind or file is ever written with a tab, a line
 * break or another control character in it (vpn_known_clean), so no line can be forged by a
 * tunnel's name.
 *
 * Only what NetworkManager says of an active connection unasked (its Uuid, Type, Id) and of a
 * profile (its Filename) goes in: never a profile's settings or secrets.
 *
 * Every change is made under an flock on vpn-profiles.lock, the file read again under it, so the
 * two programs never undo each other; written whole to a new file (O_EXCL, O_NOFOLLOW), synced,
 * renamed over, and the folder synced -- and only into a folder that is a real one of this
 * user's that nobody else may write in. At most VPN_KNOWN_CAP are kept: a new one pushes out the
 * one seen least lately, never one that is up now. A tunnel whose FILE is known is forgotten once
 * NetworkManager has no profile by its uuid; one known by uuid alone is kept (its profile may only
 * not be there yet -- NetworkManager starting, a connection being imported). */
#ifndef DESK_VPNKNOWN_H
#define DESK_VPNKNOWN_H

#include <stdbool.h>
#include <stddef.h>

#define VPN_KNOWN_CAP 12

struct vpn_known_rec {
	char uuid[40];
	char kind[16];      /* "vpn" or "wireguard" */
	char name[64];
	char file[512];     /* "" when not known */
	char *more;         /* what followed on its line, kept as it was (malloc'd), or NULL */
};

/* the file, and whether a string is a uuid as NetworkManager writes one */
bool vpn_known_path(char *out, size_t n);
bool vpn_known_uuid_ok(const char *u);
/* a name (or kind, or file) made fit to keep: control characters made spaces */
void vpn_known_clean(char *s);

/* What is kept now, least lately seen first: how many (at most max). */
int vpn_known_load(struct vpn_known_rec *r, int max);
void vpn_known_free(struct vpn_known_rec *r, int n);

/* What was seen: up[] the tunnels up now (uuid, kind, name, and file or ""), gone[] the uuids
 * NetworkManager has no profile for any more. Under the lock: the file read again, the ones up
 * made the latest seen (learnt if new, pushing out the least lately seen that is not up, or not
 * learnt if all are), the gone ones forgotten (never one that is up), and written if anything
 * changed. The list as it is then in out (at most max; vpn_known_free it). False if it could not
 * be kept (the list is still given). */
struct vpn_known_up {
	const char *uuid, *kind, *name, *file;
};
bool vpn_known_update(const struct vpn_known_up *up, int nup, const char *const *gone, int ngone,
	struct vpn_known_rec *out, int max, int *nout, int lock_ms);
/* lock_ms: how long the lock may be waited for -- the desk (netman.c) about 200 ms, and if it is
 * held longer nothing is kept this time (the next look keeps it); Settings waits (-1). The file is
 * written only when the list in it would differ: tunnels that stay up stay where they are, so a
 * look at two that are up writes nothing. */

#endif

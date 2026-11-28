/* One line of shell.conf set, safely, by whichever program writes it (rr/settings): Settings
 * (settings.c) and the desk itself (wm.c shell_conf_put) both write the file, so both go
 * through this.
 *
 *   - one writer at a time: an flock on FILE.lock (beside the file it writes), held while the
 *     file is read and written again, so neither loses the other's change. Settings waits for
 *     it (lock_ms < 0); the desk, whose loop must never stop, waits at most lock_ms and is told
 *     DESK_CONF_BUSY, to try again later;
 *   - read again under the lock, every line kept as it was however long it is, the key's
 *     first line changed (its others dropped) or one added at the end. A file that is there
 *     but cannot be read (no permission, no file descriptor left, an I/O error) is never
 *     written over: only one that truly is not there is made new;
 *   - written to a new file of its own beside it (mkstemp), its mode kept, synced, renamed
 *     over, and the folder synced -- so a reader sees the old file or the new one, never half
 *     of one. New files left by a writer that died part way are cleared under the lock;
 *   - a shell.conf that is a symlink (a dotfiles repository) is written through to the file it
 *     points at, and stays a symlink; no folder is made for a link that points nowhere.
 *
 * header: the first line of a file made new (a comment), or NULL. */
#ifndef DESK_CONFPUT_H
#define DESK_CONFPUT_H

#include <stdbool.h>
#include <stddef.h>

enum { DESK_CONF_OK = 0, DESK_CONF_BUSY = 1, DESK_CONF_FAIL = -1 };

int desk_conf_put(const char *path, const char *key, const char *value, const char *header,
	int lock_ms, char *why, size_t whyn);

#endif

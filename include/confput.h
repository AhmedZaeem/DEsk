/* One line of shell.conf set, safely, by whichever program writes it (rr/settings): Settings
 * (settings.c) and the desk itself (wm.c shell_conf_put) both write the file, so both go
 * through this.
 *
 *   - one writer at a time: an flock on PATH.lock (beside the file it writes), held while the
 *     file is read and written again, so neither loses the other's change;
 *   - read again under the lock, every line kept as it was however long it is, the key's
 *     first line changed (its others dropped) or one added at the end;
 *   - written to a new file of its own beside it (mkstemp), its mode kept, synced, and
 *     renamed over -- so a reader sees the old file or the new one, never half of one;
 *   - a shell.conf that is a symlink (a dotfiles repository) is written through to the file
 *     it points at, and stays a symlink.
 *
 * header: the first line of a file made new (a comment), or NULL. */
#ifndef DESK_CONFPUT_H
#define DESK_CONFPUT_H

#include <stdbool.h>
#include <stddef.h>

bool desk_conf_put(const char *path, const char *key, const char *value, const char *header,
	char *why, size_t whyn);

#endif

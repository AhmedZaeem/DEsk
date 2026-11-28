/* ================================================================
 * Every thing on the desk that is not paper (thing.h). A window is
 * asked for by each in turn, so the first that claims it has it.
 * ================================================================ */

#include "thing.h"

#include <string.h>

extern const struct desk_thing desk_thing_phone;
extern const struct desk_thing desk_thing_notebook;
extern const struct desk_thing desk_thing_calc;
extern const struct desk_thing desk_thing_keyboard;
extern const struct desk_thing desk_thing_tanzaku;
extern const struct desk_thing desk_thing_mat;
extern const struct desk_thing desk_thing_clipboard;
extern const struct desk_thing desk_thing_lessons;   /* Red Ronin: the dojo's lessons */
extern const struct desk_thing desk_thing_workstation;   /* rr/workstation: the editor's */
extern const struct desk_thing desk_thing_terminal;  /* rr/term: a terminal in its box */

const struct desk_thing *const desk_things[] = {
	&desk_thing_phone,
	&desk_thing_notebook,
	&desk_thing_calc,
	&desk_thing_keyboard,
	&desk_thing_tanzaku,   /* (over the mat: a strip pinned on its corner is in the way of it) */
	&desk_thing_mat,
	&desk_thing_clipboard,
	&desk_thing_lessons,
	&desk_thing_workstation,
	&desk_thing_terminal,
	NULL,
};

bool desk_things_ctl(struct desk_server *server, const char *cmd, FILE *out)
{
	for (const struct desk_thing *const *t = desk_things; *t; t++) {
		size_t n = (*t)->ctl_word ? strlen((*t)->ctl_word) : 0;
		if (n && (*t)->ctl && !strncmp(cmd, (*t)->ctl_word, n) && (cmd[n] == '\0' || cmd[n] == ' ')) {
			return (*t)->ctl(server, cmd[n] ? cmd + n + 1 : "", out);
		}
	}
	return false;
}

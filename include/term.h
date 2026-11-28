/* rr/term: the terminal, as the desk has it (src/term.c, src/thing-terminal.c,
 * docs/TERMINAL.md).
 *
 * Two things, each with its shell.conf key:
 *
 *   terminal_style = desk | plain
 *       desk: a terminal's window (kitty, foot, alacritty, wezterm, GNOME's)
 *       is set in a lacquered box with a seal and its title on the box's lip
 *       (thing-terminal.c); plain: on paper, as every other window.
 *   terminal_theme = yes | no
 *       yes: the theme's terminal colours, font and padding are written for
 *       kitty into $XDG_CONFIG_HOME/desk/theme/kitty.conf (and kitty-look.conf),
 *       DESK_KITTY_CONF names it for the programs the desk starts, and kitty
 *       windows started with it (desk-terminal) are told to read it again when
 *       the theme changes. no: nothing written, nothing told.
 *
 * Nothing here needs wlroots: the tests link it with the theme alone. */
#ifndef DESK_TERM_H
#define DESK_TERM_H

#include <stdbool.h>
#include <stddef.h>

#include "theme.h"

enum desk_term_style { DESK_TERM_PLAIN, DESK_TERM_DESK };

/* ---- shell.conf ---- */

/* Before shell.conf is read: terminal_style = desk, terminal_theme = yes. */
void desk_term_conf_reset(void);
/* A shell.conf line: true if the key is one of these (why then says what was wrong with the
 * value, or is ""). */
bool desk_term_conf_key(const char *key, const char *val, char *why, size_t whyn);
enum desk_term_style desk_term_style(void);
bool desk_term_theme_on(void);

/* Is a program with this id (a Wayland app_id, or an X class) a terminal? kitty, foot,
 * alacritty, wezterm, gnome-terminal, kgx and a few more; kitty-float and the like too. */
bool desk_term_is_terminal(const char *program_id);

/* ---- the theme's terminal ---- */

struct desk_term_colours {
	struct desk_rgb background, foreground, cursor, cursor_text, selection_bg, selection_fg,
		url, ansi[16];
	bool dark;           /* lacquer under the text, not paper */
	double opacity;      /* the background's, 1 (as made) to 0.85 */
};

/* The theme's: its [Terminal] section (theme.ini), and what that leaves out made from its
 * palette, readable whatever it says (every colour text is set in, 4.5:1 on the background or
 * more; the foreground 7:1). */
void desk_term_colours(const struct desk_theme *t, struct desk_term_colours *out);
/* WCAG's contrast ratio, 1 to 21. */
double desk_term_contrast(struct desk_rgb a, struct desk_rgb b);

/* The font kitty is to set text in, of those installed (fontconfig): JetBrains Mono, else ...,
 * and the face for Japanese and Chinese under it ("" if there is none). */
void desk_term_fonts(char *mono, size_t mn, char *cjk, size_t cn);

/* Write kitty.conf and kitty-look.conf for this theme (only if they would say something new);
 * with terminal_theme = no, nothing. True if either was written anew, and then kitty windows
 * that read them are to be told (desk_term_tell_kitty). */
bool desk_term_write_kitty(const struct desk_theme *t);
/* The file, if terminal_theme is on and it is there; else NULL. */
const char *desk_term_kitty_conf(void);
/* SIGUSR1 to each kitty of this user started with that file (and only those: a kitty of its own
 * config is not touched): kitty reads its config files again. How many were told. */
int desk_term_tell_kitty(void);

#endif

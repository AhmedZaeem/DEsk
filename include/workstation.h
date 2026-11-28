/* ================================================================
 * rr/workstation: the editor's workstation (docs/redronin/WORKSTATION.md).
 *
 * What it is made of that has nothing to do with the screen, here (src/workstation.c,
 * plain C, tested by tests/workstation-test.c): shell.conf's keys for it, which windows
 * are the editor's, the project an editor's title names, the git branch of that project,
 * and the tanzaku strips that are work. The case, the cabinet and the hand on them are
 * src/thing-workstation.c.
 * ================================================================ */

#ifndef DESK_WORKSTATION_H
#define DESK_WORKSTATION_H

#include <stdbool.h>
#include <stddef.h>

#define WS_NAME 128
#define WS_PATH 1024

struct ws_conf {
	char editor[WS_NAME];        /* editor = android-studio | code | ... | none ("": none) */
	char editor_command[WS_PATH];/* workstation_editor_command: what starts it ("": its desktop file) */
	char terminal[WS_PATH];      /* workstation_terminal: a command ("": the desk's terminal) */
	char projects[WS_PATH];      /* workstation_projects: more folders projects are in, ':' between */
	char tag[32];                /* workstation_tag: the strips that are work ("work": #work) */
	bool on;                     /* workstation = on | off */
	bool auto_enter;             /* workstation_auto = yes: entered as the editor comes up */
	bool spawn_terminal;         /* workstation_terminal_slot = yes: a terminal in the bay */
	bool strips;                 /* workstation_strips = yes: the task strips */
	bool incense;                /* workstation_incense = yes: the focus incense */
	bool status;                 /* workstation_status = yes: the status plate */
	bool hush;                   /* workstation_hush = yes: lit incense holds letters' sounds */
	int incense_min;             /* workstation_incense_minutes = 25 (5 .. 120): one stick */
};

void ws_conf_defaults(struct ws_conf *c);
/* One shell.conf line: true if the key is one of the workstation's (why says what was
 * wrong with its value, or is ""). */
bool ws_conf_key(struct ws_conf *c, const char *key, const char *val, char *why, size_t whyn);
/* Is there an editor to have a workstation for? */
bool ws_conf_active(const struct ws_conf *c);

/* Is a window that calls itself program_id (a Wayland app_id, an X class) the editor
 * named (a desktop file id, with or without .desktop, or an app_id)? also_class is the
 * editor's desktop file's StartupWMClass, or NULL. Android Studio is jetbrains-studio
 * on X; code, codium, cursor, zed, kate, gedit and the rest by their usual ids. */
bool ws_editor_matches(const char *editor, const char *also_class, const char *program_id);
/* The editor's name as the plate says it: "Android Studio", "VS Code" ... (or editor). */
const char *ws_editor_label(const char *editor);

/* The project an editor's title names, as a folder that is there: a path in the title
 * (~/ or /), else a word of it that is a folder in home, or one of the usual folders
 * projects are in there (Projects, AndroidStudioProjects, src, code, ...), or in extra
 * (':' between). False, out "", if none. */
bool ws_project_from_title(const char *title, const char *home, const char *extra, char *out,
	size_t n);
/* The top of the git work tree dir is in (it, or a folder over it, with a .git): false
 * if none within 8 folders. It never goes up to home or past it: a repository of dotfiles
 * at ~ is nobody's project. */
bool ws_git_root(const char *dir, const char *home, char *out, size_t n);
/* Is git to be asked about this work tree at all? Its real path (links followed) under home or
 * one of extra (':' between); every key of every config git would read for it (its gitdir's and
 * its commondir's config and config.worktree, listed by `git config --no-includes`, which runs
 * nothing) one of a few inert ones (core's formats, remotes' and branches' urls, user., pull.,
 * init.); every one of them readable and under 64 KiB; no attributes file at its top or in info/
 * naming a filter. A downloaded repository is not trusted with a command run every few seconds. */
bool ws_git_trusted(const char *root, const char *home, const char *extra);
/* The same with git at this absolute path and this PATH for it, both found by the caller (a thread
 * that is not to read the environment); and finding a program on a PATH, into out. */
bool ws_git_trusted_with(const char *root, const char *home, const char *extra, const char *git,
	const char *path_env);
bool ws_find_program(const char *name, const char *path_env, char *out, size_t n);
/* What `git status --porcelain=v2 --branch -z` said: changes (a line that is not a header),
 * and how far ahead of and behind its upstream ("# branch.ab +A -B"; 0 without one). */
void ws_git_status_parse(const char *buf, size_t n, bool *dirty, int *ahead, int *behind);
/* The branch checked out there ("main"), or the commit's first 7 when detached: read
 * from .git/HEAD (or the gitdir a .git file names), no git run. */
bool ws_git_branch(const char *root, char *out, size_t n);

/* Is a strip's text work (#tag anywhere in it, a word of its own, any case; or the
 * whole first word "tag:")? Then out has it without the tag, spaces tidied. */
bool ws_strip_is_work(const char *text, const char *tag, char *out, size_t n);

/* m:ss or h:mm:ss of a number of seconds, as the incense's plate says it */
void ws_elapsed(long secs, char *out, size_t n);

#endif

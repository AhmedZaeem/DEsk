/* ================================================================
 * rr/workstation: the editor's workstation, a chōba-dansu (docs/redronin/WORKSTATION.md).
 *
 * The editor named in shell.conf (editor = android-studio, code, zed ...) is a thing round
 * a window: its main window, and only that, sits in a thin case of black lacquer, and is
 * tiled as paper is (desk_thing.tiles) in a layout of its own, "workstation": the editor
 * large, and beside it (under it on a screen taller than wide) the side cabinet -- a bay a
 * terminal lies in, started in the editor's project, and under that a tray: a brass plate
 * with the project's git branch, the tanzaku strips tagged #work, and a stick of senkō that
 * holds letters' sounds while it burns.
 *
 * Its dialogs and tool windows, a splash, the welcome window, anything small, are not the
 * main window: they stay as they are (view_dialog_like, rr/dialogs). The cabinet is one
 * picture under the windows, drawn again only when what it shows changes: once a minute
 * for the incense at the most, and the plate when git says something new (a `git status`
 * every 5 seconds while the workstation is seen, never two at once, never the network).
 * It takes no keys: Super+Shift+E (the "workstation" action) goes in and out.
 * ================================================================ */

#define _GNU_SOURCE
#include "thing.h"
#include "apps.h"
#include "fonts.h"
#include "tanzaku.h"
#include "term.h"
#include "theme.h"
#include "workstation.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wlr/util/log.h>

extern char **environ;

#define CASE_INSET 8        /* the lacquer round the editor, in layout pixels */
#define CASE_PAD 10         /* and its shadow past that */
#define CAB_PAD 10          /* the cabinet's shadow */
#define GIT_EVERY_S 5.0     /* the plate's git status, while it is seen */
#define GIT_GIVE_UP_S 10.0
#define STRIPS_EVERY_S 3.0  /* the tanzaku file looked at */
#define STRIPS_MAX 12

static struct {
	struct ws_conf conf, conf_applied;
	bool conf_ever;
	char also_class[96];         /* the editor's desktop file's StartupWMClass */
	char also_for[WS_NAME];

	struct desk_server *server;
	struct desk_toplevel *editor;  /* the main window, the case round it (or left: paper) */
	bool left;                   /* gone out of the workstation: the editor is paper */
	bool want_enter;             /* the editor started for it: entered as it comes */
	bool forgetting_ours;        /* view_reconsider of our own: forget is not its going */
	bool entering;               /* going in: the window may be claimed now */

	bool active;                 /* the workstation's layout on stack ws */
	int ws, came_from;
	int prev_lay;
	double prev_rat;
	bool turned_tiling;

	pid_t term_sid;              /* the terminal it started, by its session */
	double term_at;
	struct desk_toplevel *term_view;

	/* the plate */
	char title_seen[512];
	char project[WS_PATH], root[WS_PATH], branch[128];
	int dirty;                   /* -1 not known, 0 clean, 1 changes */
	int ahead, behind;           /* of its upstream */
	pid_t git_pid;
	int git_fd;
	size_t git_bytes;
	struct wl_event_source *git_src;
	double git_at, git_started;
	unsigned plate_gen;

	/* the strips */
	double strips_at;
	struct timespec tz_mtime;
	bool tz_seen;
	char strip_text[STRIPS_MAX][256];
	int strip_dye[STRIPS_MAX];
	unsigned strip_id[STRIPS_MAX];
	int nstrips, more;
	unsigned strips_gen;

	/* the incense */
	bool lit;
	double lit_at;
	int held;

	/* the cabinet's picture */
	struct wlr_scene_tree *tree;
	struct wlr_scene_buffer *buf;
	char sig[512];
	struct tile_station st;
	struct wlr_box incense_hit;  /* layout pixels */
	bool shown;
} S = { .dirty = -1, .git_fd = -1 };

static struct tz_strip g_tz[TZ_MAX];

/* ---- which window, and which are alive ---- */

static bool alive(struct desk_server *server, const struct desk_toplevel *v)
{
	if (!server || !v) {
		return false;
	}
	for (struct desk_toplevel *w = view_next(server, NULL); w; w = view_next(server, w)) {
		if (w == v) {
			return true;
		}
	}
	return false;
}

static void editor_class_refresh(void)
{
	if (!strcmp(S.also_for, S.conf.editor)) {
		return;
	}
	snprintf(S.also_for, sizeof S.also_for, "%s", S.conf.editor);
	S.also_class[0] = '\0';
	if (!S.conf.editor[0]) {
		return;
	}
	const struct desk_app_list *l = desk_apps_acquire();
	char id[WS_NAME + 16];
	snprintf(id, sizeof id, "%s%s", S.conf.editor, strstr(S.conf.editor, ".desktop") ? "" : ".desktop");
	const struct desk_app *app = l ? desk_apps_find(l, id) : NULL;
	if (app && app->wmclass[0]) {
		snprintf(S.also_class, sizeof S.also_class, "%s", app->wmclass);
	}
	desk_apps_release(l);
}

/* the editor's main window, whatever it is now (a case round it or not) */
static bool main_window(const struct desk_toplevel *view)
{
	if (!ws_conf_active(&S.conf) || view_has_parent(view) || view_is_pip(view)
			|| view_dialog_like(view)) {
		return false;
	}
	if (!ws_editor_matches(S.conf.editor, S.also_class, view_program_id(view))) {
		return false;
	}
	/* JetBrains' welcome window is no project's (its project window comes after it) */
	const char *t = view_title(view);
	if (t && !strncmp(t, "Welcome to ", 11)) {
		return false;
	}
	/* a tool window, a splash or a popup the program did not say was one: small */
	int w = view_w(view), h = view_h(view);
	if (w > 0 && h > 0 && (w < 480 || h < 320)) {
		return false;
	}
	return true;
}

static bool ws_claims(const struct desk_toplevel *view)
{
	struct desk_server *server = view_server(view);
	if (!main_window(view)) {
		return false;
	}
	/* out of the workstation, it is paper; and in it only when it is going in, or comes
	 * up with workstation_auto */
	if (S.left || (!S.conf.auto_enter && !S.want_enter && !S.active && !S.entering)) {
		return false;
	}
	/* one window of it at a time: a second project window is paper */
	if (S.editor && S.editor != view && alive(server, S.editor) && view_is(S.editor, &desk_thing_workstation)) {
		return false;
	}
	return true;
}

/* ---- the terminal, the editor started ---- */

static const char *home_dir(void)
{
	const char *h = getenv("HOME");
	return h && h[0] ? h : "/";
}

/* rr/term's word for it */
static bool terminal_like(const struct desk_toplevel *v)
{
	return desk_term_is_terminal(view_program_id(v));
}

int desk_station_rank(const struct desk_toplevel *view)
{
	if (view == S.editor && view_is(view, &desk_thing_workstation)) {
		return 0;
	}
	if (view == S.term_view) {
		return 1;
	}
	return terminal_like(view) ? 2 : 3;
}

static pid_t launch_cmd(const char *cmd, const char *dir)
{
	char *argv[] = { (char *)"/bin/sh", (char *)"-c", (char *)cmd, NULL };
	return desk_exec_launch(argv, dir);
}

static bool on_path(const char *name)
{
	const char *path = getenv("PATH");
	char buf[1024];
	for (const char *p = path && *path ? path : "/usr/local/bin:/usr/bin:/bin"; *p;) {
		const char *e = strchr(p, ':');
		size_t n = e ? (size_t)(e - p) : strlen(p);
		if (n > 0 && snprintf(buf, sizeof buf, "%.*s/%s", (int)n, p, name) < (int)sizeof buf
				&& access(buf, X_OK) == 0) {
			return true;
		}
		p += n + (e ? 1 : 0);
	}
	return false;
}

static void terminal_spawn(void)
{
	const char *dir = S.project[0] ? S.project : home_dir();
	pid_t sid = -1;
	if (S.conf.terminal[0]) {
		sid = launch_cmd(S.conf.terminal, dir);
	} else if (on_path("desk-terminal")) {
		/* rr/term's themed terminal, when it is installed */
		char *argv[] = { (char *)"desk-terminal", NULL };
		sid = desk_exec_launch(argv, dir);
	} else {
		const struct desk_app_list *l = desk_apps_acquire();
		const struct desk_app *app = l ? desk_apps_for_std(l, DESK_STD_TERMINAL) : NULL;
		if (app) {
			char *argv[64];
			char pool[sizeof app->exec + 64];
			if (desk_app_build_argv(app, argv, 64, pool, sizeof pool) > 0) {
				sid = desk_exec_launch(argv, dir);
			}
		}
		desk_apps_release(l);
		if (sid < 0) {
			sid = launch_cmd("for t in foot kitty alacritty wezterm xterm; do command -v $t "
				">/dev/null && exec $t; done", dir);
		}
	}
	S.term_sid = sid;
	S.term_at = monotonic_sec();
	wlr_log(WLR_INFO, "workstation: a terminal in %s (session %d)", dir, (int)sid);
}

/* the terminal it started, once its window is here; and is there one in the bay at all? */
static bool terminal_find(struct desk_server *server)
{
	bool any = false;
	if (S.term_view && !alive(server, S.term_view)) {
		S.term_view = NULL;
	}
	for (struct desk_toplevel *v = view_next(server, NULL); v; v = view_next(server, v)) {
		if (!S.active || view_stack(v) != S.ws || v == S.editor) {
			continue;
		}
		pid_t p = view_pid(v);
		if (!S.term_view && S.term_sid > 0 && p > 0 && getsid(p) == S.term_sid) {
			S.term_view = v;
			wlr_log(WLR_INFO, "workstation: its terminal is here (%s)", view_title(v));
		}
		any = any || v == S.term_view || terminal_like(v);
	}
	return any || S.term_view;
}

/* ---- the plate: the project, its branch, whether it has changes ---- */

#define GIT_OUT_MAX 65536

static char g_git_out[GIT_OUT_MAX];

static void git_done(bool killed)
{
	if (S.git_src) {
		wl_event_source_remove(S.git_src);
		S.git_src = NULL;
	}
	if (S.git_fd >= 0) {
		close(S.git_fd);
		S.git_fd = -1;
	}
	if (S.git_pid > 0) {
		int st = 0;
		pid_t r;
		while ((r = waitpid(S.git_pid, &st, 0)) < 0 && errno == EINTR) {
			;
		}
		int was = S.dirty, wa = S.ahead, wb = S.behind;
		bool ok = !killed && r == S.git_pid && WIFEXITED(st) && WEXITSTATUS(st) == 0;
		if (ok) {
			bool dirty;
			size_t n = S.git_bytes < GIT_OUT_MAX ? S.git_bytes : GIT_OUT_MAX;
			ws_git_status_parse(g_git_out, n, &dirty, &S.ahead, &S.behind);
			/* (more than it keeps: changes, whatever the rest says) */
			S.dirty = dirty || S.git_bytes > GIT_OUT_MAX;
		} else {
			S.dirty = -1;
			S.ahead = S.behind = 0;
		}
		if (was != S.dirty || wa != S.ahead || wb != S.behind) {
			S.plate_gen++;
		}
		S.git_pid = 0;
	}
}

static int git_readable(int fd, uint32_t mask, void *data)
{
	(void)data;
	for (;;) {
		char buf[4096];
		ssize_t r = read(fd, buf, sizeof buf);
		if (r > 0) {
			if (S.git_bytes < GIT_OUT_MAX) {
				size_t k = GIT_OUT_MAX - S.git_bytes < (size_t)r ? GIT_OUT_MAX - S.git_bytes : (size_t)r;
				memcpy(g_git_out + S.git_bytes, buf, k);
			}
			S.git_bytes += (size_t)r;
			continue;
		}
		if (r < 0 && (errno == EAGAIN || errno == EINTR) && !(mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR))) {
			return 0;
		}
		break;
	}
	git_done(false);
	server_schedule_frames(S.server);
	return 0;
}

/* `git status`, and nothing else git can do, of a work tree it is safe to ask about: its own
 * config may not run anything (ws_git_trusted), and what could run is turned off here too --
 * fsmonitor, the untracked cache, hooks, the system's and the user's config, submodules,
 * prompts, optional locks -- in an environment of a few words. Its own process group: given
 * up on after GIT_GIVE_UP_S, all of it is killed and reaped then and there. */
static void git_poll(struct desk_server *server)
{
	double now = monotonic_sec();
	if (S.git_pid > 0) {
		if (now - S.git_started > GIT_GIVE_UP_S) {
			wlr_log(WLR_INFO, "workstation: git status took too long: killed");
			kill(-S.git_pid, SIGKILL);
			kill(S.git_pid, SIGKILL);
			git_done(true);
		}
		return;
	}
	if (!S.root[0] || now - S.git_at < GIT_EVERY_S) {
		return;
	}
	S.git_at = now;
	if (!ws_git_trusted(S.root, home_dir(), S.conf.projects)) {
		if (S.dirty != -1) {
			S.dirty = -1;
			S.plate_gen++;
		}
		return;
	}
	int fds[2];
	if (pipe2(fds, O_CLOEXEC | O_NONBLOCK) != 0) {
		return;
	}
	posix_spawn_file_actions_t fa;
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
	posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 34))
	posix_spawn_file_actions_addclosefrom_np(&fa, 3);
#endif
	posix_spawnattr_t at;
	posix_spawnattr_init(&at);
	sigset_t none;
	sigemptyset(&none);
	posix_spawnattr_setsigmask(&at, &none);
	posix_spawnattr_setpgroup(&at, 0);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK);
	char *argv[] = { (char *)"git", (char *)"--no-optional-locks",
		(char *)"-c", (char *)"core.fsmonitor=false", (char *)"-c", (char *)"core.untrackedCache=false",
		(char *)"-c", (char *)"core.hooksPath=/dev/null", (char *)"-c", (char *)"core.useBuiltinFSMonitor=false",
		(char *)"-c", (char *)"status.submoduleSummary=false",
		(char *)"-C", S.root, (char *)"status", (char *)"--porcelain=v2", (char *)"--branch", (char *)"-z",
		(char *)"--untracked-files=no", (char *)"--ignore-submodules=all", NULL };
	char e_path[1024], e_home[WS_PATH + 8];
	const char *path = getenv("PATH");
	snprintf(e_path, sizeof e_path, "PATH=%s", path && path[0] ? path : "/usr/local/bin:/usr/bin:/bin");
	snprintf(e_home, sizeof e_home, "HOME=%s", home_dir());
	char *envp[] = { e_path, e_home, (char *)"LC_ALL=C", (char *)"GIT_CONFIG_NOSYSTEM=1",
		(char *)"GIT_CONFIG_GLOBAL=/dev/null", (char *)"GIT_OPTIONAL_LOCKS=0",
		(char *)"GIT_TERMINAL_PROMPT=0", (char *)"GIT_ASKPASS=/bin/false",
		(char *)"GIT_NO_REPLACE_OBJECTS=1", NULL };
	pid_t pid = 0;
	int e = posix_spawnp(&pid, "git", &fa, &at, argv, envp);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	close(fds[1]);
	if (e != 0) {
		close(fds[0]);
		S.dirty = -1;
		return;
	}
	S.git_pid = pid;
	S.git_fd = fds[0];
	S.git_bytes = 0;
	S.git_started = now;
	S.git_src = wl_event_loop_add_fd(wl_display_get_event_loop(desk_display(server)), fds[0],
		WL_EVENT_READABLE, git_readable, NULL);
}

static void project_refresh(struct desk_server *server, bool force)
{
	if (!S.editor || !alive(server, S.editor)) {
		return;
	}
	const char *t = view_title(S.editor);
	if (!force && t && !strcmp(t, S.title_seen)) {
		return;
	}
	snprintf(S.title_seen, sizeof S.title_seen, "%s", t ? t : "");
	char proj[WS_PATH] = "", root[WS_PATH] = "";
	if (!ws_project_from_title(t, home_dir(), S.conf.projects, proj, sizeof proj)) {
		/* else where the editor was started, if not home */
		char link[64], cwd[WS_PATH];
		snprintf(link, sizeof link, "/proc/%d/cwd", (int)view_pid(S.editor));
		ssize_t n = view_pid(S.editor) > 0 ? readlink(link, cwd, sizeof cwd - 1) : -1;
		if (n > 0) {
			cwd[n] = '\0';
			if (strcmp(cwd, home_dir()) && strcmp(cwd, "/")) {
				snprintf(proj, sizeof proj, "%s", cwd);
			}
		}
	}
	ws_git_root(proj, home_dir(), root, sizeof root);
	if (strcmp(proj, S.project) || strcmp(root, S.root)) {
		snprintf(S.project, sizeof S.project, "%s", proj);
		snprintf(S.root, sizeof S.root, "%s", root);
		S.dirty = -1;
		S.git_at = 0;
		S.plate_gen++;
		wlr_log(WLR_INFO, "workstation: the project is %s%s%s", proj[0] ? proj : "(none)",
			root[0] ? ", in git at " : "", root);
	}
}

static void branch_refresh(void)
{
	char b[128] = "";
	if (S.root[0]) {
		ws_git_branch(S.root, b, sizeof b);
	}
	if (strcmp(b, S.branch)) {
		snprintf(S.branch, sizeof S.branch, "%s", b);
		S.plate_gen++;
	}
}

/* ---- the strips that are work ---- */

static void strips_refresh(bool force)
{
	double now = monotonic_sec();
	if (!force && now - S.strips_at < STRIPS_EVERY_S) {
		return;
	}
	S.strips_at = now;
	char path[512];
	tz_file_path(path, sizeof path);
	struct stat st;
	bool there = path[0] && stat(path, &st) == 0;
	if (!force && S.tz_seen && there == (S.tz_mtime.tv_sec != 0)
			&& (!there || (st.st_mtim.tv_sec == S.tz_mtime.tv_sec
				&& st.st_mtim.tv_nsec == S.tz_mtime.tv_nsec))) {
		return;
	}
	S.tz_seen = true;
	S.tz_mtime = there ? st.st_mtim : (struct timespec){ 0, 0 };
	int n = there ? tz_load(g_tz, TZ_MAX) : 0;
	S.nstrips = S.more = 0;
	for (int i = 0; i < n; i++) {
		char t[256];
		if (!ws_strip_is_work(g_tz[i].text, S.conf.tag, t, sizeof t)) {
			continue;
		}
		if (S.nstrips < STRIPS_MAX) {
			/* one line of it: its first */
			t[strcspn(t, "\n")] = '\0';
			snprintf(S.strip_text[S.nstrips], sizeof S.strip_text[0], "%s", t[0] ? t : "…");
			S.strip_dye[S.nstrips] = g_tz[i].colour;
			S.strip_id[S.nstrips] = g_tz[i].id;
			S.nstrips++;
		} else {
			S.more++;
		}
	}
	S.strips_gen++;
}

/* ---- the incense ---- */

static void incense_set(bool lit)
{
	if (lit == S.lit) {
		return;
	}
	S.lit = lit;
	S.lit_at = monotonic_sec();
	wlr_log(WLR_INFO, "workstation: the incense %s", lit ? "lit: letters held unheard" : "out");
	if (!lit && S.held > 0) {
		/* what came while it burned, heard once now, softly */
		desk_sound_play(DESK_SND_LETTER_ARRIVE, 0.55, 0.6, 0.0);
		wlr_log(WLR_INFO, "workstation: %d letter%s came while it burned", S.held, S.held == 1 ? "" : "s");
	}
	S.held = 0;
	if (S.server) {
		server_schedule_frames(S.server);
	}
}

static long incense_secs(void)
{
	return S.lit ? (long)(monotonic_sec() - S.lit_at) : 0;
}

bool desk_station_hushed(void)
{
	return S.lit && S.conf.hush;
}

void desk_station_letter_held(void)
{
	S.held++;
}

/* ---- going in and out ---- */

static struct desk_toplevel *editor_running(struct desk_server *server)
{
	if (S.editor && alive(server, S.editor) && main_window(S.editor)) {
		return S.editor;
	}
	for (struct desk_toplevel *v = view_next(server, NULL); v; v = view_next(server, v)) {
		if (main_window(v)) {
			return v;
		}
	}
	return NULL;
}

static void reconsider(struct desk_toplevel *v)
{
	S.forgetting_ours = true;
	view_reconsider(v);
	S.forgetting_ours = false;
}

static bool editor_launch(void)
{
	pid_t sid = -1;
	if (S.conf.editor_command[0]) {
		sid = launch_cmd(S.conf.editor_command, home_dir());
	} else {
		const struct desk_app_list *l = desk_apps_acquire();
		char id[WS_NAME + 16];
		snprintf(id, sizeof id, "%s%s", S.conf.editor, strstr(S.conf.editor, ".desktop") ? "" : ".desktop");
		const struct desk_app *app = l ? desk_apps_find(l, id) : NULL;
		if (app) {
			sid = desk_app_launch(app);
		}
		desk_apps_release(l);
		if (sid < 0) {
			char *argv[] = { S.conf.editor, NULL };
			sid = desk_exec_launch(argv, home_dir());
		}
	}
	wlr_log(WLR_INFO, "workstation: %s started (%s)", S.conf.editor, sid > 0 ? "on its way" : "could not be");
	return sid > 0;
}

static void station_layout_on(struct desk_server *server, int ws)
{
	if (S.active && S.ws == ws) {
		return;
	}
	S.ws = ws;
	desk_stack_raw(server, ws, &S.prev_lay, &S.prev_rat);
	S.turned_tiling = false;
	if (!desk_tiling_on(server)) {
		desk_tiling_set(server, true);
		S.turned_tiling = true;
	}
	desk_stack_raw_set(server, ws, TILE_LAYOUT_WORKSTATION + 1, TILE_STATION_RATIO);
	S.active = true;
}

static void station_enter_view(struct desk_server *server, struct desk_toplevel *v, bool go)
{
	S.left = false;
	S.want_enter = false;
	S.editor = v;
	if (!view_is(v, &desk_thing_workstation)) {
		S.entering = true;
		reconsider(v);
		S.entering = false;
	}
	if (!view_is(v, &desk_thing_workstation)) {
		wlr_log(WLR_INFO, "workstation: %s is not the editor's main window", view_title(v));
		return;
	}
	int ws = view_stack(v);
	if (ws < 1 || ws > 10) {
		ws = desk_stack_here(server);
	}
	if (S.active && S.ws != ws) {
		/* (moved to another stack: the old one as it was) */
		desk_stack_raw_set(server, S.ws, S.prev_lay, S.prev_rat);
		S.active = false;
	}
	if (go) {
		S.came_from = desk_stack_here(server);
		desk_stack_go(server, ws);
	} else {
		S.came_from = 0;
	}
	station_layout_on(server, ws);
	focus_toplevel(v);
	project_refresh(server, true);
	branch_refresh();
	strips_refresh(true);
	if (S.conf.spawn_terminal && !terminal_find(server) && monotonic_sec() - S.term_at > 8.0) {
		terminal_spawn();
	}
	wlr_log(WLR_INFO, "workstation: in, on stack %d (%s)", ws, view_title(v));
	server_schedule_frames(server);
}

static void station_leave(struct desk_server *server, bool restore, bool back)
{
	if (S.active) {
		if (restore) {
			desk_stack_raw_set(server, S.ws, S.prev_lay, S.prev_rat);
		}
		if (S.turned_tiling) {
			desk_tiling_set(server, false);
		}
		S.active = false;
		S.turned_tiling = false;
		if (back && S.came_from >= 1 && S.came_from != S.ws) {
			desk_stack_go(server, S.came_from);
		}
		wlr_log(WLR_INFO, "workstation: out, stack %d laid out as it was", S.ws);
	}
	S.left = true;
	if (S.editor && alive(server, S.editor) && view_is(S.editor, &desk_thing_workstation)) {
		reconsider(S.editor);
	}
	server_schedule_frames(server);
}

bool desk_station_act(struct desk_server *server, const char *args)
{
	S.server = server;
	if (!ws_conf_active(&S.conf)) {
		wlr_log(WLR_INFO, "workstation: no editor set (editor = ... in shell.conf), or workstation = off");
		return false;
	}
	bool enter = !strcmp(args, "enter") || (strcmp(args, "leave") && !S.active);
	if (!enter) {
		station_leave(server, true, true);
		return true;
	}
	struct desk_toplevel *v = editor_running(server);
	if (v) {
		station_enter_view(server, v, true);
		return S.active;
	}
	S.left = false;
	S.want_enter = true;
	return editor_launch();
}

/* ---- the case round the editor ---- */

static void rgb(cairo_t *cr, struct desk_rgb c, double k, double a)
{
	cairo_set_source_rgba(cr, fmin(1.0, c.r * k), fmin(1.0, c.g * k), fmin(1.0, c.b * k), a);
}

static void rounded(cairo_t *cr, double x, double y, double w, double h, double r)
{
	r = fmin(r, fmin(w, h) / 2.0);
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
	cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
	cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
	cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
	cairo_close_path(cr);
}

/* a soft shadow under a rounded box, pad wide, a little lower than it */
static void shadow(cairo_t *cr, double x, double y, double w, double h, double r, double pad)
{
	for (int i = (int)pad; i >= 1; i--) {
		double t = (double)i / pad;
		rounded(cr, x - i * 0.6, y - i * 0.3 + pad * 0.25, w + i * 1.2, h + i * 1.0, r + i);
		cairo_set_source_rgba(cr, 0, 0, 0, 0.035 * (1.0 - t) + 0.006);
		cairo_fill(cr);
	}
}

/* black urushi: a slow fall of light down it, a lip of light along the top */
static void lacquer(cairo_t *cr, double x, double y, double w, double h, double r, double lift)
{
	const struct desk_theme *th = desk_theme_now();
	cairo_pattern_t *p = cairo_pattern_create_linear(0, y, 0, y + h);
	struct desk_rgb l = th->lacquer;
	cairo_pattern_add_color_stop_rgb(p, 0, fmin(1, l.r * 1.35 * lift + 0.012),
		fmin(1, l.g * 1.3 * lift + 0.010), fmin(1, l.b * 1.3 * lift + 0.010));
	cairo_pattern_add_color_stop_rgb(p, 1, l.r * 0.85 * lift, l.g * 0.85 * lift, l.b * 0.85 * lift);
	rounded(cr, x, y, w, h, r);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	/* the edge, a hair darker; the top lip, a hair lighter */
	rounded(cr, x + 0.5, y + 0.5, w - 1, h - 1, r);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.45);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	cairo_move_to(cr, x + r, y + 1.5);
	cairo_line_to(cr, x + w - r, y + 1.5);
	cairo_set_source_rgba(cr, 1, 0.95, 0.85, 0.07);
	cairo_stroke(cr);
}

static void case_paint(cairo_t *cr, struct desk_toplevel *view, double x, double y, double w,
	double h, const char *title, bool focused, bool resting)
{
	(void)view;
	(void)title;
	(void)resting;
	const struct desk_theme *th = desk_theme_now();
	shadow(cr, x, y, w, h, 7, CASE_PAD);
	lacquer(cr, x, y, w, h, 7, 1.0);
	/* where the window sits: a fine line of brass, brighter with the keys */
	double i = CASE_INSET;
	cairo_rectangle(cr, x + i - 1.5, y + i - 1.5, w - 2 * i + 3, h - 2 * i + 3);
	rgb(cr, th->brass, 1.0, focused ? 0.55 : 0.22);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
}

static void ws_put_down(struct desk_toplevel *view)
{
	struct desk_server *server = view_server(view);
	S.server = server;
	if (S.active && S.editor == view) {
		return;   /* (in already: put down again after a title, nothing to do) */
	}
	S.editor = view;
	if (S.want_enter || (S.conf.auto_enter && !S.left)) {
		station_enter_view(server, view, false);
	}
}

static void ws_forget(struct desk_toplevel *view)
{
	if (view != S.editor || S.forgetting_ours) {
		return;
	}
	/* gone (closed, or not the main window now): the stack as it was */
	struct desk_server *server = view_server(view);
	wlr_log(WLR_INFO, "workstation: the editor's window has gone");
	if (S.active) {
		desk_stack_raw_set(server, S.ws, S.prev_lay, S.prev_rat);
		if (S.turned_tiling) {
			desk_tiling_set(server, false);
		}
		S.active = false;
		S.turned_tiling = false;
	}
	S.editor = NULL;
	S.left = false;
	S.title_seen[0] = '\0';
}

/* ---- the cabinet: the bay, the tray, the plate, the strips, the incense ---- */

/* text set with pango in font f, px high, from x (align 0 left, 1 centre, 2 right) with its
 * top at y, cut short with … at maxw: its width */
static double text(cairo_t *cr, enum desk_font f, const char *t, double px, bool bold, double x,
	double y, double maxw, int align)
{
	PangoLayout *l = pango_cairo_create_layout(cr);
	cairo_font_options_t *fo = cairo_font_options_create();
	cairo_font_options_set_hint_style(fo, CAIRO_HINT_STYLE_SLIGHT);
	cairo_font_options_set_antialias(fo, CAIRO_ANTIALIAS_GRAY);
	pango_cairo_context_set_font_options(pango_layout_get_context(l), fo);
	cairo_font_options_destroy(fo);
	PangoFontDescription *d = pango_font_description_new();
	pango_font_description_set_family(d, desk_font_family(f, t));
	pango_font_description_set_weight(d, bold ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_NORMAL);
	pango_font_description_set_absolute_size(d, px * PANGO_SCALE);
	pango_layout_set_font_description(l, d);
	pango_font_description_free(d);
	pango_layout_set_text(l, t, -1);
	if (maxw > 0) {
		pango_layout_set_width(l, (int)(maxw * PANGO_SCALE));
		pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
	}
	int tw, tht;
	pango_layout_get_pixel_size(l, &tw, &tht);
	double ax = align == 1 ? x - tw / 2.0 : align == 2 ? x - tw : x;
	cairo_move_to(cr, round(ax), round(y));
	pango_cairo_show_layout(cr, l);
	g_object_unref(l);
	return tw;
}

static void plate_paint(cairo_t *cr, double x, double y, double w, double h, double k)
{
	const struct desk_theme *th = desk_theme_now();
	struct desk_rgb b = th->brass;
	cairo_pattern_t *p = cairo_pattern_create_linear(0, y, 0, y + h);
	cairo_pattern_add_color_stop_rgb(p, 0, fmin(1, b.r * 1.12), fmin(1, b.g * 1.12), fmin(1, b.b * 1.1));
	cairo_pattern_add_color_stop_rgb(p, 1, b.r * 0.78, b.g * 0.76, b.b * 0.72);
	rounded(cr, x, y, w, h, 2.5 * k);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	rounded(cr, x + 0.5, y + 0.5, w - 1, h - 1, 2.5 * k);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	/* its two pins */
	for (int s = 0; s < 2; s++) {
		double cx = s ? x + w - 7 * k : x + 7 * k, cy = y + h / 2;
		cairo_arc(cr, cx, cy, 2.1 * k, 0, 2 * M_PI);
		cairo_set_source_rgba(cr, b.r * 0.55, b.g * 0.52, b.b * 0.48, 1);
		cairo_fill(cr);
		cairo_arc(cr, cx - 0.5, cy - 0.5, 0.9 * k, 0, 2 * M_PI);
		cairo_set_source_rgba(cr, 1, 0.95, 0.8, 0.35);
		cairo_fill(cr);
	}
	/* cut into it: the editor and the project on the left, the branch on the right */
	struct desk_rgb ink = th->lacquer;
	double px = 14 * k, ty = y + (h - px * 1.25) / 2;
	char left[WS_NAME + WS_PATH];
	const char *proj = S.project[0] ? strrchr(S.project, '/') : NULL;
	proj = proj ? proj + 1 : S.project;
	if (!S.conf.status) {
		snprintf(left, sizeof left, "%s", ws_editor_label(S.conf.editor));
	} else {
		snprintf(left, sizeof left, "%s  \xc2\xb7  %s", ws_editor_label(S.conf.editor),
			proj[0] ? proj : "no project found");
	}
	double right_w = 0;
	if (S.conf.status && S.branch[0]) {
		/* the branch, and a dot: filled shu with changes, a ring of ink with none,
		 * nothing while git has not said */
		double dot = 3.2 * k, rx = x + w - 16 * k;
		if (S.dirty >= 0) {
			cairo_arc(cr, rx, y + h / 2, dot, 0, 2 * M_PI);
			if (S.dirty) {
				rgb(cr, th->accent, 0.9, 1);
				cairo_fill(cr);
			} else {
				rgb(cr, ink, 1, 0.75);
				cairo_set_line_width(cr, 1.2 * k);
				cairo_stroke(cr);
			}
		}
		rgb(cr, ink, 1, 0.92);
		right_w = text(cr, DESK_FONT_ENGRAVE, S.branch, px, true, rx - dot - 6 * k, ty, w * 0.42, 2)
			+ dot * 2 + 10 * k;
	}
	rgb(cr, ink, 1, 0.92);
	text(cr, DESK_FONT_ENGRAVE, left, px, false, x + 14 * k, ty, w - 28 * k - right_w, 0);
}

/* one strip of washi laid along the rail, pinned at its left end */
static void strip_paint(cairo_t *cr, double x, double y, double w, double h, int dye, unsigned id,
	const char *t, double k, double ink_a)
{
	const struct tz_dye *d = tz_palette(dye >= 0 && dye < TZ_COLOURS ? dye : TZ_CREAM);
	/* a deckled right end: a few steps of it, its own each strip */
	unsigned s = id * 2654435761u + 12345u;
	cairo_move_to(cr, x, y);
	cairo_line_to(cr, x + w - 3 * k, y);
	for (int i = 1; i < 5; i++) {
		s = s * 1103515245u + 12345u;
		double jitter = ((s >> 16) % 100) / 100.0 * 2.4 * k;
		cairo_line_to(cr, x + w - jitter - 0.6 * k, y + h * i / 5.0);
	}
	cairo_line_to(cr, x + w - 2 * k, y + h);
	cairo_line_to(cr, x, y + h);
	cairo_close_path(cr);
	cairo_set_source_rgb(cr, d->paper[0], d->paper[1], d->paper[2]);
	cairo_fill_preserve(cr);
	cairo_set_source_rgba(cr, d->edge[0], d->edge[1], d->edge[2], 0.55);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	/* the iron nail */
	double nx = x + 9 * k, ny = y + h / 2;
	cairo_arc(cr, nx, ny, 2.8 * k, 0, 2 * M_PI);
	cairo_set_source_rgb(cr, 0.17, 0.16, 0.15);
	cairo_fill(cr);
	cairo_arc(cr, nx - 0.7, ny - 0.7, 1.0 * k, 0, 2 * M_PI);
	cairo_set_source_rgba(cr, 1, 1, 1, 0.22);
	cairo_fill(cr);
	cairo_set_source_rgba(cr, d->ink[0], d->ink[1], d->ink[2], ink_a);
	double px = 15 * k;
	text(cr, DESK_FONT_PRINT, t, px, false, x + 19 * k, y + (h - px * 1.3) / 2, w - 27 * k, 0);
}

static void incense_paint(cairo_t *cr, double x, double y, double w, double h, double k)
{
	const struct desk_theme *th = desk_theme_now();
	double cx = x + w / 2;
	double label_h = 34 * k;
	double bowl_w = fmin(w * 0.78, 64 * k), bowl_h = 18 * k;
	double bowl_y = y + h - label_h - bowl_h;   /* the bowl's rim */
	double top = y + 6 * k;
	double full = bowl_y - top - 8 * k;
	full = full < 20 * k ? 20 * k : full > 170 * k ? 170 * k : full;
	double frac = 1.0;
	if (S.lit) {
		frac = 1.0 - incense_secs() / (S.conf.incense_min * 60.0);
		frac = frac < 0.06 ? 0.06 : frac;
	}
	double len = full * frac;
	double tip = bowl_y + 2 * k - len;
	/* the stick, standing in the ash */
	cairo_rectangle(cr, cx - 1.6 * k, tip, 3.2 * k, len);
	cairo_set_source_rgb(cr, 0.44, 0.47, 0.29);
	cairo_fill(cr);
	if (S.lit) {
		/* ash at its tip, the ember at the very end: no glow, a dull red */
		cairo_rectangle(cr, cx - 1.6 * k, tip, 3.2 * k, 5 * k);
		cairo_set_source_rgb(cr, 0.60, 0.58, 0.55);
		cairo_fill(cr);
		cairo_arc(cr, cx, tip + 5 * k, 1.6 * k, 0, 2 * M_PI);
		cairo_set_source_rgb(cr, 0.70, 0.27, 0.15);
		cairo_fill(cr);
		/* a thread of smoke, standing still */
		cairo_move_to(cr, cx, tip - 1);
		cairo_curve_to(cr, cx + 6 * k, tip - 14 * k, cx - 6 * k, tip - 24 * k, cx + 2 * k, tip - 38 * k);
		cairo_set_source_rgba(cr, 0.85, 0.85, 0.82, 0.16);
		cairo_set_line_width(cr, 1.1 * k);
		cairo_stroke(cr);
	}
	/* the bowl: dark glaze, a bed of ash in it */
	cairo_save(cr);
	cairo_translate(cr, cx, bowl_y);
	cairo_scale(cr, bowl_w / 2, bowl_h);
	cairo_arc(cr, 0, 0, 1, 0, M_PI);
	cairo_restore(cr);
	cairo_close_path(cr);
	cairo_set_source_rgb(cr, 0.20, 0.18, 0.17);
	cairo_fill(cr);
	cairo_save(cr);
	cairo_translate(cr, cx, bowl_y);
	cairo_scale(cr, bowl_w / 2, 3.2 * k);
	cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
	cairo_restore(cr);
	cairo_set_source_rgb(cr, 0.52, 0.50, 0.47);
	cairo_fill(cr);
	/* what it says, under it */
	char a[48], b[48];
	if (S.lit) {
		snprintf(a, sizeof a, "%ld min", incense_secs() / 60);
		snprintf(b, sizeof b, "of %d \xc2\xb7 quiet", S.conf.incense_min);
	} else {
		snprintf(a, sizeof a, "focus");
		snprintf(b, sizeof b, "click to light");
	}
	rgb(cr, th->brass, 1.05, S.lit ? 0.95 : 0.8);
	text(cr, DESK_FONT_ENGRAVE, a, 13.5 * k, true, cx, y + h - label_h + 3 * k, w, 1);
	rgb(cr, th->brass, 0.95, 0.6);
	text(cr, DESK_FONT_UI, b, 11.5 * k, false, cx, y + h - label_h + 19 * k, w, 1);
}

static void cabinet_paint(cairo_t *cr, const struct tile_station *st, double ox, double oy,
	bool bay_empty)
{
	const struct desk_theme *th = desk_theme_now();
	double k = st->portrait ? st->side.w / 1050.0 : st->side.h / 1000.0;
	k = k < 0.9 ? 0.9 : k > 1.35 ? 1.35 : k;
	double sx = st->side.x - ox, sy = st->side.y - oy, sw = st->side.w, sh = st->side.h;
	shadow(cr, sx, sy, sw, sh, 7, CAB_PAD);
	lacquer(cr, sx, sy, sw, sh, 7, 1.0);
	/* the bay, sunk into it */
	double bx = st->bay.x - ox, by = st->bay.y - oy, bw = st->bay.w, bh = st->bay.h;
	rounded(cr, bx - 1, by - 1, bw + 2, bh + 2, 3);
	rgb(cr, th->lacquer, 0.45, 1);
	cairo_fill(cr);
	cairo_pattern_t *p = cairo_pattern_create_linear(0, by, 0, by + 6 * k);
	cairo_pattern_add_color_stop_rgba(p, 0, 0, 0, 0, 0.45);
	cairo_pattern_add_color_stop_rgba(p, 1, 0, 0, 0, 0);
	cairo_rectangle(cr, bx, by, bw, 6 * k);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	if (bay_empty) {
		rgb(cr, th->brass, 1.0, 0.30);
		text(cr, DESK_FONT_DISPLAY, "\xe7\xab\xaf\xe6\x9c\xab", 30 * k, false, bx + bw / 2,
			by + bh / 2 - 34 * k, bw - 20, 1);
		rgb(cr, th->brass, 1.0, 0.45);
		text(cr, DESK_FONT_UI, "a terminal comes here \xc2\xb7 Super+T", 12 * k, false, bx + bw / 2,
			by + bh / 2 + 8 * k, bw - 20, 1);
	}
	/* the tray: a drawer front along the foot of it */
	double tx = st->tray.x - ox, ty = st->tray.y - oy, tw = st->tray.w, tht = st->tray.h;
	double lip = st->bay.x - st->side.x;
	double fx = tx + lip, fy = ty, fw = tw - 2 * lip, fh = tht - lip;
	rounded(cr, fx, fy, fw, fh, 4);
	rgb(cr, th->lacquer, 1.25, 1);
	cairo_fill(cr);
	rounded(cr, fx + 0.5, fy + 0.5, fw - 1, fh - 1, 4);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.5);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	cairo_move_to(cr, fx + 4, fy + 1.5);
	cairo_line_to(cr, fx + fw - 4, fy + 1.5);
	cairo_set_source_rgba(cr, 1, 0.95, 0.85, 0.06);
	cairo_stroke(cr);
	double m = 12 * k;
	double cy = fy + m;
	{
		double ph = 28 * k;
		plate_paint(cr, fx + m, cy, fw - 2 * m, ph, k);
		cy += ph + 12 * k;
	}
	double bottom = fy + fh - m;
	double right = fx + fw - m;
	S.incense_hit = (struct wlr_box){ 0, 0, 0, 0 };
	if (S.conf.incense) {
		double iw = 92 * k;
		incense_paint(cr, right - iw, cy, iw, bottom - cy, k);
		S.incense_hit = (struct wlr_box){ (int)(right - iw + ox), (int)(cy + oy), (int)iw,
			(int)(bottom - cy) };
		/* a hairline between it and the strips */
		cairo_move_to(cr, right - iw - 6 * k + 0.5, cy + 4 * k);
		cairo_line_to(cr, right - iw - 6 * k + 0.5, bottom - 4 * k);
		rgb(cr, th->brass, 1, 0.16);
		cairo_set_line_width(cr, 1);
		cairo_stroke(cr);
		right -= iw + 14 * k;
	}
	if (!S.conf.strips) {
		return;
	}
	/* the strips: a heading, then a row each (in columns where the tray is wide) */
	rgb(cr, th->brass, 1.0, 0.75);
	char head[64];
	snprintf(head, sizeof head, "\xe4\xbb\x95\xe4\xba\x8b  \xc2\xb7  #%s", S.conf.tag);
	text(cr, DESK_FONT_ENGRAVE, head, 12 * k, true, fx + m, cy, right - fx - m, 0);
	cy += 21 * k;
	double rowh = 30 * k, gap = 6 * k;
	double aw = right - (fx + m);
	int cols = aw > 640 * k ? (int)(aw / (320 * k)) : 1;
	cols = cols < 1 ? 1 : cols > 3 ? 3 : cols;
	int rows = (int)((bottom - cy + gap) / (rowh + gap));
	rows = rows < 1 ? 1 : rows;
	int cap = rows * cols;
	double colw = (aw - (cols - 1) * 10 * k) / cols;
	if (S.nstrips == 0) {
		strip_paint(cr, fx + m, cy, colw, rowh, TZ_CREAM, 7, "tag a tanzaku #work to keep it here", k, 0.55);
		rgb(cr, th->brass, 1.0, 0.5);
		if (rows > 1) {
			text(cr, DESK_FONT_UI, "Super+Shift+N writes one", 10.5 * k, false, fx + m + 2,
				cy + rowh + gap, colw, 0);
		}
		return;
	}
	int total = S.nstrips + S.more;
	int show = total > cap ? cap - 1 : S.nstrips;
	show = show > S.nstrips ? S.nstrips : show;
	for (int i = 0; i < show; i++) {
		int c = i / rows, r = i % rows;
		strip_paint(cr, fx + m + c * (colw + 10 * k), cy + r * (rowh + gap), colw, rowh,
			S.strip_dye[i], S.strip_id[i], S.strip_text[i], k, 1.0);
	}
	if (show < total) {
		int c = show / rows, r = show % rows;
		char more[32];
		snprintf(more, sizeof more, "+ %d more", total - show);
		rgb(cr, th->brass, 1.0, 0.6);
		text(cr, DESK_FONT_UI, more, 11 * k, false, fx + m + c * (colw + 10 * k) + 4,
			cy + r * (rowh + gap) + (rowh - 14 * k) / 2, colw, 0);
	}
}

static void cabinet_hide(void)
{
	if (S.tree && S.shown) {
		wlr_scene_node_set_enabled(&S.tree->node, false);
	}
	S.shown = false;
	S.sig[0] = '\0';
}

/* drawn again if what it shows has changed: asked every frame, and nothing is drawn then */
static void cabinet_update(struct desk_server *server)
{
	struct wlr_output *out = NULL;
	struct tile_station st;
	bool seen = S.active && S.editor && alive(server, S.editor)
		&& view_is(S.editor, &desk_thing_workstation) && view_on_desk(S.editor)
		&& desk_station_area(server, S.ws, &out, &st);
	if (!seen) {
		cabinet_hide();
		return;
	}
	bool bay_empty = true;
	for (struct desk_toplevel *v = view_next(server, NULL); v; v = view_next(server, v)) {
		if (v != S.editor && view_stack(v) == S.ws && view_on_desk(v) && view_screen(v) == out
				&& !view_dialog_like(v)) {
			bay_empty = false;
			break;
		}
	}
	long minute = S.lit ? incense_secs() / 60 : -1;
	char sig[512];
	snprintf(sig, sizeof sig, "%p %d,%d,%d,%d %d,%d,%d,%d %u %u %u %ld %d %d%d%d%d %d", (void *)out,
		st.side.x, st.side.y, st.side.w, st.side.h, st.bay.x, st.bay.y, st.bay.w, st.bay.h,
		desk_theme_gen(), S.plate_gen, S.strips_gen, minute, bay_empty, S.conf.strips,
		S.conf.incense, S.conf.status, S.lit, S.conf.incense_min);
	if (S.shown && !strcmp(sig, S.sig)) {
		return;
	}
	struct wlr_scene_tree *parent = desk_on_desk(server);
	bool low = !parent;
	parent = parent ? parent : desk_windows(server);
	if (S.tree && S.tree->node.parent != parent) {
		wlr_scene_node_destroy(&S.tree->node);
		S.tree = NULL;
		S.buf = NULL;
	}
	if (!S.tree) {
		S.tree = wlr_scene_tree_create(parent);
		if (!S.tree) {
			return;
		}
	}
	if (low) {
		wlr_scene_node_lower_to_bottom(&S.tree->node);
	}
	snprintf(S.sig, sizeof S.sig, "%s", sig);
	S.st = st;
	int bw = st.side.w + 2 * CAB_PAD, bh = st.side.h + 2 * CAB_PAD;
	struct desk_buf *b = buf_create(bw, bh);
	double ox = st.side.x - CAB_PAD, oy = st.side.y - CAB_PAD;
	cabinet_paint(b->cr, &st, ox, oy, bay_empty);
	scene_put(&S.buf, S.tree, b, (int)ox, (int)oy, NULL);
	wlr_scene_node_set_enabled(&S.tree->node, true);
	S.shown = true;
	wlr_log(WLR_DEBUG, "workstation: the cabinet drawn, %dx%d", bw, bh);
	server_schedule_frames(server);
}

/* ---- every frame, every second ---- */

static void conf_changed(struct desk_server *server)
{
	editor_class_refresh();
	if (S.active && !ws_conf_active(&S.conf)) {
		station_leave(server, true, false);
		S.left = false;
	}
	/* every window of the editor asked again: on, off, another editor */
	for (struct desk_toplevel *v = view_next(server, NULL); v; v = view_next(server, v)) {
		if (v == S.editor || view_is(v, &desk_thing_workstation)
				|| ws_editor_matches(S.conf.editor, S.also_class, view_program_id(v))) {
			reconsider(v);
		}
	}
	if (S.editor && !alive(server, S.editor)) {
		S.editor = NULL;
	}
	if (ws_conf_active(&S.conf) && S.conf.auto_enter && !S.active && !S.left) {
		struct desk_toplevel *v = editor_running(server);
		if (v) {
			station_enter_view(server, v, false);
		}
	}
}

static void ws_tick(struct desk_server *server)
{
	S.server = server;
	if (!S.conf_ever || memcmp(&S.conf, &S.conf_applied, sizeof S.conf)) {
		S.conf_ever = true;
		S.conf_applied = S.conf;
		conf_changed(server);
	}
	if (S.active && S.editor && alive(server, S.editor)) {
		/* sent to another stack: the workstation goes with it, the old stack as it was */
		int at = view_stack(S.editor);
		if (at != S.ws && at >= 1 && at <= 10 && view_is(S.editor, &desk_thing_workstation)) {
			wlr_log(WLR_INFO, "workstation: the editor to stack %d: the workstation with it", at);
			station_enter_view(server, S.editor, false);
		}
		/* the layout changed away from it by hand (layout next): out, as it is now */
		int lay;
		double rat;
		desk_stack_raw(server, S.ws, &lay, &rat);
		if (lay != TILE_LAYOUT_WORKSTATION + 1) {
			wlr_log(WLR_INFO, "workstation: stack %d laid out otherwise by hand: out", S.ws);
			S.prev_lay = lay;
			S.prev_rat = rat;
			station_leave(server, false, false);
		}
	}
	cabinet_update(server);
}

static void ws_say(struct desk_server *server)
{
	S.server = server;
	if (S.lit && incense_secs() >= S.conf.incense_min * 60L) {
		incense_set(false);   /* burnt down */
	}
	if (!S.active || !S.editor || !alive(server, S.editor)) {
		return;
	}
	if (S.conf.status) {
		project_refresh(server, false);
		branch_refresh();
		if (S.shown) {
			git_poll(server);
		}
	}
	if (S.conf.strips) {
		strips_refresh(false);
	}
	terminal_find(server);
	cabinet_update(server);
}

static bool ws_hand_down(struct desk_server *server, uint32_t button)
{
	if (!S.shown || button != BTN_LEFT || !S.conf.incense || desk_busy(server)) {
		return false;
	}
	struct wlr_cursor *c = desk_cursor(server);
	struct wlr_box h = S.incense_hit;
	if (h.width <= 0 || c->x < h.x || c->y < h.y || c->x >= h.x + h.width || c->y >= h.y + h.height
			|| desk_window_at(server, c->x, c->y)) {
		return false;
	}
	incense_set(!S.lit);
	cabinet_update(server);
	return true;
}

static void ws_screen_changed(struct desk_server *server)
{
	S.sig[0] = '\0';
	cabinet_update(server);
}

static void ws_quitting(struct desk_server *server)
{
	(void)server;
	if (S.git_pid > 0) {
		kill(-S.git_pid, SIGKILL);
		kill(S.git_pid, SIGKILL);
		git_done(true);
	}
}

/* ---- desk-ctl do workstation ... ---- */

static void box_out(FILE *out, const char *name, struct tile_box b)
{
	fprintf(out, "%s %d %d %d %d\n", name, b.x, b.y, b.w, b.h);
}

static bool ws_ctl(struct desk_server *server, const char *args, FILE *out)
{
	S.server = server;
	char verb[24] = "", rest[64] = "";
	sscanf(args, "%23s %63s", verb, rest);
	if (!strcmp(verb, "enter") || !strcmp(verb, "leave") || !strcmp(verb, "toggle") || !verb[0]) {
		if (!desk_station_act(server, verb)) {
			fprintf(out, "error: no workstation (editor = ... and workstation = on in shell.conf)\n");
			return true;
		}
		fprintf(out, "ok\n");
		return true;
	}
	if (!strcmp(verb, "incense")) {
		incense_set(!strcmp(rest, "on") || !strcmp(rest, "light") || (!rest[0] && !S.lit));
		cabinet_update(server);
		fprintf(out, "ok\n");
		return true;
	}
	if (!strcmp(verb, "refresh")) {
		project_refresh(server, true);
		branch_refresh();
		strips_refresh(true);
		S.git_at = 0;
		git_poll(server);
		cabinet_update(server);
		fprintf(out, "ok\n");
		return true;
	}
	if (!strcmp(verb, "status")) {
		bool ed = S.editor && alive(server, S.editor);
		fprintf(out, "editor_set %s\n", S.conf.editor[0] ? S.conf.editor : "none");
		fprintf(out, "on %s\n", ws_conf_active(&S.conf) ? "yes" : "no");
		fprintf(out, "active %s\n", S.active ? "yes" : "no");
		fprintf(out, "stack %d\n", S.active ? S.ws : 0);
		fprintf(out, "editor %s\n", ed ? view_title(S.editor) : "-");
		fprintf(out, "cased %s\n", ed && view_is(S.editor, &desk_thing_workstation) ? "yes" : "no");
		fprintf(out, "terminal %s\n", S.term_view && alive(server, S.term_view) ? view_title(S.term_view) : "-");
		fprintf(out, "project %s\n", S.project[0] ? S.project : "-");
		fprintf(out, "branch %s\n", S.branch[0] ? S.branch : "-");
		fprintf(out, "dirty %s\n", S.dirty < 0 ? "unknown" : S.dirty ? "yes" : "no");
		fprintf(out, "strips %d\n", S.nstrips + S.more);
		for (int i = 0; i < S.nstrips; i++) {
			fprintf(out, "strip %s\n", S.strip_text[i]);
		}
		fprintf(out, "incense %s %ld\n", S.lit ? "lit" : "out", incense_secs());
		fprintf(out, "hushed %s\n", desk_station_hushed() ? "yes" : "no");
		fprintf(out, "cabinet %s\n", S.shown ? "shown" : "hidden");
		if (S.shown) {
			box_out(out, "side", S.st.side);
			box_out(out, "bay", S.st.bay);
			box_out(out, "tray", S.st.tray);
			box_out(out, "editor_tile", S.st.editor);
			fprintf(out, "incense_at %d %d %d %d\n", S.incense_hit.x, S.incense_hit.y,
				S.incense_hit.width, S.incense_hit.height);
		}
		fprintf(out, "ok\n");
		return true;
	}
	fprintf(out, "error: workstation is enter, leave, toggle, incense [on|off], refresh or status\n");
	return true;
}

/* ---- shell.conf ---- */

/* (what changed is seen in ws_tick, against what it last went by) */
void desk_station_conf_reset(void)
{
	ws_conf_defaults(&S.conf);
}

bool desk_station_conf_key(const char *key, const char *val, char *why, size_t whyn)
{
	return ws_conf_key(&S.conf, key, val, why, whyn);
}

const struct desk_thing desk_thing_workstation = {
	.name = "workstation",
	.claims = ws_claims,
	.by_title = true,
	.no = THING_NO_FOLD | THING_NO_CORNER | THING_NO_CRUMPLE | THING_NO_CREASES | THING_NO_SHADOW,
	.frame_always = true,
	.tiles = true,
	.inset_l = CASE_INSET, .inset_t = CASE_INSET, .inset_r = CASE_INSET, .inset_b = CASE_INSET,
	.pad = CASE_PAD,
	.put_down = ws_put_down,
	.paint = case_paint,
	.forget = ws_forget,
	.hand_down = ws_hand_down,
	.tick = ws_tick,
	.say = ws_say,
	.screen_changed = ws_screen_changed,
	.quitting = ws_quitting,
	.ctl_word = "workstation",
	.ctl = ws_ctl,
};

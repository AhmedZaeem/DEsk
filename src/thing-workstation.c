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
#include "desk.h"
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
#include <pthread.h>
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
#define CASE_PAD 2          /* (its shadow is the carcass's well) */
#define GIT_EVERY_S 5.0     /* the plate's git status, while it is seen */
#define GIT_GIVE_UP_S 10.0
#define STRIPS_EVERY_S 3.0  /* the tanzaku file looked at */
#define STRIPS_MAX 12

static struct {
	struct ws_conf conf, conf_applied;
	bool conf_ever;
	char also_class[96];         /* the editor's desktop file's StartupWMClass */
	char editor_name[128];       /* and its Name */
	bool trusted_said;           /* (that git is not asked: said once, not every poll) */
	char git_bin[WS_PATH];       /* git, by its absolute path, as the trust check found it */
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
	pid_t term_pid;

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
	struct wlr_box niche;
	double k;
	long minute_drawn;
	int tray_want;
	struct wlr_scene_buffer *incense_buf;
	struct wl_event_source *smoke_timer;
	struct wlr_scene_rect *veil[4];
	struct wlr_scene_buffer *doors[2];
	double doors_at;
	bool entering_anim;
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
	S.editor_name[0] = '\0';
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
	if (app && app->name[0]) {
		snprintf(S.editor_name, sizeof S.editor_name, "%s", app->name);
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
	if (view == S.term_view && S.term_pid > 0 && view_pid(view) == S.term_pid) {
		return 1;   /* (the pid as well: another window may come where a closed one was) */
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
	if (S.term_view && (!alive(server, S.term_view) || view_pid(S.term_view) != S.term_pid)) {
		S.term_view = NULL;
		S.term_pid = 0;
	}
	for (struct desk_toplevel *v = view_next(server, NULL); v; v = view_next(server, v)) {
		if (!S.active || view_stack(v) != S.ws || v == S.editor) {
			continue;
		}
		pid_t p = view_pid(v);
		if (!S.term_view && S.term_sid > 0 && p > 0 && getsid(p) == S.term_sid) {
			S.term_view = v;
			S.term_pid = p;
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
/* ---- the trust check, on a thread of its own ----
 *
 * ws_git_trusted lists every config with `git config`: a few processes, each given up to 2 s.
 * That is not done on the desk's own loop. A thread does it, every poll (nothing is kept from one
 * poll to the next: a repository cloned again or unpacked at the same path is looked at afresh),
 * and says so through a pipe; `git status` is started the moment it says yes. Between the check
 * and git reading the same files there is that moment, a few milliseconds: a repository being
 * rewritten in exactly that moment by someone who can already write in it is outside what this
 * guards against (they could as well run their program themselves). */

struct trust_job {
	char root[WS_PATH], home[WS_PATH], projects[WS_PATH];
	char git[WS_PATH], path[1024];   /* (found on the desk's thread: the worker reads no environment) */
	bool trusted;
	int fd;   /* written to when done */
};

static pthread_t g_trust_thread;
static bool g_trust_running;
static int g_trust_pipe[2] = { -1, -1 };
static struct wl_event_source *g_trust_src;
static struct trust_job g_job;

static void git_spawn(struct desk_server *server, double now);

static void *trust_main(void *data)
{
	struct trust_job *j = data;
	j->trusted = ws_git_trusted_with(j->root, j->home, j->projects, j->git, j->path);
	char c = 1;
	while (write(j->fd, &c, 1) < 0 && errno == EINTR) {
		;
	}
	return NULL;
}

static int trust_done(int fd, uint32_t mask, void *data)
{
	(void)mask;
	(void)data;
	char c[8];
	while (read(fd, c, sizeof c) > 0) {
		;
	}
	if (!g_trust_running) {
		return 0;
	}
	pthread_join(g_trust_thread, NULL);
	g_trust_running = false;
	/* (the project may have changed meanwhile: then this answer is for another) */
	if (strcmp(g_job.root, S.root)) {
		return 0;
	}
	if (!g_job.trusted) {
		if (!S.trusted_said) {
			wlr_log(WLR_INFO, "workstation: git not asked about %s: its config or attributes are not "
				"plain, or it is outside home and workstation_projects", S.root);
			S.trusted_said = true;
		}
		if (S.dirty != -1) {
			S.dirty = -1;
			S.ahead = S.behind = 0;
			S.plate_gen++;
			server_schedule_frames(S.server);
		}
		return 0;
	}
	S.trusted_said = false;
	if (S.server && S.git_pid <= 0) {
		git_spawn(S.server, monotonic_sec());
	}
	return 0;
}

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
	if (!S.root[0] || g_trust_running || now - S.git_at < GIT_EVERY_S) {
		return;
	}
	S.git_at = now;
	if (g_trust_pipe[0] < 0) {
		if (pipe2(g_trust_pipe, O_CLOEXEC | O_NONBLOCK) != 0) {
			return;
		}
		g_trust_src = wl_event_loop_add_fd(wl_display_get_event_loop(desk_display(server)), g_trust_pipe[0],
			WL_EVENT_READABLE, trust_done, NULL);
	}
	snprintf(g_job.root, sizeof g_job.root, "%s", S.root);
	snprintf(g_job.home, sizeof g_job.home, "%s", home_dir());
	snprintf(g_job.projects, sizeof g_job.projects, "%s", S.conf.projects);
	const char *path = getenv("PATH");
	snprintf(g_job.path, sizeof g_job.path, "%s", path && path[0] ? path : "/usr/local/bin:/usr/bin:/bin");
	if (!ws_find_program("git", g_job.path, g_job.git, sizeof g_job.git)) {
		return;   /* (no git: nothing to ask) */
	}
	snprintf(S.git_bin, sizeof S.git_bin, "%s", g_job.git);
	g_job.fd = g_trust_pipe[1];
	g_job.trusted = false;
	if (pthread_create(&g_trust_thread, NULL, trust_main, &g_job) == 0) {
		g_trust_running = true;
	}
}

/* `git status` itself, the trust check having said yes just now */
static void git_spawn(struct desk_server *server, double now)
{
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
	int e = S.git_bin[0] == '/' ? posix_spawn(&pid, S.git_bin, &fa, &at, argv, envp) : ENOENT;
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
	if (!view_is(v, &desk_thing_workstation)) {
		struct desk_toplevel *was = S.editor;
		S.editor = NULL;   /* (so that this one may be claimed) */
		S.entering = true;
		reconsider(v);
		S.entering = false;
		if (!view_is(v, &desk_thing_workstation)) {
			S.editor = was;
			wlr_log(WLR_INFO, "workstation: %s is not the editor's main window", view_title(v));
			return;
		}
	}
	S.editor = v;   /* (only once it is the one in the case) */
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
	if (!S.active) {
		S.entering_anim = true;   /* (the doors open as the cabinet first shows) */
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

/* ---- the materials: lacquer, keyaki, hinoki, brass ---- */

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

static unsigned rnd(unsigned *s)
{
	*s = *s * 1103515245u + 12345u;
	return (*s >> 16) & 0x7fff;
}

static double rndf(unsigned *s)
{
	return rnd(s) / 32767.0;
}

/* black urushi: light falling slowly down it, a lip of light along the top edge */
static void lacquer(cairo_t *cr, double x, double y, double w, double h, double r, double lift)
{
	const struct desk_theme *th = desk_theme_now();
	struct desk_rgb l = th->lacquer;
	cairo_pattern_t *p = cairo_pattern_create_linear(0, y, 0, y + h);
	cairo_pattern_add_color_stop_rgb(p, 0, fmin(1, l.r * 1.45 * lift + 0.014),
		fmin(1, l.g * 1.38 * lift + 0.011), fmin(1, l.b * 1.35 * lift + 0.010));
	cairo_pattern_add_color_stop_rgb(p, 1, l.r * 0.82 * lift, l.g * 0.82 * lift, l.b * 0.82 * lift);
	rounded(cr, x, y, w, h, r);
	cairo_set_source(cr, p);
	cairo_fill_preserve(cr);
	cairo_pattern_destroy(p);
	/* its sheen: a broad soft band of light across it, as a lamp is seen in urushi */
	cairo_pattern_t *sh = cairo_pattern_create_linear(x, y, x + w * 0.6 + h * 0.4, y + h);
	cairo_pattern_add_color_stop_rgba(sh, 0.0, 1, 0.92, 0.8, 0);
	cairo_pattern_add_color_stop_rgba(sh, 0.28, 1, 0.92, 0.8, 0.055 * lift);
	cairo_pattern_add_color_stop_rgba(sh, 0.42, 1, 0.92, 0.8, 0.012);
	cairo_pattern_add_color_stop_rgba(sh, 1.0, 1, 0.92, 0.8, 0);
	cairo_set_source(cr, sh);
	cairo_fill(cr);
	cairo_pattern_destroy(sh);
}

/* a raised edge: light along the top and left, dark along the bottom and right */
static void bevel(cairo_t *cr, double x, double y, double w, double h, bool raised, double a)
{
	cairo_set_line_width(cr, 1);
	cairo_move_to(cr, x + 0.5, y + h - 0.5);
	cairo_line_to(cr, x + 0.5, y + 0.5);
	cairo_line_to(cr, x + w - 0.5, y + 0.5);
	cairo_set_source_rgba(cr, raised ? 1 : 0, raised ? 0.94 : 0, raised ? 0.85 : 0, raised ? 0.10 * a : 0.55 * a);
	cairo_stroke(cr);
	cairo_move_to(cr, x + w - 0.5, y + 0.5);
	cairo_line_to(cr, x + w - 0.5, y + h - 0.5);
	cairo_line_to(cr, x + 0.5, y + h - 0.5);
	cairo_set_source_rgba(cr, raised ? 0 : 1, raised ? 0 : 0.94, raised ? 0 : 0.85, raised ? 0.55 * a : 0.08 * a);
	cairo_stroke(cr);
}

/* a sunken well: dark, a shadow falling in from its top and left edges */
static void wood(cairo_t *cr, double x, double y, double w, double h, double r, double g, double b,
	unsigned seed, bool across);

/* a sunken well; warm: its floor dark keyaki, its grain showing, not flat black */
static void well(cairo_t *cr, double x, double y, double w, double h, double depth, bool warm)
{
	const struct desk_theme *th = desk_theme_now();
	if (warm) {
		wood(cr, x, y, w, h, 0.24, 0.15, 0.085, (unsigned)(x * 7 + y), false);
	} else {
		cairo_rectangle(cr, x, y, w, h);
		rgb(cr, th->lacquer, 0.32, 1);
		cairo_fill(cr);
	}
	cairo_pattern_t *p = cairo_pattern_create_linear(0, y, 0, y + depth);
	cairo_pattern_add_color_stop_rgba(p, 0, 0, 0, 0, 0.6);
	cairo_pattern_add_color_stop_rgba(p, 1, 0, 0, 0, 0);
	cairo_rectangle(cr, x, y, w, depth);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	p = cairo_pattern_create_linear(x, 0, x + depth * 0.7, 0);
	cairo_pattern_add_color_stop_rgba(p, 0, 0, 0, 0, 0.4);
	cairo_pattern_add_color_stop_rgba(p, 1, 0, 0, 0, 0);
	cairo_rectangle(cr, x, y, depth * 0.7, h);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	bevel(cr, x - 1, y - 1, w + 2, h + 2, false, 1);
}

/* wood: a colour and its grain, lines along the board, each its own */
static void wood(cairo_t *cr, double x, double y, double w, double h, double r, double g, double b,
	unsigned seed, bool across)
{
	cairo_save(cr);
	cairo_rectangle(cr, x, y, w, h);
	cairo_clip(cr);
	cairo_pattern_t *p = across ? cairo_pattern_create_linear(0, y, 0, y + h)
		: cairo_pattern_create_linear(x, 0, x + w, 0);
	cairo_pattern_add_color_stop_rgb(p, 0, fmin(1, r * 1.08), fmin(1, g * 1.08), fmin(1, b * 1.08));
	cairo_pattern_add_color_stop_rgb(p, 1, r * 0.9, g * 0.9, b * 0.9);
	cairo_rectangle(cr, x, y, w, h);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	unsigned s = seed * 2654435761u + 7u;
	double len = across ? w : h, breadth = across ? h : w;
	int lines = (int)(breadth / 2.2) + 2;
	cairo_set_line_width(cr, 0.8);
	for (int i = 0; i < lines; i++) {
		double at = rndf(&s) * breadth, wob = (rndf(&s) - 0.5) * 3.0, a = 0.05 + rndf(&s) * 0.09;
		cairo_set_source_rgba(cr, r * 0.55, g * 0.5, b * 0.45, a);
		if (across) {
			cairo_move_to(cr, x, y + at);
			cairo_curve_to(cr, x + len * 0.33, y + at + wob, x + len * 0.66, y + at - wob, x + len, y + at + wob * 0.5);
		} else {
			cairo_move_to(cr, x + at, y);
			cairo_curve_to(cr, x + at + wob, y + len * 0.33, x + at - wob, y + len * 0.66, x + at + wob * 0.5, y + len);
		}
		cairo_stroke(cr);
	}
	cairo_restore(cr);
}

static cairo_pattern_t *brass_pattern(double y, double h)
{
	struct desk_rgb b = desk_theme_now()->brass;
	cairo_pattern_t *p = cairo_pattern_create_linear(0, y, 0, y + h);
	cairo_pattern_add_color_stop_rgb(p, 0, fmin(1, b.r * 1.25), fmin(1, b.g * 1.22), fmin(1, b.b * 1.15));
	cairo_pattern_add_color_stop_rgb(p, 0.5, b.r, b.g, b.b);
	cairo_pattern_add_color_stop_rgb(p, 1, b.r * 0.7, b.g * 0.66, b.b * 0.6);
	return p;
}

static void rivet(cairo_t *cr, double x, double y, double r)
{
	struct desk_rgb b = desk_theme_now()->brass;
	cairo_arc(cr, x, y, r, 0, 2 * M_PI);
	cairo_set_source_rgb(cr, b.r * 0.5, b.g * 0.46, b.b * 0.4);
	cairo_fill(cr);
	cairo_arc(cr, x - r * 0.3, y - r * 0.3, r * 0.45, 0, 2 * M_PI);
	cairo_set_source_rgba(cr, 1, 0.95, 0.8, 0.45);
	cairo_fill(cr);
}

/* a kanagu: an L of brass on a corner (dx, dy: which way its arms go), two rivets */
static void kanagu(cairo_t *cr, double x, double y, int dx, int dy, double arm, double t)
{
	double x0 = dx > 0 ? x : x - arm, y0 = dy > 0 ? y : y - t;
	double x1 = dx > 0 ? x : x - t, y1 = dy > 0 ? y : y - arm;
	cairo_rectangle(cr, x0, y0, arm, t);
	cairo_rectangle(cr, x1, y1, t, arm);
	cairo_pattern_t *p = brass_pattern(fmin(y0, y1), arm);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	cairo_rectangle(cr, x0 + 0.5, y0 + 0.5, arm - 1, t - 1);
	cairo_rectangle(cr, x1 + 0.5, y1 + 0.5, t - 1, arm - 1);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	/* the light along its arms */
	cairo_rectangle(cr, x0 + 1, y0 + 1, arm - 2, t * 0.28);
	cairo_rectangle(cr, x1 + 1, y1 + 1, t * 0.28, arm - 2);
	cairo_set_source_rgba(cr, 1, 0.96, 0.82, 0.45);
	cairo_fill(cr);
	rivet(cr, dx > 0 ? x0 + arm - t * 0.6 : x0 + t * 0.6, y0 + t / 2, t * 0.24);
	rivet(cr, x1 + t / 2, dy > 0 ? y1 + arm - t * 0.6 : y1 + t * 0.6, t * 0.24);
	rivet(cr, dx > 0 ? x1 + t / 2 : x1 + t / 2, dy > 0 ? y0 + t / 2 : y0 + t / 2, t * 0.24);
}

/* the editor's own frame: a bezel of hinoki, mitred, its grain along each side, in the
 * carcass's well; a line of brass inside it, brighter while the editor has the keys */
static void case_paint(cairo_t *cr, struct desk_toplevel *view, double x, double y, double w,
	double h, const char *title, bool focused, bool resting)
{
	(void)view;
	(void)title;
	(void)resting;
	const struct desk_theme *th = desk_theme_now();
	double i = CASE_INSET;
	const double hr = 0.80, hg = 0.67, hb = 0.48;   /* hinoki, oiled */
	struct { double x0, y0, x1, y1, x2, y2, x3, y3; bool across; } SIDE[4] = {
		{ x, y, x + w, y, x + w - i, y + i, x + i, y + i, true },
		{ x, y + h, x + w, y + h, x + w - i, y + h - i, x + i, y + h - i, true },
		{ x, y, x + i, y + i, x + i, y + h - i, x, y + h, false },
		{ x + w, y, x + w - i, y + i, x + w - i, y + h - i, x + w, y + h, false },
	};
	for (int k = 0; k < 4; k++) {
		cairo_save(cr);
		cairo_move_to(cr, SIDE[k].x0, SIDE[k].y0);
		cairo_line_to(cr, SIDE[k].x1, SIDE[k].y1);
		cairo_line_to(cr, SIDE[k].x2, SIDE[k].y2);
		cairo_line_to(cr, SIDE[k].x3, SIDE[k].y3);
		cairo_close_path(cr);
		cairo_clip(cr);
		double lift = k == 0 ? 1.06 : k == 2 ? 1.0 : 0.86;   /* lit from above and the left */
		wood(cr, x, y, w, h, hr * lift, hg * lift, hb * lift, 31u + (unsigned)k, SIDE[k].across);
		cairo_restore(cr);
	}
	/* the mitres, and the edges */
	cairo_set_line_width(cr, 1);
	cairo_set_source_rgba(cr, 0.25, 0.16, 0.08, 0.45);
	cairo_move_to(cr, x, y);
	cairo_line_to(cr, x + i, y + i);
	cairo_move_to(cr, x + w, y);
	cairo_line_to(cr, x + w - i, y + i);
	cairo_move_to(cr, x, y + h);
	cairo_line_to(cr, x + i, y + h - i);
	cairo_move_to(cr, x + w, y + h);
	cairo_line_to(cr, x + w - i, y + h - i);
	cairo_stroke(cr);
	bevel(cr, x, y, w, h, true, 1.6);
	cairo_rectangle(cr, x + i - 1.5, y + i - 1.5, w - 2 * i + 3, h - 2 * i + 3);
	rgb(cr, th->brass, focused ? 1.2 : 0.85, focused ? 0.95 : 0.45);
	cairo_set_line_width(cr, focused ? 1.5 : 1);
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

/* ---- the carcass: one chōba-dansu round the editor and the side cabinet ---- */

#define CARCASS_PAD 18      /* its shadow, its feet, and the nameboard over its top */
#define ENTER_S 0.22        /* the doors opening as it comes */
#define SMOKE_MS 250        /* the smoke, four times a second while the incense burns */

/* text set with pango in font f (family: NULL for the desk's choice), px high, from x (align
 * 0 left, 1 centre, 2 right) with its top at y, cut short with … at maxw: its width */
static double text_in(cairo_t *cr, enum desk_font f, const char *family, const char *t, double px,
	bool bold, double x, double y, double maxw, int align)
{
	PangoLayout *l = pango_cairo_create_layout(cr);
	cairo_font_options_t *fo = cairo_font_options_create();
	cairo_font_options_set_hint_style(fo, CAIRO_HINT_STYLE_SLIGHT);
	cairo_font_options_set_antialias(fo, CAIRO_ANTIALIAS_GRAY);
	pango_cairo_context_set_font_options(pango_layout_get_context(l), fo);
	cairo_font_options_destroy(fo);
	PangoFontDescription *d = pango_font_description_new();
	pango_font_description_set_family(d, family && family[0] ? family : desk_font_family(f, t));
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

static double text(cairo_t *cr, enum desk_font f, const char *t, double px, bool bold, double x,
	double y, double maxw, int align)
{
	return text_in(cr, f, NULL, t, px, bold, x, y, maxw, align);
}

static double text_width(enum desk_font f, const char *family, const char *t, double px, bool bold)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
	cairo_t *cr = cairo_create(s);
	PangoLayout *l = pango_cairo_create_layout(cr);
	PangoFontDescription *d = pango_font_description_new();
	pango_font_description_set_family(d, family && family[0] ? family : desk_font_family(f, t));
	pango_font_description_set_weight(d, bold ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_NORMAL);
	pango_font_description_set_absolute_size(d, px * PANGO_SCALE);
	pango_layout_set_font_description(l, d);
	pango_font_description_free(d);
	pango_layout_set_text(l, t, -1);
	int tw, tht;
	pango_layout_get_pixel_size(l, &tw, &tht);
	g_object_unref(l);
	cairo_destroy(cr);
	cairo_surface_destroy(s);
	return tw;
}

/* cut into a face: its light lower lip first, then the cut itself */
static double carved(cairo_t *cr, enum desk_font f, const char *family, const char *t, double px,
	bool bold, double x, double y, double maxw, int align, double ir, double ig, double ib, double lip)
{
	cairo_set_source_rgba(cr, 1, 0.94, 0.82, lip);
	text_in(cr, f, family, t, px, bold, x, y + 1, maxw, align);
	cairo_set_source_rgb(cr, ir, ig, ib);
	return text_in(cr, f, family, t, px, bold, x, y, maxw, align);
}

static const char *mono_family(void)
{
	static char mono[96];
	static bool have;
	if (!have) {
		char cjk[96];
		desk_term_fonts(mono, sizeof mono, cjk, sizeof cjk);
		have = true;
		if (!mono[0]) {
			snprintf(mono, sizeof mono, "monospace");
		}
	}
	return mono;
}

/* a ring pull, hanging from a round plate (warabite) */
static void pull(cairo_t *cr, double x, double y, double k)
{
	/* its plate, a rounded lozenge, and the ring hanging from two ears */
	cairo_pattern_t *p = brass_pattern(y - 7 * k, 26 * k);
	rounded(cr, x - 9 * k, y - 6 * k, 18 * k, 9 * k, 4 * k);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	rounded(cr, x - 9 * k + 0.5, y - 6 * k + 0.5, 18 * k - 1, 9 * k - 1, 4 * k);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.4);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	cairo_arc(cr, x, y + 2 * k, 8.5 * k, M_PI * 0.05, M_PI * 0.95);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.45);
	cairo_set_line_width(cr, 3.4 * k);
	cairo_stroke(cr);
	cairo_arc(cr, x, y + 1 * k, 8.5 * k, M_PI * 0.05, M_PI * 0.95);
	cairo_set_source(cr, p);
	cairo_set_line_width(cr, 2.6 * k);
	cairo_stroke(cr);
	cairo_arc(cr, x, y + 1 * k, 8.5 * k, M_PI * 0.35, M_PI * 0.65);
	cairo_set_source_rgba(cr, 1, 0.96, 0.82, 0.6);
	cairo_set_line_width(cr, 1 * k);
	cairo_stroke(cr);
	cairo_pattern_destroy(p);
	rivet(cr, x - 5 * k, y - 1.5 * k, 1.5 * k);
	rivet(cr, x + 5 * k, y - 1.5 * k, 1.5 * k);
}

/* a drawer front, raised out of the carcass */
static void drawer(cairo_t *cr, double x, double y, double w, double h, double k, bool pulls)
{
	cairo_rectangle(cr, x - 1, y - 1, w + 2, h + 2);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.55);
	cairo_fill(cr);
	wood(cr, x, y, w, h, 0.50, 0.32, 0.18, (unsigned)(x + y), true);
	bevel(cr, x, y, w, h, true, 1.6);
	if (pulls) {
		pull(cr, x + 15 * k, y + h / 2 - 3 * k, k);
		pull(cr, x + w - 15 * k, y + h / 2 - 3 * k, k);
	}
}

/* a red wax seal, pressed: changes not yet committed */
static void wax_seal(cairo_t *cr, double cx, double cy, double r)
{
	const struct desk_theme *th = desk_theme_now();
	unsigned s = 977u;
	cairo_new_path(cr);
	for (int i = 0; i <= 18; i++) {
		double a = i * 2 * M_PI / 18, rr = r * (0.9 + rndf(&s) * 0.16);
		if (i == 0) {
			cairo_move_to(cr, cx + rr * cos(a), cy + rr * sin(a));
		} else {
			cairo_line_to(cr, cx + rr * cos(a), cy + rr * sin(a));
		}
	}
	cairo_close_path(cr);
	cairo_pattern_t *p = cairo_pattern_create_radial(cx - r * 0.3, cy - r * 0.35, r * 0.1, cx, cy, r);
	cairo_pattern_add_color_stop_rgb(p, 0, fmin(1, th->accent.r * 1.15 + 0.08), th->accent.g * 0.9 + 0.04,
		th->accent.b * 0.9 + 0.03);
	cairo_pattern_add_color_stop_rgb(p, 1, th->accent.r * 0.55, th->accent.g * 0.4, th->accent.b * 0.4);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	cairo_arc(cr, cx, cy, r * 0.56, 0, 2 * M_PI);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.28);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	cairo_arc(cr, cx, cy + 0.8, r * 0.56, M_PI * 0.15, M_PI * 0.85);
	cairo_set_source_rgba(cr, 1, 0.85, 0.75, 0.25);
	cairo_stroke(cr);
}

/* a small engraved triangle, point up or down, and a number by it: its width */
static double ab_mark(cairo_t *cr, double x, double cy, bool up, int n, double k, struct desk_rgb ink)
{
	double s = 4.2 * k;
	cairo_move_to(cr, x, cy + (up ? s * 0.6 : -s * 0.6));
	cairo_line_to(cr, x + s, cy + (up ? s * 0.6 : -s * 0.6));
	cairo_line_to(cr, x + s / 2, cy + (up ? -s * 0.6 : s * 0.6));
	cairo_close_path(cr);
	rgb(cr, ink, 1, 0.85);
	cairo_fill(cr);
	char num[16];
	snprintf(num, sizeof num, "%d", n);
	double px = 12.5 * k;
	return s + 3 * k + carved(cr, DESK_FONT_PRINT, mono_family(), num, px, true, x + s + 3 * k,
		cy - px * 0.66, 0, 0, ink.r, ink.g, ink.b, 0.3) + 8 * k;
}

/* the brass plate: the editor and the project cut in serif, the branch in the terminal's
 * mono, a red wax seal for changes, marks for ahead and behind */
static void plate_paint(cairo_t *cr, double x, double y, double w, double h, double k)
{
	const struct desk_theme *th = desk_theme_now();
	cairo_pattern_t *p = brass_pattern(y, h);
	rounded(cr, x, y, w, h, 2 * k);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	/* a fine brushing along it */
	unsigned s = 41u;
	cairo_set_line_width(cr, 0.6);
	for (int i = 0; i < (int)(h / 1.6); i++) {
		double yy = y + 1.5 + rndf(&s) * (h - 3);
		cairo_move_to(cr, x + 2, yy);
		cairo_line_to(cr, x + w - 2, yy);
		cairo_set_source_rgba(cr, rndf(&s) > 0.5 ? 1 : 0, 0.9, 0.7, 0.04);
		cairo_stroke(cr);
	}
	rounded(cr, x + 0.5, y + 0.5, w - 1, h - 1, 2 * k);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.4);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	rivet(cr, x + 6 * k, y + h / 2, 1.8 * k);
	rivet(cr, x + w - 6 * k, y + h / 2, 1.8 * k);
	struct desk_rgb ink = { th->lacquer.r * 0.9, th->lacquer.g * 0.9, th->lacquer.b * 0.9 };
	double px = 14.5 * k, ty = y + (h - px * 1.32) / 2;
	double right = x + w - 14 * k;
	if (S.conf.status && S.dirty == 1) {
		wax_seal(cr, right - 8 * k, y + h / 2, 9.5 * k);
		right -= 24 * k;
	} else if (S.conf.status && S.dirty == 0) {
		/* clean: an empty ring cut where the seal would be */
		cairo_arc(cr, right - 8 * k, y + h / 2, 5 * k, 0, 2 * M_PI);
		rgb(cr, ink, 1, 0.55);
		cairo_set_line_width(cr, 1.2 * k);
		cairo_stroke(cr);
		right -= 22 * k;
	}
	if (S.conf.status && S.branch[0]) {
		double bw = fmin(text_width(DESK_FONT_PRINT, mono_family(), S.branch, px * 0.92, true), w * 0.4);
		carved(cr, DESK_FONT_PRINT, mono_family(), S.branch, px * 0.92, true, right, ty + 1, w * 0.4, 2,
			ink.r, ink.g, ink.b, 0.35);
		right -= bw + 12 * k;
		if (S.ahead > 0 || S.behind > 0) {
			double aw = 0, ax = right;
			/* (measured by drawing once off to the side: two small marks) */
			aw = (S.ahead > 0 ? 30 * k : 0) + (S.behind > 0 ? 30 * k : 0);
			ax = right - aw;
			if (S.ahead > 0) {
				ax += ab_mark(cr, ax, y + h / 2, true, S.ahead, k, ink);
			}
			if (S.behind > 0) {
				ab_mark(cr, ax, y + h / 2, false, S.behind, k, ink);
			}
			right -= aw + 6 * k;
		}
	}
	char left[WS_NAME + WS_PATH];
	const char *proj = S.project[0] ? strrchr(S.project, '/') : NULL;
	proj = proj ? proj + 1 : S.project;
	const char *label = S.editor_name[0] ? S.editor_name : ws_editor_label(S.conf.editor);
	if (S.conf.status && proj[0]) {
		snprintf(left, sizeof left, "%s  \xc2\xb7  %s", label, proj);
	} else {
		snprintf(left, sizeof left, "%s", label);
	}
	carved(cr, DESK_FONT_PRINT, NULL, left, px, true, x + 15 * k, ty, right - x - 25 * k, 0,
		ink.r, ink.g, ink.b, 0.35);
}

/* a strip of washi in a brass card holder: its fibres, its deckled end, written by hand */
static void strip_paint(cairo_t *cr, double x, double y, double w, double h, int dye, unsigned id,
	const char *t, double k)
{
	const struct tz_dye *d = tz_palette(dye >= 0 && dye < TZ_COLOURS ? dye : TZ_CREAM);
	unsigned s = id * 2654435761u + 12345u;
	double fx = x + 3 * k, fy = y + 2 * k, fw = w - 6 * k, fh = h - 3 * k;
	/* the paper, its right end torn */
	cairo_move_to(cr, fx, fy);
	cairo_line_to(cr, fx + fw - 3 * k, fy);
	for (int i = 1; i < 6; i++) {
		cairo_line_to(cr, fx + fw - rndf(&s) * 2.6 * k, fy + fh * i / 6.0);
	}
	cairo_line_to(cr, fx + fw - 2 * k, fy + fh);
	cairo_line_to(cr, fx, fy + fh);
	cairo_close_path(cr);
	cairo_set_source_rgb(cr, d->paper[0], d->paper[1], d->paper[2]);
	cairo_fill_preserve(cr);
	cairo_save(cr);
	cairo_clip(cr);
	cairo_set_line_width(cr, 0.7);
	for (int i = 0; i < 9; i++) {
		double yy = fy + rndf(&s) * fh, xx = fx + rndf(&s) * fw * 0.8, ln = (0.2 + rndf(&s) * 0.4) * fw;
		cairo_move_to(cr, xx, yy);
		cairo_curve_to(cr, xx + ln * 0.3, yy + (rndf(&s) - 0.5) * 3, xx + ln * 0.7, yy + (rndf(&s) - 0.5) * 3,
			xx + ln, yy + (rndf(&s) - 0.5) * 2);
		cairo_set_source_rgba(cr, d->fibre[0], d->fibre[1], d->fibre[2], 0.35);
		cairo_stroke(cr);
	}
	cairo_restore(cr);
	cairo_new_path(cr);
	/* the holder: brass along its foot and up its two ends, open at the top */
	cairo_pattern_t *p = brass_pattern(y, h);
	double bt = 2.2 * k;
	cairo_rectangle(cr, x, y + h - bt, w, bt);
	cairo_rectangle(cr, x, y + h * 0.35, bt, h * 0.65);
	cairo_rectangle(cr, x + w - bt, y + h * 0.35, bt, h * 0.65);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	rivet(cr, x + bt / 2, y + h * 0.35 + 2.5 * k, 1.1 * k);
	rivet(cr, x + w - bt / 2, y + h * 0.35 + 2.5 * k, 1.1 * k);
	double px = 16 * k;
	cairo_set_source_rgb(cr, d->ink[0], d->ink[1], d->ink[2]);
	text(cr, DESK_FONT_HAND, t[0] ? t : "…", px, false, fx + 9 * k, fy + (fh - px * 1.35) / 2, fw - 16 * k, 0);
}

/* where the tray's parts go, for a cabinet; and how tall it wants to be */
struct tray_geo {
	double k;
	struct { double x, y, w, h; } plate_d, strips_d, niche;
	int cols, rows, show;
	double colw, rowh, gap, sx, sy;
	int want;   /* its height, all of it showing */
};

static double station_k(const struct tile_station *st)
{
	double k = st->portrait ? st->carcass.w / 1060.0 : st->carcass.h / 1030.0;
	return k < 0.95 ? 0.95 : k > 1.35 ? 1.35 : k;
}

static void tray_geo(const struct tile_station *st, struct tray_geo *g)
{
	memset(g, 0, sizeof *g);
	double k = station_k(st);
	g->k = k;
	double lip = st->bay.x - st->side.x;
	double x = st->tray.x + lip, w = st->tray.w - 2 * lip, top = st->tray.y;
	double gap = 7 * k;
	double niche_w = S.conf.incense ? 100 * k : 0;
	double dw = w - (niche_w > 0 ? niche_w + gap : 0);
	double plate_h = 30 * k + 18 * k;
	g->plate_d.x = x;
	g->plate_d.y = top;
	g->plate_d.w = dw;
	g->plate_d.h = plate_h;
	double used = plate_h;
	g->rowh = 34 * k;
	g->gap = 6 * k;
	int total = S.nstrips + S.more;
	if (S.conf.strips && total > 0) {
		double inner_w = dw - 2 * 30 * k;
		g->cols = inner_w > 640 * k ? 2 : 1;
		int per = (total + g->cols - 1) / g->cols;
		int max_rows = 6;
		g->rows = per < max_rows ? per : max_rows;
		g->show = total <= g->rows * g->cols ? S.nstrips : g->rows * g->cols - 1;
		g->show = g->show > S.nstrips ? S.nstrips : g->show;
		g->colw = (inner_w - (g->cols - 1) * 12 * k) / g->cols;
		double sh = 26 * k + g->rows * (g->rowh + g->gap) + 8 * k;
		g->strips_d.x = x;
		g->strips_d.y = top + plate_h + gap;
		g->strips_d.w = dw;
		g->strips_d.h = sh;
		g->sx = x + 30 * k;
		g->sy = g->strips_d.y + 26 * k;
		used += gap + sh;
	}
	if (niche_w > 0) {
		used = used < 232 * k ? 232 * k : used;   /* (the incense, its bowl and its words) */
		g->niche.x = x + w - niche_w;
		g->niche.y = top;
		g->niche.w = niche_w;
		g->niche.h = st->tray.h - lip;
	}
	g->want = (int)ceil(used + lip);
}

static void carcass_paint(cairo_t *cr, const struct tile_station *st, double ox, double oy, bool bay_empty,
	const struct tray_geo *g)
{
	const struct desk_theme *th = desk_theme_now();
	double k = g->k;
	cairo_translate(cr, -ox, -oy);
	struct tile_box c = st->carcass;
	/* its shadow on the desk: soft all round, darkest where its feet stand */
	for (int i = 14; i >= 1; i--) {
		rounded(cr, c.x - i * 0.5, c.y + i * 0.4, c.w + i, c.h + i * 0.5, 6 + i);
		cairo_set_source_rgba(cr, 0, 0, 0, 0.022);
		cairo_fill(cr);
	}
	cairo_pattern_t *p = cairo_pattern_create_linear(0, c.y + c.h - 2, 0, c.y + c.h + 16);
	cairo_pattern_add_color_stop_rgba(p, 0, 0, 0, 0, 0.85);
	cairo_pattern_add_color_stop_rgba(p, 0.45, 0, 0, 0, 0.45);
	cairo_pattern_add_color_stop_rgba(p, 1, 0, 0, 0, 0);
	cairo_rectangle(cr, c.x + 4, c.y + c.h - 2, c.w - 8, 18);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
	/* its feet: short, at the ends and under the stile */
	double fw = 60 * k, fh = 10;
	double feet[3] = { c.x + 16 * k, c.x + c.w - 16 * k - fw,
		st->portrait ? -1 : (st->editor.x + st->editor.w + st->side.x) / 2.0 - fw / 2 };
	for (int i = 0; i < 3; i++) {
		if (feet[i] < 0) {
			continue;
		}
		cairo_move_to(cr, feet[i], c.y + c.h - 1);
		cairo_line_to(cr, feet[i] + fw, c.y + c.h - 1);
		cairo_line_to(cr, feet[i] + fw - 4 * k, c.y + c.h + fh);
		cairo_line_to(cr, feet[i] + 4 * k, c.y + c.h + fh);
		cairo_close_path(cr);
		cairo_set_source_rgb(cr, 0.26, 0.16, 0.09);   /* (keyaki, as the side's face) */
		cairo_fill_preserve(cr);
		cairo_set_source_rgba(cr, 1, 0.9, 0.75, 0.16);
		cairo_set_line_width(cr, 1);
		cairo_stroke(cr);
	}
	/* the carcass */
	lacquer(cr, c.x, c.y, c.w, c.h, 4, 1.0);
	/* the cornice: a rail stood out along the top, a groove under it */
	lacquer(cr, c.x, c.y, c.w, st->cornice, 4, 1.45);
	cairo_rectangle(cr, c.x + 2, c.y + st->cornice - 2, c.w - 4, 1);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.6);
	cairo_fill(cr);
	cairo_rectangle(cr, c.x + 2, c.y + st->cornice - 1, c.w - 4, 1);
	cairo_set_source_rgba(cr, 1, 0.94, 0.85, 0.05);
	cairo_fill(cr);
	cairo_rectangle(cr, c.x + 4, c.y + 1, c.w - 8, 1);
	cairo_set_source_rgba(cr, 1, 0.94, 0.85, 0.10);
	cairo_fill(cr);
	/* the plinth */
	double py = c.y + c.h - st->plinth;
	cairo_rectangle(cr, c.x + 1, py, c.w - 2, st->plinth - 1);
	rgb(cr, th->lacquer, 0.72, 1);
	cairo_fill(cr);
	cairo_rectangle(cr, c.x + 2, py, c.w - 4, 1);
	cairo_set_source_rgba(cr, 1, 0.94, 0.85, 0.07);
	cairo_fill(cr);
	/* the editor's well: it sits sunk in the carcass, framed in hinoki (its case) */
	struct tile_box e = st->editor;
	well(cr, e.x - 4, e.y - 4, e.w + 8, e.h + 8, 8 * k, false);
	/* the side cabinet: a panel raised in the carcass */
	struct tile_box s = st->side;
	/* (its face round the bay in a dark keyaki: warm, its grain upright) */
	wood(cr, s.x, s.y, s.w, s.h, 0.30, 0.19, 0.11, 13u, false);
	bevel(cr, s.x, s.y, s.w, s.h, true, 1.6);
	/* the bay: a compartment, its sliding doors drawn back into the lip on either side */
	struct tile_box b = st->bay;
	double lip = b.x - s.x;
	well(cr, b.x - 2, b.y - 2, b.w + 4, b.h + 4, 10 * k, true);
	double track_t = b.y - lip * 0.55, track_b = b.y + b.h + lip * 0.35;
	for (int side = 0; side < 2; side++) {
		double dx = side ? b.x + b.w + 2 : s.x + 3, dw = lip - 5;
		double dh = track_b - track_t - 2;
		wood(cr, dx, track_t + 2, dw, dh, 0.42, 0.26, 0.14, 50u + (unsigned)side, false);
		/* the leaf seen edge on behind the stile: its frame, and its kumiko */
		cairo_set_line_width(cr, 1.4);
		cairo_set_source_rgba(cr, 0.1, 0.05, 0.02, 0.6);
		cairo_rectangle(cr, dx + 2.5, track_t + 4.5, dw - 5, dh - 5);
		cairo_stroke(cr);
		cairo_set_line_width(cr, 1);
		cairo_move_to(cr, dx + dw / 2, track_t + 5);
		cairo_line_to(cr, dx + dw / 2, track_t + dh - 1);
		for (double yy = track_t + 2 + 26 * k; yy < track_t + dh - 8; yy += 26 * k) {
			cairo_move_to(cr, dx + 3, yy);
			cairo_line_to(cr, dx + dw - 3, yy);
		}
		cairo_set_source_rgba(cr, 0.1, 0.05, 0.02, 0.45);
		cairo_stroke(cr);
		bevel(cr, dx, track_t + 2, dw, dh, true, 1.4);
		/* its hikite, a round pull sunk in it */
		double hx = dx + dw / 2, hy = b.y + b.h / 2;
		cairo_arc(cr, hx, hy, fmin(dw * 0.32, 4 * k), 0, 2 * M_PI);
		cairo_set_source_rgba(cr, 0, 0, 0, 0.55);
		cairo_fill(cr);
		cairo_arc(cr, hx, hy, fmin(dw * 0.32, 4 * k), 0, 2 * M_PI);
		rgb(cr, th->brass, 1, 0.8);
		cairo_set_line_width(cr, 1);
		cairo_stroke(cr);
	}
	/* the doors' track along the top, brass */
	cairo_rectangle(cr, s.x + 3, track_t, s.w - 6, 2);
	rgb(cr, th->brass, 0.9, 0.8);
	cairo_fill(cr);
	if (bay_empty) {
		cairo_set_source_rgba(cr, th->brass.r, th->brass.g, th->brass.b, 0.32);
		text(cr, DESK_FONT_PRINT, "\xe7\xab\xaf\xe6\x9c\xab", 30 * k, false, b.x + b.w / 2,
			b.y + b.h / 2 - 36 * k, b.w - 20, 1);
		cairo_set_source_rgba(cr, th->brass.r, th->brass.g, th->brass.b, 0.55);
		text(cr, DESK_FONT_PRINT, "a terminal comes here \xc2\xb7 Super+T", 13 * k, false, b.x + b.w / 2,
			b.y + b.h / 2 + 8 * k, b.w - 20, 1);
	}
	/* the drawers */
	drawer(cr, g->plate_d.x, g->plate_d.y, g->plate_d.w, g->plate_d.h, k, true);
	plate_paint(cr, g->plate_d.x + 28 * k, g->plate_d.y + 9 * k, g->plate_d.w - 56 * k, 30 * k, k);
	if (g->strips_d.h > 0) {
		drawer(cr, g->strips_d.x, g->strips_d.y, g->strips_d.w, g->strips_d.h, k, true);
		char head[64];
		snprintf(head, sizeof head, "\xe4\xbb\x95\xe4\xba\x8b  \xc2\xb7  #%s", S.conf.tag);
		carved(cr, DESK_FONT_PRINT, NULL, head, 13 * k, true, g->sx, g->strips_d.y + 6 * k, g->strips_d.w,
			0, 0.14, 0.07, 0.03, 0.28);
		int total = S.nstrips + S.more;
		for (int i = 0; i < g->show; i++) {
			int col = i % g->cols, row = i / g->cols;   /* (across, then down: two columns even) */
			strip_paint(cr, g->sx + col * (g->colw + 12 * k), g->sy + row * (g->rowh + g->gap), g->colw,
				g->rowh, S.strip_dye[i], S.strip_id[i], S.strip_text[i], k);
		}
		if (g->show < total) {
			int col = g->show % g->cols, row = g->show / g->cols;
			char more[32];
			snprintf(more, sizeof more, "+ %d more in the box", total - g->show);
			cairo_set_source_rgba(cr, 0.14, 0.07, 0.03, 0.85);
			text(cr, DESK_FONT_PRINT, more, 13 * k, false, g->sx + col * (g->colw + 12 * k) + 6 * k,
				g->sy + row * (g->rowh + g->gap) + (g->rowh - 17 * k) / 2, g->colw, 0);
		}
	}
	/* the incense's niche: sunk, a shelf of hinoki at its foot (the stick is its own picture) */
	if (g->niche.w > 0) {
		well(cr, g->niche.x, g->niche.y, g->niche.w, g->niche.h, 12 * k, true);
		if (S.lit) {
			/* the lamp brought down onto it: a warm pool over the cabinet */
			double cx = g->niche.x + g->niche.w / 2, cy = g->niche.y + g->niche.h * 0.4;
			cairo_pattern_t *lp = cairo_pattern_create_radial(cx, cy, 10, cx, cy, s.h * 0.7);
			cairo_pattern_add_color_stop_rgba(lp, 0, 1, 0.74, 0.42, 0.22);
			cairo_pattern_add_color_stop_rgba(lp, 1, 1, 0.78, 0.5, 0);
			cairo_rectangle(cr, s.x, s.y, s.w, s.h);
			cairo_set_source(cr, lp);
			cairo_fill(cr);
			cairo_pattern_destroy(lp);
		}
	}
	/* brass on its corners */
	double arm = 38 * k, t = 10 * k;
	kanagu(cr, c.x, c.y, 1, 1, arm, t);
	kanagu(cr, c.x + c.w, c.y, -1, 1, arm, t);
	kanagu(cr, c.x, c.y + c.h, 1, -1, arm, t);
	kanagu(cr, c.x + c.w, c.y + c.h, -1, -1, arm, t);
	/* the nameboard: a board of keyaki on the cornice over the editor, the project cut in it */
	const char *proj = S.project[0] ? strrchr(S.project, '/') : NULL;
	proj = proj ? proj + 1 : S.project;
	const char *name = proj[0] ? proj : S.editor_name[0] ? S.editor_name : ws_editor_label(S.conf.editor);
	double bh = st->cornice - 6, npx = bh * 0.60;
	double tw = fmin(text_width(DESK_FONT_PRINT, NULL, name, npx, true), e.w * 0.5);
	double bw = fmax(tw + 64 * k, 150 * k);   /* (no wider than its name wants: clear of the desk's cord) */
	double bx = round(e.x + e.w / 2.0 - bw / 2), by = c.y + 3;   /* (in the cornice, all of it) */
	for (int i = 4; i >= 1; i--) {
		rounded(cr, bx - i * 0.5, by + i * 0.6, bw + i, bh + i * 0.3, 2 + i);
		cairo_set_source_rgba(cr, 0, 0, 0, 0.06);
		cairo_fill(cr);
	}
	wood(cr, bx, by, bw, bh, 0.66, 0.45, 0.26, 91u, true);
	bevel(cr, bx, by, bw, bh, true, 1.5);
	cairo_rectangle(cr, bx + 0.5, by + 0.5, bw - 1, bh - 1);
	cairo_set_source_rgba(cr, 0.1, 0.05, 0.02, 0.6);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	rivet(cr, bx + 9 * k, by + bh / 2, 2.2 * k);
	rivet(cr, bx + bw - 9 * k, by + bh / 2, 2.2 * k);
	carved(cr, DESK_FONT_PRINT, NULL, name, npx, true, bx + bw / 2, by + (bh - npx * 1.3) / 2, e.w * 0.5, 1,
		0.16, 0.08, 0.03, 0.30);
}

/* ---- the incense: a picture of its own over the niche, the only thing that moves ---- */

static bool still(void)
{
	return desk_gfx_level() == DESK_GFX_2D;
}

static void incense_paint(cairo_t *cr, double w, double h, double k, double phase)
{
	const struct desk_theme *th = desk_theme_now();
	double cx = w / 2;
	/* from the foot up: its words, the shelf, the bowl of ash, the holder, the stick, the smoke */
	double label_h = 44 * k, shelf = 7 * k;
	double shelf_y = h - label_h - shelf;
	double bowl_w = fmin(w * 0.82, 74 * k), bowl_h = 24 * k;
	double ash_y = shelf_y - bowl_h + 5 * k;     /* the ash's surface */
	double top = 44 * k;                          /* (smoke above this) */
	double full = ash_y - top;
	full = full < 24 * k ? 24 * k : full > 190 * k ? 190 * k : full;
	double frac = 1.0;
	if (S.lit) {
		frac = 1.0 - incense_secs() / (S.conf.incense_min * 60.0);
		frac = frac < 0.06 ? 0.06 : frac;
	}
	double len = full * frac, tip = ash_y - len;
	if (S.lit) {
		/* the lamp's warmth on the back of the niche, round the stick */
		cairo_pattern_t *wp = cairo_pattern_create_radial(cx, tip + len * 0.4, 4, cx, tip + len * 0.4, w);
		cairo_pattern_add_color_stop_rgba(wp, 0, 1, 0.7, 0.4, 0.16);
		cairo_pattern_add_color_stop_rgba(wp, 1, 1, 0.7, 0.4, 0);
		cairo_rectangle(cr, 0, 0, w, shelf_y);
		cairo_set_source(cr, wp);
		cairo_fill(cr);
		cairo_pattern_destroy(wp);
	} else {
		/* unlit: what is left of a stick burnt down lies by the bowl, a hint of what it does */
	}
	/* the stick, from its holder */
	cairo_rectangle(cr, cx - 1.8 * k, tip, 3.6 * k, len);
	cairo_set_source_rgb(cr, S.lit ? 0.47 : 0.40, S.lit ? 0.50 : 0.43, S.lit ? 0.30 : 0.27);
	cairo_fill(cr);
	cairo_rectangle(cr, cx - 1.8 * k, tip, 1.2 * k, len);
	cairo_set_source_rgba(cr, 1, 1, 0.9, 0.14);
	cairo_fill(cr);
	if (S.lit) {
		double ey = tip + 2.5 * k;
		cairo_rectangle(cr, cx - 1.8 * k, tip - 4 * k, 3.6 * k, 5 * k);
		cairo_set_source_rgb(cr, 0.66, 0.64, 0.6);
		cairo_fill(cr);
		cairo_pattern_t *gp = cairo_pattern_create_radial(cx, ey, 0, cx, ey, 15 * k);
		cairo_pattern_add_color_stop_rgba(gp, 0, 1, 0.62, 0.28, 0.9);
		cairo_pattern_add_color_stop_rgba(gp, 0.25, 1, 0.45, 0.15, 0.45);
		cairo_pattern_add_color_stop_rgba(gp, 1, 1, 0.35, 0.1, 0);
		cairo_arc(cr, cx, ey, 15 * k, 0, 2 * M_PI);
		cairo_set_source(cr, gp);
		cairo_fill(cr);
		cairo_pattern_destroy(gp);
		cairo_arc(cr, cx, ey, 2.4 * k, 0, 2 * M_PI);
		cairo_set_source_rgb(cr, 1, 0.82, 0.45);
		cairo_fill(cr);
		if (!still()) {
			double sy = tip - 5 * k, height = fmax(10 * k, fmin(80 * k, sy - 6 * k));
			for (int strand = 0; strand < 2; strand++) {
				cairo_new_path(cr);
				for (int i = 0; i <= 24; i++) {
					double f = i / 24.0, yy = sy - f * height;
					double xx = cx + sin(phase * (1.0 + strand * 0.4) + f * (5.0 + strand)) * f * (7 + strand * 3) * k;
					if (i == 0) {
						cairo_move_to(cr, xx, yy);
					} else {
						cairo_line_to(cr, xx, yy);
					}
				}
				cairo_pattern_t *sp = cairo_pattern_create_linear(0, sy, 0, sy - height);
				cairo_pattern_add_color_stop_rgba(sp, 0, 0.9, 0.89, 0.86, strand ? 0.16 : 0.32);
				cairo_pattern_add_color_stop_rgba(sp, 1, 0.9, 0.89, 0.86, 0);
				cairo_set_source(cr, sp);
				cairo_set_line_width(cr, (strand ? 1.8 : 1.2) * k);
				cairo_stroke(cr);
				cairo_pattern_destroy(sp);
			}
		}
	}
	/* the shelf, hinoki */
	wood(cr, 0, shelf_y, w, shelf, 0.8, 0.67, 0.48, 77u, true);
	bevel(cr, 0, shelf_y, w, shelf, true, 1.2);
	/* the bowl, dark bronze on three feet, its rim lit */
	double by0 = ash_y - 2 * k;
	cairo_save(cr);
	cairo_translate(cr, cx, by0);
	cairo_scale(cr, bowl_w / 2, shelf_y - by0 - 3 * k);
	cairo_arc(cr, 0, 0, 1, 0, M_PI);
	cairo_restore(cr);
	cairo_close_path(cr);
	cairo_pattern_t *bp = cairo_pattern_create_linear(cx - bowl_w / 2, 0, cx + bowl_w / 2, 0);
	cairo_pattern_add_color_stop_rgb(bp, 0, 0.26, 0.2, 0.14);
	cairo_pattern_add_color_stop_rgb(bp, 0.32, 0.50, 0.40, 0.27);
	cairo_pattern_add_color_stop_rgb(bp, 1, 0.14, 0.1, 0.07);
	cairo_set_source(cr, bp);
	cairo_fill(cr);
	cairo_pattern_destroy(bp);
	for (int f = -1; f <= 1; f++) {
		cairo_rectangle(cr, cx + f * bowl_w * 0.3 - 2.5 * k, shelf_y - 3.5 * k, 5 * k, 3.5 * k);
		cairo_set_source_rgb(cr, 0.16, 0.12, 0.08);
		cairo_fill(cr);
	}
	/* the ash, and the holder in it: a small brass flower the stick stands in */
	cairo_save(cr);
	cairo_translate(cr, cx, by0);
	cairo_scale(cr, bowl_w / 2, 4 * k);
	cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
	cairo_restore(cr);
	cairo_set_source_rgb(cr, 0.6, 0.58, 0.55);
	cairo_fill(cr);
	cairo_save(cr);
	cairo_translate(cr, cx, by0 + 0.5 * k);
	cairo_scale(cr, bowl_w / 2, 4 * k);
	cairo_arc(cr, 0, 0, 1, M_PI * 1.05, M_PI * 1.95);
	cairo_restore(cr);
	cairo_set_source_rgba(cr, 1, 0.9, 0.75, 0.3);
	cairo_set_line_width(cr, 1);
	cairo_stroke(cr);
	cairo_pattern_t *hp = brass_pattern(by0 - 4 * k, 8 * k);
	cairo_save(cr);
	cairo_translate(cr, cx, by0 - 1 * k);
	cairo_scale(cr, 7 * k, 3 * k);
	cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
	cairo_restore(cr);
	cairo_set_source(cr, hp);
	cairo_fill(cr);
	cairo_pattern_destroy(hp);
	/* its words, just under it */
	char a[48], b[48];
	if (S.lit) {
		long left = S.conf.incense_min - incense_secs() / 60;
		snprintf(a, sizeof a, "%ld min", incense_secs() / 60);
		snprintf(b, sizeof b, "%ld to go \xc2\xb7 quiet", left < 0 ? 0 : left);
	} else {
		snprintf(a, sizeof a, "focus");
		snprintf(b, sizeof b, "click to light");
	}
	double ly = shelf_y + shelf + 4 * k;
	cairo_set_source_rgba(cr, th->brass.r * 1.15, th->brass.g * 1.12, th->brass.b, S.lit ? 1 : 0.8);
	text(cr, DESK_FONT_PRINT, a, 15 * k, true, cx, ly, w - 6, 1);
	cairo_set_source_rgba(cr, th->brass.r, th->brass.g, th->brass.b, S.lit ? 0.8 : 0.6);
	text(cr, DESK_FONT_PRINT, b, 11.5 * k, false, cx, ly + 18 * k, w - 4, 1);
}

static void incense_draw(struct desk_server *server)
{
	if (!S.tree || S.niche.width <= 0) {
		if (S.incense_buf) {
			wlr_scene_node_set_enabled(&S.incense_buf->node, false);
		}
		return;
	}
	struct desk_buf *b = buf_create(S.niche.width, S.niche.height);
	incense_paint(b->cr, S.niche.width, S.niche.height, S.k, monotonic_sec() * 1.7);
	scene_put(&S.incense_buf, S.tree, b, S.niche.x, S.niche.y, NULL);
	wlr_scene_node_set_enabled(&S.incense_buf->node, true);
	wlr_scene_node_raise_to_top(&S.incense_buf->node);
	server_schedule_frames(server);
}

static int smoke_tick(void *data)
{
	(void)data;
	if (S.lit && S.shown && !still() && S.server) {
		incense_draw(S.server);
		wl_event_source_timer_update(S.smoke_timer, SMOKE_MS);
	}
	return 0;
}

static void smoke_arm(struct desk_server *server)
{
	if (!S.smoke_timer) {
		S.smoke_timer = wl_event_loop_add_timer(wl_display_get_event_loop(desk_display(server)),
			smoke_tick, NULL);
	}
	if (S.smoke_timer) {
		wl_event_source_timer_update(S.smoke_timer, S.lit && S.shown && !still() ? SMOKE_MS : 0);
	}
}

/* while it burns, the lamp is brought down onto the cabinet: the rest of the screen's desk
 * in a little more shadow (under the windows: only the desk) */
static void veil_set(struct desk_server *server, struct wlr_output *out)
{
	bool on = S.lit && S.shown && out;
	for (int i = 0; i < 4; i++) {
		if (!on) {
			if (S.veil[i]) {
				wlr_scene_node_set_enabled(&S.veil[i]->node, false);
			}
			continue;
		}
		if (!S.veil[i]) {
			const float c[4] = { 0.01f, 0.005f, 0, 0.45f };
			S.veil[i] = wlr_scene_rect_create(S.tree, 1, 1, c);
			if (!S.veil[i]) {
				continue;
			}
		}
		wlr_scene_node_set_enabled(&S.veil[i]->node, true);
	}
	if (!on) {
		return;
	}
	struct wlr_box sb;
	wlr_output_layout_get_box(desk_layout(server), out, &sb);
	struct tile_box c = S.st.carcass;
	struct wlr_box r[4] = {
		{ sb.x, sb.y, sb.width, c.y - sb.y },
		{ sb.x, c.y + c.h, sb.width, sb.y + sb.height - c.y - c.h },
		{ sb.x, c.y, c.x - sb.x, c.h },
		{ c.x + c.w, c.y, sb.x + sb.width - c.x - c.w, c.h },
	};
	for (int i = 0; i < 4; i++) {
		if (!S.veil[i]) {
			continue;
		}
		int w = r[i].width > 0 ? r[i].width : 0, h = r[i].height > 0 ? r[i].height : 0;
		wlr_scene_rect_set_size(S.veil[i], w, h);
		wlr_scene_node_set_position(&S.veil[i]->node, r[i].x, r[i].y);
		wlr_scene_node_lower_to_bottom(&S.veil[i]->node);
	}
}

/* ---- coming in: the bay's doors slide apart over what is in it, once, quickly ---- */

static void door_paint(cairo_t *cr, double w, double h, double k, bool right)
{
	wood(cr, 0, 0, w, h, 0.36, 0.22, 0.12, right ? 61u : 60u, false);
	/* kumiko: a light lattice over it */
	cairo_set_line_width(cr, 1.2 * k);
	cairo_set_source_rgba(cr, 0.12, 0.07, 0.03, 0.45);
	for (double x = w / 4; x < w - 2; x += w / 4) {
		cairo_move_to(cr, x, 6 * k);
		cairo_line_to(cr, x, h - 6 * k);
	}
	for (double y = h / 6; y < h - 2; y += h / 6) {
		cairo_move_to(cr, 6 * k, y);
		cairo_line_to(cr, w - 6 * k, y);
	}
	cairo_stroke(cr);
	bevel(cr, 0, 0, w, h, true, 1.5);
	double hx = right ? 14 * k : w - 14 * k;
	cairo_arc(cr, hx, h / 2, 5 * k, 0, 2 * M_PI);
	cairo_set_source_rgba(cr, 0, 0, 0, 0.6);
	cairo_fill(cr);
	cairo_arc(cr, hx, h / 2, 5 * k, 0, 2 * M_PI);
	rgb(cr, desk_theme_now()->brass, 1, 0.9);
	cairo_set_line_width(cr, 1.2);
	cairo_stroke(cr);
}

static void doors_begin(struct desk_server *server)
{
	if (still() || S.doors[0]) {
		return;
	}
	struct wlr_scene_tree *over = desk_over_all(server);
	if (!over) {
		return;
	}
	int hw = S.st.bay.w / 2 + 2, h = S.st.bay.h + 4;
	for (int i = 0; i < 2; i++) {
		struct desk_buf *b = buf_create(hw, h);
		door_paint(b->cr, hw, h, S.k, i == 1);
		scene_put(&S.doors[i], over, b, S.st.bay.x - 2 + i * (S.st.bay.w - hw + 4), S.st.bay.y - 2, NULL);
	}
	S.doors_at = monotonic_sec();
	server_schedule_frames(server);
}

static void doors_tick(struct desk_server *server)
{
	if (!S.doors[0]) {
		return;
	}
	double t = (monotonic_sec() - S.doors_at) / ENTER_S;
	if (t >= 1.0 || !S.shown) {
		for (int i = 0; i < 2; i++) {
			wlr_scene_node_destroy(&S.doors[i]->node);
			S.doors[i] = NULL;
		}
		if (S.buf) {
			wlr_scene_buffer_set_opacity(S.buf, 1.0f);
		}
		server_schedule_frames(server);
		return;
	}
	double e = 1.0 - pow(1.0 - t, 3.0);   /* out, quickly, then easing */
	int hw = S.st.bay.w / 2 + 2;
	int travel = hw;
	wlr_scene_node_set_position(&S.doors[0]->node, S.st.bay.x - 2 - (int)lround(travel * e), S.st.bay.y - 2);
	wlr_scene_node_set_position(&S.doors[1]->node, S.st.bay.x + S.st.bay.w - hw + 2 + (int)lround(travel * e),
		S.st.bay.y - 2);
	for (int i = 0; i < 2; i++) {
		wlr_scene_buffer_set_opacity(S.doors[i], (float)(1.0 - e * e));
	}
	if (S.buf) {
		wlr_scene_buffer_set_opacity(S.buf, (float)(0.35 + 0.65 * e));
	}
	server_schedule_frames(server);
}

/* ---- drawn when what it shows changes ---- */

static void cabinet_hide(void)
{
	if (S.tree && S.shown) {
		wlr_scene_node_set_enabled(&S.tree->node, false);
	}
	if (S.shown) {
		desk_tanzaku_put_by(false);
	}
	S.shown = false;
	S.sig[0] = '\0';
	if (S.smoke_timer) {
		wl_event_source_timer_update(S.smoke_timer, 0);
	}
}

/* asked every frame: nothing is drawn unless what it shows has changed */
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
	/* the tray as tall as what it holds: the tiling told, and laid out again */
	struct tray_geo g;
	tray_geo(&st, &g);
	if (g.want != S.tray_want) {
		S.tray_want = g.want;
		tile_station_tray_want(g.want);
		desk_tiling_again(server);
		desk_station_area(server, S.ws, &out, &st);
		tray_geo(&st, &g);
	}
	bool bay_empty = true;
	for (struct desk_toplevel *v = view_next(server, NULL); v; v = view_next(server, v)) {
		if (v != S.editor && view_stack(v) == S.ws && view_on_desk(v) && view_screen(v) == out
				&& !view_dialog_like(v)) {
			bay_empty = false;
			break;
		}
	}
	char sig[512];
	snprintf(sig, sizeof sig, "%p %d,%d,%d,%d %d,%d,%d,%d %d %u %u %u %d %d%d%d%d %d %s %s", (void *)out,
		st.carcass.x, st.carcass.y, st.carcass.w, st.carcass.h, st.side.x, st.side.y, st.tray.y, st.tray.h,
		st.editor.w, desk_theme_gen(), S.plate_gen, S.strips_gen, bay_empty, S.conf.strips,
		S.conf.incense, S.conf.status, S.lit, S.conf.incense_min, S.project, S.conf.editor);
	long minute = S.lit ? incense_secs() / 60 : -1;
	if (S.shown && !strcmp(sig, S.sig)) {
		if (minute != S.minute_drawn) {
			S.minute_drawn = minute;
			incense_draw(server);   /* (the stick shorter: its own picture alone) */
		}
		return;
	}
	struct wlr_scene_tree *parent = desk_on_desk(server);
	bool low = !parent;
	parent = parent ? parent : desk_windows(server);
	if (S.tree && S.tree->node.parent != parent) {
		wlr_scene_node_destroy(&S.tree->node);
		S.tree = NULL;
		S.buf = S.incense_buf = NULL;
		memset(S.veil, 0, sizeof S.veil);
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
	bool first = !S.shown;
	snprintf(S.sig, sizeof S.sig, "%s", sig);
	S.st = st;
	S.k = g.k;
	int bw = st.carcass.w + 2 * CARCASS_PAD, bh = st.carcass.h + 2 * CARCASS_PAD;
	struct desk_buf *b = buf_create(bw, bh);
	double ox = st.carcass.x - CARCASS_PAD, oy = st.carcass.y - CARCASS_PAD;
	carcass_paint(b->cr, &st, ox, oy, bay_empty, &g);
	scene_put(&S.buf, S.tree, b, (int)ox, (int)oy, NULL);
	S.niche = (struct wlr_box){ (int)g.niche.x, (int)g.niche.y, (int)g.niche.w, (int)g.niche.h };
	S.incense_hit = S.niche;
	S.minute_drawn = minute;
	wlr_scene_node_set_enabled(&S.tree->node, true);
	S.shown = true;
	incense_draw(server);
	veil_set(server, out);
	smoke_arm(server);
	desk_tanzaku_put_by(S.conf.strips);
	if (first && S.entering_anim) {
		S.entering_anim = false;
		doors_begin(server);
	}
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
	doors_tick(server);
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
	/* (the programs are read on a thread of their own: the editor's Name once they are) */
	static double name_at;
	if (!S.editor_name[0] && S.conf.editor[0] && monotonic_sec() - name_at > 5.0) {
		name_at = monotonic_sec();
		S.also_for[0] = '\0';
		editor_class_refresh();
		if (S.editor_name[0]) {
			S.plate_gen++;
		}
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
	bool detached = false;
	if (g_trust_running) {
		/* (a thread stuck on a network file system that has gone does not hold the desk's
		 * end: half a second, then it is let go; its job is static, so it may finish later) */
		struct timespec until;
		clock_gettime(CLOCK_REALTIME, &until);
		until.tv_nsec += 500000000L;
		if (until.tv_nsec >= 1000000000L) {
			until.tv_sec++;
			until.tv_nsec -= 1000000000L;
		}
		if (pthread_timedjoin_np(g_trust_thread, NULL, &until) != 0) {
			pthread_detach(g_trust_thread);
			detached = true;
		}
		g_trust_running = false;
	}
	if (g_trust_src) {
		wl_event_source_remove(g_trust_src);
		g_trust_src = NULL;
	}
	/* the result pipe closed -- but not under a thread let go, which may still write to it (a write
	 * with no reader would be a SIGPIPE): the desk is ending, and its ends go with it */
	if (!detached) {
		for (int i = 0; i < 2; i++) {
			if (g_trust_pipe[i] >= 0) {
				close(g_trust_pipe[i]);
				g_trust_pipe[i] = -1;
			}
		}
	}
	if (S.smoke_timer) {
		wl_event_source_remove(S.smoke_timer);
		S.smoke_timer = NULL;
	}
	if (S.git_pid > 0) {
		kill(-S.git_pid, SIGKILL);
		kill(S.git_pid, SIGKILL);
		git_done(true);
	}
}

/* ---- desk-ctl do workstation ... ---- */

/* a line of status: what a window calls itself, control characters and all, kept to one line */
static void line_out(FILE *out, const char *name, const char *v)
{
	fprintf(out, "%s ", name);
	for (const unsigned char *p = (const unsigned char *)(v ? v : "-"); *p; p++) {
		if (*p == '\\') {
			fputs("\\\\", out);
		} else if (*p == '\n') {
			fputs("\\n", out);
		} else if (*p < 0x20 || *p == 0x7f) {
			fprintf(out, "\\x%02x", *p);
		} else {
			fputc(*p, out);
		}
	}
	fputc('\n', out);
}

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
		int ago = 0;
		char what[16] = "";
		sscanf(rest, "%15s", what);
		sscanf(args, "%*s %*s %d", &ago);
		incense_set(!strcmp(what, "on") || !strcmp(what, "light") || (!what[0] && !S.lit));
		/* ("on MIN": lit that many minutes ago, to see it burnt down) */
		if (S.lit && ago > 0 && ago < S.conf.incense_min) {
			S.lit_at -= ago * 60.0;
			S.sig[0] = '\0';
		}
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
		line_out(out, "editor", ed ? view_title(S.editor) : "-");
		fprintf(out, "cased %s\n", ed && view_is(S.editor, &desk_thing_workstation) ? "yes" : "no");
		line_out(out, "terminal", S.term_view && alive(server, S.term_view) ? view_title(S.term_view) : "-");
		line_out(out, "project", S.project[0] ? S.project : "-");
		line_out(out, "branch", S.branch[0] ? S.branch : "-");
		fprintf(out, "dirty %s\n", S.dirty < 0 ? "unknown" : S.dirty ? "yes" : "no");
		fprintf(out, "ahead %d\nbehind %d\n", S.ahead, S.behind);
		fprintf(out, "strips %d\n", S.nstrips + S.more);
		for (int i = 0; i < S.nstrips; i++) {
			line_out(out, "strip", S.strip_text[i]);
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

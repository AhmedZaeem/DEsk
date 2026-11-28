/* rr/tiling: a bare test window for tests/redronin/headless.sh.
 *
 *   rr-tile-client TITLE [ssd] [app=APP_ID] ...
 *
 * Puts up one xdg toplevel (app_id rr-tile-client, or $RR_APP_ID: rr/workstation) filled with plain paper.
 * SIGUSR1 opens a second toplevel, titled TITLE + "dlg", with the first as
 * its parent -- as a file chooser or a Save As dialog comes up; it is its
 * own size (420x180) unless told one, and the next SIGUSR1, or the desk's
 * close, takes it down again as a dialog's OK does (rr/dialogs); SIGWINCH
 * puts up a dialog of that dialog, TITLE + "sub", and takes it down. SIGURG
 * puts up a menu (an xdg_popup, 200x150, at 40,40 of the first) and takes
 * it down on the next. SIGUSR2
 * takes the first one off the screen (a null buffer) and, on the next
 * SIGUSR2, puts the very same xdg_toplevel back up, as tray programs and
 * some clients do on minimise. SIGTERM ends it. Nothing else: no input, no
 * decorations asked for -- unless a second word, "ssd", asks the desk for its
 * own frame (xdg-decoration, server side), as foot does: the sheet's heading
 * is then the desk's, to be double clicked; and a third, "dark", fills it as
 * a dark terminal is, to see what is drawn over one. A word "dlg=WxH"
 * anywhere after the title gives the dialog that size of its own, and a word
 * "modal" makes the dialogs say they are modal (xdg-dialog-v1).
 *
 * SIGHUP asks for the whole screen (set_fullscreen), or to leave it when it
 * was last told it has it; SIGALRM the same with opened out
 * (set_maximized / unset_maximized) -- as F11 and a browser's maximise
 * button ask. A word "echo" anywhere after the title asks again, on every
 * configure that tells it something new, for the states it was told it
 * has, as Chromium does. SIGTTIN asks the desk to move it by the hand
 * (xdg_toplevel.move), SIGTTOU to pull its bottom right corner
 * (xdg_toplevel.resize), as a program with its own heading and edges does
 * when it is pressed on (Electron's, JetBrains'). A word "usermax" has a
 * press of a button on it ask to be opened out (or closed up), as a
 * program's own maximise button does. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "xdg-dialog-v1-client-protocol.h"

static struct zxdg_decoration_manager_v1 *deco_mgr;
static bool want_ssd;
static const char *app_id = "rr-tile-client";   /* rr/tile2: app=NAME gives it another */
static bool dark;   /* "dark" after "ssd": filled as a dark terminal is, not paper */

struct win {
	struct wl_surface *surface;
	struct xdg_surface *xs;
	struct xdg_toplevel *top;
	struct wl_buffer *buf;
	int w, h, want_w, want_h;
	bool configured, mapped, hidden;
	bool dialog, close_asked;   /* rr/dialogs: its own size; the desk asked it to go */
	struct xdg_popup *popup;
	struct zxdg_toplevel_decoration_v1 *deco;
	struct xdg_dialog_v1 *xdlg;   /* "modal": its dialogs say so (xdg-dialog-v1) */
	bool told_max, told_full;   /* what the last configure said it is */
	int seen_w, seen_h, seen_st;
};

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm_base;
static int sigpipe[2] = { -1, -1 };
static volatile sig_atomic_t got_usr1, got_usr2, got_term, got_hup, got_alrm, got_urg, got_ttin,
	got_ttou, got_winch;
static struct wl_seat *seat;
static bool user_max;   /* "usermax": a press on it asks for opened out, or closed up */
static struct xdg_toplevel *main_top;
static bool *main_told_max;
static bool echo_states;   /* "echo": asks again for what it is told it is */
static int dlg_w = 420, dlg_h = 180;   /* "dlg=WxH": the dialog's own size */
static bool want_modal;                /* "modal": the dialogs are modal (xdg-dialog-v1) */
static struct xdg_wm_dialog_v1 *dialog_mgr;

static void on_signal(int sig)
{
	if (sig == SIGUSR1) {
		got_usr1 = 1;
	} else if (sig == SIGUSR2) {
		got_usr2 = 1;
	} else if (sig == SIGHUP) {
		got_hup = 1;
	} else if (sig == SIGALRM) {
		got_alrm = 1;
	} else if (sig == SIGURG) {
		got_urg = 1;
	} else if (sig == SIGWINCH) {
		got_winch = 1;
	} else if (sig == SIGTTIN) {
		got_ttin = 1;
	} else if (sig == SIGTTOU) {
		got_ttou = 1;
	} else {
		got_term = 1;
	}
	int e = errno;
	if (write(sigpipe[1], "x", 1) < 0) {
		/* (the loop wakes on its next event anyway) */
	}
	errno = e;
}

static struct wl_buffer *paper(int w, int h, uint32_t argb)
{
	int stride = w * 4, size = stride * h;
	int fd = memfd_create("rr-tile-client", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, size) < 0) {
		return NULL;
	}
	uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) {
		close(fd);
		return NULL;
	}
	for (int i = 0; i < w * h; i++) {
		px[i] = argb;
	}
	munmap(px, size);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return b;
}

static void draw(struct win *v)
{
	int w = v->want_w > 0 ? v->want_w : v->dialog ? dlg_w : 480;
	int h = v->want_h > 0 ? v->want_h : v->dialog ? dlg_h : 320;
	if (v->popup) {
		w = 200;
		h = 150;
	}
	if (!v->buf || w != v->w || h != v->h) {
		if (v->buf) {
			wl_buffer_destroy(v->buf);
		}
		v->buf = paper(w, h, dark ? 0xff16161cu : 0xffeee6d3u);
		v->w = w;
		v->h = h;
	}
	wl_surface_attach(v->surface, v->buf, 0, 0);
	wl_surface_damage_buffer(v->surface, 0, 0, w, h);
	wl_surface_commit(v->surface);
	v->mapped = true;
}

static void xs_configure(void *data, struct xdg_surface *xs, uint32_t serial)
{
	struct win *v = data;
	xdg_surface_ack_configure(xs, serial);
	v->configured = true;
	if (!v->hidden) {
		draw(v);
	}
}

static const struct xdg_surface_listener xs_listener = { .configure = xs_configure };

static void top_configure(void *data, struct xdg_toplevel *t, int32_t w, int32_t h,
	struct wl_array *states)
{
	struct win *v = data;
	v->want_w = w;
	v->want_h = h;
	bool max = false, full = false;
	uint32_t *st;
	wl_array_for_each(st, states) {
		max = max || *st == XDG_TOPLEVEL_STATE_MAXIMIZED;
		full = full || *st == XDG_TOPLEVEL_STATE_FULLSCREEN;
	}
	v->told_max = max;
	v->told_full = full;
	int key = max + full * 2;
	if (echo_states && (w != v->seen_w || h != v->seen_h || key != v->seen_st)) {
		/* as Chromium: what it is told it is, asked for again (once for
		 * each new thing it is told, or it would ask for ever) */
		if (max) {
			xdg_toplevel_set_maximized(t);
		}
		if (full) {
			xdg_toplevel_set_fullscreen(t, NULL);
		}
	}
	v->seen_w = w;
	v->seen_h = h;
	v->seen_st = key;
}

static void top_close(void *data, struct xdg_toplevel *t)
{
	struct win *v = data;
	(void)t;
	if (v->dialog) {
		v->close_asked = true;   /* only the dialog goes, as OK or Esc does */
	} else {
		got_term = 1;
	}
}

static void win_down(struct win *v)
{
	if (v->popup) {
		xdg_popup_destroy(v->popup);
	}
	if (v->deco) {
		zxdg_toplevel_decoration_v1_destroy(v->deco);   /* (before its toplevel) */
	}
	if (v->xdlg) {
		xdg_dialog_v1_destroy(v->xdlg);
	}
	if (v->top) {
		xdg_toplevel_destroy(v->top);
	}
	xdg_surface_destroy(v->xs);
	wl_surface_destroy(v->surface);
	if (v->buf) {
		wl_buffer_destroy(v->buf);
	}
	memset(v, 0, sizeof *v);
}

static void popup_configure(void *data, struct xdg_popup *p, int32_t x, int32_t y, int32_t w, int32_t h)
{
	(void)data;
	(void)p;
	(void)x;
	(void)y;
	(void)w;
	(void)h;
}

static void popup_done(void *data, struct xdg_popup *p)
{
	(void)p;
	struct win *v = data;
	v->close_asked = true;
}

static void popup_repositioned(void *data, struct xdg_popup *p, uint32_t token)
{
	(void)data;
	(void)p;
	(void)token;
}

static const struct xdg_popup_listener popup_listener = {
	.configure = popup_configure,
	.popup_done = popup_done,
	.repositioned = popup_repositioned,
};

static void popup_up(struct win *v, struct win *parent)
{
	v->surface = wl_compositor_create_surface(compositor);
	v->xs = xdg_wm_base_get_xdg_surface(wm_base, v->surface);
	xdg_surface_add_listener(v->xs, &xs_listener, v);
	struct xdg_positioner *pos = xdg_wm_base_create_positioner(wm_base);
	xdg_positioner_set_size(pos, 200, 150);
	xdg_positioner_set_anchor_rect(pos, 40, 40, 1, 1);
	xdg_positioner_set_anchor(pos, XDG_POSITIONER_ANCHOR_TOP_LEFT);
	xdg_positioner_set_gravity(pos, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
	v->popup = xdg_surface_get_popup(v->xs, parent->xs, pos);
	xdg_positioner_destroy(pos);
	xdg_popup_add_listener(v->popup, &popup_listener, v);
	wl_surface_commit(v->surface);
}

static void top_bounds(void *data, struct xdg_toplevel *t, int32_t w, int32_t h)
{
	(void)data;
	(void)t;
	(void)w;
	(void)h;
}

static void top_caps(void *data, struct xdg_toplevel *t, struct wl_array *caps)
{
	(void)data;
	(void)t;
	(void)caps;
}

static const struct xdg_toplevel_listener top_listener = {
	.configure = top_configure,
	.close = top_close,
	.configure_bounds = top_bounds,
	.wm_capabilities = top_caps,
};

static void ping(void *data, struct xdg_wm_base *b, uint32_t serial)
{
	(void)data;
	xdg_wm_base_pong(b, serial);
}

static const struct xdg_wm_base_listener base_listener = { .ping = ping };

static void reg_global(void *data, struct wl_registry *r, uint32_t name, const char *iface,
	uint32_t version)
{
	(void)data;
	if (!strcmp(iface, wl_compositor_interface.name)) {
		compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	} else if (!strcmp(iface, wl_shm_interface.name)) {
		shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	} else if (!strcmp(iface, xdg_wm_base_interface.name)) {
		wm_base = wl_registry_bind(r, name, &xdg_wm_base_interface, version < 5 ? version : 5);
		xdg_wm_base_add_listener(wm_base, &base_listener, NULL);
	} else if (!strcmp(iface, wl_seat_interface.name) && !seat) {
		seat = wl_registry_bind(r, name, &wl_seat_interface, 1);
	} else if (!strcmp(iface, xdg_wm_dialog_v1_interface.name)) {
		dialog_mgr = wl_registry_bind(r, name, &xdg_wm_dialog_v1_interface, 1);
	} else if (!strcmp(iface, zxdg_decoration_manager_v1_interface.name)) {
		deco_mgr = wl_registry_bind(r, name, &zxdg_decoration_manager_v1_interface, 1);
	}
}

static void reg_remove(void *data, struct wl_registry *r, uint32_t name)
{
	(void)data;
	(void)r;
	(void)name;
}

static void p_enter(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s,
	wl_fixed_t x, wl_fixed_t y)
{
	(void)d; (void)p; (void)serial; (void)s; (void)x; (void)y;
}

static void p_leave(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s)
{
	(void)d; (void)p; (void)serial; (void)s;
}

static void p_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y)
{
	(void)d; (void)p; (void)t; (void)x; (void)y;
}

static void p_button(void *d, struct wl_pointer *p, uint32_t serial, uint32_t t, uint32_t button,
	uint32_t state)
{
	(void)d; (void)p; (void)serial; (void)t; (void)button;
	if (user_max && main_top && state == WL_POINTER_BUTTON_STATE_PRESSED) {
		if (*main_told_max) {
			xdg_toplevel_unset_maximized(main_top);
		} else {
			xdg_toplevel_set_maximized(main_top);
		}
	}
}

static void p_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t axis, wl_fixed_t v)
{
	(void)d; (void)p; (void)t; (void)axis; (void)v;
}

static const struct wl_pointer_listener pointer_listener = {
	.enter = p_enter, .leave = p_leave, .motion = p_motion, .button = p_button, .axis = p_axis,
};

static const struct wl_registry_listener reg_listener = { reg_global, reg_remove };

static void win_up(struct win *v, const char *title, struct win *parent)
{
	v->surface = wl_compositor_create_surface(compositor);
	v->xs = xdg_wm_base_get_xdg_surface(wm_base, v->surface);
	xdg_surface_add_listener(v->xs, &xs_listener, v);
	v->top = xdg_surface_get_toplevel(v->xs);
	xdg_toplevel_add_listener(v->top, &top_listener, v);
	xdg_toplevel_set_app_id(v->top, app_id);
	xdg_toplevel_set_title(v->top, title);
	if (parent) {
		xdg_toplevel_set_parent(v->top, parent->top);
		if (want_modal && dialog_mgr) {
			v->xdlg = xdg_wm_dialog_v1_get_xdg_dialog(dialog_mgr, v->top);
			xdg_dialog_v1_set_modal(v->xdlg);
		}
	}
	if (want_ssd && deco_mgr) {
		v->deco = zxdg_decoration_manager_v1_get_toplevel_decoration(deco_mgr, v->top);
		zxdg_toplevel_decoration_v1_set_mode(v->deco, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
	wl_surface_commit(v->surface);
}

int main(int argc, char **argv)
{
	const char *title = argc > 1 ? argv[1] : "tileclient";
	want_ssd = argc > 2 && !strcmp(argv[2], "ssd");
	dark = argc > 3 && !strcmp(argv[3], "dark");
	if (getenv("RR_APP_ID") && *getenv("RR_APP_ID")) {
		app_id = getenv("RR_APP_ID");   /* (rr/workstation's; app=NAME after it wins) */
	}
	for (int i = 2; i < argc; i++) {
		echo_states = echo_states || !strcmp(argv[i], "echo");
		if (!strncmp(argv[i], "app=", 4)) {
			app_id = argv[i] + 4;
		}
		if (!strncmp(argv[i], "dlg=", 4) && sscanf(argv[i] + 4, "%dx%d", &dlg_w, &dlg_h) != 2) {
			dlg_w = 420;
			dlg_h = 180;
		}
		user_max = user_max || !strcmp(argv[i], "usermax");
		want_modal = want_modal || !strcmp(argv[i], "modal");
	}
	struct wl_display *d = wl_display_connect(NULL);
	if (!d) {
		fprintf(stderr, "rr-tile-client: no Wayland display\n");
		return 1;
	}
	if (pipe2(sigpipe, O_CLOEXEC | O_NONBLOCK) < 0) {
		return 1;
	}
	struct sigaction sa = { 0 };
	sa.sa_handler = on_signal;
	sigaction(SIGUSR1, &sa, NULL);
	sigaction(SIGUSR2, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	sigaction(SIGALRM, &sa, NULL);
	sigaction(SIGURG, &sa, NULL);
	sigaction(SIGWINCH, &sa, NULL);
	sigaction(SIGTTIN, &sa, NULL);
	sigaction(SIGTTOU, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	struct wl_registry *reg = wl_display_get_registry(d);
	wl_registry_add_listener(reg, &reg_listener, NULL);
	wl_display_roundtrip(d);
	if (!compositor || !shm || !wm_base) {
		fprintf(stderr, "rr-tile-client: the compositor lacks wl_shm or xdg_wm_base\n");
		return 1;
	}
	struct win main_w = { 0 }, dlg = { 0 }, menu = { 0 }, sub = { 0 };
	win_up(&main_w, title, NULL);
	main_top = main_w.top;
	main_told_max = &main_w.told_max;
	if (user_max && seat) {
		wl_pointer_add_listener(wl_seat_get_pointer(seat), &pointer_listener, NULL);
	}
	char dlg_title[128];
	snprintf(dlg_title, sizeof dlg_title, "%sdlg", title);
	while (!got_term) {
		if (got_usr1) {
			got_usr1 = 0;
			if (!dlg.surface) {
				dlg.dialog = true;
				win_up(&dlg, dlg_title, &main_w);
			} else {
				if (sub.surface) {
					win_down(&sub);
				}
				win_down(&dlg);
			}
		}
		if (got_winch) {
			got_winch = 0;
			if (dlg.surface && !sub.surface) {
				char sub_title[136];
				snprintf(sub_title, sizeof sub_title, "%ssub", title);
				sub.dialog = true;
				win_up(&sub, sub_title, &dlg);
			} else if (sub.surface) {
				win_down(&sub);
			}
		}
		if (sub.surface && sub.close_asked) {
			win_down(&sub);
		}
		if (dlg.surface && dlg.close_asked) {
			if (sub.surface) {
				win_down(&sub);
			}
			win_down(&dlg);
		}
		if (got_urg) {
			got_urg = 0;
			if (!menu.surface && main_w.mapped) {
				popup_up(&menu, &main_w);
			} else if (menu.surface) {
				win_down(&menu);
			}
		}
		if (menu.surface && menu.close_asked) {
			win_down(&menu);
		}
		if (got_hup) {
			got_hup = 0;
			if (main_w.told_full) {
				xdg_toplevel_unset_fullscreen(main_w.top);
			} else {
				xdg_toplevel_set_fullscreen(main_w.top, NULL);
			}
		}
		if (got_ttin && seat) {
			xdg_toplevel_move(main_w.top, seat, 0);
		}
		if (got_ttou && seat) {
			xdg_toplevel_resize(main_w.top, seat, 0, XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_RIGHT);
		}
		got_ttin = got_ttou = 0;
		if (got_alrm) {
			got_alrm = 0;
			if (main_w.told_max) {
				xdg_toplevel_unset_maximized(main_w.top);
			} else {
				xdg_toplevel_set_maximized(main_w.top);
			}
		}
		if (got_usr2) {
			got_usr2 = 0;
			if (!main_w.hidden) {
				/* off the screen: a null buffer, the toplevel kept */
				main_w.hidden = true;
				main_w.mapped = false;
				wl_surface_attach(main_w.surface, NULL, 0, 0);
				wl_surface_commit(main_w.surface);
			} else {
				/* back: the first commit again, then a buffer on the configure */
				main_w.hidden = false;
				main_w.configured = false;
				/* (the unmap reset the toplevel's title and app_id) */
				xdg_toplevel_set_app_id(main_w.top, app_id);
				xdg_toplevel_set_title(main_w.top, title);
				wl_surface_commit(main_w.surface);
			}
		}
		wl_display_flush(d);
		struct pollfd p[2] = {
			{ wl_display_get_fd(d), POLLIN, 0 },
			{ sigpipe[0], POLLIN, 0 },
		};
		if (wl_display_prepare_read(d) != 0) {
			wl_display_dispatch_pending(d);
			continue;
		}
		if (poll(p, 2, -1) < 0 && errno != EINTR) {
			wl_display_cancel_read(d);
			break;
		}
		if (p[0].revents & POLLIN) {
			if (wl_display_read_events(d) < 0) {
				break;
			}
		} else {
			wl_display_cancel_read(d);
		}
		if (p[1].revents & POLLIN) {
			char c[16];
			while (read(sigpipe[0], c, sizeof c) > 0) {
			}
		}
		if (wl_display_dispatch_pending(d) < 0) {
			break;
		}
	}
	wl_display_disconnect(d);
	return 0;
}

/* rr/dialogs: a bare X11 test window, run under the desk's Xwayland.
 *
 *   rr-x11-dialog-client TITLE
 *
 * One 640x400 window (WM_CLASS rr-x11-client, or $RR_WM_CLASS; rr/perf2: $RR_X11_SIZE=WxH
 * another size, as Android Studio's 2548x1340). SIGUSR1 puts up a 400x160
 * dialog, TITLE + "dlg", transient for it (WM_TRANSIENT_FOR), of type
 * _NET_WM_WINDOW_TYPE_DIALOG and _NET_WM_STATE_MODAL -- as a "save
 * changes?" alert comes up -- and takes it down on the next SIGUSR1, or
 * when the desk asks it to go (WM_DELETE_WINDOW). SIGURG puts up an
 * override-redirect menu 200x150 at 40,40 of the window, and takes it down
 * on the next. SIGUSR2 goes round one reused dialog, TITLE + "re", as Java
 * reuses a JDialog's window: mapped modal, unmapped (its _NET_WM_STATE taken
 * off, as a withdrawn window's is), mapped again without the atom, unmapped.
 * SIGHUP asks for the whole screen, or to leave it, as an EWMH client does
 * (a _NET_WM_STATE client message to the root, _NET_WM_STATE_FULLSCREEN:
 * Chromium's F11, Android Studio's full screen mode; rr/fsfix).
 * SIGTERM ends it. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include <xcb/xcb_icccm.h>

static int sigpipe[2] = { -1, -1 };
static volatile sig_atomic_t got_usr1, got_usr2, got_urg, got_term, got_hup;

static void on_signal(int sig)
{
	if (sig == SIGUSR1) {
		got_usr1 = 1;
	} else if (sig == SIGUSR2) {
		got_usr2 = 1;
	} else if (sig == SIGURG) {
		got_urg = 1;
	} else if (sig == SIGHUP) {
		got_hup = 1;
	} else {
		got_term = 1;
	}
	int e = errno;
	if (write(sigpipe[1], "x", 1) < 0) {
	}
	errno = e;
}

static xcb_atom_t atom(xcb_connection_t *c, const char *name)
{
	xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c,
		xcb_intern_atom(c, 0, (uint16_t)strlen(name), name), NULL);
	xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
	free(r);
	return a;
}

static xcb_connection_t *c;
static xcb_screen_t *scr;
static xcb_atom_t a_protocols, a_delete, a_type, a_type_dialog, a_state, a_modal;

static xcb_window_t win_new(int x, int y, int w, int h, bool override, uint32_t px)
{
	xcb_window_t win = xcb_generate_id(c);
	uint32_t mask = XCB_CW_BACK_PIXEL | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK;
	uint32_t vals[] = { px, override, XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_STRUCTURE_NOTIFY };
	xcb_create_window(c, XCB_COPY_FROM_PARENT, win, scr->root, (int16_t)x, (int16_t)y,
		(uint16_t)w, (uint16_t)h, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, scr->root_visual, mask, vals);
	return win;
}

static void named(xcb_window_t w, const char *title)
{
	xcb_icccm_set_wm_name(c, w, XCB_ATOM_STRING, 8, (uint32_t)strlen(title), title);
	/* rr/workstation: $RR_WM_CLASS for both halves of it (jetbrains-studio) */
	const char *k = getenv("RR_WM_CLASS") ? getenv("RR_WM_CLASS") : "rr-x11-client";
	char cls[160];
	int n = snprintf(cls, sizeof cls, "%s%c%s", k, '\0', k);
	xcb_icccm_set_wm_class(c, w, (uint32_t)n + 1, cls);
	xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, a_protocols, XCB_ATOM_ATOM, 32, 1, &a_delete);
}

int main(int argc, char **argv)
{
	const char *title = argc > 1 ? argv[1] : "x11client";
	c = xcb_connect(NULL, NULL);
	if (!c || xcb_connection_has_error(c)) {
		fprintf(stderr, "rr-x11-dialog-client: no X display\n");
		return 1;
	}
	if (pipe2(sigpipe, O_CLOEXEC | O_NONBLOCK) < 0) {
		return 1;
	}
	struct sigaction sa = { 0 };
	sa.sa_handler = on_signal;
	sigaction(SIGUSR1, &sa, NULL);
	sigaction(SIGURG, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	sigaction(SIGUSR2, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	scr = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
	a_protocols = atom(c, "WM_PROTOCOLS");
	a_delete = atom(c, "WM_DELETE_WINDOW");
	a_type = atom(c, "_NET_WM_WINDOW_TYPE");
	a_type_dialog = atom(c, "_NET_WM_WINDOW_TYPE_DIALOG");
	a_state = atom(c, "_NET_WM_STATE");
	a_modal = atom(c, "_NET_WM_STATE_MODAL");
	xcb_atom_t a_full = atom(c, "_NET_WM_STATE_FULLSCREEN");
	bool full = false;
	int mw = 640, mh = 400;   /* rr/perf2 */
	if (getenv("RR_X11_SIZE") && (sscanf(getenv("RR_X11_SIZE"), "%dx%d", &mw, &mh) != 2
		|| mw < 1 || mh < 1 || mw > 8192 || mh > 8192)) {
		mw = 640;
		mh = 400;
	}
	xcb_window_t main_w = win_new(0, 0, mw, mh, false, 0xeee6d3), dlg = 0, menu = 0, re = 0;
	int re_step = 0;   /* 0 none, 1 up modal, 2 down, 3 up not modal (then 2 again) */
	named(main_w, title);
	xcb_map_window(c, main_w);
	xcb_flush(c);
	char dlg_title[128];
	snprintf(dlg_title, sizeof dlg_title, "%sdlg", title);
	while (!got_term) {
		if (got_usr1) {
			got_usr1 = 0;
			if (!dlg) {
				dlg = win_new(0, 0, 400, 160, false, 0xd8d0c0);
				named(dlg, dlg_title);
				xcb_icccm_set_wm_transient_for(c, dlg, main_w);
				xcb_change_property(c, XCB_PROP_MODE_REPLACE, dlg, a_type, XCB_ATOM_ATOM, 32, 1, &a_type_dialog);
				xcb_change_property(c, XCB_PROP_MODE_REPLACE, dlg, a_state, XCB_ATOM_ATOM, 32, 1, &a_modal);
				xcb_size_hints_t h = { 0 };
				xcb_icccm_size_hints_set_min_size(&h, 400, 160);
				xcb_icccm_size_hints_set_max_size(&h, 400, 160);
				xcb_icccm_set_wm_normal_hints(c, dlg, &h);
				xcb_map_window(c, dlg);
			} else {
				xcb_destroy_window(c, dlg);
				dlg = 0;
			}
		}
		if (got_usr2) {
			got_usr2 = 0;
			if (!re) {
				char t[136];
				snprintf(t, sizeof t, "%sre", title);
				re = win_new(0, 0, 400, 160, false, 0xd0c8b8);
				named(re, t);
				xcb_icccm_set_wm_transient_for(c, re, main_w);
				xcb_change_property(c, XCB_PROP_MODE_REPLACE, re, a_type, XCB_ATOM_ATOM, 32, 1, &a_type_dialog);
			}
			if (re_step == 0) {
				xcb_change_property(c, XCB_PROP_MODE_REPLACE, re, a_state, XCB_ATOM_ATOM, 32, 1, &a_modal);
				xcb_map_window(c, re);
				re_step = 1;
			} else if (re_step == 1 || re_step == 3) {
				xcb_unmap_window(c, re);
				xcb_delete_property(c, re, a_state);
				re_step = 2;
			} else {
				xcb_map_window(c, re);   /* (no _NET_WM_STATE this time) */
				re_step = 3;
			}
		}
		if (got_urg) {
			got_urg = 0;
			if (!menu) {
				xcb_get_geometry_reply_t *g = xcb_get_geometry_reply(c, xcb_get_geometry(c, main_w), NULL);
				xcb_translate_coordinates_reply_t *t = xcb_translate_coordinates_reply(c,
					xcb_translate_coordinates(c, main_w, scr->root, 40, 40), NULL);
				menu = win_new(t ? t->dst_x : 40, t ? t->dst_y : 40, 200, 150, true, 0xffffff);
				free(g);
				free(t);
				xcb_map_window(c, menu);
			} else {
				xcb_destroy_window(c, menu);
				menu = 0;
			}
		}
		if (got_hup) {
			got_hup = 0;
			full = !full;
			xcb_client_message_event_t m = { 0 };
			m.response_type = XCB_CLIENT_MESSAGE;
			m.format = 32;
			m.window = main_w;
			m.type = a_state;
			m.data.data32[0] = full ? 1 : 0;   /* _NET_WM_STATE_ADD / _REMOVE */
			m.data.data32[1] = a_full;
			m.data.data32[3] = 1;   /* a normal application */
			xcb_send_event(c, 0, scr->root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY
				| XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, (const char *)&m);
		}
		xcb_flush(c);
		xcb_generic_event_t *ev;
		while ((ev = xcb_poll_for_event(c))) {
			if ((ev->response_type & 0x7f) == XCB_CLIENT_MESSAGE) {
				xcb_client_message_event_t *m = (xcb_client_message_event_t *)ev;
				if (m->type == a_protocols && m->data.data32[0] == a_delete) {
					if (m->window == dlg) {
						xcb_destroy_window(c, dlg);
						dlg = 0;
					} else if (m->window == main_w) {
						got_term = 1;
					}
				}
			}
			free(ev);
		}
		if (xcb_connection_has_error(c)) {
			break;
		}
		xcb_flush(c);
		struct pollfd p[2] = { { xcb_get_file_descriptor(c), POLLIN, 0 }, { sigpipe[0], POLLIN, 0 } };
		if (poll(p, 2, -1) < 0 && errno != EINTR) {
			break;
		}
		if (p[1].revents & POLLIN) {
			char b[16];
			while (read(sigpipe[0], b, sizeof b) > 0) {
			}
		}
	}
	xcb_disconnect(c);
	return 0;
}

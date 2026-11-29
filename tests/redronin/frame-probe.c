/* rr/perf2: the wall clock's view of the desk, for tests/redronin/stall.sh.
 *
 *   rr-frame-probe [SIZE]
 *
 * A small square (SIZE pixels, 24 unless told) on the overlay layer at the
 * top left of the screen the desk puts it on, that draws itself again --
 * another shade -- every time the desk says a frame of it has been shown
 * (wl_surface.frame), so the screen is drawn every frame it can be. Each
 * frame's arrival is a line on stdout: the wall clock (CLOCK_REALTIME, s)
 * and how long since the last one (ms). A desk that is busy drawing one
 * thing for a second shows here as a gap of a second, whatever its own
 * timings say. SIGTERM ends it. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include "rr-layer-shell-client-protocol.h"

static struct wl_compositor *comp;
static struct wl_shm *shm;
static struct zwlr_layer_shell_v1 *layer_shell;
static struct wl_surface *surface;
static struct zwlr_layer_surface_v1 *ls;
static struct wl_buffer *bufs[2];
static uint32_t *pix[2];
static int size = 24, cur;
static bool configured;
static double last;
static volatile sig_atomic_t done;

static double now_s(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_REALTIME, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void on_term(int sig)
{
	(void)sig;
	done = 1;
}

static void reg_global(void *data, struct wl_registry *r, uint32_t name, const char *iface,
	uint32_t ver)
{
	(void)data;
	(void)ver;
	if (!strcmp(iface, wl_compositor_interface.name)) {
		comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	} else if (!strcmp(iface, wl_shm_interface.name)) {
		shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	} else if (!strcmp(iface, zwlr_layer_shell_v1_interface.name)) {
		layer_shell = wl_registry_bind(r, name, &zwlr_layer_shell_v1_interface, 1);
	}
}

static void reg_remove(void *data, struct wl_registry *r, uint32_t name)
{
	(void)data;
	(void)r;
	(void)name;
}

static const struct wl_registry_listener reg_listener = { reg_global, reg_remove };

static void draw(void);

static void frame_done(void *data, struct wl_callback *cb, uint32_t t)
{
	(void)data;
	(void)t;
	wl_callback_destroy(cb);
	double n = now_s();
	printf("%.4f %.2f\n", n, last > 0.0 ? (n - last) * 1000.0 : 0.0);
	last = n;
	draw();
}

static const struct wl_callback_listener frame_listener = { frame_done };

static void draw(void)
{
	cur ^= 1;
	wl_surface_attach(surface, bufs[cur], 0, 0);
	wl_surface_damage(surface, 0, 0, size, size);
	struct wl_callback *cb = wl_surface_frame(surface);
	wl_callback_add_listener(cb, &frame_listener, NULL);
	wl_surface_commit(surface);
}

static void ls_configure(void *data, struct zwlr_layer_surface_v1 *s, uint32_t serial,
	uint32_t w, uint32_t h)
{
	(void)data;
	(void)w;
	(void)h;
	zwlr_layer_surface_v1_ack_configure(s, serial);
	if (!configured) {
		configured = true;
		draw();
	}
}

static void ls_closed(void *data, struct zwlr_layer_surface_v1 *s)
{
	(void)data;
	(void)s;
	done = 1;
}

static const struct zwlr_layer_surface_v1_listener ls_listener = { ls_configure, ls_closed };

static struct wl_buffer *make_buf(uint32_t **out, uint32_t argb)
{
	int stride = size * 4, len = stride * size;
	int fd = memfd_create("rr-frame-probe", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, len) < 0) {
		return NULL;
	}
	uint32_t *p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED) {
		close(fd);
		return NULL;
	}
	for (int i = 0; i < size * size; i++) {
		p[i] = argb;
	}
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, len);
	struct wl_buffer *b = wl_shm_pool_create_buffer(pool, 0, size, size, stride,
		WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	*out = p;
	return b;
}

int main(int argc, char **argv)
{
	if (argc > 1) {
		size = atoi(argv[1]);
		if (size < 1 || size > 512) {
			size = 24;
		}
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	signal(SIGTERM, on_term);
	signal(SIGINT, on_term);
	struct wl_display *d = wl_display_connect(NULL);
	if (!d) {
		fprintf(stderr, "rr-frame-probe: no Wayland display\n");
		return 1;
	}
	struct wl_registry *r = wl_display_get_registry(d);
	wl_registry_add_listener(r, &reg_listener, NULL);
	wl_display_roundtrip(d);
	if (!comp || !shm || !layer_shell) {
		fprintf(stderr, "rr-frame-probe: no compositor, shm or layer-shell\n");
		return 1;
	}
	bufs[0] = make_buf(&pix[0], 0xff802020);
	bufs[1] = make_buf(&pix[1], 0xff208020);
	if (!bufs[0] || !bufs[1]) {
		fprintf(stderr, "rr-frame-probe: no buffers\n");
		return 1;
	}
	surface = wl_compositor_create_surface(comp);
	ls = zwlr_layer_shell_v1_get_layer_surface(layer_shell, surface, NULL,
		ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "rr-frame-probe");
	zwlr_layer_surface_v1_set_size(ls, (uint32_t)size, (uint32_t)size);
	zwlr_layer_surface_v1_set_anchor(ls, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP
		| ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
	zwlr_layer_surface_v1_set_exclusive_zone(ls, -1);
	zwlr_layer_surface_v1_add_listener(ls, &ls_listener, NULL);
	wl_surface_commit(surface);
	while (!done && wl_display_dispatch(d) != -1) {
	}
	wl_display_disconnect(d);
	return 0;
}

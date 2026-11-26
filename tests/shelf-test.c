/* rr/shelf-perf: what the bookcase's speed-ups must leave as it was.
 *  - text set in a face kept (desk_font_keep) is the same pixels as text set
 *    by family name, and cairo finds the kept face's scaled font again;
 *  - the book held open, its light laid on from the copy kept of it, is the
 *    light filled anew (DESK_HELD_LIGHT=fill) but for a few pixels on the
 *    face's edge, by a few levels, where cairo rounds a pixel only partly
 *    covered differently. */
#include "compat.h"
#include "desk.h"
#include "apps.h"
#include "fonts.h"
#include <cairo.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (c) { printf("ok: " __VA_ARGS__); printf("\n"); } \
	else { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static bool same_pixels(cairo_surface_t *a, cairo_surface_t *b)
{
	cairo_surface_flush(a);
	cairo_surface_flush(b);
	int w = cairo_image_surface_get_width(a), h = cairo_image_surface_get_height(a);
	if (w != cairo_image_surface_get_width(b) || h != cairo_image_surface_get_height(b)) {
		return false;
	}
	int sa = cairo_image_surface_get_stride(a), sb = cairo_image_surface_get_stride(b);
	const unsigned char *pa = cairo_image_surface_get_data(a), *pb = cairo_image_surface_get_data(b);
	for (int y = 0; y < h; y++) {
		if (memcmp(pa + (size_t)y * sa, pb + (size_t)y * sb, (size_t)w * 4) != 0) {
			return false;
		}
	}
	return true;
}

/* how many pixels differ, and by how much at most */
static long pixels_apart(cairo_surface_t *a, cairo_surface_t *b, int *most)
{
	cairo_surface_flush(a);
	cairo_surface_flush(b);
	int w = cairo_image_surface_get_width(a), h = cairo_image_surface_get_height(a);
	int sa = cairo_image_surface_get_stride(a), sb = cairo_image_surface_get_stride(b);
	const unsigned char *pa = cairo_image_surface_get_data(a), *pb = cairo_image_surface_get_data(b);
	long n = 0;
	*most = 0;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w * 4; x += 4) {
			int d = 0;
			for (int c = 0; c < 4; c++) {
				int e = abs(pa[(size_t)y * sa + x + c] - pb[(size_t)y * sb + x + c]);
				d = e > d ? e : d;
			}
			n += d > 0;
			*most = d > *most ? d : *most;
		}
	}
	return n;
}

static cairo_surface_t *text_sheet(bool keep, cairo_scaled_font_t **last14)
{
	static const char *fam[3] = { "serif", "sans-serif", "monospace" };
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 640, 480);
	cairo_t *cr = cairo_create(s);
	cairo_scale(cr, 0.83, 0.83);
	for (int i = 0; i < 24; i++) {
		cairo_select_font_face(cr, fam[i % 3], (i / 3) % 2 ? CAIRO_FONT_SLANT_ITALIC
			: CAIRO_FONT_SLANT_NORMAL, (i / 6) % 2 ? CAIRO_FONT_WEIGHT_BOLD
			: CAIRO_FONT_WEIGHT_NORMAL);
		cairo_set_font_size(cr, 9.0 + (i % 4) * 3.3);
		if (keep) {
			desk_font_keep(cr);
		}
		if (last14 && i == 0) {
			*last14 = cairo_scaled_font_reference(cairo_get_scaled_font(cr));
		}
		cairo_move_to(cr, 10.0 + (i % 2) * 0.37, 30.0 + i * 22.0);
		cairo_show_text(cr, "Quick brown fox, jumps 0123 ijk");
	}
	cairo_destroy(cr);
	return s;
}

int main(void)
{
	cairo_surface_t *plain = text_sheet(false, NULL);
	cairo_scaled_font_t *first = NULL, *again = NULL;
	cairo_surface_t *kept = text_sheet(true, &first);
	cairo_surface_t *kept2 = text_sheet(true, &again);
	CHECK(same_pixels(plain, kept), "text in kept faces is the same as by family name");
	CHECK(same_pixels(kept, kept2), "and the same again");
	CHECK(first == again, "cairo finds a kept face's scaled font again (%p, %p)",
		(void *)first, (void *)again);
	cairo_scaled_font_destroy(first);
	cairo_scaled_font_destroy(again);
	cairo_surface_destroy(plain);
	cairo_surface_destroy(kept);
	cairo_surface_destroy(kept2);

	desk_apps_init(false);
	const int W = 1280, H = 800;
	struct desk_book_look lk;
	memset(&lk, 0, sizeof lk);
	lk.query = "";
	lk.preedit = "";
	lk.hover = lk.sel = lk.hover_tab = -1;
	lk.open_t = 1.0;
	cairo_surface_t *pic[3];
	for (int i = 0; i < 3; i++) {
		if (i == 2) {
			setenv("DESK_HELD_LIGHT", "fill", 1);
		}
		pic[i] = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H);
		cairo_t *cr = cairo_create(pic[i]);
		lk.page = 0.25;
		desk_draw_book_still(cr, W, H, &lk);
		cairo_destroy(cr);
	}
	unsetenv("DESK_HELD_LIGHT");
	CHECK(same_pixels(pic[0], pic[1]), "the book still drawn twice is the same");
	int most = 0;
	long apart = pixels_apart(pic[0], pic[2], &most);
	CHECK(apart <= 64 && most <= 8, "its light laid on kept is the light filled anew "
		"(%ld of %d pixels apart, by %d at most)", apart, W * H, most);
	for (int i = 0; i < 3; i++) {
		cairo_surface_destroy(pic[i]);
	}
	desk_apps_shutdown();
	printf("%d failed\n", fails);
	return fails ? 1 : 0;
}

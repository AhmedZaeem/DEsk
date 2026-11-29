/* tools-test -- the study's tools (src/tools.c) without a desk: every pair
 * of colours they print text in holds WCAG AA, the power tray asks twice
 * before anything that ends the session, the key scroll groups and finds
 * what is bound, and each tool draws. With a directory as its argument it
 * leaves a picture of each there (tests/redronin keeps them as evidence). */
#include "tools.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <xkbcommon/xkbcommon-keysyms.h>

static int fails;
#define CHECK(c, ...) do { \
	if (!(c)) { \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
		fails++; \
	} \
} while (0)

static void contrast(const char *what, const double *a, const double *b, double need)
{
	double c = desk_contrast(a, b);
	printf("contrast %-34s %5.2f:1 (needs %.1f)\n", what, c, need);
	CHECK(c >= need, "%s is %.2f:1", what, c);
}

static const char *const BINDS[] = {
	"SUPER+T                  exec kitty",
	"SUPER+SHIFT+Return       exec kitty --class kitty-float",
	"SUPER+M                  exec kitty -e btop",
	"SUPER+slash              exec sh -c 'desk-ctl binds | fuzzel'",
	"SUPER+Q                  close",
	"SUPER+H                  focus left",
	"SUPER+Left               focus left",
	"SUPER+slash              exec desk-ctl tool keys",
	"SUPER+SHIFT+L            move right",
	"SUPER+ALT+L              move right",
	"SUPER+SHIFT+Right        move right",
	"SUPER+minus              resize -60 0",
	"SUPER+SHIFT+equal        resize 0 60",
	"SUPER+W                  tiling toggle",
	"SUPER+CTRL+V             layout next",
	"SUPER+CTRL+minus         ratio -0.05",
	"SUPER+grave              workspace previous",
	"SUPER+ALT+Left           focusscreen left",
	"SUPER+CTRL+SHIFT+Right   movetoscreen right",
	"SUPER+Escape             power",
	"SUPER+CTRL+Escape        lock",
	"SUPER+SHIFT+S            snip",
	"SUPER+1                  workspace 1", "SUPER+2                  workspace 2",
	"SUPER+3                  workspace 3", "SUPER+4                  workspace 4",
	"SUPER+5                  workspace 5", "SUPER+6                  workspace 6",
	"SUPER+7                  workspace 7", "SUPER+8                  workspace 8",
	"SUPER+9                  workspace 9", "SUPER+0                  workspace 10",
	"SUPER+SHIFT+1            movetoworkspace 1",
	"SUPER+SHIFT+2            movetoworkspace 2",
};

static void save(cairo_surface_t *s, const char *dir, const char *name)
{
	if (!dir) {
		return;
	}
	char path[512];
	snprintf(path, sizeof path, "%s/%s.png", dir, name);
	CHECK(cairo_surface_write_to_png(s, path) == CAIRO_STATUS_SUCCESS, "writing %s", path);
}

/* draws f on a dark desk-coloured ground, w x h */
static cairo_surface_t *canvas(int w, int h, cairo_t **cr)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	*cr = cairo_create(s);
	cairo_set_source_rgb(*cr, 0.08, 0.09, 0.13);
	cairo_paint(*cr);
	return s;
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : NULL;
	const struct desk_palette *p = desk_palette();

	/* ---- the palette: every pairing text is printed in ---- */
	contrast("sumi on washi (body)", p->sumi, p->washi, 4.5);
	contrast("sumi_soft on washi (secondary)", p->sumi_soft, p->washi, 4.5);
	contrast("vermilion on washi (armed, muted)", p->vermilion, p->washi, 4.5);
	contrast("washi on vermilion (seal glyph)", p->washi, p->vermilion, 4.5);
	contrast("brass_ink on washi (key names)", p->brass_ink, p->washi, 4.5);
	contrast("brass on lacquer (tray hints)", p->brass, p->lacquer, 4.5);
	contrast("washi on sumi (Take)", p->washi, p->sumi, 4.5);
	/* a theme set and put back */
	struct desk_palette t = *p;
	t.name = "test";
	t.sumi[0] = 0.5;
	desk_palette_set(&t);
	CHECK(desk_palette()->sumi[0] == 0.5, "desk_palette_set did not take");
	desk_palette_set(NULL);
	CHECK(!strcmp(desk_palette()->name, "ronin-night"), "NULL did not put Ronin Night back");

	/* ---- the power tray ---- */
	struct tools_power_state pw;
	int chosen = -1;
	tools_power_init(&pw);
	CHECK(pw.sel == TOOLS_PW_LOCK, "starts on lock");
	CHECK(tools_power_key(&pw, XKB_KEY_Escape, 0.0, &chosen) == TOOLS_CANCEL, "Esc cancels");
	CHECK(tools_power_key(&pw, XKB_KEY_Return, 0.0, &chosen) == TOOLS_CHOSEN
		&& chosen == TOOLS_PW_LOCK, "Enter on lock locks at once");
	tools_power_init(&pw);
	CHECK(tools_power_key(&pw, XKB_KEY_End, 0.0, &chosen) == TOOLS_REDRAW
		&& pw.sel == TOOLS_PW_POWEROFF, "End goes to power off");
	chosen = -1;
	CHECK(tools_power_key(&pw, XKB_KEY_Return, 1.0, &chosen) == TOOLS_REDRAW && chosen == -1
		&& pw.armed == TOOLS_PW_POWEROFF, "power off waits for a second press");
	CHECK(tools_power_tick(&pw, 1.0 + TOOLS_ARM_S + 0.1) == TOOLS_REDRAW && pw.armed == -1,
		"the second press is not waited for for ever");
	tools_power_key(&pw, XKB_KEY_Return, 10.0, &chosen);
	CHECK(tools_power_key(&pw, XKB_KEY_Left, 10.5, &chosen) == TOOLS_REDRAW && pw.armed == -1,
		"moving away disarms");
	tools_power_key(&pw, XKB_KEY_Right, 10.6, &chosen);
	tools_power_key(&pw, XKB_KEY_Return, 11.0, &chosen);
	CHECK(tools_power_key(&pw, XKB_KEY_Return, 11.5, &chosen) == TOOLS_STAMPED
		&& chosen == TOOLS_PW_POWEROFF, "the second press stamps it");
	CHECK(tools_power_key(&pw, XKB_KEY_Escape, 11.6, &chosen) == TOOLS_KEEP,
		"nothing takes back a stamped choice");
	tools_power_init(&pw);
	CHECK(tools_power_key(&pw, XKB_KEY_r, 0.0, &chosen) == TOOLS_REDRAW
		&& pw.armed == TOOLS_PW_REBOOT, "R arms restart");
	CHECK(tools_power_key(&pw, XKB_KEY_r, 0.5, &chosen) == TOOLS_STAMPED
		&& chosen == TOOLS_PW_REBOOT, "R again stamps it");
	tools_power_init(&pw);
	chosen = -1;
	CHECK(tools_power_key(&pw, XKB_KEY_s, 0.0, &chosen) == TOOLS_REDRAW && chosen == -1
		&& pw.armed == TOOLS_PW_SUSPEND, "S arms suspend: it waits for a second press too");
	CHECK(tools_power_key(&pw, XKB_KEY_s, 0.6, &chosen) == TOOLS_STAMPED
		&& chosen == TOOLS_PW_SUSPEND, "S again suspends");
	CHECK(tools_power_confirmed(TOOLS_PW_SUSPEND) && !tools_power_confirmed(TOOLS_PW_LOCK),
		"suspend is confirmed, lock is not");
	/* a double click, or a bouncing key, is one press, not two */
	tools_power_init(&pw);
	chosen = -1;
	tools_power_press(&pw, TOOLS_PW_POWEROFF, 5.0, &chosen);
	CHECK(tools_power_press(&pw, TOOLS_PW_POWEROFF, 5.08, &chosen) == TOOLS_KEEP && chosen == -1
		&& pw.armed == TOOLS_PW_POWEROFF && pw.stamped == -1,
		"two clicks 80 ms apart do not fire (still armed)");
	tools_power_init(&pw);
	pw.sel = TOOLS_PW_REBOOT;
	tools_power_key(&pw, XKB_KEY_Return, 7.0, &chosen);
	CHECK(tools_power_key(&pw, XKB_KEY_Return, 7.0 + TOOLS_ARM_GAP_S - 0.01, &chosen) == TOOLS_KEEP
		&& pw.stamped == -1, "Enter bouncing inside the gap does not fire");
	CHECK(tools_power_key(&pw, XKB_KEY_Return, 7.6, &chosen) == TOOLS_STAMPED
		&& chosen == TOOLS_PW_REBOOT, "a second Enter 0.6 s on fires");
	/* the pointer: on each slip, between them, and off the tray */
	for (double pt = 1.0; pt <= 2.0; pt += 1.0) {
		int w, h;
		tools_power_size(pt, &w, &h);
		CHECK(tools_power_hit(pt, -3, 5) == -2, "off the tray");
		CHECK(tools_power_hit(pt, 3, 3) == -1, "on the tray, no slip");
		for (int i = 0; i < TOOLS_PW_N; i++) {
			double cx, cy;
			tools_power_seal_at(pt, i, &cx, &cy);
			CHECK(tools_power_hit(pt, cx, cy) == i, "slip %d at %.0f,%.0f (pt %.0f)", i, cx, cy, pt);
		}
	}
	/* the hint asks for the second press the way the first was made */
	tools_power_init(&pw);
	tools_power_key(&pw, XKB_KEY_r, 0.0, &chosen);
	CHECK(pw.armed == TOOLS_PW_REBOOT && pw.armed_by == TOOLS_BY_LETTER, "R arms by letter");
	tools_power_init(&pw);
	pw.sel = TOOLS_PW_POWEROFF;
	tools_power_key(&pw, XKB_KEY_Return, 0.0, &chosen);
	CHECK(pw.armed == TOOLS_PW_POWEROFF && pw.armed_by == TOOLS_BY_ENTER, "Enter arms by Enter");
	tools_power_init(&pw);
	CHECK(tools_power_press(&pw, TOOLS_PW_LOGOUT, 0.0, &chosen) == TOOLS_REDRAW,
		"a click on log out arms it");
	CHECK(pw.armed_by == TOOLS_BY_POINTER, "a click arms by the pointer");
	CHECK(tools_power_press(&pw, TOOLS_PW_LOGOUT, 0.6, &chosen) == TOOLS_STAMPED,
		"a second click stamps it");

	/* ---- the key scroll ---- */
	static struct tools_keys_state ks;
	int nb = (int)(sizeof BINDS / sizeof BINDS[0]);
	tools_keys_load(&ks, BINDS, nb);
	/* ten Super+digit rows are one; the two Shift ones stay two; Super+H and
	 * Super+Left, both focus left, are one row */
	CHECK(ks.n == nb - 12, "rows: %d (expected %d)", ks.n, nb - 12);
	bool found_scroll = false;
	for (int i = 0; i < ks.n; i++) {
		found_scroll |= !strcmp(ks.b[i].what, "Every key (this scroll)")
			&& ks.b[i].group == TOOLS_G_SYSTEM && !strcmp(ks.b[i].keys, "Super + /");
	}
	CHECK(found_scroll, "Super+/ is not named as this scroll, in system");
	int found_ws = 0, found_focus = 0, found_run = 0, found_move = 0;
	for (int i = 0; i < ks.n; i++) {
		const struct tools_bind *b = &ks.b[i];
		if (!strcmp(b->what, "Go to workspace 1\xE2\x80\x93" "10")) {
			found_ws = b->group == TOOLS_G_WORKSPACES && strstr(b->keys, "Super + 1") != NULL;
		}
		if (!strcmp(b->what, "Focus left")) {
			found_focus = b->group == TOOLS_G_WINDOWS && !strcmp(b->keys, "Super + H / \xE2\x86\x90");
		}
		if (!strcmp(b->what, "Move window right")) {
			found_move = !strcmp(b->keys,
				"Super + Shift + L / \xE2\x86\x92  \xC2\xB7  Super + Alt + L");
			if (!found_move) {
				fprintf(stderr, "move row: %s\n", b->keys);
			}
		}
		if (!strcmp(b->what, "Run btop in kitty")) {
			found_run = b->group == TOOLS_G_PROGRAMS;
		}
		CHECK(b->what[0] && b->keys[0], "row %d is empty", i);
	}
	CHECK(found_ws, "the workspace row is not one row");
	CHECK(found_focus, "Super+H and Super+Left are not one \"Focus left\" row in windows");
	CHECK(found_run, "kitty -e btop is not described");
	CHECK(found_move, "move right on Shift+L, Alt+L and Shift+Right is not one row");
	for (int i = 0; i < ks.n; i++) {
		if (strstr(ks.b[i].keys, "Esc") && strstr(ks.b[i].what, "Power")) {
			CHECK(ks.b[i].group == TOOLS_G_SYSTEM, "power is not in system");
		}
	}
	int all = tools_keys_matching(&ks);
	CHECK(all == ks.n, "with nothing typed, all are shown");
	tools_keys_key(&ks, XKB_KEY_w, "w");
	tools_keys_key(&ks, XKB_KEY_o, "o");
	tools_keys_key(&ks, XKB_KEY_r, "r");
	int m = tools_keys_matching(&ks);
	CHECK(m > 0 && m < all, "\"wor\" finds some: %d of %d", m, all);
	CHECK(!strcmp(ks.query, "wor"), "typed: %s", ks.query);
	tools_keys_key(&ks, XKB_KEY_BackSpace, NULL);
	CHECK(!strcmp(ks.query, "wo"), "backspace: %s", ks.query);
	CHECK(tools_keys_key(&ks, XKB_KEY_Escape, NULL) == TOOLS_REDRAW && !ks.query[0],
		"Esc clears what is typed first");
	CHECK(tools_keys_key(&ks, XKB_KEY_Escape, NULL) == TOOLS_CANCEL, "then closes");
	tools_keys_key(&ks, XKB_KEY_z, "z");
	tools_keys_key(&ks, XKB_KEY_z, "z");
	tools_keys_key(&ks, XKB_KEY_q, "q");
	CHECK(tools_keys_matching(&ks) == 0, "zzq finds nothing");

	/* ---- each drawn, at 1366x768 (pt 1) and 1920x1080 (pt 1.33) ---- */
	static const struct { int w, h; double pt; const char *tag; } SCR[] = {
		{ 1366, 768, 1.0, "1366" }, { 1920, 1080, 1.0, "1920" }, { 2560, 1440, 1.5, "2560" },
	};
	for (size_t si = 0; si < sizeof SCR / sizeof SCR[0]; si++) {
		double pt = SCR[si].pt;
		char name[64];
		cairo_t *cr;
		int w, h;
		tools_power_init(&pw);
		pw.sel = TOOLS_PW_REBOOT;
		pw.armed = TOOLS_PW_REBOOT;
		tools_power_size(pt, &w, &h);
		CHECK(w < SCR[si].w && h < SCR[si].h, "power tray %dx%d fits %s", w, h, SCR[si].tag);
		cairo_surface_t *s = canvas(w, h, &cr);
		tools_power_draw(cr, pt, &pw);
		cairo_destroy(cr);
		snprintf(name, sizeof name, "power-armed-%s", SCR[si].tag);
		save(s, dir, name);
		cairo_surface_destroy(s);

		tools_keys_load(&ks, BINDS, nb);
		tools_keys_size(pt, SCR[si].w, SCR[si].h, &w, &h);
		CHECK(w < SCR[si].w && h < SCR[si].h, "key scroll %dx%d fits %s", w, h, SCR[si].tag);
		s = canvas(w, h, &cr);
		tools_keys_draw(cr, pt, w, h, &ks);
		cairo_destroy(cr);
		CHECK(ks.cols_total >= 1 && ks.cols_shown >= 1, "scroll laid out");
		snprintf(name, sizeof name, "keys-%s", SCR[si].tag);
		save(s, dir, name);
		cairo_surface_destroy(s);

		struct tools_osd o = { TOOLS_OSD_VOLUME, 0.45, false, false, "" };
		tools_osd_size(pt, &w, &h);
		s = canvas(w, h, &cr);
		tools_osd_draw(cr, pt, &o);
		cairo_destroy(cr);
		snprintf(name, sizeof name, "osd-volume-%s", SCR[si].tag);
		save(s, dir, name);
		cairo_surface_destroy(s);

		tools_rec_size(pt, &w, &h);
		s = canvas(w, h, &cr);
		tools_rec_draw(cr, pt, 42);
		cairo_destroy(cr);
		snprintf(name, sizeof name, "rec-%s", SCR[si].tag);
		save(s, dir, name);
		cairo_surface_destroy(s);

		/* rr/capture: the snip's one line of words fits every screen */
		static const char HINT[] = "Record: drag over an area, or click a window or the screen"
			"  \xC2\xB7  Esc cancels";
		tools_label_size(HINT, pt, &w, &h);
		CHECK(w < SCR[si].w, "snip hint fits %s", SCR[si].tag);
		s = canvas(w, h, &cr);
		tools_label_draw(cr, HINT, pt);
		cairo_destroy(cr);
		snprintf(name, sizeof name, "snip-hint-%s", SCR[si].tag);
		save(s, dir, name);
		cairo_surface_destroy(s);

		int pad;
		tools_tag_size("A very long window title that will not fit on its slip at all", "kitty",
			pt, 260.0 * pt, &w, &h, &pad);
		CHECK(w <= (int)ceil(260.0 * pt) + pad * 2 + 1, "tag kept to its width: %d", w);
		s = canvas(w, h, &cr);
		tools_tag_draw(cr, "A very long window title that will not fit on its slip at all",
			"kitty", pt, 260.0 * pt, true);
		cairo_destroy(cr);
		snprintf(name, sizeof name, "tag-%s", SCR[si].tag);
		save(s, dir, name);
		cairo_surface_destroy(s);
	}
	CHECK(fabs(tools_ease_out(0.0)) < 1e-9 && tools_ease_out(1.0) == 1.0
		&& tools_ease_out(0.5) > 0.9, "ease out");
	if (fails) {
		fprintf(stderr, "%d failed\n", fails);
		return 1;
	}
	printf("tools: all passed\n");
	return 0;
}

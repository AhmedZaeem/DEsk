/* meson test: tiling's layouts, the way to the next sheet, actions, binds
 * and shell.conf's keys for them (src/tile.c). */

#include "tile.h"

#include <stdio.h>
#include <string.h>
#include <xkbcommon/xkbcommon.h>

static int g_failed;

#define CHECK(cond, ...) do { \
	if (!(cond)) { \
		g_failed++; \
		fprintf(stderr, "tile-test:%d: ", __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} \
} while (0)

static bool overlap(struct tile_box a, struct tile_box b)
{
	return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static bool inside(struct tile_box in, struct tile_box out)
{
	return in.x >= out.x && in.y >= out.y && in.x + in.w <= out.x + out.w
		&& in.y + in.h <= out.y + out.h;
}

/* every layout, for 1 .. 12 sheets on a wide and a tall screen: inside the
 * area, clear of the gap at the edge, none on another (but monocle's) */
static void layouts(void)
{
	struct tile_box areas[] = { { 0, 0, 1920, 1080 }, { 1920, 40, 1080, 1880 }, { 0, 0, 300, 200 } };
	for (size_t a = 0; a < sizeof areas / sizeof areas[0]; a++) {
		for (int l = 0; l < TILE_LAYOUT_COUNT; l++) {
			for (int n = 1; n <= 12; n++) {
				struct tile_box out[12];
				int gap = 8;
				tile_arrange((enum tile_layout)l, areas[a], n, 0.55, gap, out);
				struct tile_box in = { areas[a].x + gap, areas[a].y + gap, areas[a].w - 2 * gap,
					areas[a].h - 2 * gap };
				for (int i = 0; i < n; i++) {
					CHECK(out[i].w >= 1 && out[i].h >= 1, "%s n=%d box %d empty",
						tile_layout_name(l), n, i);
					CHECK(inside(out[i], in), "%s n=%d box %d (%d,%d %dx%d) outside",
						tile_layout_name(l), n, i, out[i].x, out[i].y, out[i].w, out[i].h);
					for (int j = 0; j < i && l != TILE_LAYOUT_MONOCLE && a < 2; j++) {
						CHECK(!overlap(out[i], out[j]), "%s n=%d: %d over %d", tile_layout_name(l),
							n, i, j);
					}
				}
			}
		}
	}
	/* master: the first takes the ratio, the rest share the other side evenly */
	struct tile_box out[4];
	tile_arrange(TILE_LAYOUT_MASTER, (struct tile_box){ 0, 0, 1000, 600 }, 3, 0.6, 0, out);
	CHECK(out[0].x == 0 && out[0].w == 600 && out[0].h == 600, "master %d %d", out[0].w, out[0].h);
	CHECK(out[1].x == 600 && out[1].w == 400 && out[1].h == 300, "stack 1 %d,%d %dx%d", out[1].x,
		out[1].y, out[1].w, out[1].h);
	CHECK(out[2].y == 300 && out[2].h == 300, "stack 2 %d %d", out[2].y, out[2].h);
	/* one alone has all of it */
	tile_arrange(TILE_LAYOUT_DWINDLE, (struct tile_box){ 10, 20, 800, 600 }, 1, 0.5, 4, out);
	CHECK(out[0].x == 14 && out[0].y == 24 && out[0].w == 792 && out[0].h == 592, "alone");
	/* columns: as wide as each other, give or take the odd pixel */
	tile_arrange(TILE_LAYOUT_COLUMNS, (struct tile_box){ 0, 0, 1000, 500 }, 3, 0.5, 10, out);
	CHECK(out[0].w == 320 && out[1].w == 320 && out[2].x + out[2].w == 990, "columns %d %d",
		out[0].w, out[2].x + out[2].w);
	/* a ratio past the ends is held to them */
	tile_arrange(TILE_LAYOUT_MASTER, (struct tile_box){ 0, 0, 1000, 500 }, 2, 5.0, 0, out);
	CHECK(out[0].w == 900, "ratio held %d", out[0].w);
}

static void ways(void)
{
	/* a master on the left, two stacked on the right */
	struct tile_box b[3] = { { 0, 0, 600, 600 }, { 600, 0, 400, 300 }, { 600, 300, 400, 300 } };
	CHECK(tile_pick_dir(b, 3, 0, TILE_RIGHT) == 1, "master right -> top of stack");
	CHECK(tile_pick_dir(b, 3, 1, TILE_LEFT) == 0, "stack left -> master");
	CHECK(tile_pick_dir(b, 3, 2, TILE_LEFT) == 0, "lower stack left -> master");
	CHECK(tile_pick_dir(b, 3, 1, TILE_DOWN) == 2, "stack down");
	CHECK(tile_pick_dir(b, 3, 2, TILE_UP) == 1, "stack up");
	CHECK(tile_pick_dir(b, 3, 0, TILE_LEFT) == -1, "nothing left of the master");
	CHECK(tile_pick_dir(b, 3, 0, TILE_UP) == -1, "nothing over the master");
	enum tile_dir d;
	CHECK(tile_dir_parse("l", &d) && d == TILE_LEFT, "l is left, as Hyprland has it");
	CHECK(tile_dir_parse("Right", &d) && d == TILE_RIGHT, "Right");
	CHECK(!tile_dir_parse("sideways", &d), "sideways");
}

static void actions(void)
{
	struct tile_action a;
	char err[160];
	CHECK(tile_action_parse("focus left", &a, err, sizeof err) && a.act == TILE_ACT_FOCUS
		&& a.dir == TILE_LEFT, "focus left: %s", err);
	CHECK(tile_action_parse("movefocus l", &a, err, sizeof err) && a.act == TILE_ACT_FOCUS
		&& a.dir == TILE_LEFT, "Hyprland's movefocus l: %s", err);
	CHECK(tile_action_parse("workspace 10", &a, err, sizeof err) && a.arg == 10, "workspace 10");
	CHECK(!tile_action_parse("workspace 11", &a, err, sizeof err), "workspace 11");
	CHECK(tile_action_parse("workspace previous", &a, err, sizeof err)
		&& a.arg == TILE_WS_BACK, "previous");
	CHECK(tile_action_parse("exec kitty -e btop  ", &a, err, sizeof err)
		&& a.act == TILE_ACT_EXEC && !strcmp(a.cmd, "kitty -e btop"), "exec: [%s]", a.cmd);
	CHECK(!tile_action_parse("exec", &a, err, sizeof err), "exec alone");
	CHECK(tile_action_parse("ratio +0.05", &a, err, sizeof err) && !a.abs && a.num > 0.049,
		"ratio step");
	CHECK(tile_action_parse("ratio 0.6", &a, err, sizeof err) && a.abs && a.num > 0.59, "ratio");
	CHECK(tile_action_parse("layout dwindle", &a, err, sizeof err)
		&& a.arg == TILE_LAYOUT_DWINDLE, "layout");
	CHECK(tile_action_parse("tiling", &a, err, sizeof err) && a.arg == -1, "tiling toggles");
	CHECK(!tile_action_parse("close now", &a, err, sizeof err), "close takes nothing");
	CHECK(!tile_action_parse("fly away", &a, err, sizeof err) && strstr(err, "fly"), "unknown");
}

static void binds(void)
{
	uint32_t mods, sym;
	char err[160];
	CHECK(tile_combo_parse("SUPER+SHIFT+H", &mods, &sym, err, sizeof err)
		&& mods == (TILE_MOD_LOGO | TILE_MOD_SHIFT) && sym == XKB_KEY_h, "super+shift+h");
	CHECK(tile_combo_parse("super+Return", &mods, &sym, err, sizeof err) && sym == XKB_KEY_Return,
		"return");
	CHECK(tile_combo_parse("ALT+F4", &mods, &sym, err, sizeof err) && mods == TILE_MOD_ALT
		&& sym == XKB_KEY_F4, "alt+f4");
	CHECK(!tile_combo_parse("SUPER+SHIFT", &mods, &sym, err, sizeof err), "no key");
	CHECK(!tile_combo_parse("SUPER+nosuchkey", &mods, &sym, err, sizeof err), "no such key");
	CHECK(!tile_combo_parse("Escape", &mods, &sym, err, sizeof err), "a bare Escape is refused");
	CHECK(tile_combo_parse("F9", &mods, &sym, err, sizeof err) && mods == 0, "a bare F9 is fine");
	CHECK(tile_combo_parse("XF86AudioPlay", &mods, &sym, err, sizeof err), "a media key alone");
	{
		char longcmd[400] = "exec ";
		memset(longcmd + 5, 'x', 380);
		longcmd[385] = '\0';
		struct tile_action la;
		CHECK(!tile_action_parse(longcmd, &la, err, sizeof err), "an over-long command is refused");
	}

	struct tile_conf c;
	tile_conf_defaults(&c);
	CHECK(!c.tiling && c.n_binds == 0, "off as made");
	CHECK(tile_conf_key(&c, "bind", "SUPER+T exec kitty", err, sizeof err) && !err[0], "%s", err);
	CHECK(tile_conf_key(&c, "bind", "SUPER SHIFT, H, movewindow, l", err, sizeof err) && !err[0],
		"Hyprland's form: %s", err);
	CHECK(tile_conf_key(&c, "bind", "SUPER+E exec foot -e sh -c 'a, b'", err, sizeof err)
		&& !err[0], "a comma in a command: %s", err);
	CHECK(c.n_binds == 3, "three binds (%d)", c.n_binds);
	CHECK(!strcmp(c.binds[2].action.cmd, "foot -e sh -c 'a, b'"), "comma kept: [%s]",
		c.binds[2].action.cmd);
	/* the same keys again: the later wins, in the same place */
	tile_conf_key(&c, "bind", "SUPER+T exec foot", err, sizeof err);
	CHECK(c.n_binds == 3 && !strcmp(c.binds[0].action.cmd, "foot"), "later wins");
	/* bad ones say why and add nothing */
	CHECK(tile_conf_key(&c, "bind", "SUPER+T", err, sizeof err) && err[0], "no action");
	CHECK(tile_conf_key(&c, "bind", "SUPER+Y teleport", err, sizeof err) && err[0], "bad action");
	CHECK(c.n_binds == 3, "nothing added (%d)", c.n_binds);

	/* found by the key as typed, or as written: Super+Shift+1 types exclam */
	tile_conf_key(&c, "bind", "SUPER+SHIFT+1 movetoworkspace 1", err, sizeof err);
	uint32_t typed[] = { XKB_KEY_exclam, XKB_KEY_1 };
	const struct tile_bind *b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_SHIFT, typed, 2);
	CHECK(b && b->action.act == TILE_ACT_TO_WORKSPACE, "super+shift+1 by its first level");
	/* capitals as lower case, and Caps Lock (2) and Num Lock (16) not counted */
	uint32_t big_h[] = { XKB_KEY_H };
	b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_SHIFT | 2 | 16, big_h, 1);
	CHECK(b && b->action.act == TILE_ACT_MOVE, "H with caps and num lock");
	uint32_t t[] = { XKB_KEY_t };
	CHECK(!tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_CTRL, t, 1), "other modifiers");

	/* the Red Ronin set under the file's own: Super+T stays the file's */
	tile_binds_redronin(&c);
	b = tile_bind_find(&c, TILE_MOD_LOGO, t, 1);
	CHECK(b && b->action.act == TILE_ACT_EXEC && !strcmp(b->action.cmd, "foot"), "file's own wins");
	uint32_t l[] = { XKB_KEY_l };
	b = tile_bind_find(&c, TILE_MOD_LOGO, l, 1);
	CHECK(b && b->action.act == TILE_ACT_FOCUS && b->action.dir == TILE_RIGHT, "super+l right");
	uint32_t zero[] = { XKB_KEY_0 };
	b = tile_bind_find(&c, TILE_MOD_LOGO, zero, 1);
	CHECK(b && b->action.act == TILE_ACT_WORKSPACE && b->action.arg == 10, "super+0 is 10");
	CHECK(c.n_binds < TILE_BINDS_MAX, "room left (%d)", c.n_binds);
	/* the keys as Hyprland had them */
	uint32_t dkey[] = { XKB_KEY_d }, vkey[] = { XKB_KEY_v }, mkey[] = { XKB_KEY_minus },
		akey[] = { XKB_KEY_a };
	b = tile_bind_find(&c, TILE_MOD_LOGO, dkey, 1);
	CHECK(b && b->action.act == TILE_ACT_LAUNCHER, "super+d launcher");
	b = tile_bind_find(&c, TILE_MOD_LOGO, akey, 1);
	CHECK(b && b->action.act == TILE_ACT_SHELF, "super+a the bookcase");
	b = tile_bind_find(&c, TILE_MOD_LOGO, vkey, 1);
	CHECK(b && b->action.act == TILE_ACT_SPLIT, "super+v split");
	b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_CTRL, vkey, 1);
	CHECK(b && b->action.act == TILE_ACT_LAYOUT, "super+ctrl+v layout");
	b = tile_bind_find(&c, TILE_MOD_LOGO, mkey, 1);
	CHECK(b && b->action.act == TILE_ACT_RESIZE && b->action.num < 0 && b->action.num2 == 0,
		"super+minus narrower");
	b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_SHIFT, mkey, 1);
	CHECK(b && b->action.act == TILE_ACT_RESIZE && b->action.num == 0 && b->action.num2 < 0,
		"super+shift+minus shorter");
	b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_CTRL, mkey, 1);
	CHECK(b && b->action.act == TILE_ACT_RATIO, "super+ctrl+minus ratio");
	CHECK(c.super_tap_set && c.super_tap.act == TILE_ACT_NONE, "a tap of super: nothing (Super+D is the launcher)");
	/* rr/tile2: the keyboard's window keys */
	{
		uint32_t left[] = { XKB_KEY_Left }, hk[] = { XKB_KEY_h }, vk[] = { XKB_KEY_V };
		b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_SHIFT, left, 1);
		CHECK(b && b->action.act == TILE_ACT_MOVE && b->action.dir == TILE_LEFT
			&& b->action.num == 0.0, "super+shift+left move left");
		b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_ALT | TILE_MOD_SHIFT, left, 1);
		CHECK(b && b->action.act == TILE_ACT_MOVE && b->action.num == 8.0,
			"super+alt+shift+left a little");
		b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_ALT, hk, 1);
		CHECK(b && b->action.act == TILE_ACT_MOVE && b->action.num == 8.0, "super+alt+h a little");
		b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_CTRL, left, 1);
		CHECK(b && b->action.act == TILE_ACT_SNAP, "super+ctrl+left snap (tiled: narrower)");
		b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_CTRL | TILE_MOD_SHIFT, left, 1);
		CHECK(b && b->action.act == TILE_ACT_TO_SCREEN, "super+ctrl+shift+left to a screen");
		b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_SHIFT, vk, 1);
		CHECK(b && b->action.act == TILE_ACT_FLOAT, "super+shift+v float");
		struct tile_action ma;
		CHECK(tile_action_parse("move right 12", &ma, err, sizeof err) && ma.dir == TILE_RIGHT
			&& ma.num == 12.0, "move right 12");
		CHECK(tile_action_parse("movewindow l", &ma, err, sizeof err) && ma.dir == TILE_LEFT
			&& ma.num == 0.0, "movewindow l");
		CHECK(!tile_action_parse("move right far", &ma, err, sizeof err), "move right far refused");
		CHECK(!tile_action_parse("move sideways 3", &ma, err, sizeof err), "move sideways refused");
		b = tile_bind_find(&c, TILE_MOD_LOGO | TILE_MOD_ALT | TILE_MOD_SHIFT, left, 1);
		char fl[200];
		tile_bind_format(b, fl, sizeof fl);
		CHECK(strstr(fl, "move left 8") != NULL, "format [%s]", fl);
	}

	/* written back as shell.conf has it */
	char line[400];
	b = tile_bind_find(&c, TILE_MOD_LOGO, zero, 1);
	tile_bind_format(b, line, sizeof line);
	CHECK(strstr(line, "SUPER+") && strstr(line, "workspace 10"), "format: [%s]", line);

	/* the settings */
	CHECK(tile_conf_key(&c, "tiling", "yes", err, sizeof err) && c.tiling, "tiling");
	CHECK(tile_conf_key(&c, "tiling_layout", "dwindle", err, sizeof err)
		&& c.layout == TILE_LAYOUT_DWINDLE, "dwindle");
	CHECK(tile_conf_key(&c, "tiling_ratio", "1.5", err, sizeof err) && err[0] && c.ratio < 0.9,
		"ratio out of range said");
	CHECK(tile_conf_key(&c, "tiling_gap", "10", err, sizeof err) && c.gap_pt == 10.0, "gap");
	CHECK(!tile_conf_key(&c, "desk_wood", "negoro", err, sizeof err), "not ours");
}

static void test_turned(void)
{
	struct tile_box out[3], area = { 0, 0, 1600, 1000 };
	tile_arrange_turned(TILE_LAYOUT_MASTER, area, 3, 0.6, 0, true, out);
	CHECK(out[0].w == 1600 && out[0].h == 600 && out[1].y == 600 && out[2].y == 600,
		"turned master on top: %d,%d %dx%d", out[0].x, out[0].y, out[0].w, out[0].h);
	tile_arrange_turned(TILE_LAYOUT_COLUMNS, area, 2, 0.5, 0, true, out);
	CHECK(out[0].w == 1600 && out[1].y >= 500, "turned columns are rows");
	tile_arrange_turned(TILE_LAYOUT_MASTER, area, 3, 0.6, 0, false, out);
	CHECK(out[0].h == 1000 && out[0].w == 960, "unturned master at the side");
}

static void test_hypr_actions(void)
{
	struct tile_action a;
	char err[160];
	CHECK(tile_action_parse("resize 80 0", &a, err, sizeof err) && a.act == TILE_ACT_RESIZE
		&& a.num == 80 && a.num2 == 0, "resize 80 0: %s", err);
	CHECK(tile_action_parse("resizeactive -40,20", &a, err, sizeof err) && a.num == -40
		&& a.num2 == 20, "resizeactive -40,20: %s", err);
	CHECK(!tile_action_parse("resize", &a, err, sizeof err), "resize needs numbers");
	CHECK(!tile_action_parse("resize 0 0", &a, err, sizeof err), "resize 0 0 is nothing");
	CHECK(!tile_action_parse("resize 10 x", &a, err, sizeof err), "resize 10 x refused");
	CHECK(!tile_action_parse("resize 1e9 0", &a, err, sizeof err), "resize too far refused");
	CHECK(tile_action_parse("togglesplit", &a, err, sizeof err) && a.act == TILE_ACT_SPLIT,
		"togglesplit is split");
	CHECK(tile_action_parse("launcher", &a, err, sizeof err) && a.act == TILE_ACT_LAUNCHER,
		"launcher");
	struct tile_conf c;
	tile_conf_defaults(&c);
	CHECK(!c.super_tap_set && !c.launcher[0] && !c.split_flip, "defaults: none of it");
	err[0] = '\0';
	CHECK(tile_conf_key(&c, "launcher", "fuzzel --config x", err, sizeof err) && !err[0]
		&& !strcmp(c.launcher, "fuzzel --config x"), "launcher key");
	CHECK(tile_conf_key(&c, "super_tap", "none", err, sizeof err) && !err[0]
		&& c.super_tap_set && c.super_tap.act == TILE_ACT_NONE, "super_tap none");
	tile_conf_key(&c, "super_tap", "teleport", err, sizeof err);
	CHECK(err[0], "super_tap teleport complains");
	err[0] = '\0';
	CHECK(tile_conf_key(&c, "tiling_split", "flipped", err, sizeof err) && !err[0] && c.split_flip,
		"tiling_split flipped");
	tile_binds_redronin(&c);
	CHECK(c.super_tap.act == TILE_ACT_NONE, "the file's super_tap kept");
}

/* ---- rr/tiling: centred master, gaps, pseudotiling, rules, the mouse ---- */
static void test_rr_tiling(void)
{
	struct tile_box out[8];
	/* centred: the master in the middle, the next right, the one after left */
	tile_arrange_gaps(TILE_LAYOUT_CENTERED, (struct tile_box){ 0, 0, 1000, 600 }, 4, 0.5, 0, 0,
		false, out);
	CHECK(out[0].x == 250 && out[0].w == 500, "centered master %d %d", out[0].x, out[0].w);
	CHECK(out[1].x == 750 && out[2].x == 0 && out[3].x == 750, "centered sides %d %d %d",
		out[1].x, out[2].x, out[3].x);
	CHECK(out[1].h == 300 && out[3].y == 300 && out[2].h == 600, "centered columns");
	tile_arrange_gaps(TILE_LAYOUT_CENTERED, (struct tile_box){ 0, 0, 1000, 600 }, 2, 0.6, 0, 0,
		false, out);
	CHECK(out[0].x == 0 && out[0].w == 600, "centered with two is master and stack");
	/* inner and outer gaps apart */
	tile_arrange_gaps(TILE_LAYOUT_COLUMNS, (struct tile_box){ 0, 0, 1000, 600 }, 2, 0.5, 10, 30,
		false, out);
	CHECK(out[0].x == 30 && out[0].y == 30 && out[1].x == out[0].x + out[0].w + 10
		&& out[1].x + out[1].w == 970, "gaps in 10 out 30: %d %d %d", out[0].x, out[1].x, out[1].w);
	tile_arrange_gaps(TILE_LAYOUT_MASTER, (struct tile_box){ 0, 0, 1000, 600 }, 1, 0.5, 10, 0,
		false, out);
	CHECK(out[0].x == 0 && out[0].w == 1000, "no outer gap: the whole area");
	struct tile_box pb = tile_pseudo_box((struct tile_box){ 100, 100, 800, 600 }, 400, 900);
	CHECK(pb.x == 300 && pb.w == 400 && pb.y == 100 && pb.h == 600, "pseudo box %d %d %d %d",
		pb.x, pb.y, pb.w, pb.h);
	/* actions */
	struct tile_action a;
	char err[200];
	CHECK(tile_action_parse("togglespecialworkspace magic", &a, err, sizeof err)
		&& a.act == TILE_ACT_SPECIAL, "togglespecialworkspace");
	CHECK(tile_action_parse("workspace special", &a, err, sizeof err) && a.act == TILE_ACT_SPECIAL,
		"workspace special toggles");
	CHECK(tile_action_parse("movetoworkspace special", &a, err, sizeof err)
		&& a.act == TILE_ACT_TO_WORKSPACE && a.arg == TILE_WS_SPECIAL, "movetoworkspace special");
	CHECK(tile_action_parse("changegroupactive b", &a, err, sizeof err)
		&& a.act == TILE_ACT_GROUP_ACTIVE && a.arg == -1, "changegroupactive b");
	CHECK(tile_action_parse("togglegroup", &a, err, sizeof err) && a.act == TILE_ACT_GROUP,
		"togglegroup");
	CHECK(tile_action_parse("pseudo", &a, err, sizeof err) && a.act == TILE_ACT_PSEUDO, "pseudo");
	CHECK(tile_action_parse("layoutmsg orientationcenter", &a, err, sizeof err)
		&& a.act == TILE_ACT_LAYOUT && a.arg == TILE_LAYOUT_CENTERED, "layoutmsg orientationcenter");
	CHECK(tile_action_parse("layoutmsg mfact +0.1", &a, err, sizeof err)
		&& a.act == TILE_ACT_RATIO && !a.abs && a.num > 0.09, "layoutmsg mfact");
	CHECK(tile_action_parse("layout centered", &a, err, sizeof err)
		&& a.arg == TILE_LAYOUT_CENTERED, "layout centered");
	CHECK(tile_action_parse("button super+right down", &a, err, sizeof err)
		&& a.act == TILE_ACT_BUTTON && a.arg == TILE_BTN_RIGHT && a.num == 1.0
		&& (unsigned)a.num2 == TILE_MOD_LOGO, "button super+right down");
	CHECK(!tile_action_parse("button sideways", &a, err, sizeof err), "button sideways refused");
	/* rules */
	struct tile_rule r;
	CHECK(tile_rule_parse("app_id:^foot$ title:scratch pad , float, size 800x500, center", &r,
		err, sizeof err) && !err[0], "rule parses: %s", err);
	CHECK(!strcmp(r.app_id, "^foot$") && !strcmp(r.title, "scratch pad")
		&& r.fx == (TILE_FX_FLOAT | TILE_FX_SIZE | TILE_FX_CENTER) && r.w == 800 && r.h == 500,
		"rule fields [%s] [%s] %x", r.app_id, r.title, r.fx);
	CHECK(tile_rule_matches(&r, "foot", "my scratch pad"), "rule matches");
	{
		/* rr/tile2: app_id: matches the window's own app_id, not only its desktop id */
		struct tile_rule kr, km;
		CHECK(tile_rule_parse("app_id:^kitty-float$ , float", &kr, err, sizeof err), "kitty-float rule");
		const char *no_desktop[] = { "", "kitty-float", NULL };
		CHECK(tile_rules_for_ids(&kr, 1, no_desktop, 3, "~", &km) && (km.fx & TILE_FX_FLOAT),
			"app_id kitty-float with no desktop file: floated");
		const char *plain[] = { "kitty", "kitty", NULL };
		CHECK(!tile_rules_for_ids(&kr, 1, plain, 3, "~", &km), "plain kitty: not floated");
		const char *by_class[] = { "", NULL, "kitty-float" };
		CHECK(tile_rules_for_ids(&kr, 1, by_class, 3, "~", &km), "X11 class kitty-float: floated");
	}
	CHECK(!tile_rule_matches(&r, "footclient", "scratch pad"), "rule anchored");
	CHECK(tile_rule_parse("float, class:^(kitty-float)$", &r, err, sizeof err)
		&& r.fx == TILE_FX_FLOAT, "Hyprland order");
	CHECK(tile_rule_parse("title:x, workspace 3 silent", &r, err, sizeof err) && r.ws == 3
		&& (r.fx & TILE_FX_SILENT), "workspace 3 silent");
	CHECK(!tile_rule_parse("app_id:([, float", &r, err, sizeof err) && err[0], "bad regex refused");
	CHECK(!tile_rule_parse("float", &r, err, sizeof err), "a rule with no match refused");
	/* a comma inside a pattern ({1,3}, [,;], \,) is the pattern's */
	CHECK(tile_rule_parse("title:^Item {1,3}$ , float", &r, err, sizeof err)
		&& !strcmp(r.title, "^Item {1,3}$") && r.fx == TILE_FX_FLOAT, "comma in {m,n}: [%s] %s",
		r.title, err);
	CHECK(tile_rule_matches(&r, "x", "Item   ") && !tile_rule_matches(&r, "x", "Item    "),
		"{1,3} bound kept");
	CHECK(tile_rule_parse("title:a[,;]b, tile", &r, err, sizeof err) && !strcmp(r.title, "a[,;]b")
		&& r.fx == TILE_FX_TILE, "comma in [...]: [%s]", r.title);
	CHECK(tile_rule_parse("title:^Save\\, please$, float, center", &r, err, sizeof err)
		&& !strcmp(r.title, "^Save, please$") && tile_rule_matches(&r, "x", "Save, please")
		&& r.fx == (TILE_FX_FLOAT | TILE_FX_CENTER), "escaped comma: [%s]", r.title);
	CHECK(!tile_rule_parse("app_id:x, teleport", &r, err, sizeof err), "unknown effect refused");
	CHECK(tile_rule_parse("app_id:x, opacity 0.8, pin", &r, err, sizeof err) && err[0]
		&& r.fx == TILE_FX_PIN, "opacity left out, said");
	struct tile_conf c;
	tile_conf_defaults(&c);
	tile_conf_key(&c, "rule", "app_id:foot, float", err, sizeof err);
	tile_conf_key(&c, "rule", "title:^two$, tile, workspace 2", err, sizeof err);
	struct tile_rule m;
	CHECK(tile_rules_for(c.rules, c.n_rules, "foot", "two", &m) && (m.fx & TILE_FX_TILE)
		&& !(m.fx & TILE_FX_FLOAT) && m.ws == 2, "later rule wins: %x", m.fx);
	CHECK(!tile_rules_for(c.rules, c.n_rules, "kitty", "one", &m), "no rule for kitty");
	/* gaps and the mouse */
	CHECK(tile_conf_key(&c, "tiling_gap", "10", err, sizeof err) && c.gap_pt == 10
		&& c.gap_out_pt == 10, "tiling_gap both");
	tile_conf_key(&c, "tiling_gap_outer", "20", err, sizeof err);
	tile_conf_key(&c, "tiling_gap_inner", "4", err, sizeof err);
	CHECK(c.gap_pt == 4 && c.gap_out_pt == 20, "inner and outer");
	CHECK(tile_conf_key(&c, "smart_gaps", "yes", err, sizeof err) && c.smart_gaps, "smart_gaps");
	tile_binds_redronin(&c);
	CHECK(c.mouse_move_btn == TILE_BTN_LEFT && c.mouse_move_mods == TILE_MOD_LOGO
		&& c.mouse_size_btn == TILE_BTN_RIGHT, "Super and the mouse by default");
	tile_conf_defaults(&c);
	CHECK(tile_conf_key(&c, "bindm", "SUPER ALT, mouse:272, resizewindow", err, sizeof err)
		&& !err[0] && c.mouse_size_btn == TILE_BTN_LEFT
		&& c.mouse_size_mods == (TILE_MOD_LOGO | TILE_MOD_ALT), "bindm: %s", err);
	tile_binds_redronin(&c);
	CHECK(c.mouse_move_btn == 0, "a bindm line leaves the mouse as it says");
}
/* ---- end rr/tiling ---- */

/* ---- rr/tiling, the second set: masters, the master's side, the new
 * actions and keys, double clicks ---- */
static void test_rr_tiling2(void)
{
	struct tile_box area = { 0, 0, 1200, 800 }, out[8];
	struct tile_shape sh = { 2, false, false };
	tile_arrange_shape(TILE_LAYOUT_MASTER, area, 4, 0.5, 0, 0, &sh, out);
	CHECK(out[0].x == 0 && out[1].x == 0 && out[0].w == 600 && out[0].h == 400
		&& out[1].y == 400 && out[2].x == 600 && out[3].x == 600,
		"two masters: %d,%d %dx%d / %d,%d / %d", out[0].x, out[0].y, out[0].w, out[0].h,
		out[1].x, out[1].y, out[2].x);
	sh = (struct tile_shape){ 1, false, true };
	tile_arrange_shape(TILE_LAYOUT_MASTER, area, 3, 0.5, 0, 0, &sh, out);
	CHECK(out[0].x == 600 && out[1].x == 0 && out[2].x == 0, "orientation right: master %d",
		out[0].x);
	sh = (struct tile_shape){ 1, true, true };
	tile_arrange_shape(TILE_LAYOUT_MASTER, area, 3, 0.5, 0, 0, &sh, out);
	CHECK(out[0].y == 400 && out[0].w == 1200 && out[1].y == 0, "orientation bottom: %d,%d %d",
		out[0].x, out[0].y, out[0].w);
	sh = (struct tile_shape){ 5, false, false };
	tile_arrange_shape(TILE_LAYOUT_MASTER, area, 3, 0.5, 0, 0, &sh, out);
	CHECK(out[0].w == 1200 && out[2].w == 1200 && out[2].y > out[1].y, "all masters");
	sh = (struct tile_shape){ 2, false, false };
	tile_arrange_shape(TILE_LAYOUT_CENTERED, area, 5, 0.4, 0, 0, &sh, out);
	CHECK(out[0].x == out[1].x && out[0].x > 0 && out[2].x > out[0].x && out[3].x < out[0].x,
		"centered, two masters in the middle");
	CHECK(tile_ratio_next_preset(0.55) > 0.66 && tile_ratio_next_preset(0.7) < 0.34
		&& tile_ratio_next_preset(1.0 / 3.0) == 0.5, "ratio presets");
	struct tile_action a;
	char err[200];
	static const struct { const char *s; enum tile_act act; int arg; } P[] = {
		{ "moveintogroup l", TILE_ACT_INTO_GROUP, 0 },
		{ "moveoutofgroup", TILE_ACT_OUT_OF_GROUP, 0 },
		{ "moveoutofgroup left", TILE_ACT_OUT_OF_GROUP, 1 },
		{ "lockgroups lock", TILE_ACT_LOCK_GROUPS, 1 },
		{ "lockactivegroup", TILE_ACT_LOCK_GROUP, -1 },
		{ "lockactivegroup unlock", TILE_ACT_LOCK_GROUP, 0 },
		{ "addmaster", TILE_ACT_MASTERS, 1 },
		{ "layoutmsg removemaster", TILE_ACT_MASTERS, -1 },
		{ "layoutmsg orientationnext", TILE_ACT_ORIENT, TILE_ORIENT_NEXT },
		{ "layoutmsg orientationright", TILE_ACT_ORIENT, TILE_ORIENT_RIGHT },
		{ "orientation top", TILE_ACT_ORIENT, TILE_ORIENT_TOP },
		{ "ratio cycle", TILE_ACT_RATIO, 1 },
		{ "fakefullscreen", TILE_ACT_FAKEFULL, 0 },
		{ "fullscreen 1", TILE_ACT_MAXIMIZE, 0 },
		{ "focuscurrentorlast", TILE_ACT_FOCUS_LAST, 0 },
		{ "focusurgentorlast", TILE_ACT_FOCUS_LAST, 1 },
		{ "bringactivetotop", TILE_ACT_TO_TOP, 0 },
		{ "alterzorder top", TILE_ACT_TO_TOP, 0 },
		{ "balance", TILE_ACT_BALANCE, 0 },
		{ "layoutmsg rollnext", TILE_ACT_ROTATE, 1 },
		{ "rotate prev", TILE_ACT_ROTATE, -1 },
		{ "layoutmsg swapnext", TILE_ACT_SWAP_NEXT, 1 },
		{ "layoutmsg swapprev", TILE_ACT_SWAP_NEXT, -1 },
		{ "swapprev", TILE_ACT_SWAP_NEXT, -1 },
		{ "cycleprev", TILE_ACT_CYCLE, -1 },
		{ "minimize", TILE_ACT_MINIMIZE, 0 },
		{ "restorelast", TILE_ACT_RESTORE_LAST, 0 },
		{ "snap left", TILE_ACT_SNAP, 0 },
		{ "layoutmsg swapwithmaster", TILE_ACT_PROMOTE, 0 },
	};
	for (size_t i = 0; i < sizeof P / sizeof P[0]; i++) {
		CHECK(tile_action_parse(P[i].s, &a, err, sizeof err) && a.act == P[i].act
			&& a.arg == P[i].arg, "%s: %s (act %d arg %d)", P[i].s, err, a.act, a.arg);
	}
	CHECK(tile_action_parse("layoutmsg mfact exact 0.4", &a, err, sizeof err) && a.abs
		&& a.num > 0.39 && a.num < 0.41, "mfact exact");
	CHECK(tile_action_parse("button left click 2", &a, err, sizeof err) && a.count == 2
		&& a.num == 2.0 && a.arg == TILE_BTN_LEFT, "button left click 2: %s", err);
	CHECK(!tile_action_parse("button left click 9", &a, err, sizeof err), "click 9 refused");
	CHECK(tile_action_parse("button left click 4", &a, err, sizeof err) && a.count == 4, "click 4");
	CHECK(!tile_action_parse("lockgroups maybe", &a, err, sizeof err), "lockgroups maybe refused");
	CHECK(!tile_action_parse("moveintogroup", &a, err, sizeof err), "moveintogroup needs a way");
	struct tile_rule r;
	CHECK(tile_rule_parse("app_id:x, maximize", &r, err, sizeof err) && r.fx == TILE_FX_MAXIMIZE,
		"rule maximize");
	CHECK(tile_rule_parse("app_id:x, maximize, fullscreen", &r, err, sizeof err)
		&& r.fx == TILE_FX_FULLSCREEN, "rule fullscreen wins over maximize");
	struct tile_conf c;
	tile_conf_defaults(&c);
	CHECK(c.heading_dc == TILE_DC_NONE && c.float_snap == TILE_SNAP_HALVES,
		"double click and snapping as DEsk was made");
	CHECK(tile_conf_key(&c, "heading_double_click", "maximize", err, sizeof err) && !err[0]
		&& c.heading_dc == TILE_DC_MAXIMIZE, "heading_double_click");
	tile_conf_key(&c, "heading_double_click", "sideways", err, sizeof err);
	CHECK(err[0] && c.heading_dc == TILE_DC_MAXIMIZE, "a bad heading_double_click said");
	CHECK(tile_conf_key(&c, "double_click_ms", "350", err, sizeof err) && c.dc_ms == 350,
		"double_click_ms");
	CHECK(tile_conf_key(&c, "double_click_distance", "12", err, sizeof err) && c.dc_dist == 12,
		"double_click_distance");
	CHECK(tile_conf_key(&c, "float_snap", "corners", err, sizeof err)
		&& c.float_snap == TILE_SNAP_CORNERS, "float_snap");
	tile_binds_redronin(&c);
	CHECK(c.n_binds < TILE_BINDS_MAX, "room left after the second set (%d)", c.n_binds);
	uint32_t mods, sym;
	tile_combo_parse("SUPER+CTRL+Left", &mods, &sym, err, sizeof err);
	const struct tile_bind *b = tile_bind_find(&c, mods, &sym, 1);
	CHECK(b && b->action.act == TILE_ACT_SNAP && b->action.dir == TILE_LEFT, "Super+Ctrl+Left snaps");
	tile_combo_parse("SUPER+CTRL+L", &mods, &sym, err, sizeof err);
	b = tile_bind_find(&c, mods, &sym, 1);
	CHECK(b && b->action.act == TILE_ACT_WORKSPACE && b->action.arg == TILE_WS_NEXT,
		"Super+Ctrl+L still the next stack");
	char line[200];
	/* (rr/settings: a master more moved to Super+Ctrl+I; Super+I opens Settings) */
	tile_combo_parse("SUPER+CTRL+I", &mods, &sym, err, sizeof err);
	b = tile_bind_find(&c, mods, &sym, 1);
	CHECK(b && (tile_bind_format(b, line, sizeof line), strstr(line, "addmaster")), "format: %s",
		b ? line : "none");
	tile_combo_parse("SUPER+I", &mods, &sym, err, sizeof err);
	b = tile_bind_find(&c, mods, &sym, 1);
	CHECK(b && b->action.act == TILE_ACT_SETTINGS, "Super+I opens Settings");
	struct tile_action sa;
	CHECK(tile_action_parse("settings sound", &sa, err, sizeof err) && sa.act == TILE_ACT_SETTINGS
		&& !strcmp(sa.cmd, "sound"), "settings takes a leaf: %s", err);
	CHECK(!tile_action_parse("settings ../x", &sa, err, sizeof err), "settings refuses a path");
}
/* ---- end rr/tiling ---- */

/* ---- rr/workstation ---- */
static void test_workstation(void)
{
	struct tile_box out[4];
	struct tile_station st;
	enum tile_layout l;
	tile_station_tray_want(300);
	tile_station_arrange((struct tile_box){ 0, 0, 1920, 1080 }, 2, TILE_STATION_RATIO, 8, 8, out, &st);
	CHECK(st.tray.h == 300, "the tray sized to what it holds %d", st.tray.h);
	tile_station_tray_want(5000);
	tile_station_arrange((struct tile_box){ 0, 0, 1920, 1080 }, 2, TILE_STATION_RATIO, 8, 8, out, &st);
	CHECK(st.tray.h <= st.side.h * 45 / 100, "but never most of the cabinet %d", st.tray.h);
	tile_station_tray_want(0);
	CHECK(tile_layout_parse("workstation", &l) && l == TILE_LAYOUT_WORKSTATION, "parse workstation");
	CHECK(!strcmp(tile_layout_name(TILE_LAYOUT_WORKSTATION), "workstation"), "its name");
	/* 1920x1080 less a bar: the editor 70%, the cabinet the rest, a terminal in its bay */
	struct tile_box a = { 0, 32, 1920, 1048 };
	tile_station_arrange(a, 2, TILE_STATION_RATIO, 8, 8, out, &st);
	CHECK(!st.portrait, "landscape");
	CHECK(st.carcass.x == 8 && st.carcass.y == 40 && st.carcass.h == 1032 - 14, "the carcass to the gap %d",
		st.carcass.h);
	CHECK(out[0].x == 8 + 7 && out[0].y == 40 + st.cornice && out[0].h == st.carcass.h - st.cornice - st.plinth
		&& st.cornice >= 30 && st.plinth >= 14, "editor in the carcass %d,%d %d", out[0].x, out[0].y, out[0].h);
	CHECK(out[0].w >= 1300 && out[0].w <= 1340, "editor wide %d", out[0].w);
	CHECK(st.side.x == out[0].x + out[0].w + 12 && st.side.x + st.side.w == 1912 - 7, "cabinet beside it");
	CHECK(out[1].x >= st.side.x && out[1].x + out[1].w <= st.side.x + st.side.w
		&& out[1].y + out[1].h <= st.tray.y, "terminal in the bay, over the tray");
	CHECK(st.tray.h >= 220 && st.tray.h <= 420 && st.tray.y + st.tray.h == st.side.y + st.side.h,
		"tray at the foot %d", st.tray.h);
	CHECK(out[1].w >= 480, "terminal wide enough %d", out[1].w);
	/* one sheet: the editor keeps its share, the bay waits */
	tile_station_arrange(a, 1, TILE_STATION_RATIO, 8, 8, out, &st);
	CHECK(out[0].w < 1400, "editor alone keeps its share %d", out[0].w);
	/* three: two in the bay, one over the other */
	tile_station_arrange(a, 3, TILE_STATION_RATIO, 8, 8, out, &st);
	CHECK(out[1].x == out[2].x && out[2].y > out[1].y && out[1].h > 200, "two in the bay");
	/* 2560x1440 */
	struct tile_box q = { 0, 0, 2560, 1440 };
	tile_station_arrange(q, 2, TILE_STATION_RATIO, 10, 10, out, &st);
	CHECK(out[0].w >= 1750 && st.tray.h <= 420, "1440p editor %d tray %d", out[0].w, st.tray.h);
	/* a rotated screen: all of it downward */
	struct tile_box pr = { 1920, 0, 1080, 1920 };
	tile_station_arrange(pr, 2, TILE_STATION_RATIO, 8, 8, out, &st);
	CHECK(st.portrait && out[0].w == 1052 && out[0].x == 1934, "portrait editor across %d %d", out[0].w, out[0].x);
	CHECK(st.side.y > out[0].y + out[0].h && out[1].y >= st.side.y && out[1].y + out[1].h <= st.tray.y
		&& out[1].w > 1000, "portrait terminal under it");
	CHECK(out[0].h > 1000, "portrait editor tall %d", out[0].h);
	/* through tile_arrange_shape, the same */
	struct tile_box o2[2];
	tile_arrange_shape(TILE_LAYOUT_WORKSTATION, a, 2, TILE_STATION_RATIO, 8, 8, NULL, o2);
	tile_station_arrange(a, 2, TILE_STATION_RATIO, 8, 8, out, NULL);
	CHECK(!memcmp(o2, out, sizeof o2), "tile_arrange_shape is tile_station_arrange");
	/* a bind */
	struct tile_action act;
	char err[200];
	CHECK(tile_action_parse("workstation", &act, err, sizeof err) && act.act == TILE_ACT_WORKSTATION,
		"workstation action: %s", err);
	CHECK(tile_action_parse("workstation leave", &act, err, sizeof err) && !strcmp(act.cmd, "leave"), "leave");
	CHECK(!tile_action_parse("workstation dance", &act, err, sizeof err), "a bad word");
}
/* ---- end rr/workstation ---- */

int main(void)
{
	layouts();
	ways();
	actions();
	binds();
	test_hypr_actions();
	test_turned();
	test_rr_tiling();   /* rr/tiling */
	test_rr_tiling2();
	test_workstation();   /* rr/workstation */
	if (g_failed) {
		fprintf(stderr, "tile-test: %d failed\n", g_failed);
		return 1;
	}
	printf("tile-test: all passed\n");
	return 0;
}

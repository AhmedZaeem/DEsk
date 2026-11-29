#pragma once
/*
 * The pure parts of laying sheets out side by side (tiling), the desk's
 * stacks of paper (workspaces), and key binds read from shell.conf --
 * knowing nothing of wlroots or the scene, so that tests/tile-test.c can
 * check them. wm.c, section "laying the sheets out", says what they mean
 * on the desk.
 *
 * Added for Red Ronin OS (docs/TILING.md); everything here is off until
 * shell.conf asks for it, so a desk without those keys is the desk as made.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the stacks: Super+1 .. Super+0 */
#define TILE_WS_MAX 10
/* rr/tiling: the scratchpad, a stack of its own let down over the screen
 * from its top edge (togglespecial) and drawn up again */
#define TILE_WS_SPECIAL (TILE_WS_MAX + 1)
/* binds read from shell.conf, at most */
#define TILE_BINDS_MAX 192   /* rr/tiling: room for the Red Ronin set's tiling keys */
#define TILE_CMD_MAX 320

/* How the sheets on one screen are laid out when tiling is on. */
enum tile_layout {
	TILE_LAYOUT_MASTER = 0,  /* one large on the left, the rest stacked on the right */
	TILE_LAYOUT_DWINDLE,     /* each halving what the one before left, turning each time */
	TILE_LAYOUT_COLUMNS,     /* side by side, all as wide */
	TILE_LAYOUT_MONOCLE,     /* every one over all of it, the front one seen */
	TILE_LAYOUT_CENTERED,    /* rr/tiling: the master in the middle, the rest either side of it */
	TILE_LAYOUT_WORKSTATION, /* rr/workstation: the editor in its case, the side cabinet by it
	                          * (not one of those `layout next` goes round: TILE_LAYOUT_CYCLE) */
	TILE_LAYOUT_COUNT,
};
/* rr/workstation: the layouts `layout next` goes round (master .. centered) */
#define TILE_LAYOUT_CYCLE TILE_LAYOUT_WORKSTATION

const char *tile_layout_name(enum tile_layout l);
bool tile_layout_parse(const char *s, enum tile_layout *out);

struct tile_box {
	int x, y, w, h;
};

/* n boxes for n sheets, in order, inside area: gap pixels between them and
 * round the edge; ratio the share of the first split (0.1 .. 0.9). Nothing
 * comes out narrower or shorter than 1 pixel. */
/* The same, each way it turns made the other (Super+V, tiling_split):
 * the master on top of a wide screen, columns as rows, dwindle's first
 * split the other way. */
void tile_arrange_turned(enum tile_layout layout, struct tile_box area, int n, double ratio,
	int gap, bool turned, struct tile_box *out);
void tile_arrange(enum tile_layout layout, struct tile_box area, int n, double ratio, int gap,
	struct tile_box *out);
/* rr/tiling: the same with the gap between sheets (gap_in) and the gap round
 * the edge (gap_out) apart (tiling_gap_inner, tiling_gap_outer). */
void tile_arrange_gaps(enum tile_layout layout, struct tile_box area, int n, double ratio,
	int gap_in, int gap_out, bool turned, struct tile_box *out);
/* rr/tiling: what else a stack says of how its sheets lie -- how many masters
 * (addmaster / removemaster; master and centered), and the master's side
 * (Hyprland's orientation): turned puts it on top, mirror on the far side */
#define TILE_MASTERS_MAX 16
struct tile_shape {
	int nmaster;             /* 1 .. TILE_MASTERS_MAX (0 is 1) */
	bool turned;
	bool mirror;
};
void tile_arrange_shape(enum tile_layout layout, struct tile_box area, int n, double ratio,
	int gap_in, int gap_out, const struct tile_shape *shape, struct tile_box *out);

/* ---- rr/workstation (docs/redronin/WORKSTATION.md) ----
 * The workstation layout: the first sheet (the editor, in its case) takes ratio of the
 * screen's width -- of its height less a little on a screen taller than wide, where all of
 * it stacks downward -- and the side cabinet the rest. In the cabinet, the bay (where the
 * rest of the sheets lie, a terminal first, one under the other or side by side, whichever
 * keeps them nearer square) over the tray (the task strips, the incense, the status
 * plate). With one sheet the bay is there, empty. */
struct tile_station {
	struct tile_box carcass; /* the whole cabinet: cornice, rails, plinth and all */
	int cornice, plinth;     /* its rail along the top (the nameboard's) and its foot */
	struct tile_box editor;  /* the first sheet's tile */
	struct tile_box side;    /* the whole cabinet beside (or under) it */
	struct tile_box bay;     /* in it, where the other sheets lie */
	struct tile_box tray;    /* in it, under the bay: drawn, no sheet */
	bool portrait;
};
/* area as tile_arrange_shape has it (gap_out round its edge); out gets n boxes */
void tile_station_arrange(struct tile_box area, int n, double ratio, int gap_in, int gap_out,
	struct tile_box *out, struct tile_station *st);
/* The tray's height the workstation wants, sized to what it holds (0: a share of the
 * cabinet); held under half of the cabinet whatever is asked. */
void tile_station_tray_want(int px);
/* the editor's share the workstation starts with */
#define TILE_STATION_RATIO 0.70
/* ---- end rr/workstation ---- */
/* rr/tiling: the master's side (layoutmsg orientationleft ... orientationcenter);
 * TILE_ORIENT_NEXT / _PREV go round them in that order */
enum tile_orient {
	TILE_ORIENT_LEFT = 0,
	TILE_ORIENT_TOP,
	TILE_ORIENT_RIGHT,
	TILE_ORIENT_BOTTOM,
	TILE_ORIENT_CENTER,      /* the centered layout */
	TILE_ORIENT_COUNT,
};
#define TILE_ORIENT_NEXT (-1)
#define TILE_ORIENT_PREV (-2)
/* the ratio presets "ratio cycle" goes round: 1/3, 1/2, 2/3 -- the next one
 * past r, or the first after the last */
double tile_ratio_next_preset(double r);
/* rr/tiling: a box w x h (a pseudotiled sheet's own size) in the middle of
 * the tile it was given, never bigger than the tile */
struct tile_box tile_pseudo_box(struct tile_box tile, int w, int h);

enum tile_dir {
	TILE_LEFT = 0,
	TILE_RIGHT,
	TILE_UP,
	TILE_DOWN,
};
bool tile_dir_parse(const char *s, enum tile_dir *out);

/* Of boxes[0..n), the one nearest boxes[from] that way: its middle past
 * from's, nearer straight that way than across. -1 for none. */
int tile_pick_dir(const struct tile_box *boxes, int n, int from, enum tile_dir d);

/* Modifiers, numbered as wlroots numbers them (WLR_MODIFIER_*), so this
 * file needs nothing of wlroots. */
#define TILE_MOD_SHIFT 1u
#define TILE_MOD_CTRL 4u
#define TILE_MOD_ALT 8u
#define TILE_MOD_LOGO 64u
#define TILE_MOD_MASK (TILE_MOD_SHIFT | TILE_MOD_CTRL | TILE_MOD_ALT | TILE_MOD_LOGO)

enum tile_act {
	TILE_ACT_NONE = 0,       /* the keys do nothing (a default of the desk's taken off) */
	TILE_ACT_EXEC,           /* cmd, through /bin/sh */
	TILE_ACT_CLOSE,
	TILE_ACT_FULLSCREEN,
	TILE_ACT_MAXIMIZE,       /* opened out, or back */
	TILE_ACT_FOLD,           /* folded, or opened */
	TILE_ACT_FLOAT,          /* the sheet in front out of the tiling, or back in */
	TILE_ACT_TILING,         /* arg: 1 on, 0 off, -1 the other way */
	TILE_ACT_LAYOUT,         /* arg: enum tile_layout, or -1 the next */
	TILE_ACT_RATIO,          /* num: what to add, or (abs) what to make it */
	TILE_ACT_GAP,            /* num: points to add, or (abs) what to make it */
	TILE_ACT_FOCUS,          /* dir */
	TILE_ACT_MOVE,           /* dir: swapped with the one there, or laid that way */
	TILE_ACT_PROMOTE,        /* swapped with the first (the master) */
	TILE_ACT_CYCLE,          /* arg: 1 next, -1 previous, in the tiling's order */
	TILE_ACT_WORKSPACE,      /* arg: 1..10, or TILE_WS_NEXT / _PREV / _BACK */
	TILE_ACT_TO_WORKSPACE,   /* the same, the sheet in front taken there and followed */
	TILE_ACT_TO_WORKSPACE_SILENT, /* taken there, the desk staying */
	TILE_ACT_PIN,            /* the sheet in front on every stack */
	TILE_ACT_CENTER,
	TILE_ACT_TERMINAL,
	TILE_ACT_BROWSER,        /* the standard programs (README, "Standard programs") */
	TILE_ACT_FILES,
	TILE_ACT_EDITOR,
	TILE_ACT_DRAWER,
	TILE_ACT_SHELF,
	TILE_ACT_CONSOLE,
	TILE_ACT_POST,
	TILE_ACT_LOCK,
	TILE_ACT_LOGOUT,
	TILE_ACT_SNIP,           /* rr/capture: cmd "" (an area picked), "screen" or "window" */
	TILE_ACT_CLIPBOARD,
	TILE_ACT_SWITCHER,       /* Alt+Tab's spread */
	TILE_ACT_RELOAD,         /* shell.conf read again */
	TILE_ACT_RESIZE,         /* num, num2: points wider and taller (Hyprland's resizeactive);
	                          * a tiled sheet moves the split it is on */
	TILE_ACT_SPLIT,          /* the tiling turned a quarter (master on top, not at the side) */
	TILE_ACT_LAUNCHER,       /* tile_conf.launcher, or fuzzel, or the bookcase */
	TILE_ACT_WINDOW,         /* Red Ronin: the shoji window behind the desk, open or shut (storm.c) */
	TILE_ACT_LIGHTNING,      /* and lightning outside it, now */
	TILE_ACT_POWER,          /* the power menu (desk-power-menu): nothing happens till one is chosen */
	TILE_ACT_SUSPEND,        /* the machine to sleep */
	TILE_ACT_REBOOT,         /* restart, the windows asked to close first */
	TILE_ACT_POWEROFF,       /* shut down, likewise */
	TILE_ACT_SCREEN,         /* the keys and pointer to the screen that way */
	TILE_ACT_TO_SCREEN,      /* the front sheet to the screen that way, into the stack shown there */
	TILE_ACT_POINTER,        /* the pointer to X Y on the layout, as a mouse would take it (for tests) */
	TILE_ACT_SOUND,          /* Red Ronin: a sound heard by its name (cmd), to choose a chime by */
	TILE_ACT_CABINET,        /* rr/console: the Control Panel's drawers, driven (for tests) */
	TILE_ACT_NOTE,           /* rr/tanzaku: a strip out of the box (cmd "", "new [dye]") or the
	                          * last thrown away back (cmd "undo") */
	/* ---- rr/tiling ---- */
	TILE_ACT_BUTTON,         /* a mouse button: arg BTN code, num 1 down 0 up 2 click; num2 mods held */
	TILE_ACT_PSEUDO,         /* the tiled sheet in front kept at its own size in its tile, or not */
	TILE_ACT_SPECIAL,        /* the scratchpad let down over this screen, or drawn up */
	TILE_ACT_GROUP,          /* the tiled sheet in front made a group, or the group undone */
	TILE_ACT_GROUP_ACTIVE,   /* arg 1 the next sheet of the group in front, -1 the one before */
	TILE_ACT_INTO_GROUP,     /* dir: the sheet in front into the group that way (moveintogroup) */
	TILE_ACT_OUT_OF_GROUP,   /* out of its group, a tile of its own: after it, or arg 1 before */
	TILE_ACT_LOCK_GROUPS,    /* arg 1 lock, 0 unlock, -1 toggle: no sheet joins any group */
	TILE_ACT_LOCK_GROUP,     /* the same for the group in front only (lockactivegroup) */
	TILE_ACT_SNAP,           /* dir: a loose sheet to a half, then a third, two thirds;
	                          * up opened out, down back or to the middle */
	TILE_ACT_MASTERS,        /* arg +1 / -1: a master more or fewer (addmaster, removemaster) */
	TILE_ACT_ORIENT,         /* arg enum tile_orient, or TILE_ORIENT_NEXT / _PREV */
	TILE_ACT_FAKEFULL,       /* the program told it has the whole screen; it keeps its tile */
	TILE_ACT_FOCUS_LAST,     /* arg 0 the sheet that had the keys before (focuscurrentorlast),
	                          * 1 one asking for attention first (focusurgentorlast) */
	TILE_ACT_TO_TOP,         /* the sheet in front over the others (bringactivetotop) */
	TILE_ACT_BALANCE,        /* the stack's sheets made even: dwindle's and columns' halves */
	TILE_ACT_ROTATE,         /* arg +1 / -1: every tiled sheet one place on (rollnext, rollprev) */
	TILE_ACT_MINIMIZE,       /* the sheet in front put by in the scratchpad, out of sight */
	TILE_ACT_RESTORE_LAST,   /* and the last put by back where it came from */
	TILE_ACT_SWAP_NEXT,      /* arg +1 / -1: the sheet in front and the next (or the one
	                          * before) in the order change places (layoutmsg swapnext) */
	TILE_ACT_BRING_WS,       /* arg a stack: shown on the screen the pointer is on, and made
	                          * at home there (focusworkspaceoncurrentmonitor) */
	/* ---- rr/settings ---- */
	TILE_ACT_SETTINGS,       /* Settings opened (desk-settings); cmd: the leaf, if any */
	TILE_ACT_WORKSTATION,    /* rr/workstation: cmd "" or "toggle", "enter", "leave": the editor's
	                          * workstation (docs/redronin/WORKSTATION.md) */
	/* ---- rr/capture ---- */
	TILE_ACT_RECORD,         /* cmd "" (an area picked, as the snip picks it) or "screen" (the
	                          * screen under the pointer, at once): a recording begun, or the
	                          * one going stopped */
	TILE_ACT_COUNT,
};

#define TILE_WS_NEXT (-1)
#define TILE_WS_PREV (-2)
#define TILE_WS_BACK (-3)

/* rr/tiling: what a button action says (TILE_ACT_BUTTON's arg) */
#define TILE_BTN_LEFT 0x110
#define TILE_BTN_RIGHT 0x111
#define TILE_BTN_MIDDLE 0x112

struct tile_action {
	enum tile_act act;
	int arg;
	bool abs;                /* num is a value, not a step */
	double num;
	double num2;             /* resize: the second number (taller) */
	enum tile_dir dir;
	int count;               /* rr/tiling: button ... click N: N clicks, a double click's pace */
	char cmd[TILE_CMD_MAX];
};

/* "focus left", "workspace 3", "exec kitty -e btop", "ratio +0.05" ...
 * false, with why in err, for anything else. */
bool tile_action_parse(const char *s, struct tile_action *out, char *err, size_t errn);
const char *tile_act_name(enum tile_act a);
/* ---- rr/shelf-perf: test-only actions, desk-ctl's "do" alone ----
 * "click" (left, or "click right") and "scroll 15" (down; -15 up) where
 * the pointer is, to drive the desk from a test. Past TILE_ACT_COUNT, so
 * not one of the binds' actions: no name in tile_act_name, and
 * tile_action_parse (binds, shell.conf) never gives one. */
#define TILE_ACT_TEST_CLICK ((enum tile_act)(TILE_ACT_COUNT + 1))
#define TILE_ACT_TEST_SCROLL ((enum tile_act)(TILE_ACT_COUNT + 2))
/* 1: a test action, put in out; 0: not one; -1: one, wrongly given (err) */
int tile_test_action_parse(const char *s, struct tile_action *out, char *err, size_t errn);
/* ---- end rr/shelf-perf ---- */

/* The keys of a bind: "SUPER+SHIFT+H", "ALT+F4", "SUPER+grave". mods as
 * above; sym the key's keysym, made lower case. */
bool tile_combo_parse(const char *s, uint32_t *mods, uint32_t *sym, char *err, size_t errn);

struct tile_bind {
	uint32_t mods, sym;
	struct tile_action action;
};

/* rr/tiling: a window rule, "rule = app_id:REGEX title:REGEX , float, workspace 3".
 * Matches are POSIX extended regexes, kept as text and compiled when a window
 * comes up (a window mapping is rare; a regex_t cannot be copied as the conf
 * is). Every rule that matches is applied, in order, a later one winning. */
#define TILE_RULES_MAX 48
#define TILE_RULE_PAT_MAX 112
enum {
	TILE_FX_FLOAT = 1u << 0,
	TILE_FX_TILE = 1u << 1,
	TILE_FX_WORKSPACE = 1u << 2,
	TILE_FX_SILENT = 1u << 3,
	TILE_FX_SCREEN = 1u << 4,
	TILE_FX_SIZE = 1u << 5,
	TILE_FX_CENTER = 1u << 6,
	TILE_FX_PIN = 1u << 7,
	TILE_FX_PSEUDO = 1u << 8,
	TILE_FX_MAXIMIZE = 1u << 9,   /* opened out as it comes up */
	TILE_FX_FULLSCREEN = 1u << 10,
};
struct tile_rule {
	char app_id[TILE_RULE_PAT_MAX];   /* "" matches any */
	char title[TILE_RULE_PAT_MAX];
	unsigned fx;
	int ws;                  /* 1..10 or TILE_WS_SPECIAL */
	char screen[48];         /* a number (1 the first screen) or a connector, make or model */
	int w, h;                /* size, in the layout's pixels */
};
bool tile_rule_parse(const char *s, struct tile_rule *out, char *err, size_t errn);
bool tile_rule_matches(const struct tile_rule *r, const char *app_id, const char *title);
/* What every matching rule says, merged in order: false when none matched. */
bool tile_rules_for(const struct tile_rule *rules, int n, const char *app_id, const char *title,
	struct tile_rule *merged);
/* rr/tile2: the same, app_id: matched against any of the window's names (its
 * Wayland app_id, X11 class and instance, desktop file id; empty ones skipped) */
bool tile_rules_for_ids(const struct tile_rule *rules, int n, const char *const *ids, int nids,
	const char *title, struct tile_rule *merged);

/* What shell.conf says of these things: the keys tiling, tiling_layout,
 * tiling_ratio, tiling_gap, workspaces_wrap and bind. */
struct tile_conf {
	bool tiling;
	enum tile_layout layout;
	double ratio;
	double gap_pt;           /* in points, between sheets (tiling_gap_inner) */
	double gap_out_pt;       /* rr/tiling: round the edge (tiling_gap_outer; tiling_gap sets both) */
	bool smart_gaps;         /* rr/tiling: a sheet alone in the tiling has no gap round it */
	/* rr/tiling: bindm, the mouse with a modifier held (Super+left moves,
	 * Super+right sizes); 0 for none */
	uint32_t mouse_move_mods, mouse_move_btn, mouse_size_mods, mouse_size_btn;
	bool mouse_set;          /* a bindm line was given: the Red Ronin set leaves the mouse be */
	int n_rules;
	struct tile_rule rules[TILE_RULES_MAX];
	bool ws_wrap;            /* next from the last goes to the first */
	bool ws_per_screen;      /* Red Ronin: each screen shows a stack of its own (Hyprland's way) */
	/* workspace_screen = N TEXT: stack N belongs on the screen whose make,
	 * model, serial or connector has TEXT in it ("" none) */
	char ws_screen[TILE_WS_MAX + 1][64];
	bool binds_default;      /* the Red Ronin set under the binds given (bind_defaults) */
	bool style_redronin;     /* ui_style = redronin: the seal, the stack on the clock */
	bool split_flip;         /* tiling_split = flipped: the layouts turned a quarter */
	char launcher[TILE_CMD_MAX];   /* launcher = CMD: what the launcher action runs */
	bool super_tap_set;      /* super_tap = ACTION given: Super pressed and let go alone */
	struct tile_action super_tap;
	/* rr/tiling: a double click (or a double tap) on a sheet's heading:
	 * heading_double_click, and how soon and how near the second click is
	 * (double_click_ms, 0 the system's: GTK's, else 400; double_click_distance px) */
	int heading_dc;          /* TILE_DC_* */
	int dc_ms;
	int dc_dist;
	int float_snap;          /* TILE_SNAP_*: what a loose sheet let go of at an edge does */
	int n_binds;
	struct tile_bind binds[TILE_BINDS_MAX];
};
enum {
	TILE_DC_NONE = 0,        /* as DEsk was made: a second press takes the sheet again */
	TILE_DC_MAXIMIZE,        /* opened out, or back (into its tile, if it had one) */
	TILE_DC_FOLD,            /* folded into a packet */
};
enum {
	TILE_SNAP_HALVES = 0,    /* as DEsk was made: left or right half, no preview */
	TILE_SNAP_CORNERS,       /* and quarters at the corners, opened out at the top, shown
	                          * on the desk while the hand is there */
	TILE_SNAP_NONE,
};

void tile_conf_defaults(struct tile_conf *c);
/* One shell.conf line's key and value, if it is one of these: true when it
 * was (and then any complaint is in err, empty when there is none). */
bool tile_conf_key(struct tile_conf *c, const char *key, const char *val, char *err, size_t errn);

/* The bind for these keys: the last one given for them wins, as a later line
 * of a file does. NULL when there is none. syms are what the key gives at
 * the level held, and the key's own at the first level (Super+Shift+1 is
 * Super+Shift+exclam as typed and Super+Shift+1 as written). */
const struct tile_bind *tile_bind_find(const struct tile_conf *c, uint32_t mods,
	const uint32_t *syms, int nsyms);

/* The set Red Ronin OS comes with (bind_defaults = redronin): appended
 * under what the file gave, so the file's own win. */
void tile_binds_redronin(struct tile_conf *c);

/* A bind written back as shell.conf has it: "SUPER+SHIFT+H  move left" */
void tile_bind_format(const struct tile_bind *b, char *out, size_t n);

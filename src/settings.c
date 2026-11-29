/* desk-settings: Settings.
 *
 * rr/settings (2026-11-28): one place for everything that is set, as the
 * Red Ronin plan had it ("One settings place, redesigned"). The form is an
 * orihon -- a book folded like a screen, the kind a ronin's study keeps its
 * accounts and its sutras in -- open on two of its leaves, its lacquered
 * boards under it, and an index of lacquer tabs standing out of its fore-edge,
 * one to each leaf: Network, Bluetooth, Sound, Displays, Appearance, Keys and
 * tiling, Windows and desk, Power, Notifications, Users and login, Language,
 * Lessons, Programs, About. The left leaf names the part and says how it
 * stands now (the network the machine is on, the speakers in use, the screens
 * as they are laid out, the six themes to choose from); the right leaf is its
 * form. Taking hold of a tab turns one leaf over the fold to it -- the one
 * movement there is; nothing glows under the hand, a row is ruled round.
 *
 * What the shell keeps is written into shell.conf exactly as before; the
 * rest is asked of what does it: NetworkManager and BlueZ over the system bus,
 * PipeWire through wpctl, the screens over Wayland itself, the keys of the desk
 * that is running (settings-live.c). A VPN profile is only named and switched
 * on or off: its settings are never read (settings-live.h).
 *
 * The history, as it was before (the Shell Settings sheet):
 *
 * The shell's own settings, on a sheet of the shell's paper. This is a
 * program like any other on the desk: it asks DEsk for its frame, so it
 * is a sheet with a heading and a turned-down corner, folds, and is thrown
 * away like the rest -- and on that paper, its own surface clear wherever
 * nothing is drawn, it draws a folder with a pad in each of its pockets,
 * and prints its form on the pads' sheets. What is chosen goes into
 * $XDG_CONFIG_HOME/desk/shell.conf, which DEsk reads again as soon as
 * it changes; the lines it does not know about are kept as they were.
 *
 * It is also where the rest of the machine is set from, and this is where
 * the line is drawn between what DEsk makes and what it borrows (README.md
 * and docs/design.md have the same line as a table):
 *
 *   DEsk makes      what is drawn as the room and handled as its things --
 *                     windows as paper, the drawer, the shelves, the clock,
 *                     the Control Panel, the post box, the front door, the
 *                     calculator --
 *                     and what only the compositor can do: the keyboard
 *                     and pointer and their keys, the screens and their
 *                     power, going idle, the lock. Its own settings are on
 *                     this form: windows, the size of things, the language,
 *                     the clock, your birthday and the weather, how long
 *                     the screen stays on and whether the desk locks then.
 *   both              DEsk draws the thing, a program or service does the
 *                     work: the volume knob and mute (PipeWire or
 *                     PulseAudio), the brightness (logind), the Wi-Fi and
 *                     Bluetooth levers, the post box (the desk is the
 *                     notification daemon), the tray's slips (the applets'
 *                     own items), the clock's MEDIA page (MPRIS),
 *                     screenshots (grim).
 *   other programs    network connections, Bluetooth devices, sound devices
 *                     and each program's volume, where the screens stand
 *                     and their resolution, printers, the look of other
 *                     programs, default programs, disks -- and the programs
 *                     themselves, the classic GTK ones of Xfce and MATE
 *                     first; and the DEsk Experience Index, desk-index,
 *                     which is a program of its own.
 *
 * Each job on the third line is a row on the System pad (the other tab), with
 * the programs that do it in the order they are preferred: Xfce's, MATE's and ones that
 * stand alone, as plain as the desk is -- never KDE's System Settings or
 * kcmshell, which do not work outside Plasma. The first that is installed
 * is started, let go of, with the session's environment; with none, the row
 * is printed faint and, if a package here brings one, names it by the name
 * it goes by on this system (Debian's, Ubuntu's or Arch's).
 *
 * What does not work here is not offered, as tried in DEsk with a GTK
 * program beside it. MATE's appearance, display, keyboard and mouse
 * dialogs are X11 programs that crash on a Wayland display, and what they
 * write is put into effect only by MATE's settings daemon, on X. Xfce's
 * keyboard and mouse dialogs say they work on X11 only: under Wayland the
 * compositor has the keyboard and the pointer. nwg-displays speaks to sway
 * and Hyprland only.
 *
 * Only programs that need nothing running beside them are offered.
 * wdisplays puts where the screens stand into effect through
 * wlr-output-management itself, and DEsk keeps what is put into effect
 * that way (desk/displays.conf), so the screens stand the same at the next
 * login. nwg-look writes the look of programs itself where GTK on Wayland
 * reads it: GSettings' org.gnome.desktop.interface, and GTK's settings.ini;
 * where it is not packaged (Ubuntu 24.04), GNOME's Tweaks writes the same
 * GSettings. Xfce's display and appearance dialogs are not offered: they
 * put nothing into effect (4.20 and on) without xfsettingsd running, and
 * xfsettingsd, as it starts, copies Xfce's own defaults into
 * org.gnome.desktop.interface over what was set there -- Xfce's theme, the
 * Tango icons, Sans 10 -- so every GTK program would look different though
 * nothing was changed. */

#define _GNU_SOURCE
#include "theme.h"
#include "agenda.h"
#include "apps.h"
#include "compat.h"
#include "desk.h"
#include "fonts.h"
#include "i18n.h"
#include "sound.h"
#include "settings-live.h"
#include "confput.h"

#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <poll.h>
#include <pwd.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#ifdef DESK_HAVE_WL_CURSOR
#include <wayland-cursor.h>
#endif

#include "xdg-shell-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"

/* The window: the book open on two leaves, the tabs standing out of its
 * fore-edge to the right. As big as that takes, and no bigger than the desk. */
#define FORM_W 1040
#define FORM_H_MAX 720
#define BOOK_M 16.0         /* round the book: the boards' edge, and the leaves under */
#define TAB_OUT 166.0       /* how far the tabs stand out of the fore-edge */
#define TAB_STEP_MAX 40.0
#define LEAF_W_MIN 236.0    /* the left leaf; narrower than ONE_LEAF_W, it is one leaf */
#define LEAF_W_MAX 330.0
#define ONE_LEAF_W 760.0
#define HEAD_H 76.0         /* one leaf: the part's name over its form */
/* a leaf turned over the fold, and how much longer it takes as the desk's
 * Motion says (swift .. gentle) */
#define LEAF_S 0.46
/* a sample chosen coming out of its fan, and the one before going back in */
#define FAN_S 0.45
/* and the order for it signed, before it is sent */
#define SIGN_S 1.3
#define PAGES_MAX 16
/* DESK_SLOW=n, as the shell has it: what moves takes n times as long */
static double g_slow = 1.0;

/* A program part of the machine is set in: its name on PATH. */
struct prog {
	const char *bin;
};

/* Which names packages go by here (os_read), as the package lists of Debian
 * 13, Ubuntu 24.04 and 26.04, Arch and Fedora have them: Debian's and
 * Ubuntu's as they are from Debian 13 and Ubuntu 26.04 on; as they were
 * before those, when nm-connection-editor came in network-manager-gnome and
 * nwg-look was not packaged; Arch's; and Fedora's. */
enum { PKG_NOW, PKG_BEFORE, PKG_ARCH, PKG_FEDORA, PKG_KINDS };

/* What an action opens: the programs that do it, in the order they are
 * preferred; a package that brings the first of them that is packaged, by
 * the name it goes by in each kind of system -- where none is given, the
 * one Debian and Ubuntu give it now, and where it is "", nothing packaged
 * there does it; and what of the compositor's, if anything, all of them
 * need (a Wayland global's name). */
struct opens {
	const struct prog *progs;
	const char *pkg[PKG_KINDS];
	const char *needs;
};

/* What is on the form, in order: the key in shell.conf, what is printed,
 * for a choice its words and the values they are written as, and for an
 * action what it opens. */
/* S_ASK: something for the desk to do now (Restore Desk), asked for once:
 * words[0] on its button, vals[0] what it is asked (wm.c termites_requests),
 * def 1 (an action's value: there is something to do) */
/* S_SIGN: the order on its sheet signed (what the desk is made of): the
 * choices of fans on the sheet are only ticked until then, and written when
 * the signature is; words[0] what is pencilled where it is to be signed */
/* rr/settings:
 * S_CHAPTER: a leaf of the book, and its tab -- key its name for --section, label
 *   what the tab says, note what the left leaf says of it; words[0] its name in
 *   Japanese, under it while the desk is in another language.
 * S_LIVE: a place for one of what the machine has now (key: wifi, vpn, bt, screen),
 *   an action row filled in from what was asked (live_apply), and on the form only
 *   while there is something in it.
 * S_TEXT: a table to read (key: binds, about), filled in the same way.
 * S_OPEN: a file or a page opened in its own program -- vals[0] "conf:NAME" (a file
 *   beside shell.conf) or "url:..." -- words[0] on its button.
 * S_DO: something done here and now -- vals[0] "chime" (the letter's chime heard),
 *   "greeter" (the login door made again), "ctl:ACTION" (the desk asked to do ACTION,
 *   as a key bind would) -- words[0] on its button.
 * A key that starts with '@' is not shell.conf's: the machine's own (the Wi-Fi radio,
 *   the speakers, the volume), read and set as it is (live_set). */
enum { S_SECTION, S_CHECK, S_CHOICE, S_DATE, S_ACTION, S_ASK, S_SIGN, S_CHAPTER, S_LIVE,
	S_TEXT, S_OPEN, S_DO };
struct setting {
	int kind;
	const char *key;
	const char *label;
	const char *note;
	const char *const *words;
	const char *const *vals;
	int def;
	const struct opens *opens;
};

/* and a sixth, when shell.conf holds a size none of these is -- a display
 * tool (wdisplays, Xfce's Display settings) writes the scale it was given
 * there -- so the form shows the size the desk is at (val_choice) */
static char g_scale_word[16], g_scale_val[16];
static const char *SCALE_WORDS[] = { "Automatic", "100%", "125%", "150%", "200%", NULL, NULL };
static const char *SCALE_VALS[] = { "auto", "1", "1.25", "1.5", "2", NULL };
/* how much is drawn, the most first (shell.conf graphics; desk.h's enum
 * desk_gfx the other way round) */
static const char *const GFX_WORDS[] = { "Ultra", "High", "Medium", "Low", "2D Fallback", NULL };
static const char *const GFX_VALS[] = { "ultra", "high", "medium", "low", "2d" };
#define GFX_2D 4
static const char *const MOTION_WORDS[] = { "Swift", "Brisk", "Normal", "Gentle", NULL };
static const char *const MOTION_VALS[] = { "swift", "brisk", "normal", "gentle" };
static const char *const BOUNCE_WORDS[] = { "Normal", "Low", "None", NULL };
/* (2026-11-12, the owner: 夜間モードの強さを選べるように) */
static const char *const NIGHT_WORDS[] = { "night|Light", "night|Normal", "night|Strong",
	"night|Strongest", NULL };
static const char *const NIGHT_VALS[] = { "light", "normal", "strong", "strongest" };
static const char *const BOUNCE_VALS[] = { "normal", "low", "off" };
static const char *const INK_WORDS[] = { "Faded", "Normal", "Dark", "Darkest", NULL };
static const char *const INK_VALS[] = { "faded", "normal", "dark", "darkest" };
static const char *const CLOCK_WORDS[] = { "24-hour", "12-hour", NULL };
static const char *const CLOCK_VALS[] = { "24h", "12h" };
/* ---- themes (shell.conf theme; theme.h, docs/THEMES.md) ----
 * The themes there are, read at the start (themes_listed): none first --
 * the desk as MATERIAL and MAT below have it, as with no theme line --
 * then Ronin Night, then the rest by name. A theme is a folder anyone may
 * add, so this list is not written here. */
#define THEMES_MAX 24
static const char *THEME_WORDS[THEMES_MAX + 2] = { "None: as below" };
static const char *THEME_VALS[THEMES_MAX + 1] = { "none" };
static char g_theme_ids[THEMES_MAX][DESK_THEME_ID], g_theme_names[THEMES_MAX][64];

static void themes_listed(void)
{
	char ids[THEMES_MAX][DESK_THEME_ID];
	int n = desk_theme_list(ids, THEMES_MAX), k = 1;
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < n && k <= THEMES_MAX; i++) {
			bool first = !strcmp(ids[i], DESK_THEME_DEFAULT);
			if (first != (pass == 0)) {
				continue;
			}
			struct desk_theme t;
			desk_theme_load(ids[i], &t, NULL, 0);
			snprintf(g_theme_ids[k - 1], DESK_THEME_ID, "%.47s", ids[i]);
			snprintf(g_theme_names[k - 1], 64, "%.63s", t.name[0] ? t.name : ids[i]);
			THEME_VALS[k] = g_theme_ids[k - 1];
			THEME_WORDS[k] = g_theme_names[k - 1];
			k++;
		}
	}
	THEME_WORDS[k] = NULL;
}

/* what the desk is made of (shell.conf desk_wood, desk_stain) */
static const char *const WOOD_WORDS[] = { "Walnut", "Oak", "Cherry", "Maple", "Ebony", "Negoro",
	"Hinoki", NULL };
static const char *const WOOD_VALS[] = { "walnut", "oak", "cherry", "maple", "ebony", "negoro",
	"hinoki" };
static const char *const STAIN_WORDS[] = { "Natural", "Honey", "Brown", "Dark brown", "Grey", NULL };
static const char *const STAIN_VALS[] = { "natural", "honey", "brown", "dark", "grey" };
/* the mat on the desk (shell.conf desk_mat, desk_mat_size) */
static const char *const MAT_WORDS[] = { "None", "Green", "Navy", "Burgundy", "Charcoal", "Cream",
	"Leather", "Linoleum", "Shitajiki", "Photo", "Clear", NULL };
static const char *const MAT_VALS[] = { "none", "green", "navy", "burgundy", "charcoal", "cream",
	"leather", "linoleum", "shitajiki", "photo", "clear" };
static const char *const MATSZ_WORDS[] = { "Small", "Medium", "Large", "Full", NULL };
static const char *const MATSZ_VALS[] = { "small", "medium", "large", "full" };
/* what lies under a clear one (desk_mat_under), and desk-mat asked for pictures
 * for it (wm.c termites_requests) */
static const char *const MATUNDER_WORDS[] = { "Free", "Full screen", NULL };
static const char *const MATUNDER_VALS[] = { "free", "whole" };
static const char *const MATPICK_WORDS[] = { "Lay them \xe2\x80\xba", NULL };
static const char *const MATPICK_VALS[] = { "mat-pick" };
static const char *const MATWHOLE_WORDS[] = { "Choose \xe2\x80\xba", NULL };
static const char *const MATWHOLE_VALS[] = { "mat-whole" };
/* the order for what the desk is made of, signed */
static const char *const SIGN_WORDS[] = { "Sign here \xe2\x80\xba", NULL };
/* Wood Maintenance (wm.c, termites_*) */
static const char *const TERM_WAIT_WORDS[] = { "30 sec", "1 min", "2 min", "5 min", NULL };
static const char *const TERM_WAIT_VALS[] = { "30", "60", "120", "300" };
static const char *const TERM_LEVEL_WORDS[] = { "One curious guest", "A small colony",
	"Call the exterminator", NULL };
static const char *const TERM_LEVEL_VALS[] = { "curious", "colony", "infestation" };
static const char *const RESTORE_WORDS[] = { "Restore \xe2\x80\xba", NULL };
static const char *const RESTORE_VALS[] = { "restore" };
static const char *const PREVIEW_WORDS[] = { "Show me \xe2\x80\xba", NULL };
static const char *const PREVIEW_VALS[] = { "preview" };
/* Red Ronin: the dojo's lessons, replayed (wm.c termites_requests) */
static const char *const LESSONS_WORDS[] = { "Replay \xe2\x80\xba", NULL };
static const char *const LESSONS_VALS[] = { "lessons" };
static const char *const SOUND_WORDS[] = { "Off", "Quiet", "Few", "All", NULL };
/* (few, the default: only the sounds that tell something; all: every one, as DEsk had them) */
static const char *const SOUND_VALS[] = { "off", "quiet", "few", "all" };
/* Red Ronin sound: what a letter rings, and what of the rain is heard */
static const char *const CHIME_WORDS[] = { "Furin", "Rin", "Shishi-odoshi", "Koto", "Mokugyo",
	"Kane", "Shakuhachi", "None", NULL };
static const char *const CHIME_VALS[] = { "furin", "rin", "shishi", "koto", "mokugyo", "kane",
	"shakuhachi", "none" };
static const char *const RAIN_WORDS[] = { "As it comes", "Drizzle", "Steady", "Downpour",
	"On the roof", "On the bamboo", NULL };
static const char *const RAIN_VALS[] = { "mixed", "drizzle", "steady", "downpour", "roof",
	"bamboo" };
/* each language in its own words, as a language is always offered */
static const char *const LANG_WORDS[] = { "Automatic", "English",
	"\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e",   /* 日本語 */
	"\xe4\xb8\xad\xe6\x96\x87\xef\xbc\x88\xe7\xae\x80\xe4\xbd\x93\xef\xbc\x89",   /* 中文（简体） */
	"\xed\x95\x9c\xea\xb5\xad\xec\x96\xb4",   /* 한국어 */
	"Espa\xc3\xb1ol", "Fran\xc3\xa7" "ais", "Deutsch", NULL };
static const char *const LANG_VALS[] = { "auto", "en", "ja", "zh", "ko", "es", "fr", "de" };
static const char *const SCREEN_OFF_WORDS[] = { "Never", "1 min", "2 min", "5 min", "10 min",
	"15 min", "30 min", NULL };
static const char *const SCREEN_OFF_VALS[] = { "never", "1", "2", "5", "10", "15", "30" };
static const char *const PLUGGED_OFF_WORDS[] = { "Never", "As on battery", "5 min", "10 min",
	"15 min", "30 min", "60 min", NULL };
static const char *const PLUGGED_OFF_VALS[] = { "never", "same", "5", "10", "15", "30", "60" };
/* The drawer's terminal (app.terminal): the programs filed as a terminal,
 * each by its name, found where the desk finds programs (terminals_find);
 * Automatic, the first of DEsk's usual ones that is installed (apps.c);
 * and one shell.conf names that is none of these, as it is written
 * (val_choice). */
#define TERMINALS_MAX 24
static const char *TERMINAL_WORDS[TERMINALS_MAX + 3] = { "Automatic", NULL };
static const char *TERMINAL_VALS[TERMINALS_MAX + 3] = { "auto", NULL };
static int g_terminals = 1;
static const char *const KEYS_WORDS[] = { "With fingers and no keyboard", "Always", "Never", NULL };
static const char *const KEYS_VALS[] = { "auto", "always", "never" };
static const char *const SPEED_WORDS[] = { "Slow", "Normal", "Fast", NULL };
static const char *const SPEED_VALS[] = { "slow", "normal", "fast" };
/* the layouts most keyboards are; shell.conf takes any that xkb knows */
static const char *const LAYOUT_WORDS[] = { "The machine's", "English (US)", "English (UK)",
	"Japanese", "German", "French", "Spanish", "Italian", "Portuguese", "Portuguese (Brazil)",
	"Russian", "Korean", "Swedish", "Norwegian", "Danish", "Finnish", NULL };
static const char *const LAYOUT_VALS[] = { "system", "us", "gb", "jp", "de", "fr", "es", "it",
	"pt", "br", "ru", "kr", "se", "no", "dk", "fi" };
/* and the second: those, and the scripts a second layout is most often for */
static const char *const SECOND_WORDS[] = { "None", "English (US)", "English (UK)", "Japanese",
	"German", "French", "Spanish", "Italian", "Portuguese", "Portuguese (Brazil)", "Russian",
	"Korean", "Swedish", "Norwegian", "Danish", "Finnish", "Arabic", "Persian", "Hebrew", "Greek",
	"Ukrainian", "Hindi", "Thai", NULL };
static const char *const SECOND_VALS[] = { "none", "us", "gb", "jp", "de", "fr", "es", "it", "pt",
	"br", "ru", "kr", "se", "no", "dk", "fi", "ara", "ir", "il", "gr", "ua", "in", "th" };
static const char *const SWITCH_WORDS[] = { "Alt+Shift", "Super+Space", "Ctrl+Shift", "Caps Lock",
	NULL };
static const char *const SWITCH_VALS[] = { "alt_shift", "super_space", "ctrl_shift", "caps_lock" };

/* The programs the rest of the machine is set in (see the top). */
static const struct prog P_NETWORK[] = { { "nm-connection-editor" }, { NULL } };
static const struct prog P_BLUETOOTH[] = { { "blueman-manager" }, { NULL } };
static const struct prog P_SOUND[] = { { "pavucontrol" }, { "pavucontrol-qt" },
	{ "mate-volume-control" }, { NULL } };
static const struct prog P_DISPLAYS[] = { { "wdisplays" }, { NULL } };
static const struct prog P_PRINTERS[] = { { "system-config-printer" }, { NULL } };
static const struct prog P_LOOK[] = { { "nwg-look" }, { "gnome-tweaks" }, { NULL } };
static const struct prog P_DEFAULTS[] = { { "xfce4-mime-settings" },
	{ "mate-default-applications-properties" }, { NULL } };
static const struct prog P_DISKS[] = { { "gnome-disks" }, { NULL } };
static const struct prog P_INDEX[] = { { "desk-index" }, { NULL } };
static const struct prog P_COLOUR[] = { { "xfce4-color-settings" }, { NULL } };
static const struct prog P_USAGE[] = { { "qdirstat" }, { "baobab" }, { NULL } };
static const struct prog P_INPUT[] = { { "ibus-setup" }, { "fcitx5-config-qt" }, { NULL } };
static const struct prog P_TIME[] = { { "lxqt-admin-time" }, { NULL } };
static const struct prog P_FACE[] = { { "mugshot" }, { NULL } };
static const struct prog P_USERS[] = { { "lxqt-admin-user" }, { NULL } };
static const struct prog P_KEYS[] = { { "seahorse" }, { NULL } };
static const struct prog P_SOFTWARE[] = { { "gpk-application" }, { "gnome-software" }, { NULL } };
static const struct prog P_BACKUP[] = { { "backintime-qt" }, { "deja-dup" }, { NULL } };
static const struct prog P_TASKS[] = { { "xfce4-taskmanager" }, { "gnome-system-monitor" },
	{ NULL } };
static const struct prog P_ABOUT[] = { { "hardinfo2" }, { "cpu-x" }, { NULL } };

/* network-manager-gnome is only a transitional package now, which brings
 * nm-connection-editor and the panel applet */
static const struct opens O_NETWORK = { P_NETWORK,
	{ "nm-connection-editor", "network-manager-gnome" }, NULL };
static const struct opens O_BLUETOOTH = { P_BLUETOOTH, { "blueman" }, NULL };
static const struct opens O_SOUND = { P_SOUND, { "pavucontrol" }, NULL };
/* screens are arranged through the compositor, which has to offer it */
static const struct opens O_DISPLAYS = { P_DISPLAYS, { "wdisplays" }, "zwlr_output_manager_v1" };
static const struct opens O_PRINTERS = { P_PRINTERS, { "system-config-printer" }, NULL };
/* before, there was no nwg-look, and Fedora has none: GNOME's Tweaks writes
 * the same GSettings */
static const struct opens O_LOOK = { P_LOOK, { "nwg-look", "gnome-tweaks", NULL, "gnome-tweaks" },
	NULL };
static const struct opens O_DEFAULTS = { P_DEFAULTS, { "xfce4-settings" }, NULL };
static const struct opens O_DISKS = { P_DISKS, { "gnome-disk-utility" }, NULL };
static const struct opens O_INDEX = { P_INDEX, { NULL }, NULL };
/* the classic-looking ones first (QDirStat, Back In Time); Arch has them
 * only in the AUR, and GNOME's for them in its own repositories */
static const struct opens O_COLOUR = { P_COLOUR, { "xfce4-settings" }, NULL };
static const struct opens O_USAGE = { P_USAGE, { "qdirstat", "qdirstat", "baobab" }, NULL };
/* Fedora keeps IBus's setup apart from IBus */
static const struct opens O_INPUT = { P_INPUT, { "ibus", NULL, NULL, "ibus-setup" }, NULL };
static const struct opens O_TIME = { P_TIME, { "lxqt-admin" }, NULL };
/* Fedora has no Mugshot */
static const struct opens O_FACE = { P_FACE, { "mugshot", NULL, NULL, "" }, NULL };
static const struct opens O_USERS = { P_USERS, { "lxqt-admin" }, NULL };
static const struct opens O_KEYS = { P_KEYS, { "seahorse" }, NULL };
static const struct opens O_SOFTWARE = { P_SOFTWARE, { "gnome-packagekit" }, NULL };
static const struct opens O_BACKUP = { P_BACKUP, { "backintime-qt", "backintime-qt", "deja-dup" },
	NULL };
static const struct opens O_TASKS = { P_TASKS, { "xfce4-taskmanager" }, NULL };
/* hardinfo2 is not in Ubuntu 24.04 */
static const struct opens O_ABOUT = { P_ABOUT, { "hardinfo2", "cpu-x" }, NULL };

/* ---- rr/settings: the words of the new parts ---- */
static const char *const TILE_LAYOUT_WORDS[] = { "Master", "Dwindle", "Columns", "Monocle",
	"Centred", NULL };
static const char *const TILE_LAYOUT_VALS[] = { "master", "dwindle", "columns", "monocle",
	"centered" };
static const char *const GAP_WORDS[] = { "None", "2", "4", "6", "8", "12", "16", NULL };
static const char *const GAP_VALS[] = { "0", "2", "4", "6", "8", "12", "16" };
static const char *const FFM_WORDS[] = { "No", "Yes", "Yes, and bring it forward", NULL };
static const char *const FFM_VALS[] = { "no", "yes", "raise" };
static const char *const TAP_WORDS[] = { "The launcher", "All Apps", "The drawer", "Nothing",
	NULL };
static const char *const TAP_VALS[] = { "launcher", "shelf", "drawer", "none" };
static const char *const SLEEP_WORDS[] = { "Never", "As on battery", NULL };
/* (rr/term's and rr/workstation's keys, as those read them) */
static const char *const TERM_STYLE_WORDS[] = { "Desk", "Plain", NULL };
static const char *const TERM_STYLE_VALS[] = { "desk", "plain" };
static const char *const TERM_THEME_WORDS[] = { "From the theme", "My own", NULL };
static const char *const TERM_THEME_VALS[] = { "yes", "no" };
/* the workstation's editor (docs/redronin/WORKSTATION.md): a desktop file or app id, or none;
 * one written by hand into shell.conf is kept, and none of these is ringed for it */
static const char *const EDITOR_WORDS[] = { "None", "Android Studio", "VS Code", "VSCodium",
	"Cursor", "Zed", "Kate", "gedit", NULL };
static const char *const EDITOR_VALS[] = { "none", "android-studio", "code", "codium", "cursor",
	"zed", "kate", "gedit" };
static const char *const INCENSE_WORDS[] = { "15 minutes", "25 minutes", "45 minutes", "an hour",
	NULL };
static const char *const INCENSE_VALS[] = { "15", "25", "45", "60" };
static const char *const ONOFF_WORDS[] = { "On", "Off", NULL };
static const char *const ONOFF_VALS[] = { "on", "off" };
static const char *const SLEEP_VALS[] = { "never", "allow" };
static const char *const VOLUME_WORDS[] = { "Muted", "25%", "50%", "75%", "100%", NULL };
#define VOLUME_STEPS 4
static const char *const HEAR_WORDS[] = { "Hear it \xe2\x80\xba", NULL };
static const char *const HEAR_VALS[] = { "chime" };
static const char *const GREETER_WORDS[] = { "Make it again \xe2\x80\xba", NULL };
static const char *const GREETER_VALS[] = { "greeter" };
static const char *const POST_WORDS[] = { "Open the post box \xe2\x80\xba", NULL };
static const char *const POST_VALS[] = { "ctl:post" };
static const char *const EDIT_WORDS[] = { "Edit \xe2\x80\xba", NULL };
static const char *const SHELLCONF_VALS[] = { "conf:shell.conf" };
static const char *const DISPLAYSCONF_VALS[] = { "conf:displays.conf" };
static const char *const READ_WORDS[] = { "Read it \xe2\x80\xba", NULL };
static const char *const AI_VALS[] = {
	"url:https://github.com/AhmedZaeem/DEsk/blob/redronin/REDRONIN.md#ai-disclosure" };
/* each leaf's name in Japanese, under its English one */
static const char *const JA_NETWORK[] = { "\xe3\x83\x8d\xe3\x83\x83\xe3\x83\x88\xe3\x83\xaf\xe3\x83\xbc\xe3\x82\xaf", NULL };
static const char *const JA_BLUETOOTH[] = { "Bluetooth", NULL };
static const char *const JA_SOUND[] = { "\xe3\x82\xb5\xe3\x82\xa6\xe3\x83\xb3\xe3\x83\x89", NULL };
static const char *const JA_DISPLAYS[] = { "\xe3\x83\x87\xe3\x82\xa3\xe3\x82\xb9\xe3\x83\x97\xe3\x83\xac\xe3\x82\xa4", NULL };
static const char *const JA_LOOK[] = { "\xe5\xa4\x96\xe8\xa6\xb3", NULL };
static const char *const JA_KEYS[] = { "\xe3\x82\xad\xe3\x83\xbc\xe3\x81\xa8\xe3\x82\xbf\xe3\x82\xa4\xe3\x83\xab\xe9\x85\x8d\xe7\xbd\xae", NULL };
static const char *const JA_WINDOWS[] = { "\xe3\x82\xa6\xe3\x82\xa3\xe3\x83\xb3\xe3\x83\x89\xe3\x82\xa6\xe3\x81\xa8\xe6\x9c\xba", NULL };
static const char *const JA_POWER[] = { "\xe9\x9b\xbb\xe6\xba\x90", NULL };
static const char *const JA_POST[] = { "\xe9\x80\x9a\xe7\x9f\xa5", NULL };
static const char *const JA_USERS[] = { "\xe3\x83\xa6\xe3\x83\xbc\xe3\x82\xb6\xe3\x83\xbc\xe3\x81\xa8\xe3\x83\xad\xe3\x82\xb0\xe3\x82\xa4\xe3\x83\xb3", NULL };
static const char *const JA_LANG[] = { "\xe8\xa8\x80\xe8\xaa\x9e", NULL };
static const char *const JA_LESSONS[] = { "\xe7\xa8\xbd\xe5\x8f\xa4", NULL };
static const char *const JA_PROGRAMS[] = { "\xe3\x83\x97\xe3\x83\xad\xe3\x82\xb0\xe3\x83\xa9\xe3\x83\xa0", NULL };
static const char *const JA_ABOUT[] = { "\xe3\x81\x93\xe3\x81\xae\xe6\x9c\xba\xe3\x81\xab\xe3\x81\xa4\xe3\x81\x84\xe3\x81\xa6", NULL };
#define LIVE_ROW(group) { S_LIVE, group, NULL, NULL, NULL, NULL, 0, NULL }

static const struct setting SETTINGS[] = {
	/* ==== NETWORK ==== */
	{ S_CHAPTER, "#network", "Network", "Wi-Fi, and the VPN and WireGuard profiles "
		"NetworkManager keeps. Passwords, wired connections and new profiles are in "
		"Network connections, at the foot.", JA_NETWORK, NULL, 0, NULL },
	{ S_SECTION, NULL, "WI-FI", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "@wifi", "Wi-Fi", "The radio, for every wireless network.", NULL, NULL, 0,
		NULL },
	LIVE_ROW("wifi"), LIVE_ROW("wifi"), LIVE_ROW("wifi"), LIVE_ROW("wifi"), LIVE_ROW("wifi"),
	LIVE_ROW("wifi"), LIVE_ROW("wifi"), LIVE_ROW("wifi"), LIVE_ROW("wifi"), LIVE_ROW("wifi"),
	{ S_SECTION, NULL, "VPN", "The VPN and WireGuard tunnels this machine has been seen to use, "
		"by name, to turn on and off. Only their names are read here: never their settings, "
		"never their secrets.", NULL, NULL, 0, NULL },
	LIVE_ROW("vpn"), LIVE_ROW("vpn"), LIVE_ROW("vpn"), LIVE_ROW("vpn"), LIVE_ROW("vpn"),
	LIVE_ROW("vpn"), LIVE_ROW("vpn"), LIVE_ROW("vpn"),
	{ S_SECTION, NULL, "EVERYTHING ELSE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Network connections",
		"Wired, Wi-Fi and VPN connections, and their passwords.", NULL, NULL, 0, &O_NETWORK },
	/* ==== BLUETOOTH ==== */
	{ S_CHAPTER, "#bluetooth", "Bluetooth", "The radio, and the devices this machine knows. A "
		"new device is paired on the Control Panel's Bluetooth drawer, where the number it "
		"shows can be checked.", JA_BLUETOOTH, NULL, 0, NULL },
	{ S_SECTION, NULL, "BLUETOOTH", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "@bt", "Bluetooth", "The radio on or off.", NULL, NULL, 0, NULL },
	{ S_SECTION, NULL, "DEVICES", NULL, NULL, NULL, 0, NULL },
	LIVE_ROW("bt"), LIVE_ROW("bt"), LIVE_ROW("bt"), LIVE_ROW("bt"), LIVE_ROW("bt"),
	LIVE_ROW("bt"), LIVE_ROW("bt"), LIVE_ROW("bt"), LIVE_ROW("bt"), LIVE_ROW("bt"),
	{ S_SECTION, NULL, "EVERYTHING ELSE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Bluetooth devices",
		"Pairing headphones, keyboards and phones, and forgetting them.", NULL, NULL, 0,
		&O_BLUETOOTH },
	/* ==== SOUND ==== */
	{ S_CHAPTER, "#sound", "Sound", "Where the sound goes and how loud, the microphone, and "
		"the desk's own sounds.", JA_SOUND, NULL, 0, NULL },
	{ S_SECTION, NULL, "OUTPUT", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "@sink", "Play sound through", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "@volume", "Volume", NULL, VOLUME_WORDS, NULL, 0, NULL },
	{ S_SECTION, NULL, "INPUT", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "@source", "Microphone", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "@mic", "Microphone level", NULL, VOLUME_WORDS, NULL, 0, NULL },
	{ S_SECTION, NULL, "THE DESK'S SOUNDS", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "sound", "Sounds", "Few: only what tells you something -- a chime, the lock, "
		"a refusal, the storm through the open shoji. All: the shutter, the paper, the drawer, "
		"the keys and switches too. Quiet: all of them, softly.", SOUND_WORDS, SOUND_VALS, 2,
		NULL },
	/* rr/capture */
	{ S_CHECK, "capture_audio", "Record the desk's sound with the screen",
		"What the speakers play, in a screen recording (Super+Shift+R, Super+Alt+R). Off: "
		"recordings are silent.", NULL, NULL, 0, NULL },
	/* Red Ronin sound */
	{ S_CHOICE, "notification_sound", "Chime for a letter",
		"Rung as it lands in the box, when a letter is heard arriving: a wind chime of glass or "
		"iron, the altar's singing bowl, the bamboo knocker in the garden, a string of the koto, "
		"the temple's wooden fish, its bell, or a breath through the shakuhachi. None, the "
		"default: a letter comes without one.", CHIME_WORDS, CHIME_VALS, 7, NULL },
	{ S_DO, NULL, "Hear the chime", "As loud as Sounds above has the desk.", HEAR_WORDS,
		HEAR_VALS, 1, NULL },
	{ S_CHOICE, "rain_sound", "Rain through the open window",
		"As it comes: harder and softer as the storm goes. Or always a drizzle, steady rain or a "
		"downpour; or mostly the rain on the roof tiles, or on the bamboo in the garden.",
		RAIN_WORDS, RAIN_VALS, 0, NULL },
	{ S_SECTION, NULL, "EVERYTHING ELSE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Each program's volume",
		"How loud each program is, and the speakers' and microphones' own settings.", NULL,
		NULL, 0, &O_SOUND },
	/* ==== DISPLAYS ==== */
	{ S_CHAPTER, "#displays", "Displays", "The screens as the desk has them now, and how big "
		"things are on them. Where each stands is changed in Arrange screens, and kept in "
		"displays.conf for the next login.", JA_DISPLAYS, NULL, 0, NULL },
	{ S_SECTION, NULL, "SCREENS", NULL, NULL, NULL, 0, NULL },
	LIVE_ROW("screen"), LIVE_ROW("screen"), LIVE_ROW("screen"), LIVE_ROW("screen"),
	LIVE_ROW("screen"), LIVE_ROW("screen"),
	{ S_CHOICE, "scale", "Size of things on the desk",
		"Automatic follows the screen. Bigger things leave less desk; the room is traced "
		"again for it, which takes a moment.", SCALE_WORDS, SCALE_VALS, 0, NULL },
	{ S_CHECK, "auto_rotate", "Turn the screen with the machine",
		"On a tablet, or a laptop that folds back, the built-in screen turns the way it is held, "
		"and its touch screen and pen with it.", NULL, NULL, 1, NULL },
	{ S_CHOICE, "night_strength", "Night colours",
		"How warm NIGHT on the Control Panel turns the screen: the blue taken down, and the "
		"green a little.", NIGHT_WORDS, NIGHT_VALS, 1, NULL },
	{ S_SECTION, NULL, "EVERYTHING ELSE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Arrange screens",
		"Where each screen stands, its resolution and its refresh rate.", NULL, NULL, 0,
		&O_DISPLAYS },
	{ S_OPEN, NULL, "displays.conf", "Where the desk keeps how the screens were last set out, "
		"by hand.", EDIT_WORDS, DISPLAYSCONF_VALS, 1, NULL },
	{ S_ACTION, NULL, "Colour profiles", "How each screen and printer shows colour.", NULL,
		NULL, 0, &O_COLOUR },
	/* ==== APPEARANCE ==== */
	{ S_CHAPTER, "#appearance", "Appearance", "The whole desk at one hour or season: the paper "
		"and its inks, the light through the shoji, the wood, the mat and the door at the lock. "
		"A wood not made here before takes a minute the first time.", JA_LOOK, NULL, 0, NULL },
	{ S_SECTION, NULL, "THEME", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "theme", "Theme", "Choosing one sets MATERIAL and MAT below to its own wood "
		"and mat; change them after as you like.", THEME_WORDS, THEME_VALS, 0, NULL },
	{ S_SECTION, NULL, "MATERIAL", "What the desk is made of, ordered as from a joiner: a wood "
		"and a colour ticked from the samples, and the order signed.", NULL, NULL, 0, NULL },
	{ S_CHOICE, "desk_wood", "What the desk is made of", "Its top, sides and drawer.",
		WOOD_WORDS, WOOD_VALS, 0, NULL },
	{ S_CHOICE, "desk_stain", "Colour", "A stain over the wood, the grain showing through.",
		STAIN_WORDS, STAIN_VALS, 0, NULL },
	{ S_SIGN, NULL, "Apply", "Once signed, the lamp goes down while the room is traced again in it.",
		SIGN_WORDS, NULL, 0, NULL },
	{ S_SECTION, NULL, "MAT", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "desk_mat", "Desk mat",
		"A mat on the desk under the windows: felt, leather tooled in gold, linoleum, a photo, or "
		"a clear sheet over all the desk with pictures under it.", MAT_WORDS, MAT_VALS, 0, NULL },
	{ S_CHOICE, "desk_mat_size", "Size of the desk mat",
		"How much of the desk it covers. A clear one covers all of it.", MATSZ_WORDS, MATSZ_VALS, 1,
		NULL },
	{ S_CHOICE, "desk_mat_under", "Under the clear mat",
		"Free: pictures laid where you like; lift the mat by a corner to move them. Full screen: "
		"one picture under all of it.", MATUNDER_WORDS, MATUNDER_VALS, 0, NULL },
	{ S_ASK, NULL, "Pictures under the clear mat",
		"Chosen from anywhere and laid under it where no window covers them; the mat is made a clear "
		"one if it is not. Put one back in its envelope to take it away.", MATPICK_WORDS,
		MATPICK_VALS, 1, NULL },
	{ S_ASK, NULL, "The mat's picture", "For Photo, and for the clear mat in Full screen.",
		MATWHOLE_WORDS, MATWHOLE_VALS, 1, NULL },
	{ S_SECTION, NULL, "MOTION AND GRAPHICS", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "graphics", "Graphics",
		"How much the desk draws. High is the desk as it is made; Ultra traces the room "
		"finer, and wider on a screen with a GPU to do it; Medium and Low smaller and "
		"plainer. 2D Fallback is for a machine without a GPU, or a virtual machine: no "
		"shadows, nothing fading, blurred or moving, and the room traced once, small and "
		"plain. The room is traced again for it, which takes a moment.",
		GFX_WORDS, GFX_VALS, 1, NULL },
	{ S_CHOICE, "motion", "Motion", "How long everything that moves takes.",
		MOTION_WORDS, MOTION_VALS, 2, NULL },
	{ S_CHOICE, "camera_bounce", "Camera bounce",
		"How far the view swings past what you turn to look at and settles back, and how "
		"the head bobs walking to the front door. Lower it, or turn it off, if it makes you "
		"feel unwell.", BOUNCE_WORDS, BOUNCE_VALS, 0, NULL },
	{ S_CHOICE, "binder_ink", "Binder labels",
		"How dark the names on the binders in the bookcase are typed.",
		INK_WORDS, INK_VALS, 1, NULL },
	{ S_CHECK, "lights_at_login", "Bring the lamp up slowly at login",
		"The room starts dark and the lamp comes up as it is made; the clock counts how far. "
		"Off, it is lit at once.", NULL, NULL, 1, NULL },
	{ S_SECTION, NULL, "EVERYTHING ELSE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Look of other programs",
		"The theme, icons and fonts of other programs' windows. The desk keeps its own look.",
		NULL, NULL, 0, &O_LOOK },
	/* ==== KEYS AND TILING ==== */
	{ S_CHAPTER, "#keyboard", "Keys and tiling", "The keyboard, the pointer, how sheets are "
		"laid side by side, and every key the desk has bound. The binds themselves are lines "
		"in shell.conf (bind = KEYS ACTION; docs/TILING.md).", JA_KEYS, NULL, 0, NULL },
	{ S_SECTION, NULL, "KEYBOARD", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "keyboard_layout", "Keyboard layout",
		"The machine's is the one set for the whole computer. Any other layout xkb knows "
		"can be written into shell.conf.", LAYOUT_WORDS, LAYOUT_VALS, 0, NULL },
	{ S_CHOICE, "keyboard_second", "Second layout",
		"Changed to and back with the keys below.", SECOND_WORDS, SECOND_VALS, 0, NULL },
	{ S_CHOICE, "keyboard_switch", "Change layouts with", NULL, SWITCH_WORDS, SWITCH_VALS, 0,
		NULL },
	{ S_CHOICE, "key_repeat", "Key repeat",
		"How soon a key held down starts repeating, and how fast.", SPEED_WORDS, SPEED_VALS, 1,
		NULL },
	{ S_CHOICE, "onscreen_keyboard", "Keyboard on the screen",
		"When something is to be typed: it comes up by itself. It is in the drawer as well.",
		KEYS_WORDS, KEYS_VALS, 0, NULL },
	{ S_SECTION, NULL, "POINTER", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "tap_to_click", "Tap the touchpad to click",
		"Off, only its buttons click.", NULL, NULL, 1, NULL },
	{ S_CHECK, "natural_scrolling", "Natural scrolling on the touchpad",
		"The page goes the way the fingers do, as on a phone.", NULL, NULL, 0, NULL },
	{ S_CHECK, "natural_scrolling_mouse", "Natural scrolling on the mouse",
		"The wheel the other way round: the page goes the way the wheel turns.", NULL, NULL,
		0, NULL },
	{ S_CHOICE, "pointer_speed", "Pointer speed", "For mice and touchpads alike.",
		SPEED_WORDS, SPEED_VALS, 1, NULL },
	{ S_CHECK, "left_handed", "Buttons for the left hand",
		"The main button on the right, the other on the left.", NULL, NULL, 0, NULL },
	{ S_SECTION, NULL, "TILING", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "tiling", "Lay sheets side by side",
		"Off, every sheet lies where it is put, as on a real desk. Super+W turns it on and "
		"off as well.", NULL, NULL, 0, NULL },
	{ S_CHOICE, "tiling_layout", "Layout", "Master: one big sheet and the rest beside it. "
		"Dwindle: each new one halves the last. Columns side by side; Monocle one at a time; "
		"Centred: the master in the middle.", TILE_LAYOUT_WORDS, TILE_LAYOUT_VALS, 0, NULL },
	{ S_CHOICE, "tiling_gap", "Gap between sheets", "In points, round each sheet and between "
		"them.", GAP_WORDS, GAP_VALS, 3, NULL },
	{ S_CHECK, "smart_gaps", "No gap round a sheet alone", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "focus_follows_mouse", "The keys go to the sheet under the pointer",
		"No: to the one clicked.", FFM_WORDS, FFM_VALS, 0, NULL },
	{ S_CHOICE, "super_tap", "Super pressed on its own opens", NULL, TAP_WORDS, TAP_VALS, 0,
		NULL },
	{ S_SECTION, NULL, "THE KEYS BOUND NOW", "As the desk that is running has them. Super+I "
		"opens Settings.", NULL, NULL, 0, NULL },
	{ S_TEXT, "binds", NULL, NULL, NULL, NULL, 0, NULL },
	{ S_OPEN, NULL, "shell.conf", "Every bind is a line there; the desk reads it again as "
		"soon as it is saved.", EDIT_WORDS, SHELLCONF_VALS, 1, NULL },
	/* ==== WINDOWS AND DESK ==== */
	{ S_CHAPTER, "#windows", "Windows and desk", "The paper the windows are on, the drawer, "
		"the days the desk keeps, and the termites.", JA_WINDOWS, NULL, 0, NULL },
	{ S_SECTION, NULL, "WINDOWS", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "paper_for_all_windows", "Lay every window on paper",
		"Programs that draw their own frame and buttons, such as Firefox, get the shell's "
		"paper too: a margin round them, the turned-down corner, folding, the shadow.",
		NULL, NULL, 1, NULL },
	{ S_CHECK, "throw_closed_windows", "Screw up a closed window and throw it away",
		"Off, a window that is closed simply goes.", NULL, NULL, 1, NULL },
	{ S_CHECK, "corner_on_hover", "Turn a corner up when the pointer rests on it",
		"Off, it turns up only when it is clicked. For windows, letters and binder sheets.",
		NULL, NULL, 1, NULL },
	{ S_SECTION, NULL, "DRAWER AND ALL APPS", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "drawer_closes", "Put the drawer back after something in it is used",
		"Off, it stays out until it is pushed back in.", NULL, NULL, 1, NULL },
	{ S_CHECK, "fold_into_drawer", "Fold windows away into the drawer",
		"Off, a folded window is put down along the front of the desk.", NULL, NULL, 0, NULL },
	{ S_CHECK, "take_sheet", "Carry a program's sheet down to the desk",
		"A program taken out of ALL APPS has its sheet put down where its window will be, "
		"and the window comes onto it.", NULL, NULL, 1, NULL },
	{ S_SECTION, NULL, "DAYS AND WEATHER", NULL, NULL, NULL, 0, NULL },
	/* a date, and nothing said of what comes of it: the days the desk keeps
	 * (this one, Christmas, the New Year) are left to be found */
	{ S_DATE, "birthday", "Your birthday", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "weather", "The real weather at the front door",
		"Rain, snow and fog at the front door as they are where you live: the city your time "
		"zone is named after is looked up on open-meteo.com every half hour, and nothing else "
		"is sent. Off, it is always fine.", NULL, NULL, 1, NULL },
	/* the termites, which had a part of their own (WOOD MAINTENANCE), are the desk's
	 * (2026-11-12, the owner: シロアリは机の項目に移動) */
	{ S_SECTION, NULL, "TERMITES", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "termites_enabled", "Termites when the desk is left alone",
		"After a while with nobody at it, termites come out onto the desk and nibble at it, "
		"and run off when the pointer moves. Only a picture: no file or program is touched.",
		NULL, NULL, 0, NULL },
	{ S_CHOICE, "termites_wait", "Termites come", NULL, TERM_WAIT_WORDS, TERM_WAIT_VALS, 1,
		NULL },
	{ S_CHOICE, "termites_level", "How many", NULL, TERM_LEVEL_WORDS, TERM_LEVEL_VALS, 1,
		NULL },
	{ S_CHECK, "termites_chew_windows", "Nibble the edges of windows",
		"A mark goes with its window when the window moves, and when it closes.", NULL, NULL,
		1, NULL },
	{ S_CHECK, "termites_chew_folded", "Nibble folded windows", NULL, NULL, NULL, 1, NULL },
	{ S_CHECK, "termites_damage_persistent", "Keep their marks in the wood",
		"Between visits and logins, until the desk is restored. Off, it is cleaned up when "
		"they leave.", NULL, NULL, 1, NULL },
	{ S_ASK, NULL, "Restore the desk", "Every mark gone, in the wood and on the paper.",
		RESTORE_WORDS, RESTORE_VALS, 1, NULL },
	{ S_ASK, NULL, "See them now", "They come out at once, and run off when the pointer "
		"moves.", PREVIEW_WORDS, PREVIEW_VALS, 1, NULL },
	/* ==== POWER ==== */
	{ S_CHAPTER, "#power", "Power", "How long the screen stays lit with nobody at the desk, "
		"whether the desk locks then, and what the machine does on the mains and with its "
		"lid shut.", JA_POWER, NULL, 0, NULL },
	{ S_SECTION, NULL, "SCREEN", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "screen_off", "Turn the screen off when the desk is left",
		"After this long without a key or the pointer, the screen goes dark; either brings "
		"it back.", SCREEN_OFF_WORDS, SCREEN_OFF_VALS, 4, NULL },
	{ S_CHOICE, "screen_off_plugged", "And while it is plugged in",
		"On the mains the screen can stay lit, and the desk unlocked, for as long as you like; "
		"pulled out, the wait above counts again.", PLUGGED_OFF_WORDS, PLUGGED_OFF_VALS, 0, NULL },
	{ S_CHECK, "lock_on_screen_off", "Lock the desk when the screen goes off",
		"The desk is then behind the front door, and your password lets you back in. Off, a "
		"key or the pointer is enough.", NULL, NULL, 1, NULL },
	{ S_SECTION, NULL, "SLEEP AND THE LID", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "sleep_plugged", "Let the machine sleep on the mains",
		"Never: plugged in, only a Sleep asked for puts it to sleep.", SLEEP_WORDS, SLEEP_VALS,
		1, NULL },
	{ S_TEXT, "lid", NULL, NULL, NULL, NULL, 0, NULL },
	/* ==== NOTIFICATIONS ==== */
	{ S_CHAPTER, "#notifications", "Notifications", "The desk is the post box: what programs "
		"have to say comes as letters through its slot.", JA_POST, NULL, 0, NULL },
	{ S_SECTION, NULL, "LETTERS", NULL, NULL, NULL, 0, NULL },
	{ S_CHECK, "letter_sound", "Hear a letter arrive",
		"A letter coming through the slot of the post box, and its chime.", NULL, NULL, 1, NULL },
	{ S_CHOICE, "notification_sound", "Chime for a letter", "The same chime as on the Sound "
		"leaf.", CHIME_WORDS, CHIME_VALS, 7, NULL },
	{ S_DO, NULL, "Hear the chime", NULL, HEAR_WORDS, HEAR_VALS, 1, NULL },
	{ S_DO, NULL, "The post box", "Every letter still in it, to read or throw away. Super+N "
		"as well.", POST_WORDS, POST_VALS, 1, NULL },
	/* ==== USERS AND LOGIN ==== */
	{ S_CHAPTER, "#users", "Users and login", "Who you are on this machine, who else can log "
		"in, and the door the login screen shows.", JA_USERS, NULL, 0, NULL },
	{ S_SECTION, NULL, "YOU", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Your name and picture",
		"As the sign on the front door shows them, and the login screen.", NULL, NULL, 0,
		&O_FACE },
	{ S_ACTION, NULL, "Passwords and keys",
		"The passwords programs keep for you, and your SSH and PGP keys.", NULL, NULL, 0,
		&O_KEYS },
	{ S_SECTION, NULL, "THIS MACHINE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Users", "Who else can log in to this computer.", NULL, NULL, 0,
		&O_USERS },
	{ S_DO, NULL, "The login door", "Made again from this desk's own front door, at its hour "
		"and in its weather, with your name and picture on the board, into "
		"~/.cache/desk/greeter. Putting it in place is root's: sudo cp -r "
		"~/.cache/desk/greeter/. /usr/share/sddm/themes/red-ronin-dojo/", GREETER_WORDS,
		GREETER_VALS, 1, NULL },
	/* ==== LANGUAGE ==== */
	{ S_CHAPTER, "#language", "Language", "The words on the desk, the clock, and typing in other "
		"scripts.", JA_LANG, NULL, 0, NULL },
	{ S_SECTION, NULL, "LANGUAGE", NULL, NULL, NULL, 0, NULL },
	{ S_CHOICE, "language", "Language",
		"The words on the desk, and the names programs are filed under.",
		LANG_WORDS, LANG_VALS, 0, NULL },
	{ S_CHOICE, "clock", "Clock", "The clock on the desk, and the times on letters.",
		CLOCK_WORDS, CLOCK_VALS, 0, NULL },
	{ S_SECTION, NULL, "EVERYTHING ELSE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Input method",
		"Typing Japanese, Chinese, Korean and the like: which converters, and the keys that "
		"turn them on.", NULL, NULL, 0, &O_INPUT },
	{ S_ACTION, NULL, "Date and time",
		"The time zone, and setting the clock by the network.", NULL, NULL, 0, &O_TIME },
	/* ==== LESSONS ==== */
	/* ---- Red Ronin: the dojo's lessons (src/lessons.c; wm.c termites_requests) ---- */
	{ S_CHAPTER, "#lessons", "Lessons", "The dojo's ten lessons: the keys of the desk, one at a "
		"time, each sealed when it is done.", JA_LESSONS, NULL, 0, NULL },
	{ S_SECTION, NULL, "THE DOJO", NULL, NULL, NULL, 0, NULL },
	{ S_ASK, NULL, "The dojo's lessons", "The sensei's scroll unrolled on the desk again, "
		"from the first lesson.", LESSONS_WORDS, LESSONS_VALS, 1, NULL },
	/* ==== PROGRAMS ==== */
	{ S_CHAPTER, "#programs", "Programs", "The programs the rest of the machine is set in, each "
		"opening as a window on the desk; and which programs open what.", JA_PROGRAMS, NULL, 0,
		NULL },
	{ S_SECTION, NULL, "WHICH PROGRAM", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Default programs",
		"Which program opens web links, mail and each kind of file. The drawer's web "
		"browser, file manager and text editor are the ones chosen here.", NULL, NULL, 0,
		&O_DEFAULTS },
	{ S_CHOICE, "app.terminal", "Terminal program",
		"The terminal the drawer and Super+Enter open, which Default programs has no say "
		"in. Automatic is the first of the usual ones that is installed.",
		TERMINAL_WORDS, TERMINAL_VALS, 0, NULL },
	{ S_CHOICE, "terminal_style", "Terminal", "Desk: the terminal on the desk's paper, as its "
		"other sheets are. Plain: as the terminal program draws itself.", TERM_STYLE_WORDS,
		TERM_STYLE_VALS, 0, NULL },
	{ S_CHOICE, "terminal_theme", "Terminal colours", "From the theme: its paper and inks. My "
		"own: the terminal program's own colours.", TERM_THEME_WORDS, TERM_THEME_VALS, 0, NULL },
	/* rr/workstation's own keys (docs/redronin/WORKSTATION.md) */
	{ S_CHOICE, "editor", "Workstation editor", "Whose main window gets the workstation: the "
		"choba-dansu beside it, a terminal in its bay, the project on the plate. Any other "
		"program's app id can be written into shell.conf. None: no workstation.", EDITOR_WORDS,
		EDITOR_VALS, 0, NULL },
	{ S_CHOICE, "workstation", "Workstation", "The whole of it, while an editor is named. "
		"Super+Shift+E goes in and out.", ONOFF_WORDS, ONOFF_VALS, 0, NULL },
	{ S_CHECK, "workstation_auto", "Go in as the editor's window comes up", "Off: only Super+Shift+E takes you in.", NULL, NULL, 1,
		NULL },
	{ S_CHECK, "workstation_terminal_slot", "A terminal in the bay", "Started in the project's "
		"folder when there is none.", NULL, NULL, 1, NULL },
	{ S_CHECK, "workstation_strips", "Task strips", "Notes tagged #work on the tray.", NULL, NULL,
		1, NULL },
	{ S_CHECK, "workstation_status", "The project on the plate", "Its branch and changes; off, "
		"only the editor's name.", NULL, NULL, 1, NULL },
	{ S_CHECK, "workstation_incense", "Focus incense", "A stick lit for a stretch of work, burning down.", NULL, NULL, 1, NULL },
	{ S_CHOICE, "workstation_incense_minutes", "One stick burns", "How long one stretch of work is.", INCENSE_WORDS,
		INCENSE_VALS, 1, NULL },
	{ S_CHECK, "workstation_hush", "A lit stick hushes the letters", "No sound for a letter while it burns.", NULL, NULL, 1, NULL },
	{ S_SECTION, NULL, "THE MACHINE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "Printers", "Adding a printer, and what is waiting to be printed.",
		NULL, NULL, 0, &O_PRINTERS },
	{ S_ACTION, NULL, "Disks", "Formatting, partitioning and checking disks and memory sticks.",
		NULL, NULL, 0, &O_DISKS },
	{ S_ACTION, NULL, "Disk usage", "What is taking up the room on a disk, folder by folder.",
		NULL, NULL, 0, &O_USAGE },
	{ S_ACTION, NULL, "Adding and removing programs",
		"Finding programs to put on the shelves, and updating the ones there.", NULL, NULL, 0,
		&O_SOFTWARE },
	{ S_ACTION, NULL, "Backups", "Copies of your files, kept on another disk now and then.",
		NULL, NULL, 0, &O_BACKUP },
	{ S_ACTION, NULL, "What the computer is doing",
		"The programs running, and what each is using.", NULL, NULL, 0, &O_TASKS },
	/* ==== ABOUT ==== */
	{ S_CHAPTER, "#about", "About", "This desk, the machine it is on, and how it was made.",
		JA_ABOUT, NULL, 0, NULL },
	{ S_SECTION, NULL, "THIS DESK", NULL, NULL, NULL, 0, NULL },
	{ S_TEXT, "about", NULL, NULL, NULL, NULL, 0, NULL },
	{ S_OPEN, NULL, "How it was made", "This fork of DEsk was written with AI: Claude, Anthropic's "
		"model, directed by its maintainer, each change reviewed and tested before it was "
		"installed, and none read line by line by a person. REDRONIN.md says all of it.", READ_WORDS,
		AI_VALS, 1, NULL },
	{ S_SECTION, NULL, "THE MACHINE", NULL, NULL, NULL, 0, NULL },
	{ S_ACTION, NULL, "About this computer",
		"What the computer is made of, part by part.", NULL, NULL, 0, &O_ABOUT },
	{ S_ACTION, NULL, "DEsk Experience Index",
		"How this machine does at what the desk asks of it: the processor, the memory, the "
		"graphics and the disk.", NULL, NULL, 0, &O_INDEX },
};
#define N_SETTINGS ((int)(sizeof SETTINGS / sizeof SETTINGS[0]))

struct buffer {
	struct wl_buffer *wl;
	cairo_surface_t *surface;
	void *data;
	size_t size;
	int w, h;
	bool busy;
};

struct app {
	struct wl_display *dpy;
	struct wl_registry *reg;
	struct wl_compositor *comp;
	struct wl_shm *shm;
	struct xdg_wm_base *wm;
	struct zxdg_decoration_manager_v1 *decoman;
	struct wl_seat *seat;
	struct wl_pointer *ptr;
	struct wl_keyboard *kbd;
	struct wl_touch *touch;
	struct wl_surface *surf;
	struct xdg_surface *xsurf;
	struct xdg_toplevel *top;
	struct zxdg_toplevel_decoration_v1 *deco;
#ifdef DESK_HAVE_WL_CURSOR
	struct wl_cursor_theme *cursor_theme;
	struct wl_surface *cursor_surf;
#endif
	struct buffer buf[2];
	int w, h;
	int pending_w, pending_h;
	int pending_mode;         /* 0 its own size, 1 maximised or full screen, 2 resized */
	int bound_w, bound_h;     /* the most the desk has room for (configure_bounds), or 0 */
	int own_w, own_h;         /* its own size: the form's, or as the hand last left it */
	bool configured_once, closed, dirty;
	double px, py;
	int pressed, pressed_opt;
	/* a finger on the sheet (the first; the others are let be): where it went down, and
	 * how far the sheet had been slid then; sliding it, once it has gone further up or
	 * down than a tap goes */
	bool finger;
	int32_t finger_id;
	double finger_x0, finger_y0, finger_scroll0;
	bool finger_slides;
	struct desk_form_row rows[N_SETTINGS];
	const char *opt[N_SETTINGS][DESK_FORM_OPTS];   /* a choice's words, in the language */
	int found[N_SETTINGS];            /* an action: which of its programs is there, or -1 */
	bool offered[N_SETTINGS];         /* and the compositor has what they need */
	char aside[N_SETTINGS][96];       /* what is written when there is nothing to open */
	char named[N_SETTINGS][192];      /* an action's label, with what it opens by name */
	int opening;                      /* the action just used, until its window is up */
	struct timespec opened_at;
	struct desk_shell_form form;   /* the leaf open: its part's rows */
	double total;            /* the form's height, all of it */
	int page;                /* the leaf the book is open at */
	int npages;              /* a leaf to each part (S_CHAPTER) */
	int pg_chapter[PAGES_MAX];     /* its S_CHAPTER row */
	int pg_first[PAGES_MAX], pg_n[PAGES_MAX];   /* the rows of its form */
	double pg_scroll[PAGES_MAX];   /* how far each was slid, kept while it is not open */
	int tab_hover, tab_pressed;    /* the tab under the hand, and taken hold of; -1: none */
	int card_hover, card_pressed;  /* a theme's card on Appearance's left leaf; -1: none */
	double card_box[THEMES_MAX][4];
	int ncards;
	bool leaf_on;            /* a leaf turning over the fold */
	struct timespec leaf_at;
	double leaf_s;
	bool leaf_back;          /* back to an earlier part: it turns from left to right */
	int leaf_w, leaf_h;      /* the window's size it was printed for */
	cairo_surface_t *leaf_old, *leaf_new;   /* the book as it was, and is, without its tabs */
	/* what the machine has now (settings-live.c), and when it was last asked */
	struct live_net net;
	struct live_bt bt;
	struct live_sound snd;
	bool net_read, bt_read, snd_read;
	double live_at;          /* since the clock's start (now_s) */
	double live_again;       /* asked again this soon after something was done */
	char said[160];          /* what the last thing asked said back, if it failed */
	int said_page;
	char binds[16384];
	bool binds_read;
	char lid[192];
	char about[1024];
	int slot[N_SETTINGS];    /* an S_LIVE row: which of its group it is */
	char live_label[N_SETTINGS][128], live_note[N_SETTINGS][192];
	char live_word[N_SETTINGS][96];
	char pw_words[2][LIVE_PW][96];   /* the speakers' and microphones' names, as words */
	char section[32];        /* --section: the leaf to open at */
	bool fan_on;             /* a sample chosen coming out of its fan: its row on the
	                          * sheet, the one chosen before, since when */
	int fan_row, fan_was;
	struct timespec fan_at;
	/* The order for what the desk is made of (its sheet's fans and signature):
	 * their rows; what is ticked and not yet signed for (-1, nothing: as the
	 * desk is), and what shell.conf says the desk is; the signature being
	 * written, since when; signed, and nothing ticked since. */
	int ord_wood, ord_stain, ord_sign;
	int tick_wood, tick_stain;
	int conf_wood, conf_stain;
	bool sign_on, signed_;
	struct timespec sign_at;
	bool icons_done;         /* the programs' icons looked up */
	uint32_t mods;           /* the modifier keys held */
	int date_row;            /* a date being typed in, digit by digit; -1: none */
	char date_typed[5];
	double wheel;            /* the wheel turned over a date's word, not yet a step */
	char path[512];
	struct timespec seen;    /* the file as it was last read */
	off_t seen_size;
	bool seen_there;
};

static void live_apply(struct app *a);

/* ---- shell.conf ---- */

static void conf_path(char *out, size_t n)
{
	const char *cfg = getenv("XDG_CONFIG_HOME");
	const char *home = getenv("HOME");
	if (cfg && *cfg) {
		snprintf(out, n, "%s/desk/shell.conf", cfg);
	} else if (home && *home) {
		snprintf(out, n, "%s/.config/desk/shell.conf", home);
	} else {
		out[0] = '\0';
	}
}

static char *trim(char *s)
{
	while (*s == ' ' || *s == '\t') {
		s++;
	}
	size_t n = strlen(s);
	while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n'
			|| s[n - 1] == '\r')) {
		s[--n] = '\0';
	}
	return s;
}

/* Is this line "key = ..."? Then where its value starts in it. */
static bool line_is(const char *line, const char *key, char *val, size_t n)
{
	char buf[512];
	snprintf(buf, sizeof buf, "%s", line);
	char *s = trim(buf);
	if (*s == '#') {
		return false;
	}
	char *eq = strchr(s, '=');
	if (!eq) {
		return false;
	}
	*eq = '\0';
	if (strcmp(trim(s), key) != 0) {
		return false;
	}
	if (val) {
		snprintf(val, n, "%s", trim(eq + 1));
	}
	return true;
}

/* A date as a row holds it: month * 32 + day, 0 for none. The month and the
 * day only: the year a birthday is in is nobody's business, and is not
 * asked for. */
#define DATE_M(v) ((v) / 32)
#define DATE_D(v) ((v) % 32)
/* shell.conf had a year in it (from a Shell Settings that asked for one):
 * taken out again as it is read (main) */
static bool g_date_had_year;

/* MM-DD, as shell.conf has it -- or YYYY-MM-DD, its year let go */
static int date_read(const char *val)
{
	int y = 0, m = 0, d = 0;
	if (sscanf(val, "%d-%d-%d", &y, &m, &d) == 3 && y >= 1000) {
		g_date_had_year = true;
	} else if (sscanf(val, "%d-%d", &m, &d) != 2) {
		return 0;
	}
	return m >= 1 && m <= 12 && d >= 1 && d <= 31 ? m * 32 + d : 0;
}

static bool val_yes(const char *v, bool def)
{
	if (!strcasecmp(v, "no") || !strcasecmp(v, "false") || !strcasecmp(v, "off")
		|| !strcmp(v, "0")) {
		return false;
	}
	if (!strcasecmp(v, "yes") || !strcasecmp(v, "true") || !strcasecmp(v, "on")
		|| !strcmp(v, "1")) {
		return true;
	}
	return def;
}

/* Which of a choice's words a value is: -1 for one not on the form (a
 * scale of 1.75, written by hand), which leaves none of them ringed. */
static int val_choice(const struct setting *st, const char *v)
{
	for (int k = 0; st->words[k]; k++) {
		if (!strcasecmp(v, st->vals[k])) {
			return k;
		}
	}
	/* sound = normal (or yes), as it was before few: every sound, which is all now */
	if (!strcmp(st->key, "sound") && (!strcasecmp(v, "normal") || !strcasecmp(v, "yes"))) {
		return 3;
	}
	/* Red Ronin sound: the bamboo knocker by its whole name, as the desk takes it */
	if (!strcmp(st->key, "notification_sound")
		&& (!strcasecmp(v, "shishi-odoshi") || !strcasecmp(v, "shishiodoshi"))) {
		return 2;
	}
	if (!strcmp(st->key, "scale")) {
		char *end = NULL;
		double x = strtod(v, &end);
		if (end != v && x > 0.0) {
			x = end && *end == '%' ? x / 100.0 : x;
			int k = 1;
			for (; st->words[k]; k++) {
				if (fabs(atof(st->vals[k]) - x) < 1e-3) {
					return k;
				}
			}
			if (k == 5 && x >= 0.5 && x <= 4.0) {
				snprintf(g_scale_word, sizeof g_scale_word, "%.0f%%", x * 100.0);
				snprintf(g_scale_val, sizeof g_scale_val, "%g", x);
				SCALE_WORDS[5] = g_scale_word;
				SCALE_VALS[5] = g_scale_val;
				return 5;
			}
		}
	}
	if (!strcmp(st->key, "clock") && !strcmp(v, "12")) {
		return 1;
	}
	if (!strcmp(st->key, "clock") && !strcmp(v, "24")) {
		return 0;
	}
	if (!strcmp(st->key, "app.terminal") && v[0] && g_terminals < TERMINALS_MAX + 2) {
		/* a terminal not filed as one, or not installed: as it is written */
		char *own = strdup(v);
		if (own) {
			TERMINAL_WORDS[g_terminals] = TERMINAL_VALS[g_terminals] = own;
			TERMINAL_WORDS[g_terminals + 1] = NULL;
			return g_terminals++;
		}
	}
	return -1;
}

/* Every value as the file has it, defaults for what it has not. (An
 * action's is whether it has something to open: actions_find.) */
static void conf_read_file(const char *path, struct desk_form_row *rows);

/* rr/settings: whether a row is one of shell.conf's (not a leaf, a place for what the
 * machine has, or one of the machine's own '@' settings) */
static bool conf_row(const struct setting *st)
{
	return st->key && st->key[0] != '@' && st->key[0] != '#'
		&& (st->kind == S_CHECK || st->kind == S_CHOICE || st->kind == S_DATE);
}

/* Whether the user's own file says key, as the desk reads it (line_is). */
static bool conf_has_key(const char *path, const char *key)
{
	FILE *f = path[0] ? fopen(path, "re") : NULL;
	if (!f) {
		return false;
	}
	char line[512];
	bool has = false;
	while (!has && fgets(line, sizeof line, f)) {
		has = line_is(line, key, NULL, 0);
	}
	fclose(f);
	return has;
}

/* What the desk that is running says of how the screen is drawn
 * ($XDG_RUNTIME_DIR/<its Wayland display>.render, wm.c render_publish):
 * on the CPU -- pixman, or a GL that is a rasterizer on the processor --
 * and by what. Read with the settings, so a desk started since is heard. */
static bool g_on_cpu;
static char g_render_name[256];
static int g_gfx_unchosen = -1;   /* the level it starts at when no file chooses (wm.c gfx_unchosen) */
static char g_cpu_warn[512];

static void render_read(void)
{
	g_on_cpu = false;
	g_render_name[0] = '\0';
	g_gfx_unchosen = -1;
	const char *run = getenv("XDG_RUNTIME_DIR"), *wd = getenv("WAYLAND_DISPLAY");
	char path[512];
	if (!run || !*run || !wd || !*wd || strchr(wd, '/')
		|| (size_t)snprintf(path, sizeof path, "%s/%s.render", run, wd) >= sizeof path) {
		return;
	}
	FILE *f = fopen(path, "re");
	if (!f) {
		return;
	}
	char line[512], val[256];
	while (fgets(line, sizeof line, f)) {
		if (line_is(line, "on_cpu", val, sizeof val)) {
			g_on_cpu = !strcmp(val, "yes");
		} else if (line_is(line, "renderer", val, sizeof val)) {
			snprintf(g_render_name, sizeof g_render_name, "%s", val);
		} else if (line_is(line, "graphics_unchosen", val, sizeof val)) {
			for (int i = 0; i < (int)(sizeof GFX_VALS / sizeof GFX_VALS[0]); i++) {
				if (!strcmp(val, GFX_VALS[i])) {
					g_gfx_unchosen = i;
				}
			}
		}
	}
	fclose(f);
}

/* The settings as the desk has them: its own defaults, then the machine's
 * (desk/shell.conf in the first of $XDG_CONFIG_DIRS that has one, where the
 * installer puts the graphics it chose), then the user's own file. And on
 * the CPU, Graphics is 2D Fallback unless the user's own file chose -- as
 * the desk has it (wm.c gfx_wanted). */
/* The sheet in the theme the THEME row names (none: Ronin Night's
 * colours, as on the desk), its paper and its pads (desk_stick_colour) --
 * from the row as read, so a theme chosen here or anywhere else is the
 * one the sheet is drawn in at the next look. */
static void theme_follow(const struct desk_form_row *rows)
{
	for (int i = 0; i < N_SETTINGS; i++) {
		if (!SETTINGS[i].key || strcmp(SETTINGS[i].key, "theme") != 0) {
			continue;
		}
		int v = rows[i].value;
		const char *id = v > 0 && v <= THEMES_MAX && THEME_VALS[v] ? THEME_VALS[v] : NULL;
		struct desk_theme t;
		if (!id || !desk_theme_load(id, &t, NULL, 0)) {
			desk_theme_defaults(&t);
		}
		if (memcmp(&t, desk_theme_now(), sizeof t) != 0) {
			desk_theme_set(&t);
		}
		return;
	}
}

static void conf_read(const char *path, struct desk_form_row *rows)
{
	render_read();
	for (int i = 0; i < N_SETTINGS; i++) {
		if (conf_row(&SETTINGS[i])) {
			rows[i].value = SETTINGS[i].def;
			/* chosen nowhere, the level the desk starts at for what draws it */
			if (g_gfx_unchosen >= 0 && !strcmp(SETTINGS[i].key, "graphics")) {
				rows[i].value = g_gfx_unchosen;
			}
		}
	}
	const char *dirs = getenv("XDG_CONFIG_DIRS");
	if (!dirs || !*dirs) {
		dirs = "/etc/xdg";
	}
	while (*dirs) {
		size_t len = strcspn(dirs, ":");
		char sys[512];
		if (len > 0 && (size_t)snprintf(sys, sizeof sys, "%.*s/desk/shell.conf", (int)len,
			dirs) < sizeof sys && access(sys, R_OK) == 0) {
			conf_read_file(sys, rows);
			break;
		}
		dirs += len + (dirs[len] == ':');
	}
	if (path[0]) {
		conf_read_file(path, rows);
	}
	if (g_on_cpu && !conf_has_key(path, "graphics")) {
		for (int i = 0; i < N_SETTINGS; i++) {
			if (SETTINGS[i].key && !strcmp(SETTINGS[i].key, "graphics")) {
				rows[i].value = GFX_2D;
			}
		}
	}
	theme_follow(rows);
}

static void conf_read_file(const char *path, struct desk_form_row *rows)
{
	FILE *f = fopen(path, "re");
	if (!f) {
		return;
	}
	char line[512], val[256];
	while (fgets(line, sizeof line, f)) {
		for (int i = 0; i < N_SETTINGS; i++) {
			const struct setting *st = &SETTINGS[i];
			if (!conf_row(st) || !line_is(line, st->key, val, sizeof val)) {
				continue;
			}
			if (st->kind == S_DATE) {
				rows[i].value = date_read(val);
				continue;
			}
			rows[i].value = st->kind == S_CHECK ? val_yes(val, st->def) : val_choice(st, val);
		}
	}
	fclose(f);
}

/* A date's words, as the form lays them out (struct desk_form_row): the
 * month and the day in the language, each between the marks to go back and
 * on, and none. typed: the digits being typed in, if they are (MMDD so
 * far), shown as far as they go. */
static char g_date_words[3][40];

static void date_words(int value, const char *typed, const char *opt[DESK_FORM_OPTS])
{
	static const char *const MONTH[12] = { "January", "February", "March", "April", "May",
		"June", "July", "August", "September", "October", "November", "December" };
	int m = DATE_M(value), d = DATE_D(value);
	if (typed) {
		char pad[5] = "____";
		memcpy(pad, typed, strnlen(typed, 4));
		snprintf(g_date_words[0], sizeof g_date_words[0], "%.2s", pad);
		snprintf(g_date_words[1], sizeof g_date_words[1], "%.2s", pad + 2);
	} else if (m >= 1 && m <= 12 && d >= 1) {
		snprintf(g_date_words[0], sizeof g_date_words[0], "%s", TR(MONTH[m - 1]));
		snprintf(g_date_words[1], sizeof g_date_words[1], TR("day|%d"), d);
	} else {
		snprintf(g_date_words[0], sizeof g_date_words[0], "%s", TR("month|\xe2\x80\x94"));
		snprintf(g_date_words[1], sizeof g_date_words[1], "%s", TR("day|\xe2\x80\x94"));
	}
	snprintf(g_date_words[2], sizeof g_date_words[2], "%s", TR("Not set"));
	for (int k = 0; k < 2; k++) {
		opt[3 * k] = "\xe2\x80\xb9";
		opt[3 * k + 1] = g_date_words[k];
		opt[3 * k + 2] = "\xe2\x80\xba";
	}
	opt[6] = g_date_words[2];
	opt[7] = NULL;
}

/* how many days a month has, the 29th of February counted */
static int month_days(int m)
{
	return m == 2 ? 29 : m == 4 || m == 6 || m == 9 || m == 11 ? 30 : 31;
}

/* Which names packages go by here (PKG_*). */
static int g_pkg = PKG_NOW;

/* The Ubuntu releases from before the names of now. Ubuntu, and what is made
 * from it, says which it is or is made from in UBUNTU_CODENAME -- Linux
 * Mint's numbers are its own. Those between 24.04 and 26.04 are counted in:
 * the names from before install there too. */
static const char *const UBUNTU_BEFORE[] = { "bionic", "focal", "jammy", "noble", "oracular",
	"plucky", "questing", NULL };

/* The Debian releases from before the names of now. What is made from
 * Debian is numbered its own way -- LMDE 7 and Devuan 6 are Debian 13 --
 * and may say which Debian it is made from in DEBIAN_CODENAME (LMDE does). */
static const char *const DEBIAN_BEFORE[] = { "stretch", "buster", "bullseye", "bookworm", NULL };

/* Whether name is one of names (NULL at the end). */
static bool named_in(const char *const *names, const char *name)
{
	for (int k = 0; names[k]; k++) {
		if (!strcmp(name, names[k])) {
			return true;
		}
	}
	return false;
}

/* An os-release line's value, if the line is key's: KEY=value or KEY="value". */
static bool os_value(const char *line, const char *key, char *out, size_t n)
{
	size_t k = strlen(key);
	if (strncmp(line, key, k) != 0 || line[k] != '=') {
		return false;
	}
	const char *v = line + k + 1;
	v += *v == '"' || *v == '\'';
	snprintf(out, n, "%.*s", (int)strcspn(v, "\"'\r\n"), v);
	return true;
}

/* Which names packages go by, as os-release f says: Arch's for Arch and
 * what is made from it, Fedora's for Fedora and what is made from it (which
 * says so in ID_LIKE); for Ubuntu and what is made from it, by the Ubuntu
 * it is; for what else is made from Debian, by the Debian it says it is
 * made from; for Debian itself (and Raspberry Pi OS, numbered as Debian is),
 * by VERSION_ID, which its testing and unstable do not have; the names of now
 * for the rest. */
static int pkg_kind(FILE *f)
{
	char line[512], id[64] = "", like[128] = "", ver[32] = "", ubuntu[32] = "", debian[32] = "";
	while (fgets(line, sizeof line, f)) {
		if (!os_value(line, "ID", id, sizeof id)
			&& !os_value(line, "ID_LIKE", like, sizeof like)
			&& !os_value(line, "VERSION_ID", ver, sizeof ver)
			&& !os_value(line, "UBUNTU_CODENAME", ubuntu, sizeof ubuntu)) {
			os_value(line, "DEBIAN_CODENAME", debian, sizeof debian);
		}
	}
	if (strstr(id, "arch") || strstr(like, "arch")) {
		return PKG_ARCH;
	}
	if (!strcmp(id, "fedora") || strstr(like, "fedora")) {
		return PKG_FEDORA;
	}
	if (ubuntu[0]) {
		return named_in(UBUNTU_BEFORE, ubuntu) ? PKG_BEFORE : PKG_NOW;
	}
	if (debian[0]) {
		return named_in(DEBIAN_BEFORE, debian) ? PKG_BEFORE : PKG_NOW;
	}
	if ((!strcmp(id, "debian") || !strcmp(id, "raspbian")) && ver[0] && atoi(ver) < 13) {
		return PKG_BEFORE;
	}
	return PKG_NOW;
}

static void os_read(void)
{
	FILE *f = fopen("/etc/os-release", "re");
	if (!f) {
		f = fopen("/usr/lib/os-release", "re");
	}
	if (!f) {
		return;
	}
	g_pkg = pkg_kind(f);
	fclose(f);
}

/* An action's words: its label with the program it opens -- or, none of
 * them there, the one it would -- by name; "Open ›", "Opening…" while
 * what it opens is on its way, and what is written instead when there is
 * nothing to open. */
static void action_words(struct app *a, int i)
{
	const struct opens *o = SETTINGS[i].opens;
	const char *pkg = o->pkg[g_pkg] ? o->pkg[g_pkg] : o->pkg[PKG_NOW];
	const struct prog *p = &o->progs[a->found[i] >= 0 ? a->found[i] : 0];
	snprintf(a->named[i], sizeof a->named[i], TR("label|%s (%s)"), TR(SETTINGS[i].label),
		p->bin);
	a->rows[i].label = a->named[i];
	if (o->needs && !a->offered[i]) {
		snprintf(a->aside[i], sizeof a->aside[i], "%s", TR("DEsk cannot do this yet"));
	} else if (pkg && *pkg) {
		snprintf(a->aside[i], sizeof a->aside[i], TR("not installed \xe2\x80\x94 e.g. %s"), pkg);
	} else {
		snprintf(a->aside[i], sizeof a->aside[i], "%s", TR("not installed"));
	}
	a->opt[i][0] = TR(a->opening == i ? "Opening\xe2\x80\xa6" : "Open \xe2\x80\xba");
	a->opt[i][1] = a->aside[i];
	a->opt[i][2] = NULL;
	a->rows[i].options = a->opt[i];
}

/* Who signs it: the name the account goes by (its full name, without the
 * office and telephone that may follow), or its login. */
static const char *signer(void)
{
	static char name[64];
	if (!name[0]) {
		struct passwd *pw = getpwuid(getuid());
		const char *full = pw && pw->pw_gecos ? pw->pw_gecos : "";
		size_t n = strcspn(full, ",");
		if (n > 0 && n < sizeof name) {
			snprintf(name, sizeof name, "%.*s", (int)n, full);
		} else {
			snprintf(name, sizeof name, "%s", pw && pw->pw_name ? pw->pw_name : "DEsk");
		}
	}
	return name;
}

/* The form in the language it says: what the language row is set to,
 * and every word on the form put into it. */
static void words_apply(struct app *a)
{
	struct desk_form_row *rows = a->rows;
	for (int i = 0; i < N_SETTINGS; i++) {
		const struct setting *st = &SETTINGS[i];
		if (st->key && !strcmp(st->key, "language")) {
			int v = rows[i].value;
			desk_lang_set(v > 0 ? desk_lang_parse(LANG_VALS[v]) : desk_lang_from_locale());
		}
	}
	for (int i = 0; i < N_SETTINGS; i++) {
		const struct setting *st = &SETTINGS[i];
		rows[i].label = st->label ? TR(st->label) : NULL;
		rows[i].note = st->note ? TR(st->note) : NULL;
		rows[i].warn = NULL;
		if (g_on_cpu && st->key && !strcmp(st->key, "graphics")) {
			/* said where the level is chosen, as the letter says it */
			snprintf(g_cpu_warn, sizeof g_cpu_warn, "%s%s%s%s",
				TR("Running on the CPU now: check the graphics drivers, or in a virtual "
				"machine its settings. Until then the desk draws in 2D Fallback."),
				g_render_name[0] ? " (" : "", g_render_name, g_render_name[0] ? ")" : "");
			rows[i].warn = g_cpu_warn;
		}
		if (st->words && st->kind != S_CHAPTER) {
			int n = 0;
			for (; st->words[n] && n < DESK_FORM_OPTS - 1; n++) {
				a->opt[i][n] = TR(st->words[n]);
			}
			a->opt[i][n] = NULL;
			rows[i].options = a->opt[i];
		}
		if (st->kind == S_DATE) {
			date_words(rows[i].value, a->date_row == i ? a->date_typed : NULL, a->opt[i]);
			rows[i].options = a->opt[i];
		}
		if (st->kind == S_ACTION) {
			action_words(a, i);
		}
		if (st->kind == S_ASK || st->kind == S_OPEN || st->kind == S_DO) {
			a->opt[i][0] = TR(st->words[0]);
			a->opt[i][1] = NULL;
			rows[i].options = a->opt[i];
		}
		if (st->kind == S_SIGN) {
			/* the signature, and what is pencilled where it goes */
			a->opt[i][0] = signer();
			a->opt[i][1] = TR(st->words[0]);
			a->opt[i][2] = NULL;
			rows[i].options = a->opt[i];
		}
	}
	if (a->top) {
		xdg_toplevel_set_title(a->top, TR("Settings"));
	}
	live_apply(a);
}


/* The one line changed, or added; everything else as it was. */
static bool conf_write(const char *path, const char *key, const char *value)
{
	if (!path[0]) {
		return false;
	}
	/* (rr/settings: locked against the desk writing it too, and written whole: confput.h) */
	static const char HEADER[] = "# DEsk's shell settings. Settings writes this; so may you.\n"
			"#\n"
			"#   paper_for_all_windows = yes | no   programs with frames of their own on paper\n"
			"#   paper.<program> = yes | no         one program the other way (desktop id,\n"
			"#                                      app id or X class)\n"
			"#   throw_closed_windows = yes | no    closed windows screwed up and thrown away\n"
			"#   corner_on_hover = yes | no         corners turn up when the pointer rests\n"
			"#   scale = auto | 1 | 1.25 | 1.5 | 2  how big things on the desk are\n"
			"#   graphics = ultra | high | medium | low | 2d\n"
			"#                                      how much the desk draws (2d: no shadows,\n"
			"#                                      nothing fading or moving; for no GPU)\n"
			"#   motion = brisk | normal | gentle   how long things that move take\n"
			"#   camera_bounce = normal | low | off the view swinging past and settling\n"
			"#   night_strength = light | normal | strong | strongest   how warm NIGHT makes it\n"
			"#   auto_rotate = yes | no             the built-in screen turned the way it is held\n"
			"#   clock = 24h | 12h\n"
			"#   desk_wood = walnut | oak | cherry | maple | ebony | negoro   what the desk is made of\n"
			"#   desk_stain = natural | honey | brown | dark | grey   over its wood\n"
			"#                                      (ebony: not brown or dark)\n"
			"#   desk_mat = none | green | navy | burgundy | charcoal | cream | #rrggbb | leather\n"
			"#              | linoleum | photo | clear   a mat on the desk, under the windows\n"
			"#   desk_mat_photo = /path/to/picture  the picture, for photo and a clear whole\n"
			"#   desk_mat_size = small | medium | large | full, or a percentage\n"
			"#   desk_mat_under = free | whole      under a clear mat: prints where you lay\n"
			"#                                      them (desk-mat), or the picture all over\n"
			"#   language = auto | en | ja | zh | ko | es | fr | de\n"
			"#                                      the desk's words; auto: the locale's\n"
			"#   lights_at_login = yes | no         the room starts dark, the lamp comes up\n"
			"#   screen_off = never | 1 | 2 | 5 | 10 | 15 | 30\n"
			"#                                      minutes left alone before it goes dark\n"
			"#   screen_off_plugged = never | same | minutes  the same on the mains\n"
			"#   lock_on_screen_off = yes | no      and the desk locks when it does\n"
			"#   tap_to_click = yes | no            a touchpad: a tap is a click\n"
			"#   natural_scrolling = yes | no       a touchpad: the page follows the fingers\n"
			"#   natural_scrolling_mouse = yes | no a mouse: the page follows the wheel\n"
			"#   onscreen_keyboard = auto | always | never  when it comes up by itself\n"
			"#   pointer_speed = slow | normal | fast\n"
			"#   left_handed = yes | no             the buttons the other way round\n"
			"#   keyboard_layout = system | <xkb>   us, jp, de...; system: the machine's\n"
			"#   keyboard_second = none | <xkb>     a second layout to change to\n"
			"#   keyboard_switch = alt_shift | super_space | ctrl_shift | caps_lock\n"
			"#   key_repeat = slow | normal | fast\n"
			"#   birthday = MM-DD                   your birthday (no year)\n"
			"#   weather = yes | no                 the real weather at the front door\n"
			"#   drawer_closes = yes | no           the drawer goes back after use\n"
			"#   fold_into_drawer = yes | no        folded windows go into the drawer\n"
			"#   take_sheet = yes | no              ALL APPS carries the sheet down\n"
			"#   sound = few | all | quiet | off    few: only the sounds that tell something\n"
			"#   letter_sound = yes | no            a letter heard arriving\n"
			"#   capture_audio = yes | no           a screen recording has the desk's sound\n"
			"#   notification_sound = furin | rin | shishi | koto | mokugyo | kane | shakuhachi | none\n"
			"#   rain_sound = mixed | drizzle | steady | downpour | roof | bamboo\n"
			"#   app.terminal = auto | <desktop id> the drawer's terminal, and Super+Enter's";
	char why[700];
	if (desk_conf_put(path, key, value, HEADER, -1, why, sizeof why) != DESK_CONF_OK) {
		fprintf(stderr, "desk-settings: %s\n", why);
		return false;
	}
	return true;
}

/* Read again if the file has changed since it was last read -- by hand,
 * or by another copy of this. */
static bool conf_changed(const char *path, struct timespec *seen, off_t *size, bool *there)
{
	struct stat st;
	bool now = path[0] && stat(path, &st) == 0;
	if (now == *there && (!now || (st.st_mtim.tv_sec == seen->tv_sec
			&& st.st_mtim.tv_nsec == seen->tv_nsec && st.st_size == *size))) {
		return false;
	}
	*there = now;
	if (now) {
		*seen = st.st_mtim;
		*size = st.st_size;
	}
	return true;
}

/* ---- the rest of the machine ---- */

/* the directory this program is in: a DEsk run from where it was built
 * keeps its own programs there, desk-index among them, off the PATH */
static char g_exe_dir[512];

static void exe_dir_read(void)
{
	ssize_t k = readlink("/proc/self/exe", g_exe_dir, sizeof g_exe_dir - 1);
	g_exe_dir[k > 0 ? k : 0] = '\0';
	char *slash = strrchr(g_exe_dir, '/');
	if (slash) {
		*slash = '\0';
	} else {
		g_exe_dir[0] = '\0';
	}
}

static bool is_program(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode) && access(path, X_OK) == 0;
}

/* Where a program is: beside this one, then along PATH. */
static bool find_program(const char *name, char *out, size_t n)
{
	if (g_exe_dir[0] && snprintf(out, n, "%s/%s", g_exe_dir, name) < (int)n
		&& is_program(out)) {
		return true;
	}
	const char *path = getenv("PATH");
	for (const char *p = path && *path ? path : "/usr/local/bin:/usr/bin:/bin"; *p;) {
		const char *e = strchr(p, ':');
		int len = e ? (int)(e - p) : (int)strlen(p);
		if (len > 0 && snprintf(out, n, "%.*s/%s", len, p, name) < (int)n && is_program(out)) {
			return true;
		}
		p += len + (e ? 1 : 0);
	}
	out[0] = '\0';
	return false;
}

/* Which of each action's programs is there to open, and whether that is
 * now different: programs are installed and taken away while the form is
 * up. A program that needs another beside it counts only with both, and
 * none does without what the compositor has to offer for it. */
static bool actions_find(struct app *a)
{
	bool changed = false;
	char path[600];
	for (int i = 0; i < N_SETTINGS; i++) {
		const struct opens *o = SETTINGS[i].opens;
		if (SETTINGS[i].kind != S_ACTION || !o) {
			continue;
		}
		int found = -1;
		for (int k = 0; o->progs[k].bin && found < 0 && (!o->needs || a->offered[i]); k++) {
			const struct prog *p = &o->progs[k];
			if (find_program(p->bin, path, sizeof path)) {
				found = k;
			}
		}
		changed = changed || found != a->found[i];
		a->found[i] = found;
		a->rows[i].value = found >= 0;
	}
	return changed;
}

/* ---- the icons of what is opened ---- */

/* Of a desktop entry's Exec, the program: its first word, past an "env" and
 * its settings, without its directory. */
static void exec_program(const char *exec, char *out, size_t n)
{
	char word[256];
	const char *p = exec;
	out[0] = '\0';
	for (;;) {
		while (*p == ' ' || *p == '\t') {
			p++;
		}
		size_t k = 0;
		while (*p && *p != ' ' && *p != '\t' && k + 1 < sizeof word) {
			word[k++] = *p == '"' ? (p++, *p ? *p : '"') : *p;
			if (*p) {
				p++;
			}
		}
		word[k] = '\0';
		if (!k) {
			return;
		}
		if (!strcmp(word, "env") || strchr(word, '=')) {
			continue;
		}
		const char *base = strrchr(word, '/');
		if (snprintf(out, n, "%s", base ? base + 1 : word) >= (int)n) {
			out[0] = '\0';   /* a name too long to be one of these */
		}
		return;
	}
}

/* In one applications folder: the Icon= of the entry that runs bin. */
static bool icon_name_in(const char *dir, const char *bin, char *out, size_t n)
{
	DIR *d = opendir(dir);
	if (!d) {
		return false;
	}
	bool found = false;
	struct dirent *de;
	while (!found && (de = readdir(d))) {
		size_t l = strlen(de->d_name);
		if (l < 9 || strcmp(de->d_name + l - 8, ".desktop")) {
			continue;
		}
		char path[1024];
		int pl = snprintf(path, sizeof path, "%s/%s", dir, de->d_name);
		FILE *f = pl > 0 && (size_t)pl < sizeof path ? fopen(path, "re") : NULL;
		if (!f) {
			continue;
		}
		char line[1024], icon[256] = "", prog[128] = "";
		bool entry = false;
		while (fgets(line, sizeof line, f)) {
			line[strcspn(line, "\r\n")] = '\0';
			if (line[0] == '[') {
				if (entry) {
					break;   /* the actions' sections run other things */
				}
				entry = !strcmp(line, "[Desktop Entry]");
			} else if (entry && !strncmp(line, "Icon=", 5)) {
				if (snprintf(icon, sizeof icon, "%s", line + 5) >= (int)sizeof icon) {
					icon[0] = '\0';
				}
			} else if (entry && !strncmp(line, "Exec=", 5) && !prog[0]) {
				exec_program(line + 5, prog, sizeof prog);
			} else if (entry && !strncmp(line, "TryExec=", 8)) {
				exec_program(line + 8, prog, sizeof prog);
			}
		}
		fclose(f);
		if (icon[0] && !strcmp(prog, bin)) {
			snprintf(out, n, "%s", icon);
			found = true;
		}
	}
	closedir(d);
	return found;
}

/* In one applications folder: the programs filed as a terminal, by their
 * names, that none of the n_before folders before it has an entry for --
 * an entry there, a terminal or not, is the one that stands. */
static void terminals_in(const char *dir, char before[][1024], int n_before)
{
	DIR *d = opendir(dir);
	if (!d) {
		return;
	}
	struct dirent *de;
	while ((de = readdir(d))) {
		size_t l = strlen(de->d_name);
		if (l < 9 || strcmp(de->d_name + l - 8, ".desktop")) {
			continue;
		}
		bool had = false;
		for (int i = 0; i < n_before && !had; i++) {
			char other[1300];
			int ol = snprintf(other, sizeof other, "%s/%s", before[i], de->d_name);
			had = ol > 0 && (size_t)ol < sizeof other && access(other, F_OK) == 0;
		}
		if (had) {
			continue;
		}
		char path[1024];
		int pl = snprintf(path, sizeof path, "%s/%s", dir, de->d_name);
		FILE *f = pl > 0 && (size_t)pl < sizeof path ? fopen(path, "re") : NULL;
		if (!f) {
			continue;
		}
		char line[1024], name[128] = "";
		bool entry = false, terminal = false, hidden = false;
		while (fgets(line, sizeof line, f)) {
			line[strcspn(line, "\r\n")] = '\0';
			if (line[0] == '[') {
				if (entry) {
					break;   /* the actions' sections are other things */
				}
				entry = !strcmp(line, "[Desktop Entry]");
			} else if (entry && !strncmp(line, "Name=", 5) && !name[0]) {
				if (snprintf(name, sizeof name, "%s", line + 5) >= (int)sizeof name) {
					name[0] = '\0';
				}
			} else if (entry && !strncmp(line, "Categories=", 11)) {
				terminal = strstr(line + 11, "TerminalEmulator") != NULL;
			} else if (entry && (!strcmp(line, "NoDisplay=true")
					|| !strcmp(line, "Hidden=true"))) {
				hidden = true;
			}
		}
		fclose(f);
		if (!terminal || hidden || !name[0] || g_terminals > TERMINALS_MAX) {
			continue;
		}
		char *id = strdup(de->d_name), *word = strdup(name);
		if (!id || !word) {
			free(id);
			free(word);
			continue;
		}
		/* in the order of their names */
		int at = g_terminals;
		while (at > 1 && strcasecmp(TERMINAL_WORDS[at - 1], word) > 0) {
			TERMINAL_WORDS[at] = TERMINAL_WORDS[at - 1];
			TERMINAL_VALS[at] = TERMINAL_VALS[at - 1];
			at--;
		}
		TERMINAL_WORDS[at] = word;
		TERMINAL_VALS[at] = id;
		TERMINAL_WORDS[++g_terminals] = NULL;
	}
	closedir(d);
}

/* The terminals to choose from, where the desk finds programs: the user's
 * own folder first, so that an entry there stands for one of the same
 * name in the system's. */
static void terminals_find(void)
{
	static char before[16][1024];
	int n_before = 0;
	char dirs[2048];
	const char *home = getenv("HOME");
	const char *dh = getenv("XDG_DATA_HOME");
	const char *dd = getenv("XDG_DATA_DIRS");
	snprintf(dirs, sizeof dirs, "%s%s:%s", dh && *dh ? dh : home ? home : "",
		dh && *dh ? "" : "/.local/share", dd && *dd ? dd : "/usr/local/share:/usr/share");
	for (char *dir = strtok(dirs, ":"); dir && n_before < 16; dir = strtok(NULL, ":")) {
		char *apps = before[n_before];
		if (snprintf(apps, sizeof before[0], "%s/applications", dir) < (int)sizeof before[0]) {
			terminals_in(apps, before, n_before++);
		}
	}
}

/* The icon of the program bin, as its desktop entry names it, found where
 * the desk finds the shelves' icons; kept, as the programs are the same
 * few. NULL if it has none. */
static cairo_surface_t *prog_icon(const char *bin)
{
	static struct {
		char bin[64];
		cairo_surface_t *s;
	} kept[48];
	static int n_kept;
	for (int i = 0; i < n_kept; i++) {
		if (!strcmp(kept[i].bin, bin)) {
			return kept[i].s;
		}
	}
	char dirs[2048] = "", name[256] = "";
	const char *home = getenv("HOME");
	const char *dh = getenv("XDG_DATA_HOME");
	const char *dd = getenv("XDG_DATA_DIRS");
	snprintf(dirs, sizeof dirs, "%s%s%s:%s%s%s", dh && *dh ? dh : home ? home : "",
		dh && *dh ? "" : "/.local/share", "", dd && *dd ? dd : "/usr/local/share:/usr/share",
		g_exe_dir[0] ? ":" : "", g_exe_dir);
	for (char *dir = strtok(dirs, ":"); dir && !name[0]; dir = strtok(NULL, ":")) {
		char apps[1024];
		/* the build directory's own entries are in applications/ beside it */
		snprintf(apps, sizeof apps, "%s/applications", dir);
		icon_name_in(apps, bin, name, sizeof name);
	}
	cairo_surface_t *s = NULL;
	char png[1024];
	if (name[0] == '/' ? snprintf(png, sizeof png, "%s", name) > 0
		: desk_icon_path(name, NULL, png, sizeof png)) {
		size_t l = strlen(png);
		if (l > 4 && !strcmp(png + l - 4, ".png")) {
			s = cairo_image_surface_create_from_png(png);
			if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
				cairo_surface_destroy(s);
				s = NULL;
			}
		}
	}
	if (n_kept < (int)(sizeof kept / sizeof kept[0])) {
		snprintf(kept[n_kept].bin, sizeof kept[0].bin, "%s", bin);
		kept[n_kept++].s = s;
	}
	return s;
}

/* Each action's row given the icon of what it would open. */
static void icons_apply(struct app *a)
{
	for (int i = 0; i < N_SETTINGS; i++) {
		const struct opens *o = SETTINGS[i].opens;
		int k = a->found[i];
		a->rows[i].icon = SETTINGS[i].kind == S_ACTION && o && k >= 0 ? prog_icon(o->progs[k].bin)
			: NULL;
	}
}

/* Started and let go of: forked twice, so that it is nobody's child to
 * wait for, in a session of its own, in the home directory, with nothing of
 * this program's -- not the display's socket, not the sound's -- but the
 * environment, which is the session's: DEsk's, as it started this. */
static bool launch_argv(const char *path, char *const argv[]);

static bool launch(const char *path)
{
	const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
	char *const argv[] = { (char *)name, NULL };
	return launch_argv(path, argv);
}

/* (rr/settings: and with what it is to open) */
static bool launch_argv(const char *path, char *const argv[])
{
	const char *home = getenv("HOME");
	pid_t pid = fork();
	if (pid < 0) {
		return false;
	}
	if (pid == 0) {
		setsid();
		sigset_t set;
		sigemptyset(&set);
		sigprocmask(SIG_SETMASK, &set, NULL);
		struct sigaction dfl;
		memset(&dfl, 0, sizeof dfl);
		dfl.sa_handler = SIG_DFL;
		sigaction(SIGPIPE, &dfl, NULL);
		sigaction(SIGCHLD, &dfl, NULL);
		pid_t run = fork();
		if (run != 0) {
			_exit(run < 0 ? 1 : 0);
		}
		int null = open("/dev/null", O_RDONLY);
		if (null > 0) {
			dup2(null, 0);
			close(null);
		}
#ifdef SYS_close_range
		if (syscall(SYS_close_range, 3u, ~0u, 0u) != 0)
#endif
		{
			for (int fd = 3; fd < 1024; fd++) {
				close(fd);
			}
		}
		if (home && *home && chdir(home) != 0) {
			/* where it runs from matters little; it runs */
		}
		execv(path, argv);
		_exit(127);
	}
	int st = 0;
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
		;
	}
	return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

/* ---- buffers ---- */

static int shm_file(size_t size)
{
	int fd = -1;
#ifdef MFD_CLOEXEC
	fd = memfd_create("desk-settings", MFD_CLOEXEC);
#endif
	if (fd < 0) {
		char name[64];
		snprintf(name, sizeof name, "/desk-settings-%ld-%ld", (long)getpid(),
			(long)time(NULL));
		fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
		if (fd >= 0) {
			shm_unlink(name);
		}
	}
	if (fd < 0) {
		return -1;
	}
	if (ftruncate(fd, (off_t)size) != 0) {
		close(fd);
		return -1;
	}
	return fd;
}

static void buffer_release(void *data, struct wl_buffer *wl)
{
	(void)wl;
	struct buffer *b = data;
	b->busy = false;
}

static const struct wl_buffer_listener buffer_listener = { .release = buffer_release };

static void buffer_free(struct buffer *b)
{
	if (b->wl) {
		wl_buffer_destroy(b->wl);
	}
	if (b->surface) {
		cairo_surface_destroy(b->surface);
	}
	if (b->data) {
		munmap(b->data, b->size);
	}
	memset(b, 0, sizeof *b);
}

static bool buffer_make(struct app *a, struct buffer *b, int w, int h)
{
	buffer_free(b);
	int stride = w * 4;
	size_t size = (size_t)stride * h;
	int fd = shm_file(size);
	if (fd < 0) {
		return false;
	}
	void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (data == MAP_FAILED) {
		close(fd);
		return false;
	}
	struct wl_shm_pool *pool = wl_shm_create_pool(a->shm, fd, (int32_t)size);
	b->wl = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	wl_buffer_add_listener(b->wl, &buffer_listener, b);
	b->data = data;
	b->size = size;
	b->w = w;
	b->h = h;
	b->surface = cairo_image_surface_create_for_data(data, CAIRO_FORMAT_ARGB32, w, h, stride);
	return true;
}

/* ---- the pads ---- */

/* The desk set to draw in 2D (Graphics): then nothing here moves either --
 * no pad pulled out, no sheet turned over, the other one is simply there --
 * and nothing has a shadow. */
static bool app_flat(const struct app *a)
{
	static int row = -2;
	if (row == -2) {
		row = -1;
		for (int i = 0; i < N_SETTINGS; i++) {
			if (SETTINGS[i].key && !strcmp(SETTINGS[i].key, "graphics")) {
				row = i;
			}
		}
	}
	return row >= 0 && a->rows[row].value == GFX_2D;
}

/* Where the book is, open: its leaves bx .. bx + bw, by .. by + bh, the fold
 * between them at crease (the left leaf lw wide; none, on a narrow window, which
 * has one leaf with the part's name at its head); the form's box on the right
 * leaf; and the tabs, standing out of the fore-edge from tx, the first at ty,
 * each tstep further down and th tall. */
struct spread {
	double bx, by, bw, bh;
	double lw, crease;
	double fx, fy, fw, fh;
	double tx, ty, tstep, th;
};

static void spread_at(const struct app *a, struct spread *sp)
{
	sp->bx = BOOK_M;
	sp->by = BOOK_M;
	sp->bw = fmax(a->w - 2.0 * BOOK_M - TAB_OUT + 6.0, 200.0);
	sp->bh = fmax(a->h - 2.0 * BOOK_M, 120.0);
	bool one = a->w < ONE_LEAF_W;
	sp->lw = one ? 0.0 : fmin(fmax(sp->bw * 0.33, LEAF_W_MIN), LEAF_W_MAX);
	sp->crease = sp->bx + sp->lw;
	sp->fx = sp->crease + 4.0;
	sp->fy = sp->by + (one ? HEAD_H : 14.0);
	sp->fw = fmax(sp->bx + sp->bw - sp->fx - 4.0, 120.0);
	sp->fh = fmax(sp->by + sp->bh - sp->fy - 10.0, 40.0);
	sp->tx = sp->bx + sp->bw - 8.0;
	sp->ty = sp->by + 14.0;
	int n = a->npages > 0 ? a->npages : 1;
	sp->tstep = fmin(TAB_STEP_MAX, (sp->bh - 22.0) / n);
	sp->th = sp->tstep - 4.0;
}

/* How wide the form is, and how tall the room for it. */
static double ink_w(const struct app *a)
{
	struct spread sp;
	spread_at(a, &sp);
	return sp.fw;
}

static double page_h(const struct app *a)
{
	struct spread sp;
	spread_at(a, &sp);
	return sp.fh;
}

static void scroll_clamp(struct app *a);

/* ---- the order for what the desk is made of ----
 *
 * Its sheet is an order, as to a joiner: a wood and a colour are ticked
 * from fans of samples of them (each wood under the colour ticked, the
 * colour on each wood), and nothing is sent until the order is signed at
 * its foot -- then both are written, and the desk, which reads them, brings
 * its lamp down and makes the room again in them (wm.c relight_*). */

/* the order's rows on the form, found once */
static void order_rows(struct app *a)
{
	a->ord_wood = a->ord_stain = a->ord_sign = -1;
	a->tick_wood = a->tick_stain = -1;
	for (int i = 0; i < N_SETTINGS; i++) {
		const char *key = SETTINGS[i].key;
		if (key && !strcmp(key, "desk_wood")) {
			a->ord_wood = i;
		} else if (key && !strcmp(key, "desk_stain")) {
			a->ord_stain = i;
		} else if (SETTINGS[i].kind == S_SIGN) {
			a->ord_sign = i;
		}
	}
}

/* A colour not made for the wood ticked (desk_stain_offered: ebony is not
 * stained brown or dark brown): natural on the order instead, as the desk
 * would be made. */
static void order_stain_made(struct app *a)
{
	int stain = a->rows[a->ord_stain].value;
	if (desk_stain_offered(a->rows[a->ord_wood].value, stain)) {
		return;
	}
	a->rows[a->ord_stain].value = DESK_STAIN_NATURAL;
	a->tick_stain = a->conf_stain == DESK_STAIN_NATURAL ? -1 : DESK_STAIN_NATURAL;
}

/* shell.conf read again: what the desk is made of, and what is ticked over it
 * still shown ticked -- unless it is what the desk is now */
static void order_read(struct app *a)
{
	if (a->ord_wood < 0 || a->ord_stain < 0) {
		return;
	}
	a->conf_wood = a->rows[a->ord_wood].value;
	a->conf_stain = a->rows[a->ord_stain].value;
	if (!desk_stain_offered(a->conf_wood, a->conf_stain)) {
		/* as the desk takes it */
		a->conf_stain = DESK_STAIN_NATURAL;
		a->rows[a->ord_stain].value = DESK_STAIN_NATURAL;
	}
	if (a->tick_wood == a->conf_wood) {
		a->tick_wood = -1;
	}
	if (a->tick_stain == a->conf_stain) {
		a->tick_stain = -1;
	}
	if (a->tick_wood >= 0) {
		a->rows[a->ord_wood].value = a->tick_wood;
	}
	if (a->tick_stain >= 0) {
		a->rows[a->ord_stain].value = a->tick_stain;
	}
	order_stain_made(a);
}

/* Its fans of samples, each in the other's choice; and its foot: 0 nothing
 * to sign, 1 something ticked to sign for, 2 signed. */
static void swatches_apply(struct app *a)
{
	if (a->ord_wood < 0 || a->ord_stain < 0) {
		return;
	}
	a->rows[a->ord_wood].swatch = DESK_SWATCH_WOOD;
	a->rows[a->ord_wood].swatch_with = a->rows[a->ord_stain].value;
	a->rows[a->ord_stain].swatch = DESK_SWATCH_STAIN;
	a->rows[a->ord_stain].swatch_with = a->rows[a->ord_wood].value;
	if (a->ord_sign >= 0) {
		a->rows[a->ord_sign].value = a->sign_on || a->signed_ ? 2
			: a->tick_wood >= 0 || a->tick_stain >= 0 ? 1 : 0;
	}
}

/* The form on the sheet on top measured again, after its words changed. */
static void form_measure(struct app *a)
{
	swatches_apply(a);
	a->total = desk_shell_form_height(ink_w(a), &a->form);
	scroll_clamp(a);
}

/* Leaf pg's form as it stands, not under the hand. */
static struct desk_shell_form page_form(const struct app *a, int pg)
{
	struct desk_shell_form f = { 0 };
	f.rows = a->rows + a->pg_first[pg];
	f.n = a->pg_n[pg];
	f.hover = f.hover_opt = -1;
	f.scroll = pg == a->page ? a->form.scroll : a->pg_scroll[pg];
	/* where windows are put on paper or not, one by one: at the foot of their leaf */
	f.kept_in = !strcmp(SETTINGS[a->pg_chapter[pg]].key, "#windows") ? a->path : NULL;
	f.on_paper = true;
	f.fan_row = -1;
	f.quiet_hover = true;
	return f;
}

static void live_refresh(struct app *a, bool force);
static void live_apply(struct app *a);

/* The book open at leaf pg: its rows on the form, slid as far as they were, and
 * what the machine has for it asked for again. */
static void page_show(struct app *a, int pg)
{
	a->pg_scroll[a->page] = a->form.scroll;
	a->form = page_form(a, pg);
	a->page = pg;
	a->pressed = a->pressed_opt = -1;
	a->card_hover = a->card_pressed = -1;
	live_refresh(a, true);
	form_measure(a);
}

/* ---- the book ---- */

static const char *chapter_key(const struct app *a, int pg)
{
	return SETTINGS[a->pg_chapter[pg]].key + 1;   /* (past its '#') */
}

static void ink(cairo_t *cr, struct desk_rgb c, double alpha)
{
	cairo_set_source_rgba(cr, c.r, c.g, c.b, alpha);
}

/* text in lines w wide, as many as max */
static int wrap_text(cairo_t *cr, const char *s, double w, char out[][256], int max)
{
	int n = 0;
	const char *p = s;
	while (*p && n < max) {
		while (*p == ' ') {
			p++;
		}
		const char *best = NULL;
		const char *q = p;
		char buf[256];
		for (;;) {
			const char *e = q;
			while (*e && *e != ' ' && *e != '\n') {
				e++;
			}
			size_t len = (size_t)(e - p);
			if (len >= sizeof buf) {
				break;
			}
			memcpy(buf, p, len);
			buf[len] = '\0';
			cairo_text_extents_t te;
			cairo_text_extents(cr, buf, &te);
			if (te.x_advance > w && best) {
				break;
			}
			best = e;
			if (!*e || *e == '\n') {
				break;
			}
			q = e + 1;
		}
		if (!best) {
			best = p + strlen(p);
		}
		size_t len = (size_t)(best - p);
		if (len > 255) {
			len = 255;
		}
		memcpy(out[n], p, len);
		out[n][len] = '\0';
		n++;
		p = best;
		if (*p == '\n') {
			p++;
		}
	}
	if (*p && n == max && n > 0) {
		/* more than there is room for: an ellipsis on the last line */
		size_t l = strlen(out[n - 1]);
		if (l > 3) {
			snprintf(out[n - 1] + (l > 250 ? 250 : l), 6, "\xe2\x80\xa6");
		}
	}
	return n;
}

static void desk_rounded_path(cairo_t *cr, double x, double y, double w, double h, double r)
{
	r = fmin(r, fmin(w, h) * 0.5);
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2.0, 0.0);
	cairo_arc(cr, x + w - r, y + h - r, r, 0.0, M_PI / 2.0);
	cairo_arc(cr, x + r, y + h - r, r, M_PI / 2.0, M_PI);
	cairo_arc(cr, x + r, y + r, r, M_PI, 1.5 * M_PI);
	cairo_close_path(cr);
}

/* small capitals, letter-spaced, as the form's headings are */
static void caps(cairo_t *cr, const char *s, double x, double y, double size)
{
	desk_font_select(cr, DESK_FONT_UI, s, true, false);
	cairo_set_font_size(cr, size);
	for (const char *p = s; *p;) {
		int len = 1;
		unsigned char c = (unsigned char)*p;
		len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
		char ch[8];
		snprintf(ch, sizeof ch, "%.*s", len, p);
		cairo_text_extents_t e;
		cairo_text_extents(cr, ch, &e);
		cairo_move_to(cr, x, y);
		cairo_show_text(cr, ch);
		x += e.x_advance + size * 0.2;
		p += len;
	}
}

static const char *home_short(const char *path, char *out, size_t n)
{
	const char *home = getenv("HOME");
	size_t hl = home ? strlen(home) : 0;
	if (hl > 1 && !strncmp(path, home, hl) && path[hl] == '/') {
		snprintf(out, n, "~%s", path + hl);
	} else {
		snprintf(out, n, "%s", path);
	}
	return out;
}

static const char *signal_word(int s)
{
	return s >= 70 ? TR("strong signal") : s >= 45 ? TR("good signal")
		: s >= 25 ? TR("fair signal") : TR("weak signal");
}

/* How the part stands now, a few lines of it for the left leaf: a heading in small
 * capitals and what it is. */
static int chapter_facts(const struct app *a, int pg, char facts[4][2][160])
{
	const char *k = chapter_key(a, pg);
	int n = 0;
#define FACT(h, ...) do { if (n < 4) { snprintf(facts[n][0], 160, "%s", h); \
	snprintf(facts[n][1], 160, __VA_ARGS__); n++; } } while (0)
	if (!strcmp(k, "network")) {
		const struct live_net *net = &a->net;
		if (!net->present) {
			FACT(TR("WI-FI"), "%s", TR("NetworkManager is not answering"));
		} else if (!net->have_wifi) {
			FACT(TR("WI-FI"), "%s", TR("No wireless device"));
		} else if (!net->enabled) {
			FACT(TR("WI-FI"), "%s", TR("Off"));
		} else {
			const char *on = net->n > 0 && net->ap[0].active ? net->ap[0].ssid : NULL;
			FACT(TR("WI-FI"), "%s", on ? on : TR("On, and on no network"));
		}
		if (net->present) {
			int nv = 0;
			const char *one = NULL;
			for (int i = 0; i < net->nvpn; i++) {
				if (net->vpn[i].on) {
					nv++;
					one = net->vpn[i].name;
				}
			}
			if (nv == 1) {
				FACT(TR("VPN"), "%s", one);
			} else if (nv > 1) {
				FACT(TR("VPN"), TR("%d on"), nv);
			} else {
				FACT(TR("VPN"), "%s", TR("None on"));
			}
		}
	} else if (!strcmp(k, "bluetooth")) {
		const struct live_bt *bt = &a->bt;
		if (!bt->present) {
			FACT(TR("BLUETOOTH"), "%s", TR("No adapter, or BlueZ is not answering"));
		} else {
			FACT(TR("BLUETOOTH"), "%s", bt->powered ? TR("On") : TR("Off"));
			char names[160] = "";
			for (int i = 0; i < bt->n; i++) {
				if (bt->dev[i].connected) {
					size_t l = strlen(names);
					snprintf(names + l, sizeof names - l, "%s%s", l ? ", " : "", bt->dev[i].name);
				}
			}
			FACT(TR("CONNECTED"), "%s", names[0] ? names : TR("Nothing"));
		}
	} else if (!strcmp(k, "sound")) {
		const struct live_sound *sd = &a->snd;
		if (!sd->present) {
			FACT(TR("SOUND"), "%s", TR("PipeWire is not answering (wpctl)"));
		}
		for (int part = 0; part < 2 && sd->present; part++) {
			const struct live_pw_node *nd = part ? sd->source : sd->sink;
			int nn = part ? sd->nsource : sd->nsink;
			const struct live_pw_node *d = NULL;
			for (int i = 0; i < nn; i++) {
				if (nd[i].is_default) {
					d = &nd[i];
				}
			}
			if (!d) {
				FACT(part ? TR("MICROPHONE") : TR("SPEAKERS"), "%s", TR("None"));
			} else if (d->muted) {
				FACT(part ? TR("MICROPHONE") : TR("SPEAKERS"), TR("%s, muted"), d->name);
			} else {
				FACT(part ? TR("MICROPHONE") : TR("SPEAKERS"), "%s, %.0f%%", d->name,
					d->volume * 100.0);
			}
		}
	} else if (!strcmp(k, "power")) {
		/* the first line of the lid's table: on battery */
		const char *tab = strchr(a->lid, '\t');
		if (tab) {
			FACT(TR("THE LID CLOSED, ON BATTERY"), "%.*s", (int)strcspn(tab + 1, "\n"), tab + 1);
		}
	} else if (!strcmp(k, "about")) {
		FACT(TR("VERSION"), "%s", DESK_RELEASE);
		if (g_render_name[0]) {
			FACT(TR("DRAWN BY"), "%s%s", g_render_name, g_on_cpu ? TR(" (on the processor)") : "");
		}
	}
#undef FACT
	return n;
}

/* ---- the screens, as the desk has them (wl_output, xdg-output) ---- */

#define OUTS_MAX 8
struct outp {
	bool used;
	uint32_t gid;
	struct wl_output *o;
	struct zxdg_output_v1 *xo;
	char name[32], desc[128], make[64], model[64];
	int mw, mh, refresh, iscale, transform;
	int lx, ly, lw, lh;
	bool lsize;
};
static struct outp g_outs[OUTS_MAX];   /* (a place each, never moved: the listeners hold it) */

/* the screens there are now, in the order they came */
static int outs_list(struct outp *list[OUTS_MAX])
{
	int n = 0;
	for (int i = 0; i < OUTS_MAX; i++) {
		if (g_outs[i].used) {
			list[n++] = &g_outs[i];
		}
	}
	return n;
}

/* The screens laid out as they stand, in a box w by h at x, y: each a frame with its
 * name in it, as on a plan. */
static void screens_paint(cairo_t *cr, double x, double y, double w, double h)
{
	struct outp *outs[OUTS_MAX];
	int nouts = outs_list(outs);
	if (nouts <= 0) {
		return;
	}
	double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
	for (int i = 0; i < nouts; i++) {
		const struct outp *o = outs[i];
		double ow = o->lw > 0 ? o->lw : o->mw, oh = o->lh > 0 ? o->lh : o->mh;
		x0 = fmin(x0, o->lx);
		y0 = fmin(y0, o->ly);
		x1 = fmax(x1, o->lx + ow);
		y1 = fmax(y1, o->ly + oh);
	}
	if (x1 <= x0 || y1 <= y0) {
		return;
	}
	double k = fmin(w / (x1 - x0), h / (y1 - y0));
	double ox = x + (w - (x1 - x0) * k) * 0.5, oy = y + (h - (y1 - y0) * k) * 0.5;
	const struct desk_theme *t = desk_theme_now();
	for (int i = 0; i < nouts; i++) {
		const struct outp *o = outs[i];
		double ow = o->lw > 0 ? o->lw : o->mw, oh = o->lh > 0 ? o->lh : o->mh;
		double rx = ox + (o->lx - x0) * k + 2.0, ry = oy + (o->ly - y0) * k + 2.0;
		double rw = ow * k - 4.0, rh = oh * k - 4.0;
		cairo_rectangle(cr, rx, ry, rw, rh);
		ink(cr, t->sumi, 0.07);
		cairo_fill_preserve(cr);
		cairo_set_line_width(cr, 1.4);
		ink(cr, t->ink, 0.85);
		cairo_stroke(cr);
		desk_font_select(cr, DESK_FONT_UI, o->name, true, false);
		cairo_set_font_size(cr, 12.5);
		cairo_text_extents_t e;
		cairo_text_extents(cr, o->name, &e);
		ink(cr, t->ink, 0.95);
		cairo_move_to(cr, rx + (rw - e.x_advance) * 0.5, ry + rh * 0.5 + 4.0);
		cairo_show_text(cr, o->name);
	}
}

/* ---- the themes, each a sample of its paper, inks and wood (Appearance) ---- */

static int theme_row(void)
{
	static int row = -2;
	if (row == -2) {
		row = -1;
		for (int i = 0; i < N_SETTINGS; i++) {
			if (SETTINGS[i].key && !strcmp(SETTINGS[i].key, "theme")) {
				row = i;
				break;
			}
		}
	}
	return row;
}

static void cards_paint(cairo_t *cr, struct app *a, double x, double y, double w, double hmax,
	bool hand)
{
	int n = 0;
	while (n < THEMES_MAX && THEME_WORDS[n + 1]) {
		n++;
	}
	int cols = 2, rows = (n + cols - 1) / cols;
	double gap = 12.0, cw = (w - gap) / cols, ch = 56.0, lab = 22.0;
	if (rows * (ch + lab + 8.0) > hmax) {
		ch = fmax(30.0, hmax / rows - lab - 8.0);
	}
	int chosen = theme_row() >= 0 ? a->rows[theme_row()].value : -1;
	a->ncards = 0;
	for (int k = 0; k < n; k++) {
		double cx = x + (k % cols) * (cw + gap), cy = y + (k / cols) * (ch + lab + 8.0);
		struct desk_theme t;
		if (!desk_theme_load(THEME_VALS[k + 1], &t, NULL, 0)) {
			desk_theme_defaults(&t);
		}
		a->card_box[k][0] = cx;
		a->card_box[k][1] = cy;
		a->card_box[k][2] = cw;
		a->card_box[k][3] = ch + lab;
		a->ncards = k + 1;
		/* the room at its hour, small: the wall in its light, the shoji with the light
		 * through it, the lamp's pool, the desk in its wood, and a sheet of its paper on it
		 * with its ink and its seal -- each theme a scene of its own, not a swatch */
		cairo_save(cr);
		cairo_rectangle(cr, cx, cy, cw, ch);
		cairo_clip(cr);
		double dk = fmin(fmax(t.darkness, 0.0), 1.0);
		double wall[3] = { t.paper.r * 0.80 * (1.0 - dk) + t.shade.r * 0.22 * dk,
			t.paper.g * 0.78 * (1.0 - dk) + t.shade.g * 0.22 * dk,
			t.paper.b * 0.74 * (1.0 - dk) + t.shade.b * 0.22 * dk };
		cairo_set_source_rgb(cr, wall[0], wall[1], wall[2]);
		cairo_paint(cr);
		double desk_y = cy + ch * 0.60;
		/* the shoji: its light, and the lattice dark against it */
		double sx0 = cx + cw * 0.54, sx1 = cx + cw * 0.92, sy0 = cy + ch * 0.08, sy1 = desk_y - 4.0;
		double wk = t.day ? 1.0 : fmin(1.0, 0.35 + 0.55 * t.window_k);
		cairo_rectangle(cr, sx0, sy0, sx1 - sx0, sy1 - sy0);
		cairo_set_source_rgb(cr, fmin(t.window.r * wk + wall[0] * 0.2, 1.0),
			fmin(t.window.g * wk + wall[1] * 0.2, 1.0), fmin(t.window.b * wk + wall[2] * 0.2, 1.0));
		cairo_fill(cr);
		cairo_set_line_width(cr, 1.2);
		cairo_set_source_rgba(cr, t.lacquer.r, t.lacquer.g, t.lacquer.b, 0.85);
		cairo_rectangle(cr, sx0, sy0, sx1 - sx0, sy1 - sy0);
		cairo_stroke(cr);
		for (int l = 1; l < 3; l++) {
			cairo_move_to(cr, sx0 + (sx1 - sx0) * l / 3.0, sy0);
			cairo_line_to(cr, sx0 + (sx1 - sx0) * l / 3.0, sy1);
		}
		cairo_move_to(cr, sx0, (sy0 + sy1) * 0.5);
		cairo_line_to(cr, sx1, (sy0 + sy1) * 0.5);
		cairo_stroke(cr);
		if (t.snow) {
			cairo_rectangle(cr, sx0 - 2.0, sy1 - 2.5, sx1 - sx0 + 4.0, 2.5);
			cairo_set_source_rgb(cr, 0.96, 0.97, 1.0);
			cairo_fill(cr);
		}
		/* the lamp's pool, at night */
		if (dk > 0.05) {
			double lxp = cx + cw * 0.24, lyp = desk_y;
			cairo_pattern_t *pool = cairo_pattern_create_radial(lxp, lyp, 1.0, lxp, lyp, cw * 0.45);
			cairo_pattern_add_color_stop_rgba(pool, 0.0, t.lamp.r, t.lamp.g, t.lamp.b, 0.55 * dk);
			cairo_pattern_add_color_stop_rgba(pool, 1.0, t.lamp.r, t.lamp.g, t.lamp.b, 0.0);
			cairo_set_source(cr, pool);
			cairo_paint(cr);
			cairo_pattern_destroy(pool);
		}
		/* the desk, in its wood */
		double wh = cy + ch - desk_y;
		int wood = t.wood >= 0 ? t.wood : (a->ord_wood >= 0 ? a->rows[a->ord_wood].value : 0);
		int stain = t.stain >= 0 ? t.stain : 0;
		cairo_surface_t *ws = desk_wood_sample(wood, stain, (int)ceil(cw), (int)ceil(wh));
		if (ws) {
			cairo_set_source_surface(cr, ws, cx, desk_y);
			cairo_rectangle(cr, cx, desk_y, cw, wh);
			cairo_fill(cr);
			cairo_surface_destroy(ws);
		}
		if (dk > 0.05) {
			cairo_rectangle(cr, cx, desk_y, cw, wh);
			cairo_set_source_rgba(cr, t.shade.r * 0.3, t.shade.g * 0.3, t.shade.b * 0.3, 0.35 * dk);
			cairo_fill(cr);
		}
		if (t.mat_tint) {
			cairo_rectangle(cr, cx + cw * 0.06, desk_y + wh * 0.18, cw * 0.46, wh * 0.72);
			cairo_set_source_rgb(cr, t.mat_colour.r, t.mat_colour.g, t.mat_colour.b);
			cairo_fill(cr);
		}
		/* a sheet of its paper on it: a heading in its ink, ruled in sumi, its seal */
		double px0 = cx + cw * 0.12, py0 = desk_y + wh * 0.22, pw = cw * 0.32, ph = wh * 0.62;
		cairo_rectangle(cr, px0, py0, pw, ph);
		cairo_set_source_rgb(cr, t.paper.r, t.paper.g, t.paper.b);
		cairo_fill(cr);
		cairo_rectangle(cr, px0 + 3.0, py0 + 3.0, pw * 0.5, 2.0);
		ink(cr, t.ink, 0.95);
		cairo_fill(cr);
		cairo_rectangle(cr, px0 + 3.0, py0 + 7.0, pw - 6.0, 1.0);
		ink(cr, t.sumi, 0.8);
		cairo_fill(cr);
		cairo_rectangle(cr, px0 + pw - 7.0, py0 + 2.0, 4.5, 4.5);
		ink(cr, t.accent, 1.0);
		cairo_fill(cr);
		if (t.petals) {
			static const double PET[4][2] = { { 0.62, 0.30 }, { 0.75, 0.55 }, { 0.86, 0.38 },
				{ 0.55, 0.70 } };
			for (int q = 0; q < 4; q++) {
				cairo_arc(cr, cx + cw * PET[q][0], desk_y + wh * PET[q][1], 1.8, 0, 2.0 * M_PI);
				cairo_set_source_rgb(cr, 0.96, 0.74, 0.80);
				cairo_fill(cr);
			}
		}
		cairo_restore(cr);
		cairo_save(cr);
		const struct desk_theme *now = desk_theme_now();
		bool is = k + 1 == chosen;
		/* the chosen one framed in ink a little way out from it, the others edged */
		cairo_set_line_width(cr, is ? 2.0 : 1.0);
		ink(cr, now->ink, is ? 0.95 : 0.35);
		if (is) {
			cairo_rectangle(cr, cx - 3.0, cy - 3.0, cw + 6.0, ch + 6.0);
		} else {
			cairo_rectangle(cr, cx + 0.5, cy + 0.5, cw - 1.0, ch - 1.0);
		}
		cairo_stroke(cr);
		const char *name = THEME_WORDS[k + 1];
		desk_font_select(cr, DESK_FONT_UI, name, is, false);
		cairo_set_font_size(cr, 13.0);
		ink(cr, now->ink, 0.96);
		cairo_move_to(cr, cx, cy + ch + 16.0);
		cairo_show_text(cr, name);
		if (hand && k == a->card_hover && !is) {
			cairo_text_extents_t e;
			cairo_text_extents(cr, name, &e);
			cairo_set_line_width(cr, 1.0);
			ink(cr, now->ink, 0.7);
			cairo_move_to(cr, cx, cy + ch + 19.5);
			cairo_line_to(cr, cx + e.x_advance, cy + ch + 19.5);
			cairo_stroke(cr);
		}
		cairo_restore(cr);
	}
}

/* The left leaf: the part's name, brushed under; what it is; how it stands now;
 * and at its foot, the keys and where it is written. */
static void left_paint(cairo_t *cr, struct app *a, int pg, double x, double y, double w,
	double h, bool hand)
{
	const struct desk_theme *t = desk_theme_now();
	const struct setting *ch = &SETTINGS[a->pg_chapter[pg]];
	const char *title = TR(ch->label);
	cairo_save(cr);
	desk_font_select(cr, DESK_FONT_DISPLAY, title, false, false);
	cairo_set_font_size(cr, 30.0);
	ink(cr, t->ink, 0.97);
	cairo_move_to(cr, x, y + 34.0);
	cairo_show_text(cr, title);
	double yy = y + 34.0;
	if (ch->words && ch->words[0] && desk_lang_get() != DESK_LANG_JA && strcmp(ch->words[0],
			ch->label)) {
		desk_font_select(cr, DESK_FONT_PRINT, ch->words[0], false, false);
		cairo_set_font_size(cr, 14.0);
		ink(cr, t->sumi, 0.82);
		cairo_move_to(cr, x + 1.0, yy + 24.0);
		cairo_show_text(cr, ch->words[0]);
		yy += 24.0;
	}
	/* one stroke of sumi under it, heavy where the brush came down and lifting off */
	double rw = fmin(w * 0.55, 150.0), ry = yy + 15.0;
	cairo_new_path(cr);
	cairo_move_to(cr, x, ry - 1.6);
	cairo_curve_to(cr, x + rw * 0.3, ry - 2.4, x + rw * 0.7, ry - 1.2, x + rw, ry - 0.2);
	cairo_curve_to(cr, x + rw * 0.7, ry + 0.6, x + rw * 0.3, ry + 1.6, x, ry + 1.8);
	cairo_close_path(cr);
	ink(cr, t->sumi, 0.88);
	cairo_fill(cr);
	yy = ry + 14.0;
	/* what it is */
	char lines[8][256];
	desk_font_select(cr, DESK_FONT_UI, NULL, false, false);
	cairo_set_font_size(cr, 13.5);
	int nl = wrap_text(cr, TR(ch->note), w, lines, 7);
	ink(cr, t->ink, 0.92);
	for (int i = 0; i < nl; i++) {
		yy += 20.0;
		cairo_move_to(cr, x, yy);
		cairo_show_text(cr, lines[i]);
	}
	/* how it stands */
	char facts[4][2][160];
	int nf = chapter_facts(a, pg, facts);
	yy += nf ? 18.0 : 0.0;
	for (int i = 0; i < nf; i++) {
		ink(cr, t->ink, 0.90);
		caps(cr, facts[i][0], x, yy + 14.0, 10.5);
		desk_font_select(cr, DESK_FONT_PRINT, facts[i][1], true, false);
		cairo_set_font_size(cr, 14.5);
		int fl = wrap_text(cr, facts[i][1], w, lines, 3);
		ink(cr, t->ink, 0.97);
		for (int k = 0; k < fl; k++) {
			cairo_move_to(cr, x, yy + 33.0 + k * 19.0);
			cairo_show_text(cr, lines[k]);
		}
		yy += 33.0 + (fl - 1) * 19.0 + 12.0;
	}
	/* the foot: the keys, and where it is written */
	double foot = y + h - 8.0;
	char path[300];
	bool conf = false;
	for (int i = a->pg_first[pg]; i < a->pg_first[pg] + a->pg_n[pg]; i++) {
		conf |= conf_row(&SETTINGS[i]);
	}
	desk_font_select(cr, DESK_FONT_UI, NULL, false, false);
	cairo_set_font_size(cr, 11.5);
	char hint[512];
	int nh = 0;
	if (conf && a->path[0]) {
		snprintf(hint, sizeof hint, "%s", TR("Written to shell.conf; the desk reads it again at "
			"once."));
		nh = wrap_text(cr, hint, w, lines, 2);
		/* and where that is, cut short from the left if it is long */
		home_short(a->path, path, sizeof path);
		cairo_text_extents_t pe;
		cairo_text_extents(cr, path, &pe);
		const char *pp = path;
		char cut[320];
		while (pe.x_advance > w && strlen(pp) > 8) {
			pp = strchr(pp + 1, '/') ? strchr(pp + 1, '/') : pp + 1;
			snprintf(cut, sizeof cut, "\xe2\x80\xa6%s", pp);
			cairo_text_extents(cr, cut, &pe);
		}
		if (nh < 3) {
			snprintf(lines[nh++], 256, "%s", pp == path ? path : cut);
		}
	}
	char keys[256];
	snprintf(keys, sizeof keys, "%s", TR("Ctrl+Page Up and Down turn the leaves. Tab and the "
		"arrows go along the form; Space chooses."));
	char kl[3][256];
	int nk = wrap_text(cr, keys, w, kl, 3);
	double fy = foot - (nk + nh) * 16.0;
	double room_top = yy + 18.0;
	ink(cr, t->ink, 0.82);
	for (int i = 0; i < nk; i++) {
		cairo_move_to(cr, x, fy + 16.0 * (i + 1));
		cairo_show_text(cr, kl[i]);
	}
	for (int i = 0; i < nh; i++) {
		cairo_move_to(cr, x, fy + 16.0 * (nk + i + 1));
		cairo_show_text(cr, lines[i]);
	}
	/* what it shows: the themes, or the screens */
	double room = fy - 10.0 - room_top;
	const char *k = chapter_key(a, pg);
	if (!strcmp(k, "appearance") && room > 120.0) {
		ink(cr, t->ink, 0.90);
		caps(cr, TR("THE THEMES"), x, room_top + 4.0, 10.5);
		cards_paint(cr, a, x, room_top + 16.0, w, room - 20.0, hand);
	} else {
		a->ncards = pg == a->page ? 0 : a->ncards;
	}
	struct outp *any[OUTS_MAX];
	if (!strcmp(k, "displays") && room > 80.0 && outs_list(any) > 0) {
		ink(cr, t->ink, 0.90);
		caps(cr, TR("AS THEY STAND"), x, room_top + 4.0, 10.5);
		screens_paint(cr, x, room_top + 16.0, w, fmin(room - 20.0, 190.0));
	}
	cairo_restore(cr);
}

/* The boards under the leaves: black lacquer, a little lighter where the lamp catches
 * the top edge. */
static void boards_paint(cairo_t *cr, const struct app *a, const struct spread *sp)
{
	const struct desk_theme *t = desk_theme_now();
	double x = sp->bx - 10.0, y = sp->by - 8.0, w = sp->bw + 20.0, h = sp->bh + 16.0;
	if (!app_flat(a)) {
		/* its shadow on the paper under it: offset down, soft */
		for (int k = 3; k >= 1; k--) {
			cairo_set_source_rgba(cr, 0.10, 0.07, 0.04, 0.055);
			desk_rounded_path(cr, x - k + 1.0, y + 2.0 * k, w + 2.0 * k - 2.0, h, 5.0 + k);
			cairo_fill(cr);
		}
	}
	desk_rounded_path(cr, x, y, w, h, 5.0);
	cairo_pattern_t *g = cairo_pattern_create_linear(0, y, 0, y + h);
	cairo_pattern_add_color_stop_rgb(g, 0.0, t->lacquer.r + 0.06, t->lacquer.g + 0.05,
		t->lacquer.b + 0.05);
	cairo_pattern_add_color_stop_rgb(g, 0.25, t->lacquer.r, t->lacquer.g, t->lacquer.b);
	cairo_pattern_add_color_stop_rgb(g, 1.0, t->lacquer.r * 0.8, t->lacquer.g * 0.8,
		t->lacquer.b * 0.8);
	cairo_set_source(cr, g);
	cairo_fill(cr);
	cairo_pattern_destroy(g);
	cairo_set_line_width(cr, 1.0);
	cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.10);
	cairo_move_to(cr, x + 5.0, y + 0.5);
	cairo_line_to(cr, x + w - 5.0, y + 0.5);
	cairo_stroke(cr);
}

/* The index: a lacquer tab to each leaf standing out of the fore-edge, its name in
 * the paper's colour; the leaf the book is open at in the seal's vermilion, out a
 * little further. */
static void tabs_paint(cairo_t *cr, struct app *a, const struct spread *sp, bool hand)
{
	const struct desk_theme *t = desk_theme_now();
	/* one size for every label, as big as lets the longest fit, and the same margin */
	double lx = sp->bx + sp->bw + 16.0, room = sp->tx + TAB_OUT - 10.0 - 14.0 - lx;
	double size = sp->th < 26.0 ? 12.0 : 13.0;
	desk_font_select(cr, DESK_FONT_UI, "Ag", true, false);
	for (int pg = 0; pg < a->npages; pg++) {
		const char *word = TR(SETTINGS[a->pg_chapter[pg]].label);
		desk_font_select(cr, DESK_FONT_UI, word, true, false);
		cairo_set_font_size(cr, size);
		cairo_text_extents_t e;
		cairo_text_extents(cr, word, &e);
		while (e.x_advance > room && size > 10.0) {
			size -= 0.25;
			cairo_set_font_size(cr, size);
			cairo_text_extents(cr, word, &e);
		}
	}
	for (int pg = 0; pg < a->npages; pg++) {
		bool open = pg == a->page;
		double ty = sp->ty + pg * sp->tstep, th = sp->th;
		double x0 = sp->tx, x1 = sp->tx + TAB_OUT - (open ? 0.0 : 10.0);
		/* the tab: square where it goes under the leaves, its free end shaped as a
		 * lacquerer's tag is -- the corners cut round and the end a little full */
		double r = fmin(7.0, th * 0.3);
		cairo_new_path(cr);
		cairo_move_to(cr, x0, ty);
		cairo_line_to(cr, x1 - r - 3.0, ty);
		cairo_curve_to(cr, x1 - 1.0, ty, x1, ty + r * 0.4, x1, ty + r + 1.0);
		cairo_curve_to(cr, x1 + 1.2, ty + th * 0.5 - 2.0, x1 + 1.2, ty + th * 0.5 + 2.0,
			x1, ty + th - r - 1.0);
		cairo_curve_to(cr, x1, ty + th - r * 0.4, x1 - 1.0, ty + th, x1 - r - 3.0, ty + th);
		cairo_line_to(cr, x0, ty + th);
		cairo_close_path(cr);
		struct desk_rgb c = open ? t->accent : t->lacquer;
		/* lacquer: deep, a sheen along the upper third where the lamp catches it */
		cairo_pattern_t *g = cairo_pattern_create_linear(0, ty, 0, ty + th);
		cairo_pattern_add_color_stop_rgb(g, 0.0, fmin(c.r + 0.10, 1.0), fmin(c.g + 0.09, 1.0),
			fmin(c.b + 0.09, 1.0));
		cairo_pattern_add_color_stop_rgb(g, 0.22, fmin(c.r + 0.20, 1.0), fmin(c.g + 0.17, 1.0),
			fmin(c.b + 0.17, 1.0));
		cairo_pattern_add_color_stop_rgb(g, 0.42, c.r, c.g, c.b);
		cairo_pattern_add_color_stop_rgb(g, 1.0, c.r * 0.70, c.g * 0.70, c.b * 0.70);
		cairo_set_source(cr, g);
		cairo_fill_preserve(cr);
		cairo_pattern_destroy(g);
		/* its edge, and the lamp's line along the top */
		cairo_set_line_width(cr, 1.0);
		cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.45);
		cairo_stroke(cr);
		cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, open ? 0.30 : 0.16);
		cairo_move_to(cr, x0, ty + 1.5);
		cairo_line_to(cr, x1 - r - 3.0, ty + 1.5);
		cairo_stroke(cr);
		const char *word = TR(SETTINGS[a->pg_chapter[pg]].label);
		desk_font_select(cr, DESK_FONT_UI, word, open, false);
		cairo_set_font_size(cr, size);
		cairo_text_extents_t e;
		cairo_text_extents(cr, word, &e);
		double ly = ty + th * 0.5 + size * 0.36;
		cairo_set_source_rgb(cr, t->paper.r, t->paper.g, t->paper.b);
		cairo_move_to(cr, lx, ly);
		cairo_show_text(cr, word);
		if (hand && pg == a->tab_hover && !open) {
			cairo_set_line_width(cr, 1.0);
			cairo_set_source_rgba(cr, t->paper.r, t->paper.g, t->paper.b, 0.8);
			cairo_move_to(cr, lx, ly + 3.5);
			cairo_line_to(cr, lx + e.x_advance, ly + 3.5);
			cairo_stroke(cr);
		}
	}
}

/* The leaves open at pg, over the boards: the folded edges of the leaves before it at
 * the left and after it at the right, the paper, the fold between the two, the left
 * leaf's words and the right leaf's form. */
static void leaves_paint(cairo_t *cr, struct app *a, const struct spread *sp, int pg, bool hand)
{
	const struct desk_theme *t = desk_theme_now();
	int before = pg < 7 ? pg : 7, after = a->npages - 1 - pg;
	after = after < 7 ? after : 7;
	for (int k = before; k >= 1; k--) {
		cairo_rectangle(cr, sp->bx - 1.5 * k, sp->by + 0.8 * k, 3.0, sp->bh - 1.6 * k);
		cairo_set_source_rgb(cr, t->paper.r * (0.93 - 0.012 * k), t->paper.g * (0.93 - 0.012 * k),
			t->paper.b * (0.92 - 0.012 * k));
		cairo_fill(cr);
	}
	for (int k = after; k >= 1; k--) {
		cairo_rectangle(cr, sp->bx + sp->bw - 1.5 + 1.5 * k, sp->by + 0.8 * k, 3.0,
			sp->bh - 1.6 * k);
		cairo_set_source_rgb(cr, t->paper.r * (0.93 - 0.012 * k), t->paper.g * (0.93 - 0.012 * k),
			t->paper.b * (0.92 - 0.012 * k));
		cairo_fill(cr);
	}
	cairo_save(cr);
	cairo_rectangle(cr, sp->bx, sp->by, sp->bw, sp->bh);
	cairo_clip(cr);
	desk_draw_pad_paper(cr);
	cairo_restore(cr);
	cairo_set_line_width(cr, 1.0);
	cairo_set_source_rgba(cr, 0.30, 0.25, 0.19, 0.30);
	cairo_rectangle(cr, sp->bx + 0.5, sp->by + 0.5, sp->bw - 1.0, sp->bh - 1.0);
	cairo_stroke(cr);
	if (sp->lw > 0.0) {
		/* the valley of the fold: each leaf going down into it */
		cairo_pattern_t *g = cairo_pattern_create_linear(sp->crease - 30.0, 0, sp->crease + 22.0, 0);
		cairo_pattern_add_color_stop_rgba(g, 0.0, 0.25, 0.18, 0.10, 0.0);
		cairo_pattern_add_color_stop_rgba(g, 0.577, 0.25, 0.18, 0.10, 0.11);
		cairo_pattern_add_color_stop_rgba(g, 1.0, 0.25, 0.18, 0.10, 0.0);
		cairo_rectangle(cr, sp->crease - 30.0, sp->by, 52.0, sp->bh);
		cairo_set_source(cr, g);
		cairo_fill(cr);
		cairo_pattern_destroy(g);
		cairo_set_source_rgba(cr, 0.25, 0.18, 0.10, 0.22);
		cairo_move_to(cr, sp->crease + 0.5, sp->by);
		cairo_line_to(cr, sp->crease + 0.5, sp->by + sp->bh);
		cairo_stroke(cr);
		left_paint(cr, a, pg, sp->bx + 26.0, sp->by + 18.0, sp->lw - 52.0, sp->bh - 30.0, hand);
	} else {
		/* one leaf: the name over the form */
		const struct setting *ch = &SETTINGS[a->pg_chapter[pg]];
		desk_font_select(cr, DESK_FONT_DISPLAY, TR(ch->label), false, false);
		cairo_set_font_size(cr, 26.0);
		ink(cr, t->ink, 0.97);
		cairo_move_to(cr, sp->bx + 26.0, sp->by + 40.0);
		cairo_show_text(cr, TR(ch->label));
		cairo_set_line_width(cr, 2.0);
		ink(cr, t->sumi, 0.85);
		cairo_move_to(cr, sp->bx + 26.0, sp->by + 54.0);
		cairo_line_to(cr, sp->bx + 26.0 + fmin(140.0, sp->bw * 0.4), sp->by + 54.0);
		cairo_stroke(cr);
	}
	struct desk_shell_form f = pg == a->page ? a->form : page_form(a, pg);
	if (!hand) {
		f.hover = f.hover_opt = -1;
	}
	cairo_save(cr);
	cairo_translate(cr, sp->fx, sp->fy);
	desk_draw_shell_form(cr, sp->fw, sp->fh, &f);
	cairo_restore(cr);
}

/* The book open at pg on its own, as big as the window, without its tabs: for while a
 * leaf is turning. */
static cairo_surface_t *book_picture(struct app *a, int pg)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, a->w, a->h);
	if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(s);
		return NULL;
	}
	struct spread sp;
	spread_at(a, &sp);
	cairo_t *cr = cairo_create(s);
	cairo_save(cr);
	cairo_rectangle(cr, sp.bx - 14.0, sp.by - 4.0, sp.bw + 28.0, sp.bh + 8.0);
	cairo_clip(cr);
	leaves_paint(cr, a, &sp, pg, false);
	cairo_restore(cr);
	cairo_destroy(cr);
	cairo_surface_flush(s);
	return s;
}

static void leaf_end(struct app *a)
{
	if (a->leaf_old) {
		cairo_surface_destroy(a->leaf_old);
	}
	if (a->leaf_new) {
		cairo_surface_destroy(a->leaf_new);
	}
	a->leaf_old = a->leaf_new = NULL;
	a->leaf_on = false;
}

static double since(const struct timespec *t);

/* A region [x0, x1] of picture img, squeezed into [at, at + w] (w < 0: leftward) */
static void squeezed(cairo_t *cr, cairo_surface_t *img, double x0, double x1, double at,
	double w, double y, double h, double shade)
{
	if (fabs(w) < 0.5) {
		return;
	}
	cairo_save(cr);
	double l = w > 0 ? at : at + w, r = w > 0 ? at + w : at;
	cairo_rectangle(cr, l, y, r - l, h);
	cairo_clip(cr);
	cairo_translate(cr, l, 0);
	cairo_scale(cr, (r - l) / (x1 - x0), 1.0);
	cairo_translate(cr, -x0, 0);
	cairo_set_source_surface(cr, img, 0, 0);
	cairo_paint(cr);
	cairo_restore(cr);
	if (shade > 0.0) {
		cairo_rectangle(cr, l, y, r - l, h);
		cairo_set_source_rgba(cr, 0.12, 0.08, 0.05, shade);
		cairo_fill(cr);
	}
}

/* One leaf over the fold, t of the way: forward, the right leaf lifts and goes over
 * onto the left, its back the new left leaf, the new right leaf under it; back, the
 * other way. Under the leaf in the air, its shadow. */
static void leaf_paint(cairo_t *cr, struct app *a, const struct spread *sp, double t)
{
	double p = 1.0 - pow(1.0 - t, 3.0), th = p * M_PI, c = cos(th);
	double L = sp->bx, C = sp->crease, R = sp->bx + sp->bw, top = sp->by - 4.0,
		hh = sp->bh + 8.0;
	cairo_surface_t *o = a->leaf_old, *n = a->leaf_new;
	/* what lies under: on the side the leaf comes from, the new leaf; on the other, the
	 * old one until the leaf comes down on it */
	cairo_save(cr);
	cairo_rectangle(cr, L - 14.0, top, C - L + 14.0, hh);
	cairo_clip(cr);
	cairo_set_source_surface(cr, a->leaf_back ? n : o, 0, 0);
	cairo_paint(cr);
	cairo_restore(cr);
	cairo_save(cr);
	cairo_rectangle(cr, C, top, R - C + 14.0, hh);
	cairo_clip(cr);
	cairo_set_source_surface(cr, a->leaf_back ? o : n, 0, 0);
	cairo_paint(cr);
	cairo_restore(cr);
	double lift = sin(th);
	if (!a->leaf_back) {
		if (c > 0.0) {
			/* the old right leaf, lifting off the new one */
			double w = (R - C) * c;
			cairo_pattern_t *g = cairo_pattern_create_linear(C + w, 0, C + w + 26.0, 0);
			cairo_pattern_add_color_stop_rgba(g, 0, 0.12, 0.08, 0.05, 0.22 * lift);
			cairo_pattern_add_color_stop_rgba(g, 1, 0.12, 0.08, 0.05, 0.0);
			cairo_rectangle(cr, C + w, sp->by, 26.0, sp->bh);
			cairo_set_source(cr, g);
			cairo_fill(cr);
			cairo_pattern_destroy(g);
			squeezed(cr, o, C, R, C, w, sp->by, sp->bh, 0.20 * lift);
		} else {
			/* and over: its back, the new left leaf, coming down on the old */
			double w = (C - L) * -c;
			squeezed(cr, n, L, C, C, -w, sp->by, sp->bh, 0.20 * lift);
		}
	} else {
		if (c > 0.0) {
			double w = (C - L) * c;
			cairo_pattern_t *g = cairo_pattern_create_linear(C - w, 0, C - w - 26.0, 0);
			cairo_pattern_add_color_stop_rgba(g, 0, 0.12, 0.08, 0.05, 0.22 * lift);
			cairo_pattern_add_color_stop_rgba(g, 1, 0.12, 0.08, 0.05, 0.0);
			cairo_rectangle(cr, C - w - 26.0, sp->by, 26.0, sp->bh);
			cairo_set_source(cr, g);
			cairo_fill(cr);
			cairo_pattern_destroy(g);
			squeezed(cr, o, L, C, C, -w, sp->by, sp->bh, 0.20 * lift);
		} else {
			double w = (R - C) * -c;
			squeezed(cr, n, C, R, C, w, sp->by, sp->bh, 0.20 * lift);
		}
	}
}

static void draw(struct app *a);
static void sign_done(struct app *a);

/* The book turned to leaf pg: one leaf over the fold, either way. */
static void page_turn(struct app *a, int pg)
{
	if (pg == a->page || pg < 0 || pg >= a->npages) {
		return;
	}
	leaf_end(a);
	double pan = (a->px / (a->w > 0 ? a->w : 1)) * 0.6 - 0.3;
	bool back = pg < a->page;
	struct spread sp;
	spread_at(a, &sp);
	cairo_surface_t *old = !app_flat(a) && a->configured_once && sp.lw > 0.0
		? book_picture(a, a->page) : NULL;
	page_show(a, pg);
	desk_sound_play(DESK_SND_PAGE_TURN, pan, 1.0, 0.0);
	if (old) {
		a->leaf_old = old;
		a->leaf_new = book_picture(a, pg);
		if (a->leaf_new) {
			static const double MOTION_K[] = { 0.6, 0.8, 1.0, 1.3 };
			int mv = -1;
			for (int i = 0; i < N_SETTINGS; i++) {
				if (SETTINGS[i].key && !strcmp(SETTINGS[i].key, "motion")) {
					mv = a->rows[i].value;
				}
			}
			a->leaf_on = true;
			a->leaf_back = back;
			a->leaf_s = LEAF_S * g_slow * (mv >= 0 && mv < 4 ? MOTION_K[mv] : 1.0);
			a->leaf_w = a->w;
			a->leaf_h = a->h;
			clock_gettime(CLOCK_MONOTONIC, &a->leaf_at);
		} else {
			leaf_end(a);
		}
	}
	draw(a);
}

/* Everything, as it stands: the boards, the tabs, the leaves (or one turning). */
static void paint_all(cairo_t *cr, struct app *a, bool hand)
{
	struct spread sp;
	spread_at(a, &sp);
	boards_paint(cr, a, &sp);
	tabs_paint(cr, a, &sp, hand);
	if (a->leaf_on && (since(&a->leaf_at) >= a->leaf_s || a->leaf_w != a->w
		|| a->leaf_h != a->h)) {
		leaf_end(a);
	}
	if (a->leaf_on) {
		leaf_paint(cr, a, &sp, fmin(since(&a->leaf_at) / a->leaf_s, 1.0));
	} else {
		leaves_paint(cr, a, &sp, a->page, hand);
	}
}

/* For the tests (DESK_SETTINGS_MAP=FILE): where the tabs, the theme cards and the rows of the
 * open leaf are in the window as it is drawn now, and each choice's words, so a test can
 * take hold of them with the pointer as a hand would. One line each:
 *   tab PAGE KEY X Y        (the middle of it)
 *   row INDEX KEY KIND X Y  (on its label: a box ticks, an action is done)
 *   opt INDEX KEY K X Y     (a choice's word K) */
static void map_write(struct app *a)
{
	const char *path = getenv("DESK_SETTINGS_MAP");
	if (!path || !*path || a->leaf_on) {
		return;
	}
	/* (only when what is on the leaf has moved: feeling for the words takes a while) */
	static int was_page = -1, was_w, was_h;
	static double was_scroll = -1.0, was_total;
	static unsigned was_sum;
	unsigned sum = 0;
	for (int r = 0; r < a->pg_n[a->page]; r++) {
		sum = sum * 31u + (unsigned)a->rows[a->pg_first[a->page] + r].value
			+ (a->rows[a->pg_first[a->page] + r].label ? 7u : 0u);
	}
	if (was_page == a->page && was_scroll == a->form.scroll && was_total == a->total
		&& was_w == a->w && was_h == a->h && was_sum == sum) {
		return;
	}
	was_page = a->page;
	was_scroll = a->form.scroll;
	was_total = a->total;
	was_w = a->w;
	was_h = a->h;
	was_sum = sum;
	char tmp[600];
	snprintf(tmp, sizeof tmp, "%s.new", path);
	FILE *f = fopen(tmp, "we");
	if (!f) {
		return;
	}
	struct spread sp;
	spread_at(a, &sp);
	fprintf(f, "size %d %d\npage %d %s\n", a->w, a->h, a->page, chapter_key(a, a->page));
	for (int pg = 0; pg < a->npages; pg++) {
		fprintf(f, "tab %d %s %.0f %.0f\n", pg, chapter_key(a, pg), sp.tx + TAB_OUT - 40.0,
			sp.ty + pg * sp.tstep + sp.th * 0.5);
	}
	for (int k = 0; k < a->ncards; k++) {
		fprintf(f, "card %d %s %.0f %.0f\n", k, THEME_VALS[k + 1],
			a->card_box[k][0] + a->card_box[k][2] * 0.5, a->card_box[k][1] + 20.0);
	}
	struct desk_shell_form f0 = a->form;
	f0.hover = f0.hover_opt = -1;
	for (int r = 0; r < a->pg_n[a->page]; r++) {
		int i = a->pg_first[a->page] + r;
		const struct setting *st = &SETTINGS[i];
		if (st->kind == S_SECTION || st->kind == S_TEXT || !a->rows[i].label) {
			continue;
		}
		double top, h;
		desk_shell_form_row_span(sp.fw, &f0, r, &top, &h);
		double y = top - f0.scroll + 16.0;
		if (y < 4.0 || y > sp.fh - 4.0) {
			continue;   /* slid out of sight */
		}
		fprintf(f, "row %d %s %d %.0f %.0f\n", i, st->key ? st->key : "-", st->kind,
			sp.fx + 70.0, sp.fy + y);
		if (st->kind != S_CHOICE) {
			continue;
		}
		/* its words */
		for (int k = 0; k < DESK_FORM_OPTS; k++) {
			double ox, oy;
			if (!desk_shell_form_opt_at(sp.fw, &f0, r, k, &ox, &oy)) {
				break;
			}
			if (oy - f0.scroll > 4.0 && oy - f0.scroll < sp.fh - 4.0) {
				fprintf(f, "opt %d %s %d %.0f %.0f\n", i, st->key, k, sp.fx + ox,
					sp.fy + oy - f0.scroll);
			}
		}
	}
	fclose(f);
	rename(tmp, path);
}

static void draw(struct app *a)
{
	if (!a->configured_once || a->closed) {
		return;
	}
	swatches_apply(a);
	/* a sample on its way out of its fan */
	double ft = a->fan_on ? since(&a->fan_at) / (FAN_S * g_slow) : 1.0;
	if (ft >= 1.0) {
		a->fan_on = false;
	}
	a->form.fan_row = a->fan_on ? a->fan_row : -1;
	a->form.fan_was = a->fan_was;
	a->form.fan_t = a->fan_on ? fmax(ft, 1e-3) : 1.0;
	/* the order being signed, and sent once it is */
	double st = a->sign_on ? since(&a->sign_at) / (SIGN_S * g_slow) : 1.0;
	if (a->sign_on && st >= 1.0) {
		sign_done(a);
	}
	swatches_apply(a);
	a->form.sign_t = a->sign_on ? fmax(st, 1e-3) : 1.0;
	struct buffer *b = !a->buf[0].busy ? &a->buf[0] : !a->buf[1].busy ? &a->buf[1] : NULL;
	if (!b) {
		a->dirty = true;   /* both with the compositor: when one comes back */
		return;
	}
	if (b->w != a->w || b->h != a->h || !b->wl) {
		if (!buffer_make(a, b, a->w, a->h)) {
			return;
		}
	}
	cairo_t *cr = cairo_create(b->surface);
	cairo_save(cr);
	cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
	cairo_paint(cr);
	cairo_restore(cr);
	paint_all(cr, a, true);
	cairo_destroy(cr);
	cairo_surface_flush(b->surface);
	wl_surface_attach(a->surf, b->wl, 0, 0);
	wl_surface_damage(a->surf, 0, 0, a->w, a->h);
	wl_surface_commit(a->surf);
	b->busy = true;
	a->dirty = false;
	map_write(a);
}

/* ---- rr/settings: what the machine has now, on the leaves ---- */

static double sound_level(const struct app *a);

static bool g_check;   /* --check: nothing asked of the machine */

static double now_s(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec * 1e-9;
}

static int row_of_key(const char *key)
{
	for (int i = 0; i < N_SETTINGS; i++) {
		if (SETTINGS[i].key && !strcmp(SETTINGS[i].key, key)) {
			return i;
		}
	}
	return -1;
}

/* the heading over the first place of a group: where what is wrong with it is said */
static int group_heading(const char *group)
{
	int first = -1;
	for (int i = 0; i < N_SETTINGS && first < 0; i++) {
		if (SETTINGS[i].kind == S_LIVE && !strcmp(SETTINGS[i].key, group)) {
			first = i;
		}
	}
	for (int i = first; i >= 0; i--) {
		if (SETTINGS[i].kind == S_SECTION) {
			return i;
		}
	}
	return -1;
}

/* the leaf a row is on */
static int page_of_row(const struct app *a, int i)
{
	for (int pg = 0; pg < a->npages; pg++) {
		if (i >= a->pg_first[pg] && i < a->pg_first[pg] + a->pg_n[pg]) {
			return pg;
		}
	}
	return -1;
}

/* The greeter's maker: as DESK_GREETER_SCRIPT says, or in DEsk's own source. */
static bool greeter_script(char *out, size_t n)
{
	const char *env = getenv("DESK_GREETER_SCRIPT");
	if (env && *env && access(env, X_OK) == 0) {
		snprintf(out, n, "%s", env);
		return true;
	}
	if (find_program("redronin-greeter", out, n)) {
		return true;   /* installed with the desk */
	}
#ifdef DESK_SOURCE_ROOT
	snprintf(out, n, "%s/scripts/redronin-greeter.sh", DESK_SOURCE_ROOT);
	if (access(out, X_OK) == 0) {
		return true;   /* a desk run from where it was built */
	}
#endif
	out[0] = '\0';
	return false;
}

static void about_text(struct app *a)
{
	char path[300];
	int n = snprintf(a->about, sizeof a->about, "%s\t%s\n%s\t%s", TR("Version"), DESK_RELEASE,
		TR("Fork"), TR("Red Ronin, of fyzugx's DEsk (MIT)"));
	if (g_render_name[0] && n > 0 && n < (int)sizeof a->about) {
		n += snprintf(a->about + n, sizeof a->about - (size_t)n, "\n%s\t%s%s", TR("Drawn by"),
			g_render_name, g_on_cpu ? TR(" (on the processor)") : "");
	}
	struct outp *outs[OUTS_MAX];
	int nouts = outs_list(outs);
	if (nouts > 0 && n > 0 && n < (int)sizeof a->about) {
		n += snprintf(a->about + n, sizeof a->about - (size_t)n, "\n%s\t%d", TR("Screens"),
			nouts);
	}
	if (a->path[0] && n > 0 && n < (int)sizeof a->about) {
		snprintf(a->about + n, sizeof a->about - (size_t)n, "\n%s\t%s", TR("Settings kept in"),
			home_short(a->path, path, sizeof path));
	}
}

static void live_apply(struct app *a)
{
	const struct live_net *net = &a->net;
	const struct live_bt *bt = &a->bt;
	const struct live_sound *sd = &a->snd;
	struct outp *outs[OUTS_MAX];
	int nouts = outs_list(outs);
	for (int i = 0; i < N_SETTINGS; i++) {
		const struct setting *st = &SETTINGS[i];
		struct desk_form_row *r = &a->rows[i];
		if (!st->key) {
			continue;
		}
		const char *k = st->key;
		if (!strcmp(k, "@wifi")) {
			r->label = net->present && net->have_wifi ? TR(st->label) : NULL;
			r->value = net->enabled;
		} else if (!strcmp(k, "@bt")) {
			r->label = bt->present ? TR(st->label) : NULL;
			r->value = bt->powered;
		} else if (!strcmp(k, "@sink") || !strcmp(k, "@source")) {
			bool src = k[1] == 's' && k[2] == 'o';
			const struct live_pw_node *nd = src ? sd->source : sd->sink;
			int nn = src ? sd->nsource : sd->nsink, v = -1;
			for (int j = 0; j < nn && j < DESK_FORM_OPTS - 1; j++) {
				snprintf(a->pw_words[src][j], sizeof a->pw_words[src][j], "%s", nd[j].name);
				a->opt[i][j] = a->pw_words[src][j];
				if (nd[j].is_default) {
					v = j;
				}
			}
			a->opt[i][nn < DESK_FORM_OPTS - 1 ? nn : DESK_FORM_OPTS - 1] = NULL;
			r->options = a->opt[i];
			r->label = sd->present && nn > 0 ? TR(st->label) : NULL;
			r->value = v;
		} else if (!strcmp(k, "@volume") || !strcmp(k, "@mic")) {
			bool src = k[1] == 'm';
			const struct live_pw_node *nd = src ? sd->source : sd->sink, *d = NULL;
			int nn = src ? sd->nsource : sd->nsink;
			for (int j = 0; j < nn; j++) {
				if (nd[j].is_default) {
					d = &nd[j];
				}
			}
			r->label = d && d->volume >= 0.0 ? TR(st->label) : NULL;
			/* the steps are a quarter apart: what it is exactly said under them */
			static char vol_note[2][96];
			if (d && d->volume >= 0.0) {
				snprintf(vol_note[src], sizeof vol_note[src], d->muted ? TR("Now muted (%.0f%% when "
					"not).") : TR("Now %.0f%%."), d->volume * 100.0);
				r->note = vol_note[src];
			}
			if (d) {
				int v = d->muted ? 0 : (int)lround(d->volume * VOLUME_STEPS);
				v = !d->muted && v == 0 && d->volume > 0.0 ? 1 : v;   /* (quiet is not muted) */
				r->value = v < 0 ? 0 : v > VOLUME_STEPS ? VOLUME_STEPS : v;
			}
		} else if (st->kind == S_LIVE) {
			int s = a->slot[i];
			r->label = NULL;
			r->note = NULL;
			r->options = NULL;
			r->value = 1;
			r->icon = NULL;
			const char *word = NULL;
			if (!strcmp(k, "wifi") && net->enabled && s < net->n) {
				const struct live_ap *ap = &net->ap[s];
				snprintf(a->live_label[i], sizeof a->live_label[i], "%s", ap->ssid);
				bool ask = !ap->active && !ap->saved && ap->secured;
				snprintf(a->live_note[i], sizeof a->live_note[i], "%s%s \xc2\xb7 %s%s",
					ap->active ? TR("Connected \xc2\xb7 ") : ap->saved ? TR("Saved \xc2\xb7 ") : "",
					signal_word(ap->strength), ap->secured ? TR("secured") : TR("open"),
					ask ? TR(" \xc2\xb7 its password on the Control Panel") : "");
				word = ap->active ? TR("Disconnect \xe2\x80\xba") : TR("Connect \xe2\x80\xba");
			} else if (!strcmp(k, "vpn") && s < net->nvpn) {
				const struct live_vpn *v = &net->vpn[s];
				snprintf(a->live_label[i], sizeof a->live_label[i], "%s", v->name);
				snprintf(a->live_note[i], sizeof a->live_note[i], "%s%s",
					v->on ? TR("On") : v->coming ? TR("Coming on\xe2\x80\xa6") : TR("Off"),
					v->wireguard ? TR(" \xc2\xb7 WireGuard") : "");
				word = v->on || v->coming ? TR("Turn off \xe2\x80\xba") : TR("Turn on \xe2\x80\xba");
			} else if (!strcmp(k, "bt") && bt->present && s < bt->n) {
				const struct live_bt_dev *d = &bt->dev[s];
				snprintf(a->live_label[i], sizeof a->live_label[i], "%s", d->name);
				if (d->connected && d->battery >= 0) {
					snprintf(a->live_note[i], sizeof a->live_note[i], TR("Connected \xc2\xb7 battery %d%%"),
						d->battery);
				} else {
					snprintf(a->live_note[i], sizeof a->live_note[i], "%s", d->connected
						? TR("Connected") : d->paired ? TR("Paired, not connected")
						: TR("Not paired"));
				}
				word = d->connected ? TR("Disconnect \xe2\x80\xba") : d->paired
					? TR("Connect \xe2\x80\xba") : TR("Pair on the Control Panel \xe2\x80\xba");
			} else if (!strcmp(k, "screen") && s < outs_list(outs)) {
				const struct outp *o = outs[s];
				const char *desc = o->desc[0] ? o->desc : o->model;
				snprintf(a->live_label[i], sizeof a->live_label[i], "%s%s%s", o->name,
					desc[0] ? " \xe2\x80\x94 " : "", desc);
				double sc = o->lw > 0 && o->mw > 0 ? (double)o->mw / o->lw : o->iscale;
				static const char *const TURN[] = { "", ", turned 90\xc2\xb0", ", turned 180\xc2\xb0",
					", turned 270\xc2\xb0", ", flipped", ", flipped, 90\xc2\xb0", ", flipped, 180\xc2\xb0",
					", flipped, 270\xc2\xb0" };
				char hz[32] = "";
				if (o->refresh > 0) {
					snprintf(hz, sizeof hz, TR(" at %.0f Hz"), o->refresh / 1000.0);
				}
				snprintf(a->live_note[i], sizeof a->live_note[i],
					TR("%d \xc3\x97 %d%s \xc2\xb7 scale %g \xc2\xb7 placed at %d, %d%s"),
					o->mw, o->mh, hz, round(sc * 100.0) / 100.0, o->lx, o->ly,
					o->transform >= 0 && o->transform < 8 ? TURN[o->transform] : "");
			} else {
				continue;
			}
			r->label = a->live_label[i];
			r->note = a->live_note[i];
			if (word) {
				snprintf(a->live_word[i], sizeof a->live_word[i], "%s", word);
				a->opt[i][0] = a->live_word[i];
				a->opt[i][1] = NULL;
				r->options = a->opt[i];
			}
		} else if (st->kind == S_TEXT && !strcmp(k, "binds")) {
			r->label = a->binds[0] ? a->binds
				: TR("Nothing\tthe desk that is running did not answer (desk --ctl binds)");
		} else if (st->kind == S_TEXT && !strcmp(k, "lid")) {
			r->label = a->lid[0] ? a->lid : NULL;
		} else if (st->kind == S_TEXT && !strcmp(k, "about")) {
			about_text(a);
			r->label = a->about;
		}
	}
	/* what each group's heading says when there is nothing to show, and why */
	static char said_net[200], said_vpn[200], said_bt[200], said_scr[200];
	struct { const char *group; char *buf; } H[] = { { "wifi", said_net }, { "vpn", said_vpn },
		{ "bt", said_bt }, { "screen", said_scr } };
	for (size_t h = 0; h < sizeof H / sizeof H[0]; h++) {
		int sec = group_heading(H[h].group);
		if (sec < 0) {
			continue;
		}
		const char *g = H[h].group, *say = NULL;
		if (!strcmp(g, "wifi")) {
			say = !net->present ? TR("NetworkManager is not answering, so there is nothing here "
				"to set. Is it installed and running?") : !net->have_wifi
				? TR("This machine has no wireless device.") : !net->enabled
				? TR("Wi-Fi is off.") : net->n == 0 ? TR("No network in reach.") : NULL;
		} else if (!strcmp(g, "vpn")) {
			say = net->present && net->vpn_known == 0 ? TR("No VPN or WireGuard tunnel has been "
				"seen on here yet. Make or import one in Network connections, below, and turn it on "
				"once there: from then on it is listed here by name, to turn on and off.")
				: net->present && net->nvpn == 0 ? TR("The tunnels seen here before are not in "
				"NetworkManager now.") : NULL;
			if (!net->present) {
				say = TR("NetworkManager is not answering.");
			}
		} else if (!strcmp(g, "bt")) {
			say = !bt->present ? TR("BlueZ is not answering, or there is no Bluetooth adapter.")
				: !bt->powered ? TR("Bluetooth is off.") : bt->n == 0
				? TR("No device known yet.") : NULL;
		} else if (!strcmp(g, "screen")) {
			say = nouts == 0 ? TR("The desk has not said which screens it has.") : NULL;
		}
		if (say) {
			snprintf(H[h].buf, 200, "%s", say);
			a->rows[sec].note = H[h].buf;
		} else {
			a->rows[sec].note = SETTINGS[sec].note ? TR(SETTINGS[sec].note) : NULL;
		}
	}
	/* the greeter's maker, there or not */
	int gr = -1;
	for (int i = 0; i < N_SETTINGS; i++) {
		if (SETTINGS[i].kind == S_DO && !strcmp(SETTINGS[i].vals[0], "greeter")) {
			gr = i;
		}
	}
	if (gr >= 0) {
		char p[600];
		/* not there to run: not offered */
		a->rows[gr].label = greeter_script(p, sizeof p) ? TR(SETTINGS[gr].label) : NULL;
		a->rows[gr].value = 1;
	}
	/* what the last thing asked said back, over its leaf's form */
	for (int pg = 0; pg < a->npages; pg++) {
		int first = a->pg_first[pg];
		if (SETTINGS[first].kind == S_SECTION) {
			a->rows[first].warn = a->said[0] && pg == a->said_page ? a->said : NULL;
		}
	}
}

static void live_refresh(struct app *a, bool force)
{
	if (g_check || a->npages <= 0) {
		return;
	}
	double now = now_s();
	if (!force && now - a->live_at < 3.0 && !(a->live_again > 0.0 && now >= a->live_again)) {
		return;
	}
	a->live_at = now;
	a->live_again = 0.0;
	const char *k = chapter_key(a, a->page);
	if (!strcmp(k, "network")) {
		live_net_read(&a->net);
		a->net_read = true;
	} else if (!strcmp(k, "bluetooth")) {
		live_bt_read(&a->bt);
		a->bt_read = true;
	} else if (!strcmp(k, "sound")) {
		live_sound_read(&a->snd);
		a->snd_read = true;
	} else if (!strcmp(k, "keyboard") && (force || !a->binds_read)) {
		char desk[600];
		if (!find_program("desk", desk, sizeof desk) || !live_binds(desk, a->binds,
				sizeof a->binds)) {
			a->binds[0] = '\0';
		}
		a->binds_read = true;
	} else if (!strcmp(k, "power") && !a->lid[0]) {
		live_lid(a->lid, sizeof a->lid);
	}
	live_apply(a);
}

/* the desk asked to do something, as a key bind would (desk --ctl do ...) */
static bool desk_do(const char *what)
{
	char desk[600];
	if (!find_program("desk", desk, sizeof desk)) {
		return false;
	}
	char act[128];
	snprintf(act, sizeof act, "%s", what);
	char *argv[8] = { desk, "--ctl", "do", NULL };
	int n = 3;
	for (char *tok = strtok(act, " "); tok && n < 7; tok = strtok(NULL, " ")) {
		argv[n++] = tok;
	}
	argv[n] = NULL;
	return live_run(argv, NULL, 0, 3000) == 0;
}

static bool launch_argv(const char *path, char *const argv[]);

static void live_said(struct app *a, int i, const char *what)
{
	if (what && *what) {
		snprintf(a->said, sizeof a->said, "%s", what);
	} else {
		a->said[0] = '\0';
	}
	a->said_page = page_of_row(a, i);
}

/* the machine's own setting (a '@' row) changed on the form */
static void live_set(struct app *a, int i, int v)
{
	const char *k = SETTINGS[i].key;
	bool ok = false;
	if (!strcmp(k, "@wifi")) {
		ok = live_net_wifi_enable(v != 0);
	} else if (!strcmp(k, "@bt")) {
		ok = live_bt_power(&a->bt, v != 0);
	} else if (!strcmp(k, "@sink") && v >= 0 && v < a->snd.nsink) {
		ok = live_sound_default(a->snd.sink[v].id);
	} else if (!strcmp(k, "@source") && v >= 0 && v < a->snd.nsource) {
		ok = live_sound_default(a->snd.source[v].id);
	} else if (!strcmp(k, "@volume") || !strcmp(k, "@mic")) {
		ok = live_sound_volume(k[1] == 'm', (double)v / VOLUME_STEPS, v == 0);
	}
	live_said(a, i, ok ? NULL : TR("That could not be done: the service did not take it."));
	if (ok) {
		a->rows[i].value = v;
	}
	desk_sound_play(DESK_SND_PENCIL_TICK, (a->px / (a->w > 0 ? a->w : 1)) * 0.6 - 0.3, 1.0, 0.0);
	a->live_again = now_s() + 0.4;
	live_refresh(a, true);
	form_measure(a);
	draw(a);
}

/* one of what the machine has, used: a network joined or left, a VPN turned on or off,
 * a device connected */
static void live_use(struct app *a, int i)
{
	const char *k = SETTINGS[i].key;
	int s = a->slot[i];
	char said[128] = "";
	bool ok = true, asked = false;
	if (!strcmp(k, "wifi") && s < a->net.n) {
		const struct live_ap *ap = &a->net.ap[s];
		asked = true;
		if (ap->active) {
			ok = live_net_wifi_leave(&a->net);
		} else if (ap->saved || !ap->secured) {
			ok = live_net_wifi_join(&a->net, s, said, sizeof said);
		} else {
			ok = desk_do("console");   /* the password is asked for on the Control Panel */
		}
	} else if (!strcmp(k, "vpn") && s < a->net.nvpn) {
		asked = true;
		const struct live_vpn *v = &a->net.vpn[s];
		ok = live_net_vpn_switch(&a->net, s, !(v->on || v->coming), said, sizeof said);
	} else if (!strcmp(k, "bt") && s < a->bt.n) {
		asked = true;
		const struct live_bt_dev *d = &a->bt.dev[s];
		ok = d->paired ? live_bt_connect(d->path, !d->connected, said, sizeof said)
			: desk_do("console");
	}
	if (!asked) {
		return;
	}
	char line[200];
	snprintf(line, sizeof line, "%s%s%s", TR("That could not be done"), said[0] ? ": " : ".",
		said);
	live_said(a, i, ok ? NULL : line);
	desk_sound_play(DESK_SND_PENCIL_TICK, (a->px / (a->w > 0 ? a->w : 1)) * 0.6 - 0.3, 1.0, 0.0);
	a->live_again = now_s() + 0.6;
	live_refresh(a, true);
	form_measure(a);
	draw(a);
}

/* a file or a page opened, or something done here (S_OPEN, S_DO) */
static void do_row(struct app *a, int i)
{
	const char *what = SETTINGS[i].vals[0];
	bool ok = false;
	const char *fail = TR("That could not be done.");
	char path[700], prog[600];
	if (!strcmp(what, "chime")) {
		int r = row_of_key("notification_sound");
		int v = r >= 0 ? a->rows[r].value : -1;
		const char *word = v >= 0 && CHIME_VALS[v] ? CHIME_VALS[v] : "none";
		int chime = desk_sound_chime(word);
		if (chime >= 0) {
			desk_sound_set_level(sound_level(a));
			desk_sound_play((enum desk_sound)chime, 0.0, 0.8, 0.0);
			ok = true;
		} else {
			fail = TR("No chime is chosen: a letter comes without one.");
		}
	} else if (!strcmp(what, "greeter")) {
		if (greeter_script(path, sizeof path)) {
			char *argv[] = { path, NULL };
			ok = launch_argv(path, argv);
			if (ok) {
				a->opt[i][0] = TR("Being made, into ~/.cache/desk/greeter");
			}
		}
	} else if (!strncmp(what, "ctl:", 4)) {
		ok = desk_do(what + 4);
	} else if (!strncmp(what, "conf:", 5) || !strncmp(what, "url:", 4)) {
		if (what[0] == 'c') {
			snprintf(path, sizeof path, "%s", a->path);
			char *slash = strrchr(path, '/');
			if (slash) {
				snprintf(slash + 1, sizeof path - (size_t)(slash + 1 - path), "%s", what + 5);
			}
			if (access(path, R_OK) != 0) {
				fail = !strcmp(what + 5, "displays.conf")
					? TR("There is no displays.conf yet: the desk writes it once the screens are "
						"set out in Arrange screens.")
					: TR("That file is not there yet.");
				path[0] = '\0';
			}
		} else {
			snprintf(path, sizeof path, "%s", what + 4);
		}
		if (path[0] && find_program("xdg-open", prog, sizeof prog)) {
			char *argv[] = { prog, path, NULL };
			ok = launch_argv(prog, argv);
		} else if (path[0]) {
			fail = TR("Nothing here opens it: xdg-open is not installed.");
		}
	}
	live_said(a, i, ok ? NULL : fail);
	if (ok) {
		desk_sound_play(DESK_SND_PENCIL_TICK, (a->px / (a->w > 0 ? a->w : 1)) * 0.6 - 0.3, 1.0,
			0.0);
	}
	live_apply(a);
	form_measure(a);
	draw(a);
}

/* ---- the screens: wl_output and xdg-output ---- */

static struct outp *outp_of(void *data)
{
	return data;
}

static void out_geometry(void *data, struct wl_output *o, int32_t x, int32_t y, int32_t pw,
	int32_t ph, int32_t sub, const char *make, const char *model, int32_t transform)
{
	(void)o, (void)pw, (void)ph, (void)sub;
	struct outp *p = outp_of(data);
	snprintf(p->make, sizeof p->make, "%s", make ? make : "");
	snprintf(p->model, sizeof p->model, "%s", model ? model : "");
	p->transform = transform;
	if (!p->xo) {
		p->lx = x;
		p->ly = y;
	}
}

static void out_mode(void *data, struct wl_output *o, uint32_t flags, int32_t w, int32_t h,
	int32_t refresh)
{
	(void)o;
	struct outp *p = outp_of(data);
	if (flags & WL_OUTPUT_MODE_CURRENT) {
		p->mw = w;
		p->mh = h;
		p->refresh = refresh;
	}
}

static void out_done(void *data, struct wl_output *o)
{
	(void)data, (void)o;
}

static void out_scale(void *data, struct wl_output *o, int32_t f)
{
	(void)o;
	outp_of(data)->iscale = f;
}

static void out_name(void *data, struct wl_output *o, const char *name)
{
	(void)o;
	snprintf(outp_of(data)->name, sizeof outp_of(data)->name, "%s", name ? name : "");
}

static void out_desc(void *data, struct wl_output *o, const char *desc)
{
	(void)o;
	snprintf(outp_of(data)->desc, sizeof outp_of(data)->desc, "%s", desc ? desc : "");
}

static const struct wl_output_listener out_listener = {
	.geometry = out_geometry,
	.mode = out_mode,
	.done = out_done,
	.scale = out_scale,
	.name = out_name,
	.description = out_desc,
};

static void xo_pos(void *data, struct zxdg_output_v1 *xo, int32_t x, int32_t y)
{
	(void)xo;
	struct outp *p = outp_of(data);
	p->lx = x;
	p->ly = y;
}

static void xo_size(void *data, struct zxdg_output_v1 *xo, int32_t w, int32_t h)
{
	(void)xo;
	struct outp *p = outp_of(data);
	p->lw = w;
	p->lh = h;
}

static void xo_done(void *data, struct zxdg_output_v1 *xo)
{
	(void)data, (void)xo;
}

static void xo_name(void *data, struct zxdg_output_v1 *xo, const char *name)
{
	(void)xo;
	struct outp *p = outp_of(data);
	if (!p->name[0]) {
		snprintf(p->name, sizeof p->name, "%s", name ? name : "");
	}
}

static void xo_desc(void *data, struct zxdg_output_v1 *xo, const char *desc)
{
	(void)xo;
	struct outp *p = outp_of(data);
	if (!p->desc[0]) {
		snprintf(p->desc, sizeof p->desc, "%s", desc ? desc : "");
	}
}

static const struct zxdg_output_v1_listener xo_listener = {
	.logical_position = xo_pos,
	.logical_size = xo_size,
	.done = xo_done,
	.name = xo_name,
	.description = xo_desc,
};

static struct zxdg_output_manager_v1 *g_xom;

static void outp_watch(struct outp *p)
{
	if (g_xom && !p->xo) {
		p->xo = zxdg_output_manager_v1_get_xdg_output(g_xom, p->o);
		zxdg_output_v1_add_listener(p->xo, &xo_listener, p);
	}
}

/* ---- the sheet ---- */

static void wm_ping(void *data, struct xdg_wm_base *wm, uint32_t serial)
{
	(void)data;
	xdg_wm_base_pong(wm, serial);
}

static const struct xdg_wm_base_listener wm_listener = { .ping = wm_ping };

static void xsurf_configure(void *data, struct xdg_surface *xs, uint32_t serial)
{
	struct app *a = data;
	xdg_surface_ack_configure(xs, serial);
	/* Its own size, unless it is maximised, has the whole screen or is
	 * being made bigger or smaller by hand: the size every new window is
	 * offered (and offered again with every configure) is too big for one
	 * form. */
	if (a->pending_mode && a->pending_w > 0 && a->pending_h > 0) {
		a->w = a->pending_w < 320 ? 320 : a->pending_w;
		a->h = a->pending_h < 180 ? 180 : a->pending_h;
		if (a->pending_mode == 2) {
			a->own_w = a->w;
			a->own_h = a->h;
		}
	} else {
		a->w = a->own_w;
		a->h = a->own_h;
		/* and never more than the desk has room for (a small screen: 800 by 600, the form is
		 * 694 by 660 and it slides; 2026-11-12) */
		if (a->bound_w > 0 && a->w > a->bound_w) {
			a->w = a->bound_w < 320 ? 320 : a->bound_w;
		}
		if (a->bound_h > 0 && a->h > a->bound_h) {
			a->h = a->bound_h < 180 ? 180 : a->bound_h;
		}
	}
	bool first = !a->configured_once;
	a->configured_once = true;
	(void)first;
	form_measure(a);
	draw(a);
}

static const struct xdg_surface_listener xsurf_listener = { .configure = xsurf_configure };

static void top_configure(void *data, struct xdg_toplevel *t, int32_t w, int32_t h,
	struct wl_array *states)
{
	(void)t;
	struct app *a = data;
	a->pending_w = w;
	a->pending_h = h;
	a->pending_mode = 0;
	uint32_t *st;
	wl_array_for_each(st, states) {
		if (*st == XDG_TOPLEVEL_STATE_MAXIMIZED || *st == XDG_TOPLEVEL_STATE_FULLSCREEN) {
			a->pending_mode = 1;
		} else if (*st == XDG_TOPLEVEL_STATE_RESIZING && a->pending_mode == 0) {
			a->pending_mode = 2;
		}
	}
}

static void top_close(void *data, struct xdg_toplevel *t)
{
	(void)t;
	struct app *a = data;
	a->closed = true;
}

static void top_bounds(void *data, struct xdg_toplevel *t, int32_t w, int32_t h)
{
	(void)t;
	struct app *a = data;
	a->bound_w = w;
	a->bound_h = h;
}

static const struct xdg_toplevel_listener top_listener = {
	.configure = top_configure,
	.close = top_close,
	.configure_bounds = top_bounds,
};

/* ---- the hand ---- */

static void scroll_clamp(struct app *a)
{
	double most = a->total - page_h(a);
	a->form.scroll = a->form.scroll > most ? most : a->form.scroll;
	a->form.scroll = a->form.scroll < 0.0 ? 0.0 : a->form.scroll;
}

/* The tab under the hand, or -1. */
static int tab_at(const struct app *a)
{
	struct spread sp;
	spread_at(a, &sp);
	if (a->px < sp.bx + sp.bw + 2.0 || a->px > sp.tx + TAB_OUT) {
		return -1;
	}
	int pg = (int)floor((a->py - sp.ty) / sp.tstep);
	if (pg < 0 || pg >= a->npages || a->py - sp.ty - pg * sp.tstep > sp.th) {
		return -1;
	}
	return pg;
}

/* A theme's card under the hand (Appearance's left leaf), or -1. */
static int card_at(const struct app *a)
{
	if (a->leaf_on || strcmp(chapter_key(a, a->page), "appearance")) {
		return -1;
	}
	for (int k = 0; k < a->ncards; k++) {
		const double *b = a->card_box[k];
		if (a->px >= b[0] && a->px <= b[0] + b[2] && a->py >= b[1] && a->py <= b[1] + b[3]) {
			return k;
		}
	}
	return -1;
}

/* The row of the leaf open under the hand (its place on the form), or -1; opt, the
 * word on it. Nothing while a leaf is turning. */
static int row_at(const struct app *a, int *opt)
{
	*opt = -1;
	struct spread sp;
	spread_at(a, &sp);
	if (a->py < sp.fy || a->px < sp.fx || a->px > sp.fx + sp.fw || a->leaf_on) {
		return -1;
	}
	return desk_shell_form_hit(sp.fw, sp.fh, &a->form, a->px - sp.fx, a->py - sp.fy, opt);
}

static void date_untype(struct app *a);

static void track(struct app *a)
{
	int opt;
	int at = row_at(a, &opt);
	int tab = tab_at(a);
	int card = card_at(a);
	if (a->date_row >= 0 && (at < 0 || a->pg_first[a->page] + at != a->date_row)) {
		date_untype(a);
	}
	if (at != a->form.hover || opt != a->form.hover_opt || tab != a->tab_hover
		|| card != a->card_hover) {
		a->form.hover = at;
		a->form.hover_opt = opt;
		a->tab_hover = tab;
		a->card_hover = card;
		draw(a);
	}
}

/* How loud the desk is, as the form says. */
static double sound_level(const struct app *a)
{
	for (int i = 0; i < N_SETTINGS; i++) {
		if (SETTINGS[i].key && !strcmp(SETTINGS[i].key, "sound")) {
			int v = a->rows[i].value;
			desk_sound_set_few(v == 2);   /* (few: as loud, but only what tells) */
			return v == 0 ? 0.0 : (v == 1 ? 0.45 : 1.0);
		}
	}
	return 1.0;
}

static void live_set(struct app *a, int i, int v);

/* Row i set to v, and written down. */
static void set_value(struct app *a, int i, int v)
{
	const struct setting *st = &SETTINGS[i];
	if (!st->key || v == a->rows[i].value) {
		return;
	}
	if (st->key[0] == '@') {
		live_set(a, i, v);   /* the machine's own, not shell.conf's */
		return;
	}
	char date[24] = "";
	if (st->kind == S_DATE && v > 0) {
		snprintf(date, sizeof date, "%02d-%02d", DATE_M(v), DATE_D(v));
	}
	const char *word = st->kind == S_DATE ? date : st->kind == S_CHECK ? (v ? "yes" : "no")
		: st->vals[v];
	if (i == a->ord_wood || i == a->ord_stain) {
		/* ticked on the order: taken out of its fan, and written only when
		 * the order is signed */
		if (a->sign_on) {
			return;
		}
		int on_sheet = i - a->pg_first[a->page];
		if (on_sheet >= 0 && on_sheet < a->pg_n[a->page]) {
			a->fan_on = true;
			a->fan_row = on_sheet;
			a->fan_was = a->rows[i].value;
			clock_gettime(CLOCK_MONOTONIC, &a->fan_at);
		}
		if (i == a->ord_wood) {
			a->tick_wood = v == a->conf_wood ? -1 : v;
		} else {
			a->tick_stain = v == a->conf_stain ? -1 : v;
		}
		a->rows[i].value = v;
		order_stain_made(a);
		a->signed_ = false;
		form_measure(a);
		desk_sound_set_level(sound_level(a));
		desk_sound_play(DESK_SND_PENCIL_TICK, (a->px / (a->w > 0 ? a->w : 1)) * 0.6 - 0.3, 1.0,
			0.0);
		draw(a);
		return;
	}
	if (conf_write(a->path, st->key, word)) {
		a->rows[i].value = v;
		/* the same setting on another leaf (the chime: Sound's and Notifications') */
		for (int j = 0; j < N_SETTINGS; j++) {
			if (j != i && conf_row(&SETTINGS[j]) && !strcmp(SETTINGS[j].key, st->key)) {
				a->rows[j].value = v;
			}
		}
		if (st->kind == S_DATE) {
			date_words(v, NULL, a->opt[i]);
		}
		if (!strcmp(st->key, "language")) {
			words_apply(a);
		}
		form_measure(a);
		/* ticked, or ringed, in pencil -- as loud as the desk now is */
		desk_sound_set_level(sound_level(a));
		desk_sound_play(st->kind != S_CHOICE ? DESK_SND_PENCIL_TICK : DESK_SND_PENCIL_RING,
			(a->px / (a->w > 0 ? a->w : 1)) * 0.6 - 0.3, 1.0, 0.0);
		/* Red Ronin sound: and the chime chosen, heard after the pencil */
		int chime = !strcmp(st->key, "notification_sound") ? desk_sound_chime(word) : -1;
		if (chime >= 0) {
			desk_sound_play_in((enum desk_sound)chime, 0.0, 0.8, 0.0, 0.3);
		}
		draw(a);
	}
}

/* A date moved on (or back) a month or a day -- a day past the end of its
 * month into the next -- or set to none (see date_words for which word is
 * which: 0 to 2 the month, 3 to 5 the day, 6 none). With none set, the
 * first step puts in today. */
static void date_step(struct app *a, int i, int opt)
{
	int v = a->rows[i].value, m = DATE_M(v), d = DATE_D(v);
	if (opt == 6) {
		set_value(a, i, 0);
		return;
	}
	if (opt < 0 && m >= 1 && d >= 1) {
		return;   /* Space or Enter on it: only what puts in a first date */
	}
	if (m < 1 || d < 1) {
		time_t now = time(NULL);
		struct tm tm;
		localtime_r(&now, &tm);
		set_value(a, i, (tm.tm_mon + 1) * 32 + tm.tm_mday);
		return;
	}
	if (opt <= 2) {
		m += opt == 0 ? -1 : 1;
		m = m < 1 ? 12 : m > 12 ? 1 : m;
	} else {
		d += opt == 3 ? -1 : 1;
		if (d < 1) {
			m = m == 1 ? 12 : m - 1;
			d = month_days(m);
		} else if (d > month_days(m)) {
			m = m == 12 ? 1 : m + 1;
			d = 1;
		}
	}
	d = d > month_days(m) ? month_days(m) : d;
	set_value(a, i, m * 32 + d);
}

/* The date on row i typed in, a digit at a time, MMDD: shown as it comes,
 * and put in when it is whole and a real day. */
static void date_type(struct app *a, int i, int digit)
{
	if (a->date_row != i) {
		a->date_row = i;
		a->date_typed[0] = '\0';
	}
	size_t n = strlen(a->date_typed);
	if (n < 4) {
		a->date_typed[n] = (char)('0' + digit);
		a->date_typed[n + 1] = '\0';
		n++;
	}
	if (n == 4) {
		int v = 0, m = 0, d = 0;
		if (sscanf(a->date_typed, "%2d%2d", &m, &d) == 2 && m >= 1 && m <= 12 && d >= 1
			&& d <= month_days(m)) {
			v = m * 32 + d;
		}
		a->date_row = -1;
		a->date_typed[0] = '\0';
		if (v > 0 && v != a->rows[i].value) {
			set_value(a, i, v);
			return;
		}
	}
	words_apply(a);
	form_measure(a);
	draw(a);
}

/* What was being typed into a date, given up (the hand gone from its row,
 * Esc). */
static void date_untype(struct app *a)
{
	if (a->date_row >= 0) {
		a->date_row = -1;
		a->date_typed[0] = '\0';
		words_apply(a);
		form_measure(a);
		draw(a);
	}
}

/* How long an action's "Opening…" stays: about as long as the slowest of
 * the programs takes to put its window up. Not used again in that time. */
#define OPENING_S 2.5

static double since(const struct timespec *t)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)(now.tv_sec - t->tv_sec) + (now.tv_nsec - t->tv_nsec) / 1e9;
}

/* Action i used: the first of its programs that is there started; a page
 * turned, as for another form. */
static void open_row(struct app *a, int i)
{
	if (a->opening == i) {
		return;
	}
	if (actions_find(a)) {
		words_apply(a);
	}
	int k = a->found[i];
	char path[600];
	if (k >= 0) {
		const struct prog *p = &SETTINGS[i].opens->progs[k];
		if (find_program(p->bin, path, sizeof path) && launch(path)) {
			fprintf(stderr, "desk-settings: opened %s\n", path);
			/* one "Opening…" at a time: the last one used */
			int was = a->opening;
			a->opening = i;
			clock_gettime(CLOCK_MONOTONIC, &a->opened_at);
			action_words(a, i);
			if (was >= 0) {
				action_words(a, was);
			}
			desk_sound_play(DESK_SND_PAGE_TURN, (a->px / (a->w > 0 ? a->w : 1)) * 0.6 - 0.3,
				1.0, 0.0);
		}
	}
	form_measure(a);
	draw(a);
}

/* "Opening…" back to "Open ›" when its time is up. */
static void opening_done(struct app *a)
{
	if (a->opening >= 0 && since(&a->opened_at) >= OPENING_S) {
		int i = a->opening;
		a->opening = -1;
		action_words(a, i);
		form_measure(a);
		draw(a);
	}
}

/* Something asked of the desk (S_ASK): one word, in a file of its own
 * beside the desk's socket, which the desk reads within a second and takes
 * away (wm.c termites_requests). */
static bool ask_desk(const char *word)
{
	const char *run = getenv("XDG_RUNTIME_DIR"), *sock = getenv("WAYLAND_DISPLAY");
	if (!run || !sock || strchr(sock, '/')) {
		return false;
	}
	char path[512];
	snprintf(path, sizeof path, "%s/%s.termites", run, sock);
	FILE *f = fopen(path, "we");
	if (!f) {
		return false;
	}
	bool ok = fprintf(f, "%s\n", word) > 0;
	return fclose(f) == 0 && ok;
}

/* The order signed: the signature written along its line (draw), and then
 * what is ticked written to shell.conf, for the desk to make. */
static void sign_begin(struct app *a)
{
	if (a->sign_on || (a->tick_wood < 0 && a->tick_stain < 0)) {
		return;
	}
	a->sign_on = true;
	clock_gettime(CLOCK_MONOTONIC, &a->sign_at);
	desk_sound_set_level(sound_level(a));
	desk_sound_play(DESK_SND_PENCIL_RING, (a->px / (a->w > 0 ? a->w : 1)) * 0.6 - 0.3, 0.8, 0.0);
	draw(a);
}

/* Both written, as the order shows them -- the colour too when only the
 * wood was ticked, so that one shell.conf had that is not made for the new
 * wood, or was not for the old, is not what it is made in. */
static void sign_done(struct app *a)
{
	a->sign_on = false;
	a->signed_ = true;
	int wood = a->rows[a->ord_wood].value, stain = a->rows[a->ord_stain].value;
	if (conf_write(a->path, "desk_stain", STAIN_VALS[stain])) {
		a->conf_stain = stain;
		a->tick_stain = -1;
	}
	if (conf_write(a->path, "desk_wood", WOOD_VALS[wood])) {
		a->conf_wood = wood;
		a->tick_wood = -1;
	}
	desk_sound_play(DESK_SND_PENCIL_TICK, 0.0, 0.7, 0.0);
}

static void live_use(struct app *a, int i);
static void do_row(struct app *a, int i);

/* What a click, or Space, on row i does: a box is ticked or not; a choice
 * goes to the word under the hand, or the next one; an action opens what
 * it opens; something asked of the desk is asked. */
static void use_row(struct app *a, int i, int opt)
{
	if (i < 0 || i >= N_SETTINGS) {
		return;
	}
	const struct setting *st = &SETTINGS[i];
	if (st->kind == S_CHECK) {
		set_value(a, i, !a->rows[i].value);
	} else if (st->kind == S_CHOICE) {
		int n = 0;
		while (a->rows[i].options && a->rows[i].options[n]) {
			n++;
		}
		if (n == 0) {
			return;
		}
		int v = opt >= 0 ? opt : (a->rows[i].value + 1 + n) % n;
		/* on the order, the next colour that is made for the wood */
		while (i == a->ord_stain && a->ord_wood >= 0
			&& !desk_stain_offered(a->rows[a->ord_wood].value, v)) {
			v = (v + 1) % n;
		}
		set_value(a, i, v);
	} else if (st->kind == S_DATE) {
		date_step(a, i, opt);
	} else if (st->kind == S_ACTION) {
		open_row(a, i);
	} else if (st->kind == S_ASK && ask_desk(st->vals[0])) {
		desk_sound_play(DESK_SND_PENCIL_TICK, 0.0, 1.0, 0.0);
		draw(a);
	} else if (st->kind == S_SIGN) {
		sign_begin(a);
	} else if (st->kind == S_LIVE) {
		live_use(a, i);
	} else if (st->kind == S_OPEN || st->kind == S_DO) {
		do_row(a, i);
	}
}

/* The keyboard's row on the page in front: the next one that is not a
 * heading, either way. */
static int next_row(const struct app *a, int from, int dir)
{
	const struct setting *page = SETTINGS + a->pg_first[a->page];
	for (int i = from + dir; i >= 0 && i < a->pg_n[a->page]; i += dir) {
		/* (not a heading, a table to read, or a place with nothing in it) */
		if (page[i].kind != S_SECTION && page[i].kind != S_TEXT
			&& a->rows[a->pg_first[a->page] + i].label) {
			return i;
		}
	}
	return from;
}

/* The sheet slid as far as it takes for the keyboard's row to be in the
 * window -- and the heading over it, when it is the first in its part. */
static void show_row(struct app *a, int i)
{
	double top, h, ht, hh;
	desk_shell_form_row_span(ink_w(a), &a->form, i, &top, &h);
	if (i > 0 && SETTINGS[a->pg_first[a->page] + i - 1].kind == S_SECTION) {
		desk_shell_form_row_span(ink_w(a), &a->form, i - 1, &ht, &hh);
		h += top - ht;
		top = ht;
	}
	if (top < a->form.scroll) {
		a->form.scroll = top;
	} else if (top + h > a->form.scroll + page_h(a)) {
		a->form.scroll = top + h - page_h(a);
	}
	scroll_clamp(a);
}

/* The hand (the pointer, or a finger) come onto the sheet at x, y. */
static void hand_comes(struct app *a, double x, double y)
{
	/* someone may have changed it in the meantime, by hand, or installed
	 * something */
	conf_read(a->path, a->rows);
	order_read(a);
	actions_find(a);
	if (a->icons_done) {
		icons_apply(a);
	}
	words_apply(a);
	form_measure(a);
	a->px = x;
	a->py = y;
	a->form.hover = -2;
	track(a);
}

/* and gone again */
static void hand_goes(struct app *a)
{
	a->pressed = -1;
	a->form.hover = -1;
	a->form.hover_opt = -1;
	a->tab_hover = a->card_hover = -1;
	draw(a);
}

/* Taken hold of where the hand is, and let go there: the left button, or a finger's tap. */
static void hand_press(struct app *a)
{
	int opt;
	a->pressed = row_at(a, &opt);
	a->pressed_opt = opt;
	a->tab_pressed = tab_at(a);
	a->card_pressed = card_at(a);
}

static void hand_release(struct app *a)
{
	int opt;
	int at = row_at(a, &opt);
	int tab = tab_at(a);
	int card = card_at(a);
	/* let go where it was taken hold of: a tab; a theme's card; a box or an
	 * action anywhere on its row, a choice on the same word */
	if (tab >= 0 && tab == a->tab_pressed) {
		page_turn(a, tab);
	} else if (card >= 0 && card == a->card_pressed && theme_row() >= 0) {
		set_value(a, theme_row(), card + 1);
	} else if (at >= 0 && at == a->pressed) {
		int i = a->pg_first[a->page] + at;
		int kind = SETTINGS[i].kind;
		if (kind == S_CHECK || kind == S_ACTION || kind == S_ASK || kind == S_SIGN
			|| kind == S_LIVE || kind == S_OPEN || kind == S_DO) {
			use_row(a, i, -1);
		} else if (opt >= 0 && opt == a->pressed_opt) {
			use_row(a, i, opt);
		}
	}
	a->pressed = -1;
	a->tab_pressed = -1;
	a->card_pressed = -1;
}

static void ptr_enter(void *data, struct wl_pointer *p, uint32_t serial, struct wl_surface *s,
	wl_fixed_t x, wl_fixed_t y)
{
	(void)s;
	struct app *a = data;
#ifdef DESK_HAVE_WL_CURSOR
	struct wl_cursor *c = a->cursor_theme
		? wl_cursor_theme_get_cursor(a->cursor_theme, "left_ptr") : NULL;
	if (c && c->image_count > 0) {
		struct wl_cursor_image *img = c->images[0];
		wl_pointer_set_cursor(p, serial, a->cursor_surf, (int32_t)img->hotspot_x,
			(int32_t)img->hotspot_y);
		wl_surface_attach(a->cursor_surf, wl_cursor_image_get_buffer(img), 0, 0);
		wl_surface_damage(a->cursor_surf, 0, 0, (int32_t)img->width, (int32_t)img->height);
		wl_surface_commit(a->cursor_surf);
	}
#else
	(void)p;
	(void)serial;
#endif
	hand_comes(a, wl_fixed_to_double(x), wl_fixed_to_double(y));
}

static void ptr_leave(void *data, struct wl_pointer *p, uint32_t serial, struct wl_surface *s)
{
	(void)p;
	(void)serial;
	(void)s;
	hand_goes(data);
}

static void ptr_motion(void *data, struct wl_pointer *p, uint32_t time, wl_fixed_t x,
	wl_fixed_t y)
{
	(void)p;
	(void)time;
	struct app *a = data;
	a->px = wl_fixed_to_double(x);
	a->py = wl_fixed_to_double(y);
	track(a);
}

static void ptr_button(void *data, struct wl_pointer *p, uint32_t serial, uint32_t time,
	uint32_t button, uint32_t state)
{
	(void)p;
	(void)serial;
	(void)time;
	struct app *a = data;
	if (button != BTN_LEFT) {
		return;
	}
	if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
		hand_press(a);
	} else {
		hand_release(a);
	}
}

/* The wheel slides the sheet up and down, when it is longer than the
 * window it is in. */
static void ptr_axis(void *data, struct wl_pointer *p, uint32_t time, uint32_t axis,
	wl_fixed_t value)
{
	(void)p;
	(void)time;
	struct app *a = data;
	if (axis != WL_POINTER_AXIS_VERTICAL_SCROLL) {
		return;
	}
	int at = a->form.hover, opt = a->form.hover_opt;
	int i = at >= 0 ? a->pg_first[a->page] + at : -1;
	if (i >= 0 && SETTINGS[i].kind == S_DATE && opt >= 0 && opt < 6) {
		/* over a date's month or day: the wheel turns it, up on and
		 * down back, a notch a step */
		a->wheel -= wl_fixed_to_double(value);
		while (a->wheel >= 10.0 || a->wheel <= -10.0) {
			bool on = a->wheel > 0.0;
			a->wheel += on ? -10.0 : 10.0;
			date_step(a, i, opt / 3 * 3 + (on ? 2 : 0));
		}
		return;
	}
	a->wheel = 0.0;
	double before = a->form.scroll;
	a->form.scroll += wl_fixed_to_double(value) * 2.4;
	scroll_clamp(a);
	if (a->form.scroll != before) {
		track(a);
		draw(a);
	}
}

static const struct wl_pointer_listener ptr_listener = {
	.enter = ptr_enter,
	.leave = ptr_leave,
	.motion = ptr_motion,
	.button = ptr_button,
	.axis = ptr_axis,
};

/* A finger (2026-11-12, the owner: シェルの設定がタッチ非対応 -- the sheet only listened to the
 * pointer). The first finger down is the hand: a tap takes hold of what is under it and lets go
 * there, as a click does; moved up or down further than a tap goes, it slides the sheet with it,
 * one to one, and takes hold of nothing. The others are let be. */
#define FINGER_SLOP 10.0

static void touch_down(void *data, struct wl_touch *t, uint32_t serial, uint32_t time,
	struct wl_surface *surface, int32_t id, wl_fixed_t x, wl_fixed_t y)
{
	(void)t;
	(void)serial;
	(void)time;
	(void)surface;
	struct app *a = data;
	if (a->finger) {
		return;
	}
	a->finger = true;
	a->finger_id = id;
	a->finger_slides = false;
	a->finger_x0 = wl_fixed_to_double(x);
	a->finger_y0 = wl_fixed_to_double(y);
	a->finger_scroll0 = a->form.scroll;
	hand_comes(a, a->finger_x0, a->finger_y0);
	hand_press(a);
}

static void touch_motion(void *data, struct wl_touch *t, uint32_t time, int32_t id,
	wl_fixed_t x, wl_fixed_t y)
{
	(void)t;
	(void)time;
	struct app *a = data;
	if (!a->finger || id != a->finger_id) {
		return;
	}
	a->px = wl_fixed_to_double(x);
	a->py = wl_fixed_to_double(y);
	if (!a->finger_slides && fabs(a->py - a->finger_y0) > FINGER_SLOP) {
		/* a slide, not a tap: nothing is pressed after all */
		a->finger_slides = true;
		a->pressed = -1;
		a->tab_pressed = -1;
		a->card_pressed = -1;
	}
	if (a->finger_slides) {
		/* the sheet goes the way the finger does */
		double before = a->form.scroll;
		a->form.scroll = a->finger_scroll0 + (a->finger_y0 - a->py);
		scroll_clamp(a);
		if (a->form.scroll != before) {
			track(a);
			draw(a);
			return;
		}
	}
	track(a);
}

static void touch_up(void *data, struct wl_touch *t, uint32_t serial, uint32_t time,
	int32_t id)
{
	(void)t;
	(void)serial;
	(void)time;
	struct app *a = data;
	if (!a->finger || id != a->finger_id) {
		return;
	}
	a->finger = false;
	if (!a->finger_slides) {
		hand_release(a);
	}
	/* (no pointer is left resting on the sheet: nothing is lit for one) */
	hand_goes(a);
}

static void touch_frame(void *data, struct wl_touch *t)
{
	(void)data;
	(void)t;
}

static void touch_cancel(void *data, struct wl_touch *t)
{
	(void)t;
	struct app *a = data;
	a->finger = false;
	a->tab_pressed = -1;
	a->card_pressed = -1;
	hand_goes(a);
}

static void touch_shape(void *data, struct wl_touch *t, int32_t id, wl_fixed_t major,
	wl_fixed_t minor)
{
	(void)data;
	(void)t;
	(void)id;
	(void)major;
	(void)minor;
}

static void touch_orientation(void *data, struct wl_touch *t, int32_t id,
	wl_fixed_t orientation)
{
	(void)data;
	(void)t;
	(void)id;
	(void)orientation;
}

static const struct wl_touch_listener touch_listener = {
	.down = touch_down,
	.up = touch_up,
	.motion = touch_motion,
	.frame = touch_frame,
	.cancel = touch_cancel,
	.shape = touch_shape,
	.orientation = touch_orientation,
};

static void kbd_keymap(void *data, struct wl_keyboard *k, uint32_t format, int32_t fd,
	uint32_t size)
{
	(void)data;
	(void)k;
	(void)format;
	(void)size;
	close(fd);
}

static void kbd_enter(void *data, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s,
	struct wl_array *keys)
{
	(void)data;
	(void)k;
	(void)serial;
	(void)s;
	(void)keys;
}

static void kbd_leave(void *data, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s)
{
	(void)data;
	(void)k;
	(void)serial;
	(void)s;
}

static void kbd_key(void *data, struct wl_keyboard *k, uint32_t serial, uint32_t time,
	uint32_t key, uint32_t state)
{
	(void)k;
	(void)serial;
	(void)time;
	struct app *a = data;
	if (state != WL_KEYBOARD_KEY_STATE_PRESSED) {
		return;
	}
	/* Ctrl+Tab (Shift: back), Ctrl+Page Up and Down: the leaf before or after */
	if ((a->mods & 4) && (key == KEY_TAB || key == KEY_PAGEUP || key == KEY_PAGEDOWN)) {
		bool back = key == KEY_PAGEUP || (key == KEY_TAB && (a->mods & 1));
		page_turn(a, (a->page + (back ? -1 : 1) + a->npages) % a->npages);
		return;
	}
	int row = a->form.hover;
	/* the row as the whole form has it */
	int i = row >= 0 ? a->pg_first[a->page] + row : -1;
	int pad_end = a->npages;
	/* a date typed in: the digits along the top of the keyboard or on the
	 * keypad, as they are on the keys */
	static const uint32_t DIGIT_KEY[10][2] = { { KEY_0, KEY_KP0 }, { KEY_1, KEY_KP1 },
		{ KEY_2, KEY_KP2 }, { KEY_3, KEY_KP3 }, { KEY_4, KEY_KP4 }, { KEY_5, KEY_KP5 },
		{ KEY_6, KEY_KP6 }, { KEY_7, KEY_KP7 }, { KEY_8, KEY_KP8 }, { KEY_9, KEY_KP9 } };
	if (i >= 0 && SETTINGS[i].kind == S_DATE && !(a->mods & 4)) {
		for (int dg = 0; dg < 10; dg++) {
			if (key == DIGIT_KEY[dg][0] || key == DIGIT_KEY[dg][1]) {
				date_type(a, i, dg);
				return;
			}
		}
		if (key == KEY_BACKSPACE && a->date_row == i) {
			size_t n = strlen(a->date_typed);
			if (n <= 1) {
				date_untype(a);
			} else {
				a->date_typed[n - 1] = '\0';
				words_apply(a);
				draw(a);
			}
			return;
		}
	}
	if (a->date_row >= 0 && (key == KEY_ESC || i != a->date_row || key == KEY_DOWN
		|| key == KEY_UP || key == KEY_TAB)) {
		/* Esc gives up what was being typed (and closes nothing) */
		bool esc = key == KEY_ESC;
		date_untype(a);
		if (esc) {
			return;
		}
	}
	if (key == KEY_DOWN || key == KEY_TAB || key == KEY_UP) {
		bool up = key == KEY_UP;
		int to = up ? next_row(a, row < 0 ? a->pg_n[a->page] : row, -1)
			: next_row(a, row < 0 ? -1 : row, 1);
		if (row >= 0 && to == row && (up ? a->page > 0 : a->page + 1 < pad_end)) {
			/* past the last row on the sheet, or the first: on to the next
			 * sheet, or back */
			page_turn(a, a->page + (up ? -1 : 1));
			to = up ? next_row(a, a->pg_n[a->page], -1) : next_row(a, -1, 1);
		}
		a->form.hover = to;
		a->form.hover_opt = -1;
		show_row(a, a->form.hover);
		draw(a);
	} else if ((key == KEY_LEFT || key == KEY_RIGHT || key == KEY_PAGEUP || key == KEY_PAGEDOWN)
		&& i >= 0 && SETTINGS[i].kind == S_DATE) {
		/* a day either way; a month, Page Up and Down */
		date_step(a, i, key == KEY_LEFT ? 3 : key == KEY_RIGHT ? 5 : key == KEY_PAGEUP ? 0 : 2);
	} else if (key == KEY_PAGEUP || key == KEY_PAGEDOWN) {
		/* the sheet before, or the next */
		int pg = a->page + (key == KEY_PAGEUP ? -1 : 1);
		if (pg >= 0 && pg < pad_end) {
			page_turn(a, pg);
		}
	} else if ((key == KEY_LEFT || key == KEY_RIGHT) && i >= 0 && SETTINGS[i].kind == S_CHOICE) {
		int n = 0;
		while (a->rows[i].options && a->rows[i].options[n]) {
			n++;
		}
		int v = a->rows[i].value + (key == KEY_RIGHT ? 1 : -1);
		set_value(a, i, v < 0 ? 0 : (v >= n ? n - 1 : v));
	} else if (key == KEY_SPACE || key == KEY_ENTER) {
		use_row(a, i, -1);
	} else if (key == KEY_ESC) {
		a->closed = true;
	}
}

static void kbd_modifiers(void *data, struct wl_keyboard *k, uint32_t serial, uint32_t dep,
	uint32_t lat, uint32_t lock, uint32_t group)
{
	struct app *a = data;
	(void)k;
	(void)serial;
	a->mods = dep;
	(void)lat;
	(void)lock;
	(void)group;
}

static void kbd_repeat(void *data, struct wl_keyboard *k, int32_t rate, int32_t delay)
{
	(void)data;
	(void)k;
	(void)rate;
	(void)delay;
}

static const struct wl_keyboard_listener kbd_listener = {
	.keymap = kbd_keymap,
	.enter = kbd_enter,
	.leave = kbd_leave,
	.key = kbd_key,
	.modifiers = kbd_modifiers,
	.repeat_info = kbd_repeat,
};

static void seat_caps(void *data, struct wl_seat *seat, uint32_t caps)
{
	struct app *a = data;
	if ((caps & WL_SEAT_CAPABILITY_POINTER) && !a->ptr) {
		a->ptr = wl_seat_get_pointer(seat);
		wl_pointer_add_listener(a->ptr, &ptr_listener, a);
	}
	if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !a->kbd) {
		a->kbd = wl_seat_get_keyboard(seat);
		wl_keyboard_add_listener(a->kbd, &kbd_listener, a);
	}
	if ((caps & WL_SEAT_CAPABILITY_TOUCH) && !a->touch) {
		a->touch = wl_seat_get_touch(seat);
		wl_touch_add_listener(a->touch, &touch_listener, a);
	}
}

static void seat_name(void *data, struct wl_seat *seat, const char *name)
{
	(void)data;
	(void)seat;
	(void)name;
}

static const struct wl_seat_listener seat_listener = {
	.capabilities = seat_caps,
	.name = seat_name,
};

static void reg_global(void *data, struct wl_registry *reg, uint32_t name, const char *iface,
	uint32_t version)
{
	struct app *a = data;
	for (int i = 0; i < N_SETTINGS; i++) {
		if (SETTINGS[i].opens && SETTINGS[i].opens->needs
			&& !strcmp(iface, SETTINGS[i].opens->needs)) {
			a->offered[i] = true;
		}
	}
	if (!strcmp(iface, wl_compositor_interface.name)) {
		a->comp = wl_registry_bind(reg, name, &wl_compositor_interface,
			version < 4 ? version : 4);
	} else if (!strcmp(iface, wl_shm_interface.name)) {
		a->shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
	} else if (!strcmp(iface, xdg_wm_base_interface.name)) {
		/* 4 for configure_bounds: the room there is on the desk for it */
		a->wm = wl_registry_bind(reg, name, &xdg_wm_base_interface, version < 4 ? version : 4);
		xdg_wm_base_add_listener(a->wm, &wm_listener, a);
	} else if (!strcmp(iface, zxdg_decoration_manager_v1_interface.name)) {
		a->decoman = wl_registry_bind(reg, name, &zxdg_decoration_manager_v1_interface, 1);
	} else if (!strcmp(iface, wl_seat_interface.name) && !a->seat) {
		a->seat = wl_registry_bind(reg, name, &wl_seat_interface, version < 4 ? version : 4);
		wl_seat_add_listener(a->seat, &seat_listener, a);
	} else if (!strcmp(iface, wl_output_interface.name)) {
		/* rr/settings: the screens, for the Displays leaf */
		for (int i = 0; i < OUTS_MAX; i++) {
			struct outp *o = &g_outs[i];
			if (!o->used) {
				memset(o, 0, sizeof *o);
				o->used = true;
				o->gid = name;
				o->o = wl_registry_bind(reg, name, &wl_output_interface, version < 4 ? version : 4);
				wl_output_add_listener(o->o, &out_listener, o);
				outp_watch(o);
				a->dirty = true;
				break;
			}
		}
	} else if (!strcmp(iface, zxdg_output_manager_v1_interface.name)) {
		g_xom = wl_registry_bind(reg, name, &zxdg_output_manager_v1_interface,
			version < 3 ? version : 3);
		for (int i = 0; i < OUTS_MAX; i++) {
			if (g_outs[i].used) {
				outp_watch(&g_outs[i]);
			}
		}
	}
}

static void reg_remove(void *data, struct wl_registry *reg, uint32_t name)
{
	(void)reg;
	struct app *a = data;
	for (int i = 0; i < OUTS_MAX; i++) {
		struct outp *o = &g_outs[i];
		if (o->used && o->gid == name) {
			if (o->xo) {
				zxdg_output_v1_destroy(o->xo);
			}
			wl_output_release(o->o);
			memset(o, 0, sizeof *o);
			live_apply(a);
			form_measure(a);
			a->dirty = true;
		}
	}
}

static const struct wl_registry_listener reg_listener = {
	.global = reg_global,
	.global_remove = reg_remove,
};

/* desk-settings --check: the rows of the System pad, each with the program
 * it opens here -- or, with none, the package that would bring one, by
 * this system's name -- for the installers to show at the end, and for
 * anyone who wants to know, without a display. The compositor's part of a
 * row (Displays needs wlr-output-management) is not asked after. Returns
 * how many rows open nothing. */
static int check_rows(struct app *a)
{
	int missing = 0;
	for (int i = 0; i < N_SETTINGS; i++) {
		if (SETTINGS[i].opens) {
			a->offered[i] = true;
		}
	}
	actions_find(a);
	for (int i = 0; i < N_SETTINGS; i++) {
		const struct setting *st = &SETTINGS[i];
		if (st->kind == S_SECTION && i + 1 < N_SETTINGS && SETTINGS[i + 1].kind == S_ACTION) {
			printf("%s\n", st->label);
		}
		if (st->kind != S_ACTION || !st->opens) {
			continue;
		}
		const struct opens *o = st->opens;
		char path[600];
		if (a->found[i] >= 0 && find_program(o->progs[a->found[i]].bin, path, sizeof path)) {
			printf("  %-32s %s\n", st->label, path);
		} else {
			const char *pkg = o->pkg[g_pkg] ? o->pkg[g_pkg] : o->pkg[PKG_NOW];
			printf("  %-32s MISSING -- %s%s\n", st->label,
				pkg && *pkg ? "install " : "nothing packaged here does it", pkg ? pkg : "");
			missing++;
		}
	}
	if (missing) {
		printf("%d row%s open%s nothing.\n", missing, missing == 1 ? "" : "s",
			missing == 1 ? "s" : "");
	} else {
		printf("Every row opens something.\n");
	}
	return missing;
}

int main(int argc, char **argv)
{
	desk_compat();
	bool check = argc > 1 && !strcmp(argv[1], "--check");
	if (argc > 1 && !strcmp(argv[1], "--version")) {
		printf("%s\n", DESK_RELEASE);
		return 0;
	}
	/* rr/settings: --section NAME, the leaf to open at (network, sound, displays ...);
	 * --render DIR [--size WxH], every leaf drawn into DIR as a picture, with no window */
	const char *section = NULL, *render = NULL;
	int rw = 1040, rh = 700;
	for (int i = 1; i < argc && !check; i++) {
		if (!strcmp(argv[i], "--section") && i + 1 < argc) {
			section = argv[++i];
		} else if (!strcmp(argv[i], "--render") && i + 1 < argc) {
			render = argv[++i];
		} else if (!strcmp(argv[i], "--size") && i + 1 < argc
			&& sscanf(argv[++i], "%dx%d", &rw, &rh) == 2 && rw >= 320 && rh >= 240) {
			;
		} else {
			fprintf(stderr, "usage: desk-settings [--section NAME] | --check | --version | "
				"--render DIR [--size WxH]\n");
			return strcmp(argv[i], "--help") && strcmp(argv[i], "-h") ? 2 : 0;
		}
	}
	g_check = check;
	/* one Settings at a time: another asked for opens nothing new, and turns the one
	 * there is to the leaf it was asked for */
	int lock_fd = -1;
	const char *run = getenv("XDG_RUNTIME_DIR");
	char turn_path[512] = "";
	if (!check && !render && run && *run) {
		char lock_path[512];
		snprintf(lock_path, sizeof lock_path, "%s/desk-settings.lock", run);
		snprintf(turn_path, sizeof turn_path, "%s/desk-settings.turn", run);
		lock_fd = open(lock_path, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
		for (int tries = 0; lock_fd >= 0; tries++) {
			if (flock(lock_fd, LOCK_EX | LOCK_NB) == 0) {
				break;   /* the one Settings: this */
			}
			if (errno != EWOULDBLOCK || tries >= 3) {
				/* cannot tell, or the one there will neither answer nor go: open anyway */
				close(lock_fd);
				lock_fd = -1;
				break;
			}
			/* another is open: it is asked to turn to the leaf (written whole, then put in
			 * place), and if it takes the word within a moment this one is not needed -- if it
			 * does not, it is on its way out, and the lock is tried again */
			char tmp[600];
			snprintf(tmp, sizeof tmp, "%s.%ld", turn_path, (long)getpid());
			FILE *f = fopen(tmp, "we");
			if (f) {
				fprintf(f, "%s\n", section ? section : "");
				fclose(f);
				rename(tmp, turn_path);
			}
			for (int k = 0; k < 15 && access(turn_path, F_OK) == 0; k++) {
				usleep(100000);
			}
			if (access(turn_path, F_OK) != 0) {
				fprintf(stderr, "desk-settings: already open%s%s\n",
					section ? "; turned to " : "", section ? section : "");
				return 0;
			}
		}
		if (lock_fd >= 0) {
			unlink(turn_path);
		}
	}
	const char *slow = getenv("DESK_SLOW");
	if (slow && atof(slow) > 0.0) {
		g_slow = atof(slow);
	}
	terminals_find();
	themes_listed();
	struct app a;
	memset(&a, 0, sizeof a);
	a.w = a.own_w = FORM_W;
	a.pressed = a.pressed_opt = -1;
	a.opening = -1;
	a.date_row = -1;
	for (int i = 0; i < N_SETTINGS; i++) {
		const struct setting *st = &SETTINGS[i];
		a.rows[i] = (struct desk_form_row){
			st->kind == S_SECTION || st->kind == S_CHAPTER ? DESK_FORM_SECTION
				: st->kind == S_CHECK ? DESK_FORM_CHECK
				: st->kind == S_DATE ? DESK_FORM_DATE
				: st->kind == S_TEXT ? DESK_FORM_TEXT
				: st->kind == S_ACTION || st->kind == S_ASK || st->kind == S_LIVE
					|| st->kind == S_OPEN || st->kind == S_DO ? DESK_FORM_ACTION
				: st->kind == S_SIGN ? DESK_FORM_SIGN : DESK_FORM_CHOICE,
			st->label, st->note, st->words, st->def, NULL, NULL, 0, 0 };
		a.found[i] = -2;
	}
	/* a leaf to each part: from its S_CHAPTER to the next */
	for (int i = 0; i < N_SETTINGS && a.npages < PAGES_MAX; i++) {
		if (SETTINGS[i].kind == S_CHAPTER) {
			a.pg_chapter[a.npages] = i;
			a.pg_first[a.npages] = i + 1;
			a.npages++;
		}
	}
	for (int pg = 0; pg < a.npages; pg++) {
		a.pg_n[pg] = (pg + 1 < a.npages ? a.pg_chapter[pg + 1] : N_SETTINGS) - a.pg_first[pg];
	}
	/* each place for what the machine has: which of its group it is */
	for (int i = 0; i < N_SETTINGS; i++) {
		a.slot[i] = 0;
		for (int j = 0; j < i; j++) {
			a.slot[i] += SETTINGS[j].kind == S_LIVE && SETTINGS[i].kind == S_LIVE
				&& !strcmp(SETTINGS[j].key, SETTINGS[i].key);
		}
	}
	a.tab_hover = a.tab_pressed = a.card_hover = a.card_pressed = -1;
	a.tab_hover = a.tab_pressed = -1;
	conf_path(a.path, sizeof a.path);
	order_rows(&a);
	conf_read(a.path, a.rows);
	order_read(&a);
	if (g_date_had_year && !check) {
		/* a birthday kept with its year: the month and the day only, from
		 * now on, and the year gone from the file */
		for (int i = 0; i < N_SETTINGS; i++) {
			if (SETTINGS[i].kind == S_DATE && SETTINGS[i].key && a.rows[i].value > 0) {
				char md[8];
				snprintf(md, sizeof md, "%02d-%02d", DATE_M(a.rows[i].value) % 100,
					DATE_D(a.rows[i].value));
				conf_write(a.path, SETTINGS[i].key, md);
			}
		}
		g_date_had_year = false;
	}
	exe_dir_read();
	os_read();
	words_apply(&a);
	int first_pg = 0;
	for (int pg = 0; section && pg < a.npages; pg++) {
		if (!strcasecmp(chapter_key(&a, pg), section)) {
			first_pg = pg;
		}
	}
	if (render) {
		/* no window: the leaves as pictures (for the tests, and for looking at) */
		a.w = rw;
		a.h = rh;
		a.configured_once = true;
		mkdir(render, 0755);
		int bad = 0;
		for (int pg = 0; pg < a.npages; pg++) {
			page_show(&a, pg);
			words_apply(&a);
			form_measure(&a);
			cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, a.w, a.h);
			cairo_t *cr = cairo_create(img);
			desk_draw_pad_paper(cr);   /* (the shell's sheet, under it on the desk) */
			cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.06);
			cairo_paint(cr);
			paint_all(cr, &a, false);
			cairo_destroy(cr);
			char out[700];
			snprintf(out, sizeof out, "%s/%02d-%s.png", render, pg + 1, chapter_key(&a, pg));
			if (cairo_surface_write_to_png(img, out) == CAIRO_STATUS_SUCCESS) {
				printf("rendered %s (%d rows, %.0f tall)\n", chapter_key(&a, pg), a.pg_n[pg],
					a.total);
			} else {
				bad++;
			}
			cairo_surface_destroy(img);
		}
		return bad;
	}
	page_show(&a, first_pg);
	if (check) {
		return check_rows(&a) ? 1 : 0;
	}
	desk_sound_set_level(sound_level(&a));
	desk_sound_init("Settings");

	a.dpy = wl_display_connect(NULL);
	if (!a.dpy) {
		fprintf(stderr, "desk-settings: no Wayland display to open on\n");
		return 1;
	}
	a.reg = wl_display_get_registry(a.dpy);
	wl_registry_add_listener(a.reg, &reg_listener, &a);
	wl_display_roundtrip(a.dpy);
	if (!a.comp || !a.shm || !a.wm) {
		fprintf(stderr, "desk-settings: the compositor lacks what a window needs\n");
		return 1;
	}
	/* what there is to open, now that it is known what the compositor offers */
	actions_find(&a);
	words_apply(&a);
	/* as tall as the tallest sheet, and the notes, as long as that fits on
	 * a desk */
	/* as tall as the index of tabs needs, and the left leaf's words */
	double tallest = 2.0 * BOOK_M + 22.0 + a.npages * TAB_STEP_MAX + 8.0;
	a.h = a.own_h = tallest < FORM_H_MAX ? (int)ceil(fmax(tallest, 660.0)) : FORM_H_MAX;
	form_measure(&a);
#ifdef DESK_HAVE_WL_CURSOR
	a.cursor_theme = wl_cursor_theme_load(getenv("XCURSOR_THEME"),
		getenv("XCURSOR_SIZE") && atoi(getenv("XCURSOR_SIZE")) > 0
			? atoi(getenv("XCURSOR_SIZE")) : 24, a.shm);
	a.cursor_surf = wl_compositor_create_surface(a.comp);
#endif
	a.surf = wl_compositor_create_surface(a.comp);
	a.xsurf = xdg_wm_base_get_xdg_surface(a.wm, a.surf);
	xdg_surface_add_listener(a.xsurf, &xsurf_listener, &a);
	a.top = xdg_surface_get_toplevel(a.xsurf);
	xdg_toplevel_add_listener(a.top, &top_listener, &a);
	xdg_toplevel_set_title(a.top, TR("Settings"));
	xdg_toplevel_set_app_id(a.top, "desk-settings");
	xdg_toplevel_set_min_size(a.top, 320, 180);
	if (a.decoman) {
		/* the shell's frame: this is one of its sheets */
		a.deco = zxdg_decoration_manager_v1_get_toplevel_decoration(a.decoman, a.top);
		zxdg_toplevel_decoration_v1_set_mode(a.deco, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
	wl_surface_commit(a.surf);

	conf_changed(a.path, &a.seen, &a.seen_size, &a.seen_there);
	/* the display's events, and once a second a look at the file */
	int fd = wl_display_get_fd(a.dpy);
	while (!a.closed) {
		while (wl_display_prepare_read(a.dpy) != 0) {
			if (wl_display_dispatch_pending(a.dpy) < 0) {
				a.closed = true;
				break;
			}
		}
		if (a.closed) {
			break;
		}
		wl_display_flush(a.dpy);
		struct pollfd pfd = { fd, POLLIN, 0 };
		/* sooner, when an action's "Opening…" is to go */
		int ms = 1000;
		if (a.leaf_on || a.fan_on || a.sign_on) {
			ms = 16;   /* a leaf turning, a sample coming out, a signature */
		} else if (a.opening >= 0) {
			double left = OPENING_S - since(&a.opened_at);
			ms = left <= 0.0 ? 0 : left < 1.0 ? (int)ceil(left * 1000.0) : 1000;
		}
		int r = poll(&pfd, 1, ms);
		if (r > 0 && (pfd.revents & POLLIN)) {
			if (wl_display_read_events(a.dpy) < 0) {
				break;
			}
		} else {
			wl_display_cancel_read(a.dpy);
			if (r > 0 && (pfd.revents & (POLLHUP | POLLERR))) {
				break;
			}
		}
		if (wl_display_dispatch_pending(a.dpy) < 0) {
			break;
		}
		if (conf_changed(a.path, &a.seen, &a.seen_size, &a.seen_there)) {
			conf_read(a.path, a.rows);
			order_read(&a);
			words_apply(&a);
			form_measure(&a);
			desk_sound_set_level(sound_level(&a));
			draw(&a);
		}
		opening_done(&a);
		/* what the machine has, asked for again now and then while its leaf is open */
		{
			double before = a.live_at;
			live_refresh(&a, false);
			if (a.live_at != before) {
				form_measure(&a);
				a.dirty = true;
			}
		}
		/* another Settings asked for: this one turned to the leaf it wanted */
		char taking[600];
		snprintf(taking, sizeof taking, "%s.taking", turn_path);
		if (turn_path[0] && lock_fd >= 0 && rename(turn_path, taking) == 0) {
			/* (taken out of the way first: a word that comes meanwhile is the next one) */
			char want[64] = "";
			FILE *f = fopen(taking, "re");
			if (f) {
				if (fgets(want, sizeof want, f)) {
					want[strcspn(want, "\r\n")] = '\0';
				}
				fclose(f);
			}
			unlink(taking);
			fprintf(stderr, "desk-settings: asked to turn to %s\n", want);
			for (int pg = 0; want[0] && pg < a.npages; pg++) {
				if (!strcasecmp(chapter_key(&a, pg), want)) {
					page_turn(&a, pg);
				}
			}
		}
		/* once the sheet is up, the programs' icons: looking them up can
		 * take a moment the first time */
		if (a.configured_once && !a.icons_done) {
			a.icons_done = true;
			icons_apply(&a);
			draw(&a);
		}
		if (a.dirty || a.leaf_on || a.fan_on || a.sign_on) {
			draw(&a);
		}
	}

	/* closing: the next Settings asked for is its own at once */
	if (lock_fd >= 0) {
		close(lock_fd);
		lock_fd = -1;
	}
	leaf_end(&a);
	buffer_free(&a.buf[0]);
	buffer_free(&a.buf[1]);
	if (a.deco) {
		zxdg_toplevel_decoration_v1_destroy(a.deco);
	}
	xdg_toplevel_destroy(a.top);
	xdg_surface_destroy(a.xsurf);
	wl_surface_destroy(a.surf);
#ifdef DESK_HAVE_WL_CURSOR
	if (a.cursor_theme) {
		wl_cursor_theme_destroy(a.cursor_theme);
	}
	if (a.cursor_surf) {
		wl_surface_destroy(a.cursor_surf);
	}
#endif
	if (a.ptr) {
		wl_pointer_destroy(a.ptr);
	}
	if (a.kbd) {
		wl_keyboard_destroy(a.kbd);
	}
	if (a.seat) {
		wl_seat_destroy(a.seat);
	}
	if (a.decoman) {
		zxdg_decoration_manager_v1_destroy(a.decoman);
	}
	xdg_wm_base_destroy(a.wm);
	wl_shm_destroy(a.shm);
	wl_compositor_destroy(a.comp);
	wl_registry_destroy(a.reg);
	wl_display_disconnect(a.dpy);
	desk_sound_shutdown();
	return 0;
}

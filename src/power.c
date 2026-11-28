/* Ending the session.
 *
 * Through logind, which is the only thing on a systemd machine that will
 * take this from an unprivileged process: it knows the asking session is
 * the active one on this seat, and that is the whole of the permission.
 * PolicyKit may still put a password in the way, which is its business and
 * not ours -- we get told no, and say so.
 *
 * Where there is no libsystemd to build against, the same request goes out
 * through systemctl, which does the same thing the long way round. */

#include "testenv.h"
#include "power.h"
#include "sysbus.h"
#include "panel.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/wait.h>

#ifdef DESK_HAVE_POST
#include <systemd/sd-bus.h>
#endif

static const char *const POWER_VERB[] = { "PowerOff", "Reboot", "Suspend" };

/* A desk being tried asks for nothing real. The one gate for this is
 * desk_sysbus_power_dry() (sysbus.c, shared with the console's bus): the
 * variable that made it dry, or NULL -- in which case what is asked for
 * goes to the test bus if there is one, else to the machine. */
static const char *power_dry_why(void)
{
	return desk_sysbus_power_dry();
}

/* a desk being tried: what it would ask for, said */
static bool power_dry(enum desk_power what)
{
	const char *why = power_dry_why();
	if (!why) {
		return false;
	}
	fprintf(stderr, "power: would ask logind to %s (%s)\n", POWER_VERB[what], why);
	return true;
}

/* ---- sleep_plugged = never: no sleep on the mains ----
 *
 * While the machine is on the mains, the desk holds logind's sleep inhibitor
 * in block mode (one fd: closing it lets go), so nothing -- an idle timer, the
 * lid, another program -- puts it to sleep. Off the mains it is let go. An
 * explicit Sleep (the power tray, the console's seal, the suspend action)
 * lets go of it first, asks, and takes it again once the machine has slept and
 * woken (CLOCK_BOOTTIME has gone on further than CLOCK_MONOTONIC: the one
 * counts the sleep, the other does not), or after a minute if it never slept.
 * A desk being tried never takes one (desk_sysbus_power_dry, a test bus). */
static int g_block_fd = -1;
static bool g_block_waking;     /* let go for a Sleep asked for: not taken again till after it */
static double g_block_slept0;   /* boottime - monotonic when it was asked */
static double g_block_asked;    /* monotonic, then */

static double clk(clockid_t c)
{
	struct timespec ts;
	clock_gettime(c, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void block_drop(void)
{
	if (g_block_fd >= 0) {
		close(g_block_fd);
		g_block_fd = -1;
		fprintf(stderr, "power: sleep allowed again (the block let go)\n");
	}
}

#ifdef DESK_HAVE_POST
static void block_take(void)
{
	if (g_block_fd >= 0) {
		return;
	}
	const char *why = desk_sysbus_power_dry();
	if (why || desk_sysbus_test_address()) {
		static bool said;
		if (!said) {
			said = true;
			fprintf(stderr, "power: would hold logind's sleep block on the mains (%s)\n",
				why ? why : "a test bus");
		}
		return;
	}
	sd_bus *bus = NULL;
	if (desk_sysbus_connect(&bus, true) < 0) {
		return;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus_message *reply = NULL;
	int r = sd_bus_call_method(bus, "org.freedesktop.login1", "/org/freedesktop/login1",
		"org.freedesktop.login1.Manager", "Inhibit", &err, &reply, "ssss", "sleep", "DEsk",
		"On the mains (sleep_plugged = never)", "block");
	int fd = -1;
	if (r >= 0 && sd_bus_message_read(reply, "h", &fd) >= 0 && fd >= 0) {
		g_block_fd = fcntl(fd, F_DUPFD_CLOEXEC, 3);   /* (the message's own goes with it) */
	}
	if (g_block_fd >= 0) {
		fprintf(stderr, "power: on the mains: sleep blocked (sleep_plugged = never)\n");
	} else {
		fprintf(stderr, "power: logind would not take a sleep block: %s\n",
			err.message ? err.message : strerror(-r));
	}
	sd_bus_error_free(&err);
	sd_bus_message_unref(reply);
	sd_bus_unref(bus);
}
#else
static void block_take(void)
{
}
#endif

void desk_power_sleep_block(bool want)
{
	if (g_block_waking) {
		double slept = clk(CLOCK_BOOTTIME) - clk(CLOCK_MONOTONIC) - g_block_slept0;
		if (slept < 1.0 && clk(CLOCK_MONOTONIC) - g_block_asked < 60.0) {
			return;   /* (not slept yet: the Sleep asked for is still to come) */
		}
		g_block_waking = false;
	}
	if (want) {
		block_take();
	} else {
		block_drop();
	}
}

/* before a Sleep asked for: let go, to be taken again after it */
static void block_for_sleep(void)
{
	if (g_block_fd < 0) {
		return;
	}
	block_drop();
	g_block_waking = true;
	g_block_slept0 = clk(CLOCK_BOOTTIME) - clk(CLOCK_MONOTONIC);
	g_block_asked = clk(CLOCK_MONOTONIC);
}

#ifdef DESK_HAVE_POST
bool desk_power_request(enum desk_power what)
{
	if (power_dry(what)) {
		return true;
	}
	if (what == DESK_POWER_SUSPEND) {
		block_for_sleep();
	}
	sd_bus *bus = NULL;
	if (desk_sysbus_connect(&bus, true) < 0) {
		return false;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	/* false: do not ask us to be polite about inhibitors. Whoever pushed
	 * the button had to turn a key and lift a lid to get at it. */
	int r = sd_bus_call_method(bus,
		"org.freedesktop.login1", "/org/freedesktop/login1",
		"org.freedesktop.login1.Manager", POWER_VERB[what],
		&err, NULL, "b", 0);
	sd_bus_error_free(&err);
	sd_bus_unref(bus);
	return r >= 0;
}
/* The power-profiles daemon: under its new name first, then its old one. */
static const char *const PPD[2][3] = {
	{ "org.freedesktop.UPower.PowerProfiles", "/org/freedesktop/UPower/PowerProfiles",
		"org.freedesktop.UPower.PowerProfiles" },
	{ "net.hadess.PowerProfiles", "/net/hadess/PowerProfiles", "net.hadess.PowerProfiles" },
};

static sd_bus *ppd_bus(void)
{
	static sd_bus *bus;
	static bool tried;
	if (!bus && !tried) {
		tried = true;
		if (desk_sysbus_connect(&bus, true) < 0) {
			bus = NULL;
		}
	}
	return bus;
}

int desk_power_saver(void)
{
	sd_bus *bus = ppd_bus();
	for (int k = 0; bus && k < 2; k++) {
		char *prof = NULL;
		sd_bus_error err = SD_BUS_ERROR_NULL;
		int r = sd_bus_get_property_string(bus, PPD[k][0], PPD[k][1], PPD[k][2],
			"ActiveProfile", &err, &prof);
		sd_bus_error_free(&err);
		if (r >= 0 && prof) {
			int on = strcmp(prof, "power-saver") == 0;
			free(prof);
			return on;
		}
		free(prof);
	}
	return -1;
}

/* (a desk being tried says what it would have set the profile to, and sets nothing) */
static bool power_dry_profile(bool on)
{
	const char *why = power_dry_why();
	if (!why) {
		return false;
	}
	fprintf(stderr, "power: would set the power profile to %s (%s)\n",
		on ? "power-saver" : "balanced", why);
	return true;
}

bool desk_power_saver_set(bool on)
{
	if (power_dry_profile(on)) {
		return true;
	}
	sd_bus *bus = ppd_bus();
	for (int k = 0; bus && k < 2; k++) {
		sd_bus_error err = SD_BUS_ERROR_NULL;
		int r = sd_bus_set_property(bus, PPD[k][0], PPD[k][1], PPD[k][2], "ActiveProfile",
			&err, "s", on ? "power-saver" : "balanced");
		sd_bus_error_free(&err);
		if (r >= 0) {
			return true;
		}
	}
	return false;
}
#else
int desk_power_saver(void)
{
	return -1;
}

bool desk_power_saver_set(bool on)
{
	(void)on;
	return false;
}

bool desk_power_request(enum desk_power what)
{
	if (power_dry(what)) {
		return true;
	}
	if (what == DESK_POWER_SUSPEND) {
		block_for_sleep();
	}
	if (desk_sysbus_test_address() || desk_sysbus_no_power()) {
		/* a desk under test: never the machine's own systemctl */
		fprintf(stderr, "power: not asking systemctl to %s on a test bus\n", POWER_VERB[what]);
		return false;
	}
	pid_t pid = fork();
	if (pid < 0) {
		return false;
	}
	if (pid == 0) {
		setsid();
		execlp("systemctl", "systemctl", what == DESK_POWER_REBOOT ? "reboot"
			: what == DESK_POWER_SUSPEND ? "suspend" : "poweroff", (char *)NULL);
		_exit(127);
	}
	int st = 0;
	waitpid(pid, &st, 0);
	return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}
#endif

/* ---- the screen's light ---- */

#ifdef DESK_HAVE_POST
static bool backlight_logind(const char *name, uint32_t raw)
{
	static sd_bus *bus;
	static bool tried;
	if (!bus && !tried) {
		tried = true;
		if (desk_sysbus_connect(&bus, true) < 0) {
			bus = NULL;
		}
	}
	if (!bus) {
		return false;
	}
	sd_bus_error err = SD_BUS_ERROR_NULL;
	int r = sd_bus_call_method(bus, "org.freedesktop.login1",
		"/org/freedesktop/login1/session/auto", "org.freedesktop.login1.Session",
		"SetBrightness", &err, NULL, "ssu", "backlight", name, raw);
	sd_bus_error_free(&err);
	return r >= 0;
}
#endif

bool desk_backlight_set(double v)
{
	char name[256];
	double max, now;
	if (!desk_backlight_find(name, sizeof name, &max, &now)) {
		return false;
	}
	v = v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
	double low = fmax(1.0, ceil(max * 0.01));
	uint32_t raw = (uint32_t)fmax(low, lround(v * max));
	const char *test = desk_test_env("DESK_SYSFS");
#ifdef DESK_HAVE_POST
	/* a tree of our own is ours to write; the real one is the seat's */
	if (!(test && *test) && backlight_logind(name, raw)) {
		return true;
	}
#else
	(void)test;
#endif
	char path[1024];
	snprintf(path, sizeof path, "%s/class/backlight/%s/brightness", desk_sys_root(), name);
	FILE *f = fopen(path, "we");
	if (!f) {
		return false;
	}
	bool ok = fprintf(f, "%u\n", (unsigned)raw) > 0;
	ok = fclose(f) == 0 && ok;
	return ok;
}

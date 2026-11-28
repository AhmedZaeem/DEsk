/* The system bus, or a test's stand-in for it (sysbus.h). */

#include "sysbus.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef DESK_HAVE_POST
#include <systemd/sd-bus.h>
#endif

static bool in_desktop(void)
{
	/* (session.c's desk_session_is_desktop, said again here so this stands on its own) */
	const char *s = getenv("DESK_SESSION");
	return s && !strcmp(s, "1");
}

const char *desk_sysbus_test_address(void)
{
	static bool said;
	const char *addr = getenv("DESK_SYSTEM_BUS_ADDRESS");
	if (!addr || !*addr) {
		return NULL;
	}
	if (in_desktop()) {
		if (!said) {
			said = true;
			fprintf(stderr, "desk: WARNING: DESK_SYSTEM_BUS_ADDRESS is set in a desktop "
				"session; it is for tests only and is IGNORED -- the system bus is used\n");
		}
		return NULL;
	}
	return addr;
}

void desk_sysbus_harden(void)
{
	if (in_desktop() && getenv("DBUS_SYSTEM_BUS_ADDRESS")) {
		fprintf(stderr, "desk: WARNING: DBUS_SYSTEM_BUS_ADDRESS is set in a desktop session; "
			"IGNORED -- the system bus is " DESK_SYSBUS_REAL "\n");
		unsetenv("DBUS_SYSTEM_BUS_ADDRESS");
	}
}

const char *desk_sysbus_address(void)
{
	const char *test = desk_sysbus_test_address();
	if (test) {
		return test;
	}
	return in_desktop() ? DESK_SYSBUS_REAL : NULL;
}

bool desk_sysbus_no_power(void)
{
	const char *v = getenv("DESK_TEST_NO_POWER");
	return v && *v && strcmp(v, "0") && !in_desktop();
}

/* The one power gate (rr/integrate: rr/tools' power_dry_why and rr/console's bus gate, made one).
 * DESK_POWER_DRY: always dry -- but never in a desktop session, where it is a stray test
 * variable and is ignored, and said so once. DESK_TEST_NO_POWER (outside a desktop session):
 * the power goes to the test bus's stand-in logind if there is a test bus, and is dry if not,
 * so a desk under test can never reach the machine's own. */
const char *desk_sysbus_power_dry(void)
{
	static bool said;
	const char *dry = getenv("DESK_POWER_DRY");
	if (dry && *dry && strcmp(dry, "0")) {
		if (!in_desktop()) {
			return "DESK_POWER_DRY";
		}
		if (!said) {
			said = true;
			fprintf(stderr, "desk: WARNING: DESK_POWER_DRY is set in a desktop session; it is "
				"for tests only and is IGNORED -- the power menu really asks logind\n");
		}
	}
	if (desk_sysbus_no_power() && !desk_sysbus_test_address()) {
		return "DESK_TEST_NO_POWER";
	}
	return NULL;
}

#ifdef DESK_HAVE_POST
static int open_at(struct sd_bus **out, const char *addr)
{
	sd_bus *bus = NULL;
	int r = sd_bus_new(&bus);
	if (r < 0) {
		return r;
	}
	r = sd_bus_set_address(bus, addr);
	if (r >= 0) {
		r = sd_bus_set_bus_client(bus, 1);
	}
	if (r >= 0) {
		r = sd_bus_start(bus);
	}
	if (r < 0) {
		sd_bus_unref(bus);
		return r;
	}
	*out = bus;
	return 0;
}

int desk_sysbus_open_real(struct sd_bus **out)
{
	return open_at(out, DESK_SYSBUS_REAL);
}

int desk_sysbus_connect(struct sd_bus **out, bool power)
{
	const char *addr = desk_sysbus_address();
	if (!addr) {
		if (power && desk_sysbus_no_power()) {
			fprintf(stderr, "desk: DESK_TEST_NO_POWER and no test bus: not asking the "
				"machine's own bus for power\n");
			return -EPERM;
		}
		return sd_bus_open_system(out);
	}
	return open_at(out, addr);
}
#else
int desk_sysbus_open_real(struct sd_bus **out)
{
	(void)out;
	return -ENOTSUP;
}

int desk_sysbus_connect(struct sd_bus **out, bool power)
{
	(void)out;
	(void)power;
	return -ENOTSUP;
}
#endif

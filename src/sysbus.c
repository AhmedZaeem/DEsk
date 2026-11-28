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

bool desk_sysbus_no_power(void)
{
	const char *v = getenv("DESK_TEST_NO_POWER");
	return v && *v && strcmp(v, "0") && !in_desktop();
}

#ifdef DESK_HAVE_POST
int desk_sysbus_connect(struct sd_bus **out, bool power)
{
	const char *addr = desk_sysbus_test_address();
	if (!addr) {
		if (power && desk_sysbus_no_power()) {
			fprintf(stderr, "desk: DESK_TEST_NO_POWER and no test bus: not asking the "
				"machine's own bus for power\n");
			return -EPERM;
		}
		return sd_bus_open_system(out);
	}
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
#else
int desk_sysbus_connect(struct sd_bus **out, bool power)
{
	(void)out;
	(void)power;
	return -ENOTSUP;
}
#endif

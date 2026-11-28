/* A desktop session never takes a test's system bus (src/sysbus.c, rr/console): with
 * DESK_SESSION=1, DESK_SYSTEM_BUS_ADDRESS and DESK_TEST_NO_POWER are ignored; outside one,
 * they are taken. */
#include "sysbus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void check(bool ok, const char *what)
{
	printf("%s: %s\n", ok ? "ok" : "FAIL", what);
	fails += !ok;
}

int main(void)
{
	setenv("DESK_SYSTEM_BUS_ADDRESS", "unix:path=/nonexistent/planted", 1);
	setenv("DESK_TEST_NO_POWER", "1", 1);

	setenv("DESK_SESSION", "1", 1);
	check(desk_sysbus_test_address() == NULL, "a desktop session ignores DESK_SYSTEM_BUS_ADDRESS");
	check(!desk_sysbus_no_power(), "a desktop session ignores DESK_TEST_NO_POWER");

	unsetenv("DESK_SESSION");
	const char *a = desk_sysbus_test_address();
	check(a && !strcmp(a, "unix:path=/nonexistent/planted"), "a desk under test takes it");
	check(desk_sysbus_no_power(), "a desk under test keeps power off the machine's bus");
	struct sd_bus *bus = NULL;
	check(desk_sysbus_connect(&bus, true) < 0 && !bus,
		"and asks the test bus (here, not there) rather than the system bus");

	setenv("DESK_SESSION", "0", 1);
	check(desk_sysbus_test_address() != NULL, "DESK_SESSION other than 1 is not a desktop");
	return fails ? 1 : 0;
}

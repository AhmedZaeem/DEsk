#ifndef DESK_SYSBUS_H
#define DESK_SYSBUS_H

#include <stdbool.h>

/* The system bus, as the desk opens it -- and the test bus a desk under test opens instead.
 *
 * DESK_SYSTEM_BUS_ADDRESS points a desk being tested (tests/redronin) at a stand-in bus with
 * a stand-in NetworkManager, BlueZ and logind on it. It is a test's, never a session's: in a
 * desktop session (DESK_SESSION=1) it is ignored, and said so in the log -- a line planted in
 * a user-writable environment file must not be able to move the desk's logind, its locking
 * and its power off the machine's own bus. The screen lock (lock.c) does not ask here at all:
 * it is always the system bus. DESK_TEST_NO_POWER=1, likewise only outside a desktop session,
 * keeps what asks for power (power.c) off the machine's own bus altogether: the test bus or
 * nothing. */

/* The test bus's address, or NULL (not set, or a desktop session). */
const char *desk_sysbus_test_address(void);

/* Whether what asks for power must not reach the machine's own bus (DESK_TEST_NO_POWER). */
bool desk_sysbus_no_power(void);

/* The bus: the test bus if there is one, else the system bus -- for power (power true) not
 * even that under DESK_TEST_NO_POWER. 0, or < 0 as sd_bus_open_system. */
struct sd_bus;
int desk_sysbus_connect(struct sd_bus **out, bool power);

#endif

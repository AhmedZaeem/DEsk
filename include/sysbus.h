#ifndef DESK_SYSBUS_H
#define DESK_SYSBUS_H

#include <stdbool.h>

/* The system bus, as the desk opens it -- and the test bus a desk under test opens instead.
 *
 * DESK_SYSTEM_BUS_ADDRESS points a desk being tested (tests/redronin) at a stand-in bus with
 * a stand-in NetworkManager, BlueZ and logind on it. It is a test's, never a session's: in a
 * desktop session (DESK_SESSION=1) it is ignored, and said so in the log, and the desk talks
 * to the machine's own bus at its own socket (DESK_SYSBUS_REAL) -- not wherever the standard
 * DBUS_SYSTEM_BUS_ADDRESS says, which desk_sysbus_harden() also clears. The screen lock
 * (lock.c) always uses that socket. DESK_TEST_NO_POWER=1, likewise only outside a desktop
 * session, keeps what asks for power (power.c) off the machine's own bus: the test bus or
 * nothing.
 *
 * What this guards against is a stray test variable left in a session's environment (the
 * user's ~/.config/desk/environment, read by desk-session). It is not a defence against a
 * determined attacker: that file is a shell script the session sources, and whoever can
 * write it can set PATH or LD_PRELOAD and replace the desk outright. */
#define DESK_SYSBUS_REAL "unix:path=/run/dbus/system_bus_socket"

/* In a desktop session, DBUS_SYSTEM_BUS_ADDRESS cleared from the environment before any bus is
 * opened (main calls it first): defence in depth for libraries that open the bus themselves. */
void desk_sysbus_harden(void);

/* The address desk_sysbus_connect would use: the test bus's, the machine's own socket in a
 * desktop session, or NULL for libsystemd's default (a desk run by hand, not under test). */
const char *desk_sysbus_address(void);

/* The machine's own system bus at its own socket, whatever the environment says. */
struct sd_bus;
int desk_sysbus_open_real(struct sd_bus **out);

/* The test bus's address, or NULL (not set, or a desktop session). */
const char *desk_sysbus_test_address(void);

/* Whether what asks for power must not reach the machine's own bus (DESK_TEST_NO_POWER). */
bool desk_sysbus_no_power(void);

/* The one gate for power (power.c): the variable that makes a power request dry -- said in the
 * log and not asked -- or NULL. DESK_POWER_DRY outside a desktop session (inside one it is
 * ignored, with a warning); DESK_TEST_NO_POWER when there is no test bus to send it to. */
const char *desk_sysbus_power_dry(void);

/* The bus: the test bus if there is one, else the system bus -- for power (power true) not
 * even that under DESK_TEST_NO_POWER. 0, or < 0 as sd_bus_open_system. */
int desk_sysbus_connect(struct sd_bus **out, bool power);

#endif

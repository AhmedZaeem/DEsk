#ifndef DESK_TESTENV_H
#define DESK_TESTENV_H

/* The test hooks that reach power, idle or the lock -- a fake mains supply
 * (DESK_IDLE_TEST_MAINS), a short idle (DESK_IDLE_TEST_S), another sysfs tree
 * for the battery and backlight (DESK_SYSFS), another name at the lock
 * (DESK_LOCK_NAME) -- are a test's, never a session's. A stray one left in
 * ~/.config/desk/environment would keep a laptop awake on its battery in a bag,
 * or put another account's name to the lock. In a desktop session
 * (DESK_SESSION=1) each is ignored, and said so once in the log; desk-session
 * unsets them too. (DESK_POWER_DRY and DESK_TEST_NO_POWER: sysbus.c, the same
 * way; DESK_LOCK_PAM_DIR: lock.c.) */

/* The variable's value outside a desktop session; NULL if unset, empty, or in one. */
const char *desk_test_env(const char *name);

/* At startup: each such variable that is set in a desktop session named in the log. */
void desk_test_env_say(void);

#endif

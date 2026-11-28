/* Test hooks a desktop session ignores (testenv.h). */

#include "testenv.h"

#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const HOOKS[] = { "DESK_IDLE_TEST_MAINS", "DESK_IDLE_TEST_S", "DESK_SYSFS",
	"DESK_LOCK_NAME", NULL };

static pthread_mutex_t g_said_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned g_said;   /* one bit a hook in HOOKS, once it has been warned of */

const char *desk_test_env(const char *name)
{
	const char *v = getenv(name);
	if (!v || !*v) {
		return NULL;
	}
	const char *s = getenv("DESK_SESSION");
	if (!(s && !strcmp(s, "1"))) {
		return v;
	}
	for (int i = 0; HOOKS[i]; i++) {
		if (!strcmp(HOOKS[i], name)) {
			pthread_mutex_lock(&g_said_lock);
			bool said = g_said & (1u << i);
			g_said |= 1u << i;
			pthread_mutex_unlock(&g_said_lock);
			if (!said) {
				fprintf(stderr, "desk: WARNING: %s is set in a desktop session; it is for tests "
					"only and is IGNORED\n", name);
			}
			break;
		}
	}
	return NULL;
}

void desk_test_env_say(void)
{
	for (int i = 0; HOOKS[i]; i++) {
		(void)desk_test_env(HOOKS[i]);
	}
}

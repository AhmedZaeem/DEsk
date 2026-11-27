// SPDX-License-Identifier: MIT
/* DESK_PROFILE_SAMPLE=FILE: where the desk's own thread spends its time,
 * for a machine where perf cannot be had (a sandbox, perf_event_paranoid,
 * no ptrace). A timer on the thread's own CPU clock interrupts it every
 * millisecond it runs; the handler takes the stack (backtrace) and the
 * time, into a buffer made beforehand. At exit the buffer is written out
 * with the process's map, for scripts/desk-sample-report to name the
 * functions (addr2line). Idle in the event loop costs nothing: the clock
 * does not run there. Off (unset), nothing is done at all. */
#define _GNU_SOURCE
#include "prof-sample.h"

#include <errno.h>
#include <execinfo.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define SAMPLE_DEPTH 48
#define SAMPLE_WORDS (8u << 20)   /* 64 MB: about 12 minutes of a busy thread */

static uintptr_t *g_buf;
static volatile size_t g_n;
static char g_path[4096];
static timer_t g_timer;

static void sample_handler(int sig)
{
	(void)sig;
	int saved = errno;
	void *fr[SAMPLE_DEPTH];
	int n = backtrace(fr, SAMPLE_DEPTH);
	size_t at = g_n;
	if (n > 1 && at + (size_t)n + 2 <= SAMPLE_WORDS) {
		struct timespec ts;
		clock_gettime(CLOCK_MONOTONIC, &ts);
		g_buf[at] = (uintptr_t)ts.tv_sec * 1000000u + (uintptr_t)ts.tv_nsec / 1000u;
		g_buf[at + 1] = (uintptr_t)(n - 1);
		/* the first frame is this handler */
		memcpy(&g_buf[at + 2], &fr[1], sizeof(void *) * (size_t)(n - 1));
		g_n = at + 2 + (size_t)(n - 1);
	}
	errno = saved;
}

static void sample_dump(void)
{
	if (!g_buf) {
		return;
	}
	timer_delete(g_timer);
	signal(SIGPROF, SIG_IGN);
	FILE *f = fopen(g_path, "we");
	if (!f) {
		return;
	}
	FILE *m = fopen("/proc/self/maps", "re");
	if (m) {
		char line[4096];
		while (fgets(line, sizeof line, m)) {
			fprintf(f, "map %s", line);
		}
		fclose(m);
	}
	size_t i = 0;
	while (i + 2 <= g_n) {
		size_t n = g_buf[i + 1];
		fprintf(f, "s %.6f", (double)g_buf[i] / 1e6);
		for (size_t k = 0; k < n; k++) {
			fprintf(f, " %lx", (unsigned long)g_buf[i + 2 + k]);
		}
		fputc('\n', f);
		i += 2 + n;
	}
	fclose(f);
}

void desk_sample_start(void)
{
	const char *path = getenv("DESK_PROFILE_SAMPLE");
	if (!path || !*path || strlen(path) >= sizeof g_path) {
		return;
	}
	strcpy(g_path, path);
	g_buf = malloc(sizeof *g_buf * SAMPLE_WORDS);
	if (!g_buf) {
		return;
	}
	/* backtrace loads libgcc_s the first time: not in the handler */
	void *warm[4];
	backtrace(warm, 4);
	struct sigaction sa = {0};
	sa.sa_handler = sample_handler;
	sa.sa_flags = SA_RESTART;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGPROF, &sa, NULL);
	struct sigevent sev = {0};
	sev.sigev_notify = SIGEV_THREAD_ID;
	sev.sigev_signo = SIGPROF;
	sev._sigev_un._tid = (pid_t)syscall(SYS_gettid);
	if (timer_create(CLOCK_THREAD_CPUTIME_ID, &sev, &g_timer) != 0) {
		free(g_buf);
		g_buf = NULL;
		return;
	}
	struct itimerspec it = {
		.it_interval = { 0, 1000000 },
		.it_value = { 0, 1000000 },
	};
	timer_settime(g_timer, 0, &it, NULL);
	atexit(sample_dump);
}

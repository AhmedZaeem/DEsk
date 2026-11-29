/* rr/shelf-perf: the book of every program, printed ahead on a thread of
 * its own.
 *
 * What the bookcase draws of the book is all cairo on the processor: the
 * pictures it comes off the shelf from, the covers it lies open on, and
 * each spread of it lying still -- 40 to 145 ms apiece at 1920x1080 and
 * more at 2560x1440 (2026-11-27, sampled). Printed ahead on the desk's own
 * thread, each was a frame the screen stood still for, whenever it was
 * done; so they are printed here, on a thread at the back of the queue,
 * while the desk goes on drawing. What they are drawn with is kept for
 * two threads (draw.c: the light and the index each thread's own, the
 * covers and the take-down pictures under locks), and a still printed
 * here is the same pixels as one printed there (tests/redronin).
 *
 * One thread, one job at a time: the pictures for taking the book down
 * first (desk_press_warm), then the stills asked for, in order. A still
 * printed is put on a list and the fd made readable; the desk takes it
 * (desk_press_take) and keeps it as it keeps the stills it draws itself.
 * DESK_BOOK_PRESS=off: no thread, everything drawn on the desk's, as
 * before.
 *
 * What the press must never do is touch the room (draw.c: room_for* reaps
 * the room a publish displaced, and only the painting thread may). The
 * one thing of the room a still is drawn with -- where the book stands on
 * the shelf, for the pose it comes down from -- is worked out on the
 * desk's thread as the still is asked for (desk_book_spine) and handed in
 * with it; the thread is marked as not the painter (desk_draw_off_painter)
 * and draw.c refuses it the room if it ever asks.
 *
 * Every still is stamped with the press's generation when it is asked
 * for; desk_press_forget moves the generation on, so a still asked for
 * before -- queued, being printed or printed and not taken -- is never
 * handed over after (a screen of another size, a graphics level with
 * another overlay, the book another now). */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "book-press.h"

#define PRESS_QUEUE 8
#define PRESS_DONE 8
#define PRESS_JOBS 4

struct press_slot {
	bool used;
	struct desk_press_still job;
	cairo_surface_t *pic;   /* on the done list */
	unsigned gen;           /* g_press.gen when it was asked for */
	unsigned long seq;      /* on the done list: when it was put there */
};

static struct {
	pthread_mutex_t m;
	pthread_cond_t go, done;
	pthread_once_t once;
	pthread_t th;
	int fd;
	bool up;
	bool stop;               /* desk_press_stop: the thread to end */
	unsigned gen;            /* moved on by desk_press_forget */
	unsigned long seq;
	int warm_w, warm_h;      /* asked for, not yet started */
	bool warming;
	struct { void (*fn)(void *); void (*drop)(void *); void *arg; } jobs[PRESS_JOBS];
	int njobs;
	bool jobbing;
	struct press_slot queue[PRESS_QUEUE];   /* in order: [0] first */
	int nq;
	bool busy;               /* printing `printing` */
	struct desk_press_still printing;
	unsigned printing_gen;
	struct press_slot ready[PRESS_DONE];
} g_press = {
	.m = PTHREAD_MUTEX_INITIALIZER,
	.go = PTHREAD_COND_INITIALIZER,
	.done = PTHREAD_COND_INITIALIZER,
	.once = PTHREAD_ONCE_INIT,
	.fd = -1,
};

static void press_fix_strings(struct desk_press_still *j)
{
	j->lk.query = j->query;
	j->lk.preedit = j->preedit;
	j->lk.cands = NULL;
	j->lk.ncand = 0;
}

static cairo_surface_t *press_print(const struct desk_press_still *j)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, j->bw, j->bh);
	if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(s);
		return NULL;
	}
	/* as sprite_picture draws it */
	cairo_t *cr = cairo_create(s);
	cairo_translate(cr, -j->x0, -j->y0);
	cairo_scale(cr, j->fx, j->fy);
	desk_draw_book_still_at(cr, j->w, j->h, &j->lk, &j->spine);
	cairo_destroy(cr);
	cairo_surface_flush(s);
	return s;
}

static void press_ring(void)
{
	uint64_t one = 1;
	ssize_t r = write(g_press.fd, &one, sizeof one);
	(void)r;
}

static void *press_main(void *arg)
{
	(void)arg;
	/* rr/perf2: at the desk's own priority, not behind it. It holds what
	 * the desk's thread needs too -- cairo's and fontconfig's locks as it
	 * sets a page's type -- and niced, on a machine busy with a build it
	 * was kept off the CPU holding them while the screen stood still
	 * (0.3-0.6 s a page turn, 2026-11-29). */
	desk_draw_off_painter();
	pthread_mutex_lock(&g_press.m);
	for (;;) {
		while (!g_press.stop && !g_press.warm_w && g_press.nq == 0 && g_press.njobs == 0) {
			pthread_cond_wait(&g_press.go, &g_press.m);
		}
		if (g_press.stop) {
			break;
		}
		if (g_press.warm_w) {
			int w = g_press.warm_w, h = g_press.warm_h;
			g_press.warm_w = g_press.warm_h = 0;
			g_press.warming = true;
			pthread_mutex_unlock(&g_press.m);
			desk_book_warm_all(w, h);
			desk_book_base_warm(w, h);
			pthread_mutex_lock(&g_press.m);
			g_press.warming = false;
			pthread_cond_broadcast(&g_press.done);
			continue;
		}
		if (g_press.njobs > 0) {
			void (*fn)(void *) = g_press.jobs[0].fn;
			void *arg = g_press.jobs[0].arg;
			memmove(&g_press.jobs[0], &g_press.jobs[1],
				(size_t)(g_press.njobs - 1) * sizeof g_press.jobs[0]);
			g_press.njobs--;
			g_press.jobbing = true;
			pthread_mutex_unlock(&g_press.m);
			fn(arg);
			pthread_mutex_lock(&g_press.m);
			g_press.jobbing = false;
			pthread_cond_broadcast(&g_press.done);
			continue;
		}
		g_press.printing = g_press.queue[0].job;
		g_press.printing_gen = g_press.queue[0].gen;
		press_fix_strings(&g_press.printing);
		memmove(&g_press.queue[0], &g_press.queue[1],
			(size_t)(g_press.nq - 1) * sizeof g_press.queue[0]);
		g_press.nq--;
		memset(&g_press.queue[g_press.nq], 0, sizeof g_press.queue[0]);
		g_press.busy = true;
		struct desk_press_still job = g_press.printing;
		unsigned gen = g_press.printing_gen;
		press_fix_strings(&job);
		pthread_mutex_unlock(&g_press.m);
		cairo_surface_t *pic = press_print(&job);
		pthread_mutex_lock(&g_press.m);
		g_press.busy = false;
		if (pic && gen != g_press.gen) {
			/* forgotten while it was printed: for a screen, a look, gone */
			cairo_surface_destroy(pic);
			pic = NULL;
		}
		if (pic) {
			/* a free place, or the oldest not taken gives way */
			int at = -1;
			for (int i = 0; i < PRESS_DONE; i++) {
				if (!g_press.ready[i].used) {
					at = i;
					break;
				}
				if (at < 0 || g_press.ready[i].seq < g_press.ready[at].seq) {
					at = i;
				}
			}
			if (g_press.ready[at].used && g_press.ready[at].pic) {
				cairo_surface_destroy(g_press.ready[at].pic);
			}
			g_press.ready[at].used = true;
			g_press.ready[at].job = job;
			g_press.ready[at].pic = pic;
			g_press.ready[at].gen = gen;
			g_press.ready[at].seq = ++g_press.seq;
			press_ring();
		}
		pthread_cond_broadcast(&g_press.done);
	}
	pthread_mutex_unlock(&g_press.m);
	return NULL;
}

static void press_start(void)
{
	const char *e = getenv("DESK_BOOK_PRESS");
	if (e && !strcmp(e, "off")) {
		return;
	}
	g_press.fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
	if (g_press.fd < 0) {
		return;
	}
	pthread_attr_t at;
	pthread_attr_init(&at);
	/* joinable: desk_press_stop ends it before what it draws with goes */
	/* the drawing goes deep, and pixman's and cairo's stacks with it */
	pthread_attr_setstacksize(&at, 8u << 20);
	sigset_t all, was;
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &was);
	g_press.up = pthread_create(&g_press.th, &at, press_main, NULL) == 0;
	pthread_sigmask(SIG_SETMASK, &was, NULL);
	pthread_attr_destroy(&at);
	if (!g_press.up) {
		close(g_press.fd);
		g_press.fd = -1;
	}
}

static void press_start_none(void)
{
}

int desk_press_fd(void)
{
	pthread_once(&g_press.once, press_start);
	return g_press.up ? g_press.fd : -1;
}

void desk_press_warm(int w, int h)
{
	if (desk_press_fd() < 0 || w < 8 || h < 8) {
		return;
	}
	pthread_mutex_lock(&g_press.m);
	g_press.warm_w = w;
	g_press.warm_h = h;
	pthread_cond_signal(&g_press.go);
	pthread_mutex_unlock(&g_press.m);
}

/* the one being printed, if it is still wanted (not forgotten since) */
static bool press_printing_locked(uint64_t key)
{
	return g_press.busy && g_press.printing_gen == g_press.gen && g_press.printing.key == key;
}

static bool press_has_locked(uint64_t key)
{
	if (press_printing_locked(key)) {
		return true;
	}
	for (int i = 0; i < g_press.nq; i++) {
		if (g_press.queue[i].job.key == key) {
			return true;
		}
	}
	for (int i = 0; i < PRESS_DONE; i++) {
		if (g_press.ready[i].used && g_press.ready[i].job.key == key) {
			return true;
		}
	}
	return false;
}

bool desk_press_has(uint64_t key)
{
	if (desk_press_fd() < 0) {
		return false;
	}
	pthread_mutex_lock(&g_press.m);
	bool has = press_has_locked(key);
	pthread_mutex_unlock(&g_press.m);
	return has;
}

bool desk_press_still(const struct desk_press_still *job)
{
	if (desk_press_fd() < 0 || job->bw < 1 || job->bh < 1 || job->lk.ncand > 0) {
		return false;
	}
	/* the room's part of it, from this thread (the desk's), now */
	struct desk_book_spine spine;
	desk_book_spine(job->w, job->h, &spine);
	pthread_mutex_lock(&g_press.m);
	bool ok = !g_press.stop && !press_has_locked(job->key) && g_press.nq < PRESS_QUEUE;
	if (ok) {
		struct press_slot *s = &g_press.queue[g_press.nq++];
		s->used = true;
		s->job = *job;
		s->job.spine = spine;
		s->gen = g_press.gen;
		const char *q = job->lk.query ? job->lk.query : "";
		const char *p = job->lk.preedit ? job->lk.preedit : "";
		if (q != job->query) {
			snprintf(s->job.query, sizeof s->job.query, "%s", q);
		}
		if (p != job->preedit) {
			snprintf(s->job.preedit, sizeof s->job.preedit, "%s", p);
		}
		press_fix_strings(&s->job);
		pthread_cond_signal(&g_press.go);
	}
	pthread_mutex_unlock(&g_press.m);
	return ok;
}

static cairo_surface_t *press_take_locked(int i, struct desk_press_still *out)
{
	cairo_surface_t *pic = g_press.ready[i].pic;
	if (out) {
		*out = g_press.ready[i].job;
		press_fix_strings(out);
	}
	memset(&g_press.ready[i], 0, sizeof g_press.ready[i]);
	return pic;
}

cairo_surface_t *desk_press_take(struct desk_press_still *out)
{
	if (desk_press_fd() < 0) {
		return NULL;
	}
	uint64_t n;
	while (read(g_press.fd, &n, sizeof n) > 0) {
	}
	pthread_mutex_lock(&g_press.m);
	cairo_surface_t *pic = NULL;
	for (int i = 0; i < PRESS_DONE && !pic; i++) {
		if (g_press.ready[i].used) {
			pic = press_take_locked(i, out);
		}
	}
	pthread_mutex_unlock(&g_press.m);
	return pic;
}

cairo_surface_t *desk_press_wait(uint64_t key, struct desk_press_still *out)
{
	if (desk_press_fd() < 0) {
		return NULL;
	}
	pthread_mutex_lock(&g_press.m);
	for (int i = 0; i < g_press.nq; i++) {
		if (g_press.queue[i].job.key == key) {
			/* not started: quicker drawn by the one who wants it */
			memmove(&g_press.queue[i], &g_press.queue[i + 1],
				(size_t)(g_press.nq - i - 1) * sizeof g_press.queue[0]);
			g_press.nq--;
			memset(&g_press.queue[g_press.nq], 0, sizeof g_press.queue[0]);
			pthread_mutex_unlock(&g_press.m);
			return NULL;
		}
	}
	/* rr/perf2: waited for a few milliseconds at most. On a machine busy
	 * with other things (an emulator, a build) the press's thread can be
	 * kept off the CPU for a long time, and the screen stood still with it
	 * -- 0.75 s, mid turn (2026-11-29). Not done by then, the caller draws
	 * it itself and what the press prints is let go of unused. */
	struct timespec until;
	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_nsec += 6 * 1000000L;
	if (until.tv_nsec >= 1000000000L) {
		until.tv_sec++;
		until.tv_nsec -= 1000000000L;
	}
	while (press_printing_locked(key)) {
		if (pthread_cond_timedwait(&g_press.done, &g_press.m, &until) == ETIMEDOUT) {
			pthread_mutex_unlock(&g_press.m);
			return NULL;
		}
	}
	cairo_surface_t *pic = NULL;
	for (int i = 0; i < PRESS_DONE && !pic; i++) {
		if (g_press.ready[i].used && g_press.ready[i].job.key == key) {
			pic = press_take_locked(i, out);
		}
	}
	pthread_mutex_unlock(&g_press.m);
	return pic;
}

void desk_press_forget(void)
{
	if (desk_press_fd() < 0) {
		return;
	}
	cairo_surface_t *gone[PRESS_DONE];
	int ngone = 0;
	pthread_mutex_lock(&g_press.m);
	/* the one being printed is let go of when it is done (press_main) */
	g_press.gen++;
	memset(g_press.queue, 0, sizeof g_press.queue);
	g_press.nq = 0;
	for (int i = 0; i < PRESS_DONE; i++) {
		if (g_press.ready[i].used && g_press.ready[i].pic) {
			gone[ngone++] = g_press.ready[i].pic;
		}
		memset(&g_press.ready[i], 0, sizeof g_press.ready[i]);
	}
	pthread_mutex_unlock(&g_press.m);
	for (int i = 0; i < ngone; i++) {
		cairo_surface_destroy(gone[i]);
	}
}

bool desk_press_job(void (*fn)(void *), void (*drop)(void *), void *arg)
{
	if (desk_press_fd() < 0) {
		return false;
	}
	pthread_mutex_lock(&g_press.m);
	bool ok = !g_press.stop && g_press.njobs < PRESS_JOBS;
	if (ok) {
		g_press.jobs[g_press.njobs].fn = fn;
		g_press.jobs[g_press.njobs].drop = drop;
		g_press.jobs[g_press.njobs].arg = arg;
		g_press.njobs++;
		pthread_cond_signal(&g_press.go);
	}
	pthread_mutex_unlock(&g_press.m);
	return ok;
}

bool desk_press_idle(void)
{
	if (desk_press_fd() < 0) {
		return true;
	}
	pthread_mutex_lock(&g_press.m);
	bool idle = !g_press.busy && !g_press.warming && !g_press.warm_w && g_press.nq == 0
		&& g_press.njobs == 0 && !g_press.jobbing;
	pthread_mutex_unlock(&g_press.m);
	return idle;
}

void desk_press_stop(void)
{
	/* started or not, it is not started after this */
	pthread_once(&g_press.once, press_start_none);
	if (!g_press.up) {
		return;
	}
	pthread_mutex_lock(&g_press.m);
	g_press.stop = true;
	pthread_cond_broadcast(&g_press.go);
	pthread_mutex_unlock(&g_press.m);
	/* what it is printing it finishes; nothing after */
	pthread_join(g_press.th, NULL);
	g_press.up = false;
	for (int i = 0; i < g_press.njobs; i++) {
		if (g_press.jobs[i].drop) {
			g_press.jobs[i].drop(g_press.jobs[i].arg);
		}
	}
	g_press.njobs = 0;
	g_press.nq = 0;
	g_press.warm_w = g_press.warm_h = 0;
	memset(g_press.queue, 0, sizeof g_press.queue);
	for (int i = 0; i < PRESS_DONE; i++) {
		if (g_press.ready[i].used && g_press.ready[i].pic) {
			cairo_surface_destroy(g_press.ready[i].pic);
		}
		memset(&g_press.ready[i], 0, sizeof g_press.ready[i]);
	}
	close(g_press.fd);
	g_press.fd = -1;
}

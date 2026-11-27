/* rr/shelf-perf: the book of every program, printed ahead on a thread of
 * its own (src/book-press.c). */
#ifndef DESK_BOOK_PRESS_H
#define DESK_BOOK_PRESS_H

#include <stdbool.h>
#include <stdint.h>
#include <cairo.h>

#include "desk.h"

/* A still of the book lying open (desk_draw_book_still), printed as the
 * compositor's sprite_picture would print it: its pixels bw by bh, the
 * corner of them x0, y0 of the overlay's pixels, fx, fy of those to a
 * pixel of the w by h screen; and the rest of what the sprite wants kept
 * with it, handed back as it was. */
struct desk_press_still {
	uint64_t key;
	int w, h;
	double fx, fy;
	int x0, y0, bw, bh;
	int x, y, dw, dh, ox, oy;
	struct desk_book_look lk;   /* its strings are the job's own, below */
	char query[256];
	char preedit[256];
};

/* The press's thread started, and the fd that is readable when it has a
 * still ready (desk_press_take); -1 when there is no thread. */
int desk_press_fd(void);
/* What taking the book down is drawn from (desk_book_warm_all) and what
 * it lies open on (desk_book_base_warm), for a w by h screen: printed
 * before any still waiting. */
void desk_press_warm(int w, int h);
/* A still to print: false when it is queued, printing or printed already,
 * or there is no room for it. lk's strings are copied. */
bool desk_press_still(const struct desk_press_still *job);
/* Queued, printing or printed and not yet taken. */
bool desk_press_has(uint64_t key);
/* One printed (its picture, a reference of the caller's own, and the job
 * as it was asked for); NULL when there is none. Drains the fd. */
cairo_surface_t *desk_press_take(struct desk_press_still *out);
/* The still for key, wanted now: printed, it is handed over; being
 * printed, it is waited for; only queued, it is taken off the queue and
 * NULL returned, for the caller to draw it itself. */
cairo_surface_t *desk_press_wait(uint64_t key, struct desk_press_still *out);
/* Every still queued and not yet started let go (the screen, the book is
 * another now). Those printed stay, for take to let go of. */
void desk_press_forget(void);
/* Something else to print on the press's thread, before any still: fn(arg)
 * is called there, and owns arg. False: no press, or no room (fn is not
 * called). */
bool desk_press_job(void (*fn)(void *), void *arg);
/* Nothing queued, nothing printing. */
bool desk_press_idle(void);

#endif

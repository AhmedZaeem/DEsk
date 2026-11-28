/* The night over the desk, and a storm outside the window. See storm.h.
 *
 * The same way of drawing as the stacks changing (wstrans.c): a shader in
 * the compositor's own GL context, inside a wlroots render pass, into the
 * next buffer of a little swapchain that a scene buffer shows as it is.
 * Drawn only while something moves -- the rain (or the snow) through the
 * open window (thirty times a second), a flash, a drop, the cord swinging -- or once a
 * second while a wet spot dries; at rest the last picture simply stays. */
#define _POSIX_C_SOURCE 200809L
#include "storm.h"

#include <GLES2/gl2.h>
#include <drm_fourcc.h>
#include <math.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>
#include <time.h>
#include <wayland-server-core.h>
#include <wlr/render/allocator.h>
#include <wlr/render/drm_format_set.h>
#include <wlr/render/gles2.h>
#include <wlr/render/swapchain.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/util/log.h>

#include "sound.h"
#include "storm_glsl.h"

#define DROPS 12
#define FLAKES 24      /* snow going past the open window (storm.glsl's u_flakes) */
#define CORD_X 0.30     /* the cord, across the screen as a share of its width */

/* the light it is drawn in (desk_storm_light): night, shade, lamp, window */
enum { LV_NIGHT, LV_SHADE, LV_LAMP = 4, LV_WIN = 7, LV_WINK = 10, LV_DAY, LV_SNOW, LV_PETALS,
	LV_PRESENT, LV_N };

/* Ronin Night's, as storm.glsl had them before there were themes */
static const struct desk_storm_light LIGHT_RONIN = {
	.shade = { 0.004f, 0.007f, 0.02f }, .lamp = { 0.05f, 0.03f, 0.012f },
	.window = { 0.55f, 0.68f, 1.0f }, .window_k = 1.0f,
};


struct drop {
	double at;          /* when it lands */
	float x, y, seed;
};

/* a flake going past the open window: across (heights, before its sway),
 * down, how fast, how big, how bright, and its sway's phase and pace */
struct flake {
	double x, y, v, r, a, ph, w;
};

struct desk_storm {
	struct wlr_renderer *renderer;
	struct wlr_swapchain *sc;
	struct wlr_scene_buffer *node;
	struct wlr_scene_output *so;
	struct wl_event_source *timer;
	void (*wake)(void *data);
	void *wake_data;
	int w, h;
	struct desk_storm_conf conf;

	bool open;              /* where the window is going */
	double open_t;          /* where it is, 0 .. 1 */
	double last;            /* the last tick */
	double pull, pull_v;    /* the cord: pulled down, springing back */
	double swing, swing_v;
	bool hover;

	double next_flash;      /* when the next one comes on its own */
	double flash_at;        /* when the last began; its pulses */
	double pulse_t[4], pulse_a[4], pulse_w[4];
	float bolt_near, bolt_across, bolt_seed;   /* this strike: how near, where across the sky */

	struct drop drop[DROPS];
	int ndrops;
	double next_drop;
	struct flake flake[FLAKES];
	bool flakes_set;

	int thunder;            /* thunder on its way (heard a moment after the flash) */
	double rain_set;        /* when it was last kept up, real time: a loop not set for a second stops */
	bool broken;            /* the shader would not build: nothing more is tried */
	double ox, oy, oscale;  /* where and how big it was laid, to see when that changes */
	int otransform;
	double rain_gain;       /* where its loudness has got to */

	double drawn_at;        /* when it was last drawn */
	bool dirty;
	unsigned rng;

	/* Red Ronin sound: the rain heard in layers (rain_heard) */
	int layer[6];           /* each layer's loop, while it plays (RL_*) */
	double wet, wet_to;     /* how hard it rains, 0 .. 1, and where it is going */
	double wet_next;        /* when it changes its mind, real time */
	double wet_at;          /* its last step, real time */
	bool wet_quick;         /* rain_sound was changed: there at once, not over half a minute */
	double rain_at;         /* the rain's last fade step, real time */
	double drip_next[3];    /* when each place under the eave next has a drop, real time */
	double leaf_next;       /* when the bamboo next sheds, real time */
	/* the light (desk_storm_light): what it is going to, what it was
	 * going from and since when, and what is shown now (LV_*) */
	struct desk_storm_light light;
	float lv[16], lv_from[16], lv_to[16];
	double lv_t0;
	bool lv_set, lv_moving;
	bool absent;            /* desk_storm_present(false): going, all of it */
};

static double real_now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static double frand(struct desk_storm *s)
{
	s->rng = s->rng * 1664525u + 1013904223u;
	return (s->rng >> 8) / 16777216.0;
}

/* ---- the program ---- */

struct prog {
	GLint id;
	GLint pos, size, time, open, flash, night, cord, drops, ndrops, bolt;
	GLint shade, lamp, win, day, props, flakes, nflakes;
};
/* two: the themes' (any light), and Ronin Night's as it was before there
 * were themes (storm.glsl's STORM_RONIN), used whenever the light is that
 * and nothing is going over, so its picture is the same to the bit */
static struct prog g_prog[2];

static GLuint compile(GLenum type, const char *head, const char *src)
{
	GLuint sh = glCreateShader(type);
	const char *srcs[2] = { head, src };
	glShaderSource(sh, 2, srcs, NULL);
	glCompileShader(sh);
	GLint ok = 0;
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[2048] = "";
		glGetShaderInfoLog(sh, sizeof log, NULL, log);
		wlr_log(WLR_ERROR, "storm: the shader does not compile: %s", log);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}

static struct prog *prog_get(bool ronin)
{
	struct prog *p = &g_prog[ronin ? 1 : 0];
	if (p->id != 0) {
		return p->id > 0 ? p : NULL;
	}
	p->id = -1;
	GLuint vs = compile(GL_VERTEX_SHADER, "",
		"attribute vec2 pos;\nvoid main() { gl_Position = vec4(pos, 0.0, 1.0); }\n");
	GLuint fs = compile(GL_FRAGMENT_SHADER, ronin ? "#define STORM_RONIN 1\n" : "", STORM_GLSL);
	if (!vs || !fs) {
		return NULL;
	}
	GLuint id = glCreateProgram();
	glAttachShader(id, vs);
	glAttachShader(id, fs);
	glLinkProgram(id);
	glDeleteShader(vs);
	glDeleteShader(fs);
	GLint ok = 0;
	glGetProgramiv(id, GL_LINK_STATUS, &ok);
	if (!ok) {
		wlr_log(WLR_ERROR, "storm: the shader does not link");
		glDeleteProgram(id);
		return NULL;
	}
	p->id = (GLint)id;
	p->pos = glGetAttribLocation(id, "pos");
	p->size = glGetUniformLocation(id, "u_size");
	p->time = glGetUniformLocation(id, "u_time");
	p->open = glGetUniformLocation(id, "u_open");
	p->flash = glGetUniformLocation(id, "u_flash");
	p->night = glGetUniformLocation(id, "u_night");
	p->cord = glGetUniformLocation(id, "u_cord");
	p->drops = glGetUniformLocation(id, "u_drops");
	p->ndrops = glGetUniformLocation(id, "u_ndrops");
	p->bolt = glGetUniformLocation(id, "u_bolt");
	p->shade = glGetUniformLocation(id, "u_shade");
	p->lamp = glGetUniformLocation(id, "u_lamp");
	p->win = glGetUniformLocation(id, "u_win");
	p->day = glGetUniformLocation(id, "u_day");
	p->props = glGetUniformLocation(id, "u_props");
	p->flakes = glGetUniformLocation(id, "u_flakes");
	p->nflakes = glGetUniformLocation(id, "u_nflakes");
	return p;
}

/* ---- lightning ---- */

static double flash_now(const struct desk_storm *s, double now)
{
	double t = now - s->flash_at, f = 0.0;
	if (s->flash_at <= 0.0 || t < 0.0 || t > 2.0) {
		return 0.0;
	}
	for (int k = 0; k < 4; k++) {
		/* each flicker comes up over a few frames and dies away over a
		 * quarter of a second: a light outside, not the screen blinking */
		double u = t - s->pulse_t[k];
		if (u < 0.0 || s->pulse_a[k] <= 0.0) {
			continue;
		}
		double up = u < 0.045 ? u / 0.045 : 1.0;
		up = up * up * (3.0 - 2.0 * up);
		f += s->pulse_a[k] * up * exp(-fmax(u - 0.045, 0.0) / s->pulse_w[k]);
	}
	return fmin(f, 1.0);
}

void desk_storm_flash(struct desk_storm *s, double now)
{
	/* one at a time, till the last has quite gone: a new one over it would
	 * cut it off, or throw its light from somewhere else all at once */
	if (!s || s->flash_at > 0.0) {
		return;
	}
	s->flash_at = now;
	/* far off, behind the paper of the window: one flash, sometimes a
	 * second fainter one after it */
	int n = frand(s) < 0.45 ? 2 : 1;
	double t = 0.0;
	for (int k = 0; k < 4; k++) {
		s->pulse_t[k] = t;
		s->pulse_a[k] = k < n ? (k == 0 ? 0.7 + 0.3 * frand(s) : 0.35 + 0.3 * frand(s)) : 0.0;
		s->pulse_w[k] = 0.18 + 0.12 * frand(s);
		t += 0.16 + 0.14 * frand(s);
	}
	/* how far off it struck, and where across the sky: the light, its
	 * shadows and the thunder all go by it */
	double dist = frand(s);
	static const char *force;   /* DESK_STORM_NEAR, for trying it: 0 far .. 1 overhead */
	static bool looked;
	if (!looked) {
		looked = true;
		force = getenv("DESK_STORM_NEAR");
	}
	if (force && *force) {
		dist = 1.0 - fmin(fmax(atof(force), 0.0), 1.0);
	}
	s->bolt_near = (float)(1.0 - dist);
	s->bolt_across = (float)(frand(s) * 2.0 - 1.0);
	s->bolt_seed = (float)frand(s);
	/* near, it is brighter and comes on harder */
	for (int k = 0; k < 4; k++) {
		s->pulse_a[k] *= 0.6 + 0.4 * (1.0 - dist);
	}
	/* Red Ronin sound: heard as far off as it is -- overhead, the crack
	 * and the clap almost with the flash and then the roll; some way off,
	 * a muffled crack; beyond the hills only the rumble, seconds later */
	double delay = 0.12 + 6.5 * pow(dist, 1.4);
	double gain = 1.0 - 0.4 * dist;
	double rate = 1.0 - 0.15 * dist;
	enum desk_sound th = dist < 0.3 ? DESK_SND_THUNDER_NEAR
		: dist < 0.68 ? DESK_SND_THUNDER : DESK_SND_THUNDER_FAR;
	/* heard only through the open window: shut, the storm is seen, not heard */
	if (s->thunder) {
		desk_sound_cancel(s->thunder);   /* (the last one's, if it has not begun) */
	}
	s->thunder = 0;
	if (s->open) {
		s->thunder = desk_sound_play_in(th, (CORD_X * 2.0 - 1.0) * 0.3 + 0.16, gain, rate, delay);
	}
	s->dirty = true;
}

/* ---- the rain heard (Red Ronin sound) ----
 *
 * Not one loop but six, each a different length (sfx.c), so that together
 * they never come round the same: the beds -- a drizzle, steady rain, a
 * downpour -- crossfaded by how hard it is raining, and what it falls on --
 * the kawara overhead, the engawa's boards, the bamboo in the garden --
 * over them, each where it is. Not looped at all, and played as they fall:
 * the drops off the eave, three places each with its own, as often as the
 * rain feeds them, and the bamboo shedding now and then. How hard it rains
 * wanders by itself: it picks where to go, gets there over half a minute
 * or so, and stays a while. All of it only through the open window, faded
 * in and out with it (rain_gain). */

enum { RL_DRIZZLE, RL_STEADY, RL_DOWNPOUR, RL_ROOF, RL_ENGAWA, RL_BAMBOO, RL_N };
#define DRIPS 3
_Static_assert(RL_N == sizeof ((struct desk_storm *)0)->layer / sizeof(int), "a handle a layer");
_Static_assert(DRIPS == sizeof ((struct desk_storm *)0)->drip_next / sizeof(double), "a time a drip");

static const enum desk_sound RL_SOUND[RL_N] = { DESK_SND_RAIN_DRIZZLE, DESK_SND_RAIN,
	DESK_SND_RAIN_DOWNPOUR, DESK_SND_RAIN_ROOF, DESK_SND_RAIN_ENGAWA, DESK_SND_RAIN_BAMBOO };
/* the beds through the window, the roof over all of it, the boards off to
 * one side of the window and the grove to the other */
static const double RL_PAN[RL_N] = { 0.16, 0.16, 0.16, 0.0, 0.34, -0.14 };

double desk_storm_wet(const struct desk_storm *s)
{
	return s ? s->wet : 0.0;
}

/* how loud each layer is, against the rain as a whole, wet as it is */
static void rain_weights(int mode, double wet, double g[RL_N])
{
	/* the beds each strongest at its own wetness, two at a time, their
	 * powers summing to one (two noises crossfaded) */
	static const double at_[3] = { 0.0, 0.5, 1.0 };
	for (int k = 0; k < 3; k++) {
		g[k] = sqrt(fmax(0.0, 1.0 - fabs(wet - at_[k]) / 0.5));
	}
	g[RL_ROOF] = 0.45 + 0.4 * wet;
	g[RL_ENGAWA] = 0.15 + 0.7 * wet;   /* blown in under the eave only when it is heavy */
	g[RL_BAMBOO] = 0.5 + 0.25 * wet;
	if (mode == DESK_RAIN_ROOF || mode == DESK_RAIN_BAMBOO) {
		for (int k = 0; k < 3; k++) {
			g[k] *= 0.45;
		}
		bool roof = mode == DESK_RAIN_ROOF;
		g[RL_ROOF] *= roof ? 1.6 : 0.25;
		g[RL_BAMBOO] *= roof ? 0.25 : 1.7;
		g[RL_ENGAWA] *= roof ? 0.5 : 0.4;
	}
}

/* where the wetness goes next, and for how long it stays there */
static void wet_pick(struct desk_storm *s, double rt)
{
	double to, hold;
	switch (s->conf.rain_sound) {
	case DESK_RAIN_DRIZZLE:
		to = 0.04 + 0.12 * frand(s);
		hold = 20.0 + 30.0 * frand(s);
		break;
	case DESK_RAIN_STEADY:
		to = 0.42 + 0.16 * frand(s);
		hold = 20.0 + 30.0 * frand(s);
		break;
	case DESK_RAIN_DOWNPOUR:
		to = 0.86 + 0.12 * frand(s);
		hold = 20.0 + 30.0 * frand(s);
		break;
	default: {
		/* a storm: steady mostly, easing off to a drizzle now and then,
		 * and now and then coming down hard */
		double u = frand(s);
		to = u < 0.25 ? 0.03 + 0.2 * frand(s) : u < 0.7 ? 0.35 + 0.3 * frand(s) : 0.7 + 0.3 * frand(s);
		hold = 40.0 + 90.0 * frand(s);
		break;
	}
	}
	s->wet_to = to;
	s->wet_next = rt + (s->conf.test ? hold / 8.0 : hold);
}

static void wet_step(struct desk_storm *s, double rt)
{
	static const char *force;   /* DESK_RAIN_WET, for trying it: 0 drizzle .. 1 downpour */
	static bool looked;
	if (!looked) {
		looked = true;
		force = getenv("DESK_RAIN_WET");
	}
	if (force && *force) {
		s->wet = s->wet_to = fmin(fmax(atof(force), 0.0), 1.0);
		s->wet_at = rt;
		return;
	}
	if (s->wet_at <= 0.0) {
		s->wet = 0.45;
		s->wet_at = rt;
		wet_pick(s, rt);
	}
	if (rt >= s->wet_next) {
		wet_pick(s, rt);
	}
	double dt = fmin(fmax(rt - s->wet_at, 0.0), 600.0);
	double tau = s->wet_quick ? 1.5 : s->conf.test ? 3.0 : 25.0;
	s->wet += (s->wet_to - s->wet) * (1.0 - exp(-dt / tau));
	s->wet_quick = s->wet_quick && fabs(s->wet_to - s->wet) > 0.02;
	s->wet_at = rt;
}

/* the loops kept going at their loudness, started and stopped as they come
 * and go; the drops off the eave and the bamboo's let fall. True while any
 * of it plays. */
static bool rain_heard(struct desk_storm *s, double rt, bool falling)
{
	wet_step(s, rt);
	double g[RL_N];
	rain_weights(s->conf.rain_sound, s->wet, g);
	/* not kept up for a second (the screen was dark, the loop stalled):
	 * they have stopped by themselves, so they are started again */
	bool stalled = rt - s->rain_set > 0.9;
	bool any = false;
	for (int k = 0; k < RL_N; k++) {
		double gain = s->rain_gain * g[k];
		if (s->layer[k] && stalled) {
			desk_sound_stop(s->layer[k], 0.0);
			s->layer[k] = 0;
		}
		if (gain > (s->layer[k] ? 0.003 : 0.006)) {
			if (!s->layer[k]) {
				s->layer[k] = desk_sound_loop(RL_SOUND[k], RL_PAN[k], gain);
			} else {
				/* (a loop not set for a second stops; one whose voice was
				 * taken for another sound is started again) */
				if (!desk_sound_set(s->layer[k], RL_PAN[k], gain)) {
					s->layer[k] = desk_sound_loop(RL_SOUND[k], RL_PAN[k], gain);
				}
			}
		} else if (s->layer[k]) {
			desk_sound_stop(s->layer[k], 0.3);
			s->layer[k] = 0;
		}
		any = any || s->layer[k];
	}
	if (any) {
		s->rain_set = rt;
	}
	/* off the eave: into the puddle by the step, into the stone basin, and
	 * onto the stepping stone, each as often as the gutter feeds it */
	static const double base[DRIPS] = { 1.3, 1.9, 2.7 };
	static const double pan[DRIPS] = { -0.3, 0.06, 0.42 };
	static const double rate[DRIPS] = { 1.0, 0.86, 1.04 };
	for (int k = 0; k < DRIPS; k++) {
		if (!falling) {
			s->drip_next[k] = 0.0;
		} else if (s->drip_next[k] <= 0.0) {
			s->drip_next[k] = rt + base[k] * (0.5 + frand(s));
		} else if (rt >= s->drip_next[k]) {
			enum desk_sound d = k == 2 ? DESK_SND_RAIN_DRIP_HARD : DESK_SND_RAIN_DRIP;
			desk_sound_play(d, pan[k], s->rain_gain * (0.55 + 0.45 * s->wet) * (k == 2 ? 0.8 : 1.0),
				rate[k]);
			/* now and then a second hard on the first, as a drop splits */
			s->drip_next[k] = rt + (frand(s) < 0.12 ? 0.12 + 0.2 * frand(s)
				: base[k] * (1.6 - s->wet) * (0.7 + 0.6 * frand(s)));
		}
	}
	/* the bamboo, shedding what its leaves held */
	if (!falling) {
		s->leaf_next = 0.0;
	} else if (s->leaf_next <= 0.0) {
		s->leaf_next = rt + (4.0 + 8.0 * frand(s)) / fmax(g[RL_BAMBOO], 0.2);
	} else if (rt >= s->leaf_next) {
		desk_sound_play(DESK_SND_RAIN_LEAF, RL_PAN[RL_BAMBOO] - 0.1 + 0.2 * frand(s),
			s->rain_gain * g[RL_BAMBOO], 0.0);
		s->leaf_next = 0.0;
	}
	return any;
}

/* the soonest the rain wants to be seen to (a drop due), on the clock of now */
static double rain_next(const struct desk_storm *s, double now, double rt)
{
	double next = now + 3600.0;
	for (int k = 0; k < DRIPS; k++) {
		if (s->drip_next[k] > 0.0) {
			next = fmin(next, now + fmax(s->drip_next[k] - rt, 0.0));
		}
	}
	if (s->leaf_next > 0.0) {
		next = fmin(next, now + fmax(s->leaf_next - rt, 0.0));
	}
	return next;
}

/* ---- snow past the open window (a theme with snow: Yuki) ----
 *
 * Few and slow, in three depths: the far ones small and faint, the near
 * ones bigger and softer. They fall only while the window is open (the
 * shader draws them only there, and only then is it drawn every frame);
 * one gone below the light comes in again at its top, somewhere else. */
static void flake_new(struct desk_storm *s, struct flake *f, bool anywhere)
{
	double a = (double)s->w / s->h;
	double depth = frand(s);                       /* 0 far .. 1 near */
	f->x = a * 0.58 - 0.55 + 0.62 * frand(s);      /* (the open half, and a little over) */
	f->y = anywhere ? 0.70 * frand(s) : -0.02 - 0.05 * frand(s);
	f->v = 0.035 + 0.06 * depth + 0.01 * frand(s);  /* heights a second */
	f->r = 0.0028 + 0.0060 * depth * depth;
	f->a = 0.85 - 0.35 * depth;
	f->ph = 6.2831853 * frand(s);
	f->w = 0.5 + 0.6 * frand(s);
}

static void flakes_step(struct desk_storm *s, double dt)
{
	if (s->light.snow <= 0.0f || s->open_t <= 0.0) {
		s->flakes_set = false;   /* (laid afresh next time) */
		return;
	}
	if (!s->flakes_set) {
		for (int i = 0; i < FLAKES; i++) {
			flake_new(s, &s->flake[i], true);
		}
		s->flakes_set = true;
	}
	for (int i = 0; i < FLAKES; i++) {
		struct flake *f = &s->flake[i];
		f->y += f->v * dt;
		if (f->y > 0.70) {
			flake_new(s, f, false);
		}
	}
}

/* ---- drops ---- */

static void drops_spawn(struct desk_storm *s, double now)
{
	double a = (double)s->w / s->h;
	int n = 1 + (int)(frand(s) * 2.5);
	for (int k = 0; k < n; k++) {
		/* the oldest gives way */
		if (s->ndrops == DROPS) {
			memmove(&s->drop[0], &s->drop[1], (DROPS - 1) * sizeof s->drop[0]);
			s->ndrops--;
		}
		int i = s->ndrops++;
		/* on the open half of the window's light, not far from the wall */
		double v = 0.12 + 0.6 * frand(s);
		double hw = 0.34 + (0.52 - 0.34) * v;
		double u = 0.05 + 0.4 * frand(s);
		s->drop[i].x = (float)(a * 0.58 - hw + 2.0 * hw * u);
		s->drop[i].y = (float)(v * 0.66);
		s->drop[i].seed = (float)frand(s);
		s->drop[i].at = now + 0.3 + 0.25 * k + 0.2 * frand(s);
	}
	s->dirty = true;
}

static void drops_age(struct desk_storm *s, double now)
{
	int j = 0;
	for (int i = 0; i < s->ndrops; i++) {
		if (now - s->drop[i].at < 30.0) {
			s->drop[j++] = s->drop[i];
		}
	}
	if (j != s->ndrops) {
		s->dirty = true;
	}
	s->ndrops = j;
}

/* ---- drawing ---- */

/* the light as it is now, Ronin Night's to the bit, with nothing of a
 * theme's in it (storm.glsl's STORM_RONIN) */
static bool light_is_ronin(const struct desk_storm *s)
{
	const struct desk_storm_light *r = &LIGHT_RONIN;
	for (int i = 0; i < 3; i++) {
		if (s->lv[LV_SHADE + i] != r->shade[i] || s->lv[LV_LAMP + i] != r->lamp[i]
			|| s->lv[LV_WIN + i] != r->window[i]) {
			return false;
		}
	}
	return s->lv[LV_WINK] == r->window_k && s->lv[LV_DAY] == 0.0f && s->lv[LV_SNOW] == 0.0f
		&& s->lv[LV_PETALS] == 0.0f && s->lv[LV_PRESENT] == 1.0f;
}

static bool draw(struct desk_storm *s, double now)
{
	struct prog *p;
	struct wlr_buffer *buf = wlr_swapchain_acquire(s->sc, NULL);
	if (!buf) {
		return false;
	}
	struct wlr_render_pass *pass = wlr_renderer_begin_buffer_pass(s->renderer, buf, NULL);
	if (!pass) {
		wlr_buffer_unlock(buf);
		return false;
	}
	p = prog_get(light_is_ronin(s));
	if (!p) {
		s->broken = true;
	}
	if (p) {
		static const GLfloat tri[] = { -1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f };
		GLfloat d[DROPS * 4];
		for (int i = 0; i < s->ndrops; i++) {
			d[i * 4 + 0] = s->drop[i].x;
			d[i * 4 + 1] = s->drop[i].y;
			d[i * 4 + 2] = (GLfloat)(now - s->drop[i].at);
			d[i * 4 + 3] = s->drop[i].seed;
		}
		glViewport(0, 0, s->w, s->h);
		glDisable(GL_BLEND);
		glDisable(GL_SCISSOR_TEST);
		glUseProgram((GLuint)p->id);
		glUniform2f(p->size, (GLfloat)s->w, (GLfloat)s->h);
		glUniform1f(p->time, (GLfloat)fmod(now, 3600.0));
		glUniform1f(p->open, (GLfloat)s->open_t);
		glUniform1f(p->flash, (GLfloat)flash_now(s, now));
		glUniform1f(p->night, s->lv[LV_NIGHT]);
		glUniform3f(p->shade, s->lv[LV_SHADE], s->lv[LV_SHADE + 1], s->lv[LV_SHADE + 2]);
		glUniform3f(p->lamp, s->lv[LV_LAMP], s->lv[LV_LAMP + 1], s->lv[LV_LAMP + 2]);
		glUniform4f(p->win, s->lv[LV_WIN], s->lv[LV_WIN + 1], s->lv[LV_WIN + 2], s->lv[LV_WINK]);
		glUniform1f(p->day, s->lv[LV_DAY]);
		glUniform3f(p->props, s->lv[LV_SNOW], s->lv[LV_PETALS], s->lv[LV_PRESENT]);
		glUniform4f(p->cord, (GLfloat)(CORD_X * s->w / s->h), (GLfloat)s->pull,
			(GLfloat)s->swing, s->hover ? 1.0f : 0.0f);
		if (s->ndrops > 0) {
			glUniform4fv(p->drops, s->ndrops, d);
		}
		glUniform1i(p->ndrops, s->ndrops);
		glUniform4f(p->bolt, s->bolt_near, s->bolt_across, s->bolt_seed, 0.0f);
		/* the snow past the open window (none drawn without snow, or shut) */
		int nf = s->lv[LV_SNOW] > 0.0f && s->open_t > 0.0 && s->flakes_set ? FLAKES : 0;
		if (nf > 0 && p->flakes >= 0) {
			GLfloat fv[FLAKES * 4];
			for (int i = 0; i < nf; i++) {
				const struct flake *f = &s->flake[i];
				fv[i * 4 + 0] = (GLfloat)(f->x + 0.010 * sin(f->ph + now * f->w));
				fv[i * 4 + 1] = (GLfloat)f->y;
				fv[i * 4 + 2] = (GLfloat)f->r;
				fv[i * 4 + 3] = (GLfloat)f->a;
			}
			glUniform4fv(p->flakes, nf, fv);
		}
		glUniform1i(p->nflakes, nf);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glVertexAttribPointer((GLuint)p->pos, 2, GL_FLOAT, GL_FALSE, 0, tri);
		glEnableVertexAttribArray((GLuint)p->pos);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glDisableVertexAttribArray((GLuint)p->pos);
		glUseProgram(0);
	}
	bool ok = wlr_render_pass_submit(pass) && p;
	if (ok) {
		wlr_scene_buffer_set_buffer(s->node, buf);
		s->drawn_at = now;
		s->dirty = false;
	}
	wlr_buffer_unlock(buf);
	return ok;
}

/* ---- the clock it keeps ---- */

static int timer_fired(void *data)
{
	struct desk_storm *s = data;
	if (s->wake) {
		s->wake(s->wake_data);
	}
	return 0;
}

static void arm(struct desk_storm *s, double now, double when)
{
	if (!s->timer) {
		return;
	}
	double in = when - now;
	int ms = in <= 0.0 ? 1 : in > 3600.0 ? 3600000 : (int)ceil(in * 1000.0);
	wl_event_source_timer_update(s->timer, ms);
}

static bool passes_through(struct wlr_scene_buffer *b, double *sx, double *sy)
{
	(void)b;
	(void)sx;
	(void)sy;
	return false;
}

struct desk_storm *desk_storm_create(struct wlr_renderer *renderer,
	struct wlr_allocator *allocator, struct wlr_scene_output *so,
	struct wlr_scene_tree *parent, struct wl_event_loop *loop,
	void (*wake)(void *data), void *data)
{
	if (!renderer || !allocator || !so || !wlr_renderer_is_gles2(renderer)) {
		return NULL;
	}
	struct wlr_output *out = so->output;
	if (out->width < 64 || out->height < 64) {
		return NULL;
	}
	struct desk_storm *s = calloc(1, sizeof *s);
	if (!s) {
		return NULL;
	}
	s->renderer = renderer;
	s->so = so;
	s->w = out->width;
	s->h = out->height;
	s->wake = wake;
	s->wake_data = data;
	s->rng = 0x9E3779B9u ^ (unsigned)(uintptr_t)s;
	s->conf = (struct desk_storm_conf){ .lightning = true, .night = 0.6, .rain_gain = 0.6 };
	s->light = LIGHT_RONIN;
	/* ARGB with the output's own buffers' modifiers (the GPU renders to
	 * those), else the allocator's own choice */
	uint64_t mods[64], invalid = DRM_FORMAT_MOD_INVALID;
	struct wlr_drm_format fmt = { .format = DRM_FORMAT_ARGB8888, .len = 1, .capacity = 1,
		.modifiers = &invalid };
	if (out->swapchain && out->swapchain->format.len > 0) {
		size_t n = out->swapchain->format.len < 64 ? out->swapchain->format.len : 64;
		memcpy(mods, out->swapchain->format.modifiers, n * sizeof *mods);
		fmt.len = fmt.capacity = n;
		fmt.modifiers = mods;
	}
	s->sc = wlr_swapchain_create(allocator, s->w, s->h, &fmt);
	s->node = s->sc ? wlr_scene_buffer_create(parent, NULL) : NULL;
	if (!s->node) {
		wlr_swapchain_destroy(s->sc);
		free(s);
		return NULL;
	}
	int lw, lh;
	wlr_output_effective_resolution(out, &lw, &lh);
	wlr_scene_node_set_position(&s->node->node, so->x, so->y);
	wlr_scene_buffer_set_dest_size(s->node, lw, lh);
	wlr_scene_buffer_set_transform(s->node, out->transform);
	s->node->point_accepts_input = passes_through;
	s->ox = so->x;
	s->oy = so->y;
	s->oscale = out->scale;
	s->otransform = out->transform;
	if (loop) {
		s->timer = wl_event_loop_add_timer(loop, timer_fired, s);
	}
	s->dirty = true;
	return s;
}

void desk_storm_lost(struct desk_storm *s)
{
	if (s) {
		s->so = NULL;
	}
}

void desk_storm_destroy(struct desk_storm *s)
{
	if (!s) {
		return;
	}
	for (int k = 0; k < RL_N; k++) {
		if (s->layer[k]) {
			desk_sound_stop(s->layer[k], 0.4);
		}
	}
	if (s->thunder) {
		desk_sound_cancel(s->thunder);
		desk_sound_stop(s->thunder, 0.3);
	}
	if (s->timer) {
		wl_event_source_remove(s->timer);
	}
	wlr_scene_node_destroy(&s->node->node);
	wlr_swapchain_destroy(s->sc);
	free(s);
}

struct wlr_output *desk_storm_output(const struct desk_storm *s)
{
	return s && s->so ? s->so->output : NULL;
}

bool desk_storm_stale(const struct desk_storm *s)
{
	if (!s || !s->so) {
		return true;
	}
	struct wlr_output *o = s->so->output;
	return o->width != s->w || o->height != s->h || o->scale != s->oscale
		|| (int)o->transform != s->otransform || s->so->x != s->ox || s->so->y != s->oy;
}

/* ---- the theme's light, and the night's darkness, going over ---- */
static void light_goal(const struct desk_storm *s, float g[LV_N])
{
	const struct desk_storm_light *l = &s->light;
	g[LV_NIGHT] = (float)s->conf.night;
	for (int i = 0; i < 3; i++) {
		g[LV_SHADE + i] = l->shade[i];
		g[LV_LAMP + i] = l->lamp[i];
		g[LV_WIN + i] = l->window[i];
	}
	g[LV_WINK] = l->window_k;
	g[LV_DAY] = l->day;
	g[LV_SNOW] = l->snow;
	g[LV_PETALS] = l->petals;
	g[LV_PRESENT] = s->absent ? 0.0f : 1.0f;
}

/* Where the light has got to now; true while it is still going. One curve
 * for all of it (the colour, the strength, the night, the props fading in
 * or out), so nothing in it runs ahead of the rest. */
static bool light_step(struct desk_storm *s, double now)
{
	float g[LV_N];
	light_goal(s, g);
	if (!s->lv_set) {
		/* as it is from the first, but come in, not there all at once */
		memcpy(s->lv, g, sizeof g);
		memcpy(s->lv_from, g, sizeof g);
		memcpy(s->lv_to, g, sizeof g);
		s->lv[LV_PRESENT] = s->lv_from[LV_PRESENT] = 0.0f;
		s->lv_set = true;
		s->lv_moving = true;
		s->lv_t0 = now;
	}
	if (memcmp(g, s->lv_to, sizeof g) != 0) {
		memcpy(s->lv_from, s->lv, sizeof g);   /* from where it is, if it was going elsewhere */
		memcpy(s->lv_to, g, sizeof g);
		s->lv_t0 = now;
		s->lv_moving = true;
	}
	if (!s->lv_moving) {
		return false;
	}
	double t = (now - s->lv_t0) / DESK_STORM_LIGHT_S;
	t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
	float k = (float)(0.5 - 0.5 * cos(3.14159265358979 * t));
	for (int i = 0; i < LV_N; i++) {
		s->lv[i] = s->lv_from[i] + (s->lv_to[i] - s->lv_from[i]) * k;
	}
	s->dirty = true;
	s->lv_moving = t < 1.0;
	if (!s->lv_moving) {
		memcpy(s->lv, s->lv_to, sizeof s->lv);   /* (there to the bit: the shader knows Ronin Night's) */
	}
	return s->lv_moving;
}

void desk_storm_light(struct desk_storm *s, const struct desk_storm_light *l)
{
	if (s && l) {
		s->light = *l;
	}
}

void desk_storm_present(struct desk_storm *s, bool on)
{
	if (s) {
		s->absent = !on;
	}
}

bool desk_storm_light_moving(const struct desk_storm *s)
{
	return s && s->lv_moving;
}

void desk_storm_configure(struct desk_storm *s, const struct desk_storm_conf *conf)
{
	if (!s || !conf) {
		return;
	}
	/* field by field: the struct has padding after its bools, and one built
	 * on the stack each frame has whatever was there in it -- compared whole,
	 * it differed every frame, and the overlay was drawn again every frame
	 * and the next lightning chosen afresh (so never came) */
	const struct desk_storm_conf *c = &s->conf;
	if (c->lightning != conf->lightning || c->night != conf->night
		|| c->rain_gain != conf->rain_gain || c->test != conf->test
		|| c->rain_sound != conf->rain_sound) {
		if (conf->rain_sound != c->rain_sound) {
			s->wet_next = 0.0;   /* Red Ronin sound: chosen afresh, and gone to quickly */
			s->wet_quick = s->wet_at > 0.0;
		}
		s->conf = *conf;
		s->next_flash = 0.0;   /* chosen again */
		s->dirty = true;
	}
}

bool desk_storm_cord_hit(const struct desk_storm *s, double lx, double ly)
{
	if (!s || !s->so) {
		return false;
	}
	int lw, lh;
	wlr_output_effective_resolution(s->so->output, &lw, &lh);
	double x = (lx - s->so->x) / lh, y = (ly - s->so->y) / lh;
	double cx = CORD_X * lw / lh;
	double len = 0.15 + 0.03 * s->pull + 0.085;   /* the cord, its toggle and tassel */
	return y >= 0.0 && y <= len && fabs(x - cx - sin(s->swing) * y) < 0.018;
}

void desk_storm_hover(struct desk_storm *s, bool over)
{
	if (s && s->hover != over) {
		s->hover = over;
		s->dirty = true;
		if (s->wake) {
			s->wake(s->wake_data);
		}
	}
}

bool desk_storm_window_open(const struct desk_storm *s)
{
	return s && s->open;
}

void desk_storm_pull(struct desk_storm *s, double now)
{
	if (!s) {
		return;
	}
	s->open = !s->open;
	if (!s->open && s->thunder) {
		/* shut: thunder not yet heard is not heard, and what is rolling fades */
		desk_sound_cancel(s->thunder);
		desk_sound_stop(s->thunder, 0.35);
		s->thunder = 0;
	}
	s->pull_v = 2.6;
	s->swing_v += (frand(s) - 0.5) * 1.4;
	desk_sound_play(DESK_SND_KEY_PRESS, CORD_X * 2.0 - 1.0, 0.5, 0.8);
	/* the shoji on its runners for as long as it slides (two thirds of a
	 * second), let go of softly: the take is longer than that, and was
	 * heard to its end, stopping short (Red Ronin sound) */
	int slide = desk_sound_play_in(DESK_SND_SLIDE_WOOD_QUICK, 0.16, 0.7, 1.15, 0.12);
	desk_sound_stop_after(slide, 0.12 + 0.62, 0.2);
	s->next_drop = s->open ? now + 1.0 + 2.0 * frand(s) : 0.0;
	s->dirty = true;
	if (s->wake) {
		s->wake(s->wake_data);
	}
}

bool desk_storm_tick(struct desk_storm *s, double now, bool paused)
{
	if (!s || !s->so || s->broken) {
		return false;
	}
	double dt = s->last > 0.0 ? fmin(fmax(now - s->last, 0.0), 0.05) : 0.016;
	s->last = now;
	bool moving = false;

	/* the window sliding: two thirds of a second end to end */
	double to = s->open ? 1.0 : 0.0;
	if (fabs(s->open_t - to) > 1e-4) {
		double step = dt / 0.65;
		s->open_t = s->open_t < to ? fmin(s->open_t + step, to) : fmax(s->open_t - step, to);
		moving = true;
	}
	/* the cord: a spring back up, and a pendulum */
	s->pull_v += (-90.0 * s->pull - 9.0 * s->pull_v) * dt;
	s->pull += s->pull_v * dt;
	s->swing_v += (-26.0 * s->swing - 4.5 * s->swing_v) * dt;   /* settled in about two seconds */
	s->swing += s->swing_v * dt;
	if (fabs(s->pull) + fabs(s->pull_v) + fabs(s->swing) + fabs(s->swing_v) > 4e-3) {
		moving = true;
	} else {
		s->pull = s->pull_v = s->swing = s->swing_v = 0.0;
	}

	/* lightning on its own, somewhere between half a minute and a minute and a half */
	if (paused || !s->conf.lightning) {
		s->next_flash = 0.0;   /* chosen afresh when it may come */
	} else if (s->next_flash <= 0.0) {
		s->next_flash = now + (s->conf.test ? 3.0 + 4.0 * frand(s) : 25.0 + 65.0 * frand(s));
	}
	if (s->next_flash > 0.0 && now >= s->next_flash) {
		desk_storm_flash(s, now);
		s->next_flash = 0.0;
	}
	bool flashing = flash_now(s, now) > 0.002 || (s->flash_at > 0.0 && now - s->flash_at < 2.0);
	if (!flashing && s->flash_at > 0.0) {
		/* over: drawn once more, with none of it left */
		s->flash_at = 0.0;
		s->dirty = true;
	}

	/* drops, only through an open window */
	if (s->open && s->open_t > 0.5 && !paused) {
		if (s->next_drop <= 0.0) {
			s->next_drop = now + (s->conf.test ? 1.5 : 3.0) + (s->conf.test ? 2.0 : 8.0) * frand(s);
		}
		if (now >= s->next_drop) {
			drops_spawn(s, now);
			s->next_drop = 0.0;
		}
	} else {
		s->next_drop = 0.0;
	}
	drops_age(s, now);
	flakes_step(s, dt);
	bool splashing = false, drying = false;
	for (int i = 0; i < s->ndrops; i++) {
		double age = now - s->drop[i].at;
		splashing = splashing || age < 0.5;
		drying = true;
	}

	/* the rain heard through the open window, faded in and out -- by the
	 * real clock, as the window shut is not drawn often (Red Ronin sound);
	 * where it snows there is none to hear: snow falls without a sound (themes) */
	double want = !paused && s->open ? s->conf.rain_gain * s->open_t * (1.0 - s->light.snow) : 0.0;
	double rt = real_now();
	double rdt = s->rain_at > 0.0 ? fmin(fmax(rt - s->rain_at, 0.0), 0.25) : dt;
	s->rain_at = rt;
	s->rain_gain += (want - s->rain_gain) * (1.0 - exp(-rdt * 2.5));
	bool rain_on = rain_heard(s, rt, s->open && s->open_t > 0.5 && !paused && s->rain_gain > 0.02);
	bool rain_fading = rain_on && fabs(want - s->rain_gain) > 0.002;

	/* drawn: every frame while something moves or flashes, thirty times a
	 * second for the rain through the window, once a second while a spot dries */
	bool raining = s->open_t > 0.0 && !paused;
	bool lighting = light_step(s, now);   /* (the theme's light going over: every frame) */
	moving = moving || lighting;
	double period = moving || flashing || splashing ? 0.0 : raining ? 1.0 / 30.0 : drying ? 1.0 : -1.0;
	if (s->dirty || (period >= 0.0 && now - s->drawn_at >= period - 0.002)) {
		draw(s, now);
	}

	/* the next time anything happens with nobody asking: the rain's next
	 * picture by the timer, so the screens are not all asked for a frame
	 * every vblank for it */
	double next = s->next_flash > 0.0 ? s->next_flash : now + 3600.0;
	if (raining && !(moving || flashing || splashing) && s->drawn_at + 1.0 / 30.0 < next) {
		next = s->drawn_at + 1.0 / 30.0;
	}
	if (s->next_drop > 0.0 && s->next_drop < next) {
		next = s->next_drop;
	}
	if (rain_on && now + (rain_fading ? 0.04 : 0.5) < next) {
		next = now + (rain_fading ? 0.04 : 0.5);   /* the loops kept up, and faded smoothly */
	}
	next = fmin(next, rain_next(s, now, rt));
	if (drying && now + 1.0 < next) {
		next = now + 1.0;
	}
	arm(s, now, next);
	return moving || flashing || splashing;
}

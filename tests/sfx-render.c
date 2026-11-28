/* sfx-render [DIR] -- Red Ronin's sounds made, checked, and written out.
 *
 * Every variant of the storm's rain and thunder and of the post box's
 * chimes is made as the desk makes it (sfx.c desk_sfx_make) and checked:
 * nothing past full scale (peak under 0.99), no NaN or infinity, no DC
 * offset, a loudness that is neither silent nor shouting, a chime no
 * longer than it should be, and -- for the rain's loops -- no step where
 * the end runs into the start. With DIR, each is written there as a 48 kHz
 * mono WAV (<name>-<variant>.wav), for listening to and for
 * tests/redronin/sounds.sh's spectrograms. Exit status 1 if any check
 * failed (meson test 'sounds'). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sound.h"

struct want {
	enum desk_sound s;
	bool loop;
	double max_s;        /* longest it may be */
	double rms_lo, rms_hi;   /* dBFS, over the whole of it (a loop) or its loudest 50 ms */
};

static const struct want WANT[] = {
	{ DESK_SND_RAIN_DRIZZLE, true, 16.0, -36.0, -24.0 },
	{ DESK_SND_RAIN, true, 16.0, -31.0, -19.0 },
	{ DESK_SND_RAIN_DOWNPOUR, true, 16.0, -26.0, -14.0 },
	{ DESK_SND_RAIN_ROOF, true, 18.0, -38.0, -22.0 },
	{ DESK_SND_RAIN_ENGAWA, true, 18.0, -40.0, -24.0 },
	{ DESK_SND_RAIN_BAMBOO, true, 19.0, -35.0, -23.0 },
	{ DESK_SND_RAIN_DRIP, false, 0.6, -30.0, -8.0 },
	{ DESK_SND_RAIN_DRIP_HARD, false, 0.4, -32.0, -8.0 },
	{ DESK_SND_RAIN_LEAF, false, 0.5, -38.0, -8.0 },
	{ DESK_SND_THUNDER_NEAR, false, 7.5, -24.0, -6.0 },
	{ DESK_SND_THUNDER, false, 6.5, -26.0, -8.0 },
	{ DESK_SND_THUNDER_FAR, false, 6.5, -30.0, -12.0 },
	{ DESK_SND_FURIN, false, 1.5, -30.0, -12.0 },
	{ DESK_SND_RIN, false, 1.5, -30.0, -12.0 },
	{ DESK_SND_SHISHI, false, 1.5, -30.0, -12.0 },
	{ DESK_SND_KOTO, false, 1.5, -30.0, -12.0 },
	{ DESK_SND_MOKUGYO, false, 1.5, -30.0, -12.0 },
	{ DESK_SND_KANE, false, 4.0, -30.0, -12.0 },
	{ DESK_SND_SHAKUHACHI, false, 1.5, -30.0, -12.0 },
};

static void wav(const char *path, const float *x, int n)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		perror(path);
		return;
	}
	uint32_t data = (uint32_t)n * 2, riff = 36 + data, rate = DESK_SFX_RATE, bps = rate * 2;
	uint32_t sixteen = 16;
	uint16_t fmt = 1, ch = 1, bits = 16, align = 2;
	fwrite("RIFF", 1, 4, f);
	fwrite(&riff, 4, 1, f);
	fwrite("WAVEfmt ", 1, 8, f);
	fwrite(&sixteen, 4, 1, f);
	fwrite(&fmt, 2, 1, f);
	fwrite(&ch, 2, 1, f);
	fwrite(&rate, 4, 1, f);
	fwrite(&bps, 4, 1, f);
	fwrite(&align, 2, 1, f);
	fwrite(&bits, 2, 1, f);
	fwrite("data", 1, 4, f);
	fwrite(&data, 4, 1, f);
	for (int i = 0; i < n; i++) {
		double v = x[i] * 32767.0;
		int16_t q = (int16_t)(v > 32767.0 ? 32767 : (v < -32768.0 ? -32768 : lrint(v)));
		fwrite(&q, 2, 1, f);
	}
	fclose(f);
}

static double db(double v)
{
	return v > 1e-12 ? 20.0 * log10(v) : -240.0;
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : NULL;
	int fails = 0;
	printf("%-16s %2s %7s %7s %7s %8s %7s %s\n", "sound", "v", "secs", "peak", "rms", "dc", "make",
		"seam");
	for (size_t w = 0; w < sizeof WANT / sizeof WANT[0]; w++) {
		const struct want *q = &WANT[w];
		int nv = desk_sound_variants(q->s);
		if (nv < (q->loop ? 1 : 3)) {
			printf("FAIL %s: only %d variants\n", desk_sound_name(q->s), nv);
			fails++;
		}
		for (int v = 0; v < nv; v++) {
			struct timespec a, b;
			clock_gettime(CLOCK_MONOTONIC, &a);
			int n = 0;
			float *x = desk_sfx_make(q->s, v, &n);
			clock_gettime(CLOCK_MONOTONIC, &b);
			double ms = (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6;
			const char *name = desk_sound_name(q->s);
			if (!x || n < 2) {
				printf("FAIL %s-%d: nothing made\n", name, v);
				fails++;
				free(x);
				continue;
			}
			bool finite = true;
			double peak = 0.0, sum = 0.0, ss = 0.0, best = 0.0, win = 0.0;
			int wn = DESK_SFX_RATE / 20;
			for (int i = 0; i < n; i++) {
				double s = x[i];
				if (!isfinite(s)) {
					finite = false;
					break;
				}
				peak = fmax(peak, fabs(s));
				sum += s;
				ss += s * s;
				win += s * s;
				if (i >= wn) {
					win -= (double)x[i - wn] * x[i - wn];
				}
				best = fmax(best, win / wn);
			}
			double secs = (double)n / DESK_SFX_RATE, dc = sum / n;
			double rms = db(q->loop ? sqrt(ss / n) : sqrt(best));
			/* the seam: the step from the last sample into the first,
			 * against the steps inside it (a loop's last is made its first,
			 * so the mixer goes from the one before it into the second) */
			double seam = 0.0;
			if (q->loop && finite) {
				double steps = 0.0;
				for (int i = 1; i < n; i++) {
					steps += fabs((double)x[i] - x[i - 1]);
				}
				steps /= (n - 1);
				seam = fabs((double)x[1] - x[n - 2]) / (2.0 * fmax(steps, 1e-9));
			}
			char why[160] = "";
			if (!finite) {
				snprintf(why, sizeof why, "not a number in it");
			} else if (peak >= 0.99) {
				snprintf(why, sizeof why, "clips: peak %.3f", peak);
			} else if (fabs(dc) > 1e-3) {
				snprintf(why, sizeof why, "DC offset %.5f", dc);
			} else if (rms < q->rms_lo || rms > q->rms_hi) {
				snprintf(why, sizeof why, "loudness %.1f dB outside %.0f..%.0f", rms, q->rms_lo,
					q->rms_hi);
			} else if (secs > q->max_s + 1e-3) {
				snprintf(why, sizeof why, "%.2f s long, more than %.2f", secs, q->max_s);
			} else if (q->loop && x[0] != x[n - 1]) {
				snprintf(why, sizeof why, "the loop's last sample is not its first");
			} else if (q->loop && seam > 6.0) {
				snprintf(why, sizeof why, "a step at the seam %.1f times the usual", seam);
			}
			printf("%-16s %2d %7.2f %7.3f %7.1f %8.5f %6.0fms", name, v, secs, peak, rms, dc, ms);
			if (q->loop) {
				printf(" %.2fx", seam);
			}
			printf("\n");
			if (why[0]) {
				printf("FAIL %s-%d: %s\n", name, v, why);
				fails++;
			}
			if (dir) {
				char path[1024];
				snprintf(path, sizeof path, "%s/%s-%d.wav", dir, name, v);
				wav(path, x, n);
			}
			free(x);
		}
	}
	/* and every name finds its sound */
	for (int s = 0; s < DESK_SND_COUNT; s++) {
		if (desk_sound_find(desk_sound_name(s)) != s) {
			printf("FAIL: %s is not found by its name\n", desk_sound_name(s));
			fails++;
		}
	}
	printf("== %d failed\n", fails);
	return fails ? 1 : 0;
}

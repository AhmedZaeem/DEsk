/* SPDX-License-Identifier: MIT */
#ifndef DESK_PROF_SAMPLE_H
#define DESK_PROF_SAMPLE_H
/* DESK_PROFILE_SAMPLE=FILE: the calling thread sampled every millisecond of
 * its CPU time, the stacks written to FILE at exit (src/prof-sample.c) */
void desk_sample_start(void);
#endif

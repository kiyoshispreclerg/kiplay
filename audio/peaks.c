/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "peaks.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dec.h"

/* Buckets across the whole file: enough for any window width, small
 * enough to cache (2 KB). Decoding at 8 kHz keeps a song's scan at a
 * fraction of a second of one core. */
#define BUCKETS 1000
#define RATE 8000

int ka_peaks(const char *location)
{
    char err[128];
    ka_dec *d = ka_dec_open(location, RATE, err, sizeof err);
    if (!d)
        return 1;
    double duration = ka_dec_duration(d);
    if (duration <= 0) {
        ka_dec_close(d);
        return 1; /* no length, no bar (streams, some game music) */
    }
    double per_bucket = duration * RATE / BUCKETS;
    if (per_bucket < 1)
        per_bucket = 1;
    static uint8_t peak[BUCKETS], rms[BUCKETS];
    memset(peak, 0, sizeof peak);
    memset(rms, 0, sizeof rms);
    double sumsq = 0;
    long in_bucket = 0;
    int bucket = 0;
    int16_t buf[4096 * 2];
    long frames;
    while (bucket < BUCKETS && (frames = ka_dec_read(d, buf, 4096)) > 0) {
        for (long i = 0; i < frames && bucket < BUCKETS; i++) {
            int l = buf[2 * i], r = buf[2 * i + 1];
            int mono = (l + r) / 2;
            int a = mono < 0 ? -mono : mono;
            uint8_t p = (uint8_t)(a * 255 / 32768);
            if (p > peak[bucket])
                peak[bucket] = p;
            sumsq += (double)mono * mono;
            if (++in_bucket >= per_bucket) {
                double mean = sqrt(sumsq / (double)in_bucket);
                rms[bucket] = (uint8_t)(mean * 255 / 32768);
                bucket++;
                sumsq = 0;
                in_bucket = 0;
            }
        }
    }
    ka_dec_close(d);
    if (bucket < BUCKETS / 2)
        return 1; /* decoded far less than promised: not trustworthy */
    while (bucket < BUCKETS) {
        peak[bucket] = peak[bucket - 1];
        rms[bucket] = rms[bucket - 1];
        bucket++;
    }
    /* Relative to the file's own loudest moment: a quiet recording
     * still shows its shape. */
    int loudest = 1;
    for (int i = 0; i < BUCKETS; i++)
        if (peak[i] > loudest)
            loudest = peak[i];
    for (int i = 0; i < BUCKETS; i++) {
        peak[i] = (uint8_t)(peak[i] * 255 / loudest);
        rms[i] = (uint8_t)(rms[i] * 255 / loudest);
    }
    printf("peaks %d ", BUCKETS);
    for (int i = 0; i < BUCKETS; i++)
        printf("%02x%02x", peak[i], rms[i]);
    putchar('\n');
    return 0;
}

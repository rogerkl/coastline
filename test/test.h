/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* COASTLINE's unit tests: shared helpers. Host only: these may use double (the firmware may not). */
#pragma once
#define _POSIX_C_SOURCE 199309L   /* clock_gettime under -std=c99 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "coast.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int fails, checks;
#define CHECK(cond, ...)                                                                                              \
    do {                                                                                                              \
        checks++;                                                                                                     \
        if (!(cond)) {                                                                                                \
            fails++;                                                                                                  \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                               \
            printf(__VA_ARGS__);                                                                                      \
            printf("\n");                                                                                             \
        }                                                                                                             \
    } while (0)

static int done(const char *name)
{
    printf("%s: %d checks, %s\n", name, checks, fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}

static double cents(double f, double ref) { return 1200.0 * log2(f / ref); }
static double note_hz(double volts) { return (double)C3_HZ * pow(2.0, volts); }   /* 1V/Oct above C3 */

/* the mean frequency (Hz) between the first and the last upward crossing of `level`, crossings found by linear
 * interpolation between samples; 0 if fewer than two */
static double freq_zc(const float *x, long n, double level)
{
    double first = -1.0, last = -1.0;
    long i, count = 0;
    for (i = 1; i < n; i++)
        if ((double)x[i - 1] < level && (double)x[i] >= level) {
            double t = (double)(i - 1) + (level - (double)x[i - 1]) / ((double)x[i] - (double)x[i - 1]);
            if (first < 0.0)
                first = t;
            last = t;
            count++;
        }
    return count > 1 ? (double)(count - 1) * (double)COAST_FS / (last - first) : 0.0;
}

/* the amplitude of the component at f (Hz) over n samples (a single DFT bin; exact when n holds whole periods of f) */
static double amp_at(const float *x, long n, double f)
{
    double re = 0.0, im = 0.0, w = 2.0 * M_PI * f / (double)COAST_FS;
    long i;
    for (i = 0; i < n; i++) {
        re += (double)x[i] * cos(w * (double)i);
        im -= (double)x[i] * sin(w * (double)i);
    }
    return 2.0 * sqrt(re * re + im * im) / (double)n;
}

static double peak_abs(const float *x, long n)
{
    double p = 0.0;
    long i;
    for (i = 0; i < n; i++)
        if (fabs((double)x[i]) > p)
            p = fabs((double)x[i]);
    return p;
}

static int all_finite(const float *x, long n)
{
    long i;
    for (i = 0; i < n; i++)
        if (!isfinite((double)x[i]))
            return 0;
    return 1;
}

/* in-place radix-2 FFT, n a power of two */
static void fft(double *re, double *im, long n)
{
    long i, j, len;
    for (i = 1, j = 0; i < n; i++) {
        long bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i];
            re[i] = re[j];
            re[j] = t;
            t = im[i];
            im[i] = im[j];
            im[j] = t;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        double a = -2.0 * M_PI / (double)len, wr = cos(a), wi = sin(a);
        for (i = 0; i < n; i += len) {
            double cr = 1.0, ci = 0.0;
            for (j = 0; j < len / 2; j++) {
                long u = i + j, v = i + j + len / 2;
                double tr = re[v] * cr - im[v] * ci, ti = re[v] * ci + im[v] * cr, nr;
                re[v] = re[u] - tr;
                im[v] = im[u] - ti;
                re[u] += tr;
                im[u] += ti;
                nr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = nr;
            }
        }
    }
}

/* Power spectrum of x (n a power of two, Blackman-Harris window) into p[0 .. n/2] */
static void power_spectrum(const float *x, long n, double *p)
{
    double *re = malloc(sizeof(double) * (size_t)n), *im = malloc(sizeof(double) * (size_t)n);
    long i;
    for (i = 0; i < n; i++) {
        double t = 2.0 * M_PI * (double)i / (double)n;
        double w = 0.35875 - 0.48829 * cos(t) + 0.14128 * cos(2.0 * t) - 0.01168 * cos(3.0 * t);
        re[i] = (double)x[i] * w;
        im[i] = 0.0;
    }
    fft(re, im, n);
    for (i = 0; i <= n / 2; i++)
        p[i] = re[i] * re[i] + im[i] * im[i];
    free(re);
    free(im);
}

/* How much of x's power (dB, relative to all of it) is away from the harmonics of f0: aliasing, for a periodic signal.
 * Bins within +-6 of a harmonic below Nyquist count as the harmonic; below 20 Hz is left out. n a power of two. */
static double alias_db(const float *x, long n, double f0)
{
    double *p = malloc(sizeof(double) * (size_t)(n / 2 + 1)), bin = (double)COAST_FS / (double)n, all = 0.0, off = 0.0;
    long i;
    power_spectrum(x, n, p);
    for (i = 0; i <= n / 2; i++) {
        double f = (double)i * bin, h = floor(f / f0 + 0.5);
        if (f < 20.0)
            continue;
        all += p[i];
        if (h < 1.0 || fabs(f - h * f0) > 6.0 * bin)
            off += p[i];
    }
    free(p);
    return 10.0 * log10(off / all + 1e-30);
}

static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}

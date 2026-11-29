#ifndef SLIDELAB_ANALYSIS_H
#define SLIDELAB_ANALYSIS_H
#include <stddef.h>

/* Small signal-analysis helpers (no SDL). Used by the spectrum display and by the tests.
 * Not real-time safe: some of them allocate. Call from the UI/test thread only. */

#define ANALYSIS_MAX_FFT 8192

/* Hann-windowed magnitude spectrum of n samples (n a power of two, <= ANALYSIS_MAX_FFT).
 * mag[0 .. n/2-1] is in "sine amplitude" units: a full-scale sine on a bin centre reads ~1.0. */
int    analysis_magnitude(const float *x, int n, double *mag);

/* Amplitude of the sinusoid component at frequency f (Goertzel, Hann window). */
double analysis_amp_at(const float *x, int n, double f, double sample_rate);

/* Frequency of the strongest sinusoid in [f_lo, f_hi] by scan + refinement; accurate to a few
 * thousandths of a percent for a steady tone. Returns 0 on failure. */
double analysis_estimate_freq(const float *x, int n, double sample_rate, double f_lo, double f_hi);

/* Spectral centroid in Hz (n a power of two). */
double analysis_centroid_hz(const float *x, int n, double sample_rate);

double analysis_rms(const float *x, int n);
double analysis_peak(const float *x, int n);
#endif

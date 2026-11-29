#include "analysis.h"
#include <math.h>
#include <stdlib.h>

#define PI 3.14159265358979323846

static void fft(double *re, double *im, int n)
{
    int i, j = 0, len;
    for (i = 1; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        double ang = -2.0 * PI / len, wr = cos(ang), wi = sin(ang);
        for (i = 0; i < n; i += len) {
            double cr = 1.0, ci = 0.0;
            int k;
            for (k = 0; k < len / 2; k++) {
                int a = i + k, b = i + k + len / 2;
                double xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
                re[b] = re[a] - xr; im[b] = im[a] - xi;
                re[a] += xr;        im[a] += xi;
                {
                    double ncr = cr * wr - ci * wi;
                    ci = cr * wi + ci * wr;
                    cr = ncr;
                }
            }
        }
    }
}

int analysis_magnitude(const float *x, int n, double *mag)
{
    static double re[ANALYSIS_MAX_FFT], im[ANALYSIS_MAX_FFT];   /* UI/test thread only */
    int i;
    if (n < 4 || n > ANALYSIS_MAX_FFT || (n & (n - 1))) return -1;
    for (i = 0; i < n; i++) {
        double w = 0.5 - 0.5 * cos(2.0 * PI * i / n);
        re[i] = x[i] * w;
        im[i] = 0.0;
    }
    fft(re, im, n);
    for (i = 0; i < n / 2; i++) mag[i] = sqrt(re[i] * re[i] + im[i] * im[i]) / (n * 0.25);
    return 0;
}

static double goertzel_amp(const double *w, int n, double f, double sr)
{
    double wn = 2.0 * PI * f / sr, coeff = 2.0 * cos(wn), s1 = 0.0, s2 = 0.0, p;
    int i;
    for (i = 0; i < n; i++) { double s0 = w[i] + coeff * s1 - s2; s2 = s1; s1 = s0; }
    p = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    return sqrt(p > 0.0 ? p : 0.0) / (n * 0.25);
}

static double *windowed_copy(const float *x, int n)
{
    double *w = (double *)malloc((size_t)n * sizeof *w);
    int i;
    if (!w) return NULL;
    for (i = 0; i < n; i++) w[i] = x[i] * (0.5 - 0.5 * cos(2.0 * PI * i / n));
    return w;
}

double analysis_amp_at(const float *x, int n, double f, double sr)
{
    double *w = windowed_copy(x, n), a;
    if (!w) return 0.0;
    a = goertzel_amp(w, n, f, sr);
    free(w);
    return a;
}

double analysis_estimate_freq(const float *x, int n, double sr, double f_lo, double f_hi)
{
    double *w = windowed_copy(x, n), best_f = 0.0, best_a = -1.0, f, step, lo, hi;
    if (!w) return 0.0;
    step = f_lo * 0.002;                                   /* coarse: 0.2 % */
    for (f = f_lo; f <= f_hi; f += step) {
        double a = goertzel_amp(w, n, f, sr);
        if (a > best_a) { best_a = a; best_f = f; }
    }
    lo = best_f * 0.998; hi = best_f * 1.002;
    for (f = lo; f <= hi; f += best_f * 0.00002) {         /* fine: 0.002 % */
        double a = goertzel_amp(w, n, f, sr);
        if (a > best_a) { best_a = a; best_f = f; }
    }
    free(w);
    return best_a > 0.0 ? best_f : 0.0;
}

double analysis_centroid_hz(const float *x, int n, double sr)
{
    static double mag[ANALYSIS_MAX_FFT / 2];
    double num = 0.0, den = 0.0;
    int i;
    if (analysis_magnitude(x, n, mag) != 0) return 0.0;
    for (i = 1; i < n / 2; i++) { num += mag[i] * (i * sr / n); den += mag[i]; }
    return den > 0.0 ? num / den : 0.0;
}

double analysis_rms(const float *x, int n)
{
    double s = 0.0;
    int i;
    for (i = 0; i < n; i++) s += (double)x[i] * x[i];
    return n > 0 ? sqrt(s / n) : 0.0;
}

double analysis_peak(const float *x, int n)
{
    double p = 0.0;
    int i;
    for (i = 0; i < n; i++) if (fabs(x[i]) > p) p = fabs(x[i]);
    return p;
}

#ifndef TEST_COMMON_H
#define TEST_COMMON_H
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "instrument_profile.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)
#define CHECK_NEAR(a, b, tol) do { double _a = (a), _b = (b); \
    if (fabs(_a - _b) > (tol)) { printf("FAIL %s:%d: %s = %.6f, expected %.6f +/- %g\n", \
        __FILE__, __LINE__, #a, _a, _b, (double)(tol)); g_fail++; } } while (0)

#if defined(SLIDELAB_PROFILE_DIR) && !defined(NO_LOAD_PROFILE)
static int load_profile(const char *file, InstrumentProfile *p)
{
    char path[512], err[128];
    snprintf(path, sizeof path, "%s/%s", SLIDELAB_PROFILE_DIR, file);
    if (profile_load(path, p, err, sizeof err) != 0) {
        printf("FAIL loading %s: %s\n", path, err);
        g_fail++;
        return 0;
    }
    return 1;
}
#endif
#define TEST_DONE() do { printf(g_fail ? "%d check(s) FAILED\n" : "all checks passed\n", g_fail); return g_fail ? 1 : 0; } while (0)
#endif

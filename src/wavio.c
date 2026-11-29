#include "wavio.h"
#include <stdio.h>

static void put32(unsigned char *b, unsigned long v) { b[0] = v & 255; b[1] = (v >> 8) & 255; b[2] = (v >> 16) & 255; b[3] = (v >> 24) & 255; }
static void put16(unsigned char *b, unsigned v) { b[0] = v & 255; b[1] = (v >> 8) & 255; }

int wav_write_mono16(const char *path, const float *x, size_t n, int sr)
{
    unsigned char h[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,0,0,0,0,0,0,0,0,2,0,16,0,'d','a','t','a',0,0,0,0};
    FILE *f = fopen(path, "wb");
    size_t i;
    if (!f) return 1;
    put32(h + 4, 36ul + (unsigned long)n * 2ul);
    put32(h + 24, (unsigned long)sr);
    put32(h + 28, (unsigned long)sr * 2ul);
    put32(h + 40, (unsigned long)n * 2ul);
    if (fwrite(h, 1, 44, f) != 44) { fclose(f); return 1; }
    for (i = 0; i < n; i++) {
        double v = x[i] * 32767.0;
        unsigned char b[2];
        int q;
        if (v > 32767.0) v = 32767.0;
        if (v < -32768.0) v = -32768.0;
        q = (int)(v < 0 ? v - 0.5 : v + 0.5);
        put16(b, (unsigned)(q & 0xFFFF));
        if (fwrite(b, 1, 2, f) != 2) { fclose(f); return 1; }
    }
    return fclose(f) == 0 ? 0 : 1;
}

#ifndef SLIDELAB_WAVIO_H
#define SLIDELAB_WAVIO_H
#include <stddef.h>

/* Write mono 16-bit PCM WAV. Returns 0 on success. */
int wav_write_mono16(const char *path, const float *x, size_t n, int sample_rate);
#endif

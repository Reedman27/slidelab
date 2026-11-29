#ifndef SLIDELAB_SETTINGS_H
#define SLIDELAB_SETTINGS_H
#include <stddef.h>
#include "synth.h"

/* Saved sound settings: the things you tune by ear (breath, tone, volume, attack, release, vibrato,
 * articulation) plus the last instrument. Stored as <config dir>/settings.json. No SDL. */

int settings_path(const char *dir, char *out, size_t cap);

/* Returns 0 = loaded, 1 = no file, -1 = unusable file (nothing changed). Values are clamped to the ranges the
 * UI allows. `instrument` (may be NULL) receives the saved short name, or "" if none. Fields missing from the
 * file keep their current value in *play. */
int settings_load(SynthParams *play, char *instrument, size_t icap, const char *path, char *err, size_t errcap);

int settings_save(const SynthParams *play, const char *instrument, const char *path, char *err, size_t errcap);

/* 1 if the user-tunable fields differ. */
int settings_differ(const SynthParams *a, const SynthParams *b);
#endif

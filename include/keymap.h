#ifndef SLIDELAB_KEYMAP_H
#define SLIDELAB_KEYMAP_H
#include <stddef.h>
#include <stdio.h>
#include <SDL_keycode.h>

/* Configurable key bindings. Fixed (not rebindable): 1-9 select instrument, calibration-mode keys,
 * mouse controls, Shift = fine slide movement. */

typedef enum {
    ACT_SLIDE_LEFT, ACT_SLIDE_RIGHT, ACT_SLIDE_RESET,
    ACT_PARTIAL_UP, ACT_PARTIAL_DOWN,
    ACT_TRIGGER_F, ACT_TRIGGER_G,
    ACT_NEXT_INSTRUMENT, ACT_CALIBRATE, ACT_QUIT,
    ACT_SOUND_TOGGLE, ACT_SOUND_HOLD,
    ACT_BREATH_UP, ACT_BREATH_DOWN,
    ACT_TONE_UP, ACT_TONE_DOWN,
    ACT_VOLUME_UP, ACT_VOLUME_DOWN,
    ACT_ATTACK_UP, ACT_ATTACK_DOWN,
    ACT_RELEASE_UP, ACT_RELEASE_DOWN,
    ACT_VIBRATO, ACT_ARTICULATION,
    ACT_COUNT
} Action;

typedef struct Keymap { SDL_Keycode key[ACT_COUNT]; } Keymap;

const char *action_name(int act);                         /* "slide_left" */
int         action_from_name(const char *name);           /* -1 if unknown */
void        keymap_default(Keymap *km);
int         keymap_lookup(const Keymap *km, SDL_Keycode sym);   /* action, or -1 */
#define KEYMAP_NAME_RING 32  /* keymap_key_name() results stay valid for this many further calls */
const char *keymap_key_name(const Keymap *km, int act);   /* display name, e.g. "Space", "A", ","; rotating buffers */

/* 0 = loaded, 1 = no file, -1 = bad file (km unchanged; err names the line). Unlisted actions keep their
 * current binding. A key bound to two actions, or to 1-9, is an error. */
int  keymap_load(Keymap *km, const char *path, char *err, size_t errcap);
int  keymap_save(const Keymap *km, const char *path, char *err, size_t errcap);
int  keymap_path(const char *dir, char *out, size_t cap);
void keymap_format(const Keymap *km, FILE *out);          /* the file format, with a header comment */
#endif

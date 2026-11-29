#ifndef SLIDELAB_APP_H
#define SLIDELAB_APP_H
#include "instrument.h"
#include "synth.h"
#include "calibration.h"
#include "keymap.h"

struct Audio;

typedef struct App {
    InstrumentProfile profiles[SL_MAX_PROFILES];
    int        profile_count;
    int        current;
    Instrument inst;      /* points into profiles[]; do not copy an App by value */
    int        running;
    int        dragging;

    /* playing state (what the player is doing) */
    SynthParams play;     /* freq_hz and gate are filled in by app_publish_audio() */
    int        sound_latched;   /* Space toggles */
    int        sound_held;      /* Enter held */
    struct Audio *audio;        /* NULL when no output device could be opened */

    /* user calibration (see calibration.h) */
    int        cal_mode;                      /* calibration panel + keys active */
    int        cal_sel;                       /* selected parameter */
    int        cal_dirty[SL_MAX_PROFILES];    /* edited since last save/load, per profile */
    const char *cal_dir;                      /* config directory override, NULL = default (also used for settings/keys) */
    Keymap     keys;                          /* key bindings */
    char       cal_msg[160];                  /* last status message for the panel */
} App;

void app_select(App *a, int index);
void app_init_play(App *a);
int  app_sounding(const App *a);
void app_change_partial(App *a, int delta);       /* re-articulates a sounding tongued note */
void app_publish_audio(App *a);                   /* pitch engine -> synth parameters -> audio thread */

void app_cal_load_all(App *a, const char *dir);   /* apply saved calibration to every profile (warns on stderr) */
void app_cal_toggle(App *a);
void app_cal_select(App *a, int delta);
void app_cal_adjust(App *a, double cents);
void app_cal_reset(App *a, int all);
void app_cal_save(App *a);
#endif

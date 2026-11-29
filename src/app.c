#include "app.h"
#include "audio.h"
#include "slide.h"
#include <stdio.h>

void app_select(App *a, int index)
{
    if (index < 0 || index >= a->profile_count) return;
    a->current = index;
    instrument_init(&a->inst, &a->profiles[index]);
    a->dragging = 0;
    if (a->cal_sel >= cal_param_count(&a->profiles[index])) a->cal_sel = cal_param_count(&a->profiles[index]) - 1;
    a->cal_msg[0] = '\0';
}

void app_init_play(App *a)
{
    synth_params_default(&a->play);
    a->sound_latched = 0;
    a->sound_held = 0;
}

int app_sounding(const App *a) { return a->sound_latched || a->sound_held; }

void app_change_partial(App *a, int delta)
{
    int before = a->inst.partial;
    instrument_set_partial(&a->inst, before + delta);
    if (a->inst.partial != before && a->play.tongued && app_sounding(a)) a->play.retrigger++;
}

void app_publish_audio(App *a)
{
    PitchResult r;
    instrument_pitch(&a->inst, &r);
    a->play.freq_hz = r.freq_hz;
    a->play.gate = app_sounding(a);
    audio_publish(a->audio, &a->play);      /* no-op when there is no device */
}

/* ---------------- calibration ---------------- */

static InstrumentProfile *cal_profile(App *a) { return &a->profiles[a->current]; }

static void cal_snap_slide(App *a)
{
    /* Keep the slide on the selected position's marker so the player sees where it now sits. */
    InstrumentProfile *p = cal_profile(a);
    if (cal_param_is_position(a->cal_sel)) instrument_set_slide(&a->inst, slide_marker_s(p, a->cal_sel + 1));
}

void app_cal_load_all(App *a, const char *dir)
{
    int i;
    a->cal_dir = dir;
    for (i = 0; i < a->profile_count; i++) {
        char path[512], err[160];
        int rc;
        if (calibration_path(&a->profiles[i], dir, path, sizeof path) != 0) continue;
        rc = calibration_load(&a->profiles[i], path, err, sizeof err);
        if (rc < 0) fprintf(stderr, "slidelab: ignoring calibration %s: %s\n", path, err);
        a->cal_dirty[i] = 0;
    }
}

void app_cal_toggle(App *a)
{
    a->cal_mode = !a->cal_mode;
    if (a->cal_sel >= cal_param_count(cal_profile(a))) a->cal_sel = 0;
    a->cal_msg[0] = '\0';
    if (a->cal_mode) cal_snap_slide(a);
}

void app_cal_select(App *a, int delta)
{
    int n = cal_param_count(cal_profile(a));
    a->cal_sel = ((a->cal_sel + delta) % n + n) % n;
    cal_snap_slide(a);
}

void app_cal_adjust(App *a, double cents)
{
    InstrumentProfile *p = cal_profile(a);
    char err[128];
    double before = cal_param_get(p, a->cal_sel);
    if (cal_param_set(p, a->cal_sel, before + cents, err, sizeof err) != 0) {
        snprintf(a->cal_msg, sizeof a->cal_msg, "rejected: %.120s", err);
        return;
    }
    if (cal_param_get(p, a->cal_sel) != before) a->cal_dirty[a->current] = 1;
    {
        double lim = cal_param_is_position(a->cal_sel) ? CAL_MAX_POSITION_TRIM : CAL_MAX_VALVE_TRIM;
        if (before + cents > lim || before + cents < -lim) snprintf(a->cal_msg, sizeof a->cal_msg, "limit reached (+-%.0f cents)", lim);
        else a->cal_msg[0] = '\0';
    }
    cal_snap_slide(a);
}

void app_cal_reset(App *a, int all)
{
    InstrumentProfile *p = cal_profile(a);
    if (all) cal_reset_all(p);
    else cal_param_set(p, a->cal_sel, 0.0, NULL, 0);
    a->cal_dirty[a->current] = 1;
    snprintf(a->cal_msg, sizeof a->cal_msg, all ? "all trims reset (save to keep)" : "trim reset (save to keep)");
    cal_snap_slide(a);
}

void app_cal_save(App *a)
{
    InstrumentProfile *p = cal_profile(a);
    char path[512], err[160];
    if (calibration_path(p, a->cal_dir, path, sizeof path) != 0) {
        snprintf(a->cal_msg, sizeof a->cal_msg, "error: no config directory (set HOME)");
        return;
    }
    if (calibration_save(p, path, err, sizeof err) != 0) {
        snprintf(a->cal_msg, sizeof a->cal_msg, "error: %.140s", err);
        return;
    }
    a->cal_dirty[a->current] = 0;
    snprintf(a->cal_msg, sizeof a->cal_msg, "saved %.140s", path);
}

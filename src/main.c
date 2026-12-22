#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#include "app.h"
#include "audio.h"
#include "input.h"
#include "keymap.h"
#include "settings.h"
#include "ui.h"
#include "wavio.h"

#define MAX_RATE        192000
#define MAX_WAV_SECONDS 3600     /* the whole note is held in memory before it is written */

static const char *k_profile_files[] = {
    "alto_eb.json", "tenor_bb.json", "tenor_f.json", "bass_independent.json", "bass_dependent.json", NULL
};

static int dir_has_profiles(const char *dir)
{
    char path[1024];
    FILE *f;
    if (!dir || !*dir) return 0;
    snprintf(path, sizeof path, "%s/%s", dir, "tenor_bb.json");
    f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static const char *find_profile_dir(const char *arg)
{
    const char *cands[8];
    int i, n = 0;
    cands[n++] = arg;
    cands[n++] = getenv("SLIDELAB_PROFILES");
    cands[n++] = "profiles";
    cands[n++] = "../profiles";
#ifdef SLIDELAB_INSTALL_PROFILE_DIR
    cands[n++] = SLIDELAB_INSTALL_PROFILE_DIR;
#endif
#ifdef SLIDELAB_PROFILE_DIR
    cands[n++] = SLIDELAB_PROFILE_DIR;
#endif
    for (i = 0; i < n; i++) if (dir_has_profiles(cands[i])) return cands[i];
    return NULL;
}

static void usage(void)
{
    puts("SlideLab " SLIDELAB_VERSION " - trombone simulator\n"
         "usage: slidelab [options]\n"
         "  --profiles DIR       instrument profile directory\n"
         "  --instrument N       start on instrument N (1-5)\n"
         "  --slide S            slide position 0..1\n"
         "  --valves MASK        valve bitmask (1 = F, 2 = Gb)\n"
         "  --partial N          start on partial N\n"
         "saved files (calibration, sound settings, key bindings):\n"
         "  --config-dir DIR     use DIR instead of ~/.config/slidelab\n"
         "  --no-calibration     ignore saved per-instrument calibration\n"
         "  --no-settings        ignore and do not save sound settings / last instrument\n"
         "  --dump-keys          print the effective key bindings in keys.conf format and exit\n"
         "  --calibrate          start in calibration mode (press C in the app to toggle)\n"
         "audio:\n"
         "  --no-audio           do not open an output device\n"
         "  --sample-rate HZ     requested output rate (default 48000)\n"
         "  --audio-buffer N     requested callback size in frames (default 512)\n"
         "  --sound              start with the note sounding\n"
         "  --breath B --tone T --vibrato 0|1 --tongued 0|1 --attack-ms MS --release-ms MS\n"
         "testing / listening:\n"
         "  --screenshot FILE.bmp   render one frame and exit (smoke test); with --run-seconds, capture after running\n"
         "  --wav FILE.wav [--seconds S]   render the current note offline to a WAV file and exit\n"
         "  --run-seconds S      run the normal loop for S seconds, print audio diagnostics, exit\n"
         "  --press K1|K2|...    feed these SDL key names (e.g. A|A|Space|,) into the normal input path at\n"
         "                       start-up; for scripted smoke tests");
}

/* Offline render: the same synth the audio callback uses, written to a WAV file. */
static int render_wav(App *app, const char *path, double seconds, int sample_rate)
{
    Synth syn;
    SynthParams p = app->play;
    PitchResult r;
    size_t n_on, n_tail, total, done = 0;
    float *buf;
    int rc;

    if (seconds <= 0.0) seconds = 2.0;
    instrument_pitch(&app->inst, &r);
    p.freq_hz = r.freq_hz;
    synth_init(&syn, (double)sample_rate);
    n_on = (size_t)(seconds * sample_rate);
    n_tail = (size_t)(0.6 * sample_rate);
    total = n_on + n_tail;
    buf = (float *)malloc(total * sizeof *buf);
    if (!buf) { fprintf(stderr, "slidelab: not enough memory to render %.1f s\n", seconds); return 1; }
    while (done < total) {
        size_t m = total - done < 512 ? total - done : 512;
        p.gate = done < n_on;
        synth_render(&syn, &p, buf + done, (int)m);
        done += m;
    }
    rc = wav_write_mono16(path, buf, total, sample_rate);
    printf("%s: %s%d, %.2f Hz (%+.1f cents), %.1f s + release -> %s\n", app->inst.profile->short_name, r.name, r.octave,
           r.freq_hz, r.cents, seconds, rc == 0 ? path : "WRITE FAILED");
    free(buf);
    return rc;
}

int main(int argc, char **argv)
{
    static App app;           /* static: App holds the profile array the Instrument points into */
    const char *profile_arg = NULL, *shot = NULL, *wav = NULL, *dir;
    int opt_inst = 0, opt_mask = 0, opt_partial = 0, i;
    const char *opt_press = NULL;
    int opt_cal = 1, opt_calmode = 0, opt_settings = 1, opt_dump_keys = 0;
    const char *cal_dir = NULL;
    int opt_audio = 1, opt_rate = 48000, opt_buffer = 512, opt_sound = 0;
    double opt_s = 0.0, opt_seconds = 0.0, opt_run = 0.0;
    double o_breath = -1, o_tone = -1, o_att = -1, o_rel = -1;
    int o_vib = -1, o_tongue = -1;
    char err[256], path[1024], inst_name[32];
    int start, start_inst;
    SynthParams start_play;
    UI ui;
    Uint64 prev, t_start;
    double freq;
    unsigned long frames = 0;   /* frames drawn; reported by --run-seconds */

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { usage(); return 0; }
        else if (!strcmp(argv[i], "--version")) { puts("SlideLab " SLIDELAB_VERSION); return 0; }
        else if (!strcmp(argv[i], "--profiles") && i + 1 < argc) profile_arg = argv[++i];
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--instrument") && i + 1 < argc) opt_inst = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--slide") && i + 1 < argc) opt_s = atof(argv[++i]);
        else if (!strcmp(argv[i], "--valves") && i + 1 < argc) opt_mask = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--partial") && i + 1 < argc) opt_partial = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--no-calibration")) opt_cal = 0;
        else if ((!strcmp(argv[i], "--config-dir") || !strcmp(argv[i], "--calibration-dir")) && i + 1 < argc) cal_dir = argv[++i];
        else if (!strcmp(argv[i], "--no-settings")) opt_settings = 0;
        else if (!strcmp(argv[i], "--dump-keys")) opt_dump_keys = 1;
        else if (!strcmp(argv[i], "--press") && i + 1 < argc) opt_press = argv[++i];
        else if (!strcmp(argv[i], "--calibrate")) opt_calmode = 1;
        else if (!strcmp(argv[i], "--no-audio")) opt_audio = 0;
        else if (!strcmp(argv[i], "--sample-rate") && i + 1 < argc) opt_rate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--audio-buffer") && i + 1 < argc) opt_buffer = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--sound")) opt_sound = 1;
        else if (!strcmp(argv[i], "--breath") && i + 1 < argc) o_breath = atof(argv[++i]);
        else if (!strcmp(argv[i], "--tone") && i + 1 < argc) o_tone = atof(argv[++i]);
        else if (!strcmp(argv[i], "--vibrato") && i + 1 < argc) o_vib = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--tongued") && i + 1 < argc) o_tongue = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--attack-ms") && i + 1 < argc) o_att = atof(argv[++i]);
        else if (!strcmp(argv[i], "--release-ms") && i + 1 < argc) o_rel = atof(argv[++i]);
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) opt_seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "--run-seconds") && i + 1 < argc) opt_run = atof(argv[++i]);
        else { fprintf(stderr, "unknown argument: %s\n", argv[i]); usage(); return 2; }
    }
    /* SDL stores the buffer size in a 16-bit field: a larger value would silently wrap (70000 -> 4464). */
    if (opt_buffer < 32 || opt_buffer > 8192) {
        fprintf(stderr, "slidelab: --audio-buffer must be 32..8192 frames (got %d)\n", opt_buffer);
        return 2;
    }
    /* Below SYNTH_MIN_RATE the synth would run at 48000 while the file or device used the lower rate: wrong pitch. */
    if (opt_rate < SYNTH_MIN_RATE || opt_rate > MAX_RATE) {
        fprintf(stderr, "slidelab: --sample-rate must be %d..%d Hz (got %d)\n", SYNTH_MIN_RATE, MAX_RATE, opt_rate);
        return 2;
    }
    /* Written so that NaN is refused too: every comparison with NaN is false. 0 means "use the default". */
    if (!(opt_seconds >= 0.0 && opt_seconds <= MAX_WAV_SECONDS)) {
        fprintf(stderr, "slidelab: --seconds must be 0..%d (got %g)\n", MAX_WAV_SECONDS, opt_seconds);
        return 2;
    }

    dir = find_profile_dir(profile_arg);
    if (!dir) { fprintf(stderr, "slidelab: cannot find instrument profiles (use --profiles DIR or SLIDELAB_PROFILES)\n"); return 1; }
    for (i = 0; k_profile_files[i] && app.profile_count < SL_MAX_PROFILES; i++) {
        snprintf(path, sizeof path, "%s/%s", dir, k_profile_files[i]);
        if (profile_load(path, &app.profiles[app.profile_count], err, sizeof err) == 0) app.profile_count++;
        else fprintf(stderr, "slidelab: skipping %s: %s\n", path, err);
    }
    if (app.profile_count == 0) { fprintf(stderr, "slidelab: no valid profiles loaded\n"); return 1; }

    app.running = 1;
    app.cal_dir = cal_dir;

    keymap_default(&app.keys);
    if (keymap_path(cal_dir, path, sizeof path) == 0 && keymap_load(&app.keys, path, err, sizeof err) < 0)
        fprintf(stderr, "slidelab: ignoring key bindings %s: %s\n", path, err);
    if (opt_dump_keys) { keymap_format(&app.keys, stdout); return 0; }

    if (opt_cal) app_cal_load_all(&app, cal_dir);
    app_init_play(&app);
    inst_name[0] = '\0';
    if (opt_settings && settings_path(cal_dir, path, sizeof path) == 0 &&
        settings_load(&app.play, inst_name, sizeof inst_name, path, err, sizeof err) < 0)
        fprintf(stderr, "slidelab: ignoring settings %s: %s\n", path, err);

    /* instrument: --instrument N, else the one used last time, else the tenor */
    start = 1 % app.profile_count;
    if (inst_name[0])
        for (i = 0; i < app.profile_count; i++) if (!strcmp(app.profiles[i].short_name, inst_name)) start = i;
    if (opt_inst >= 1 && opt_inst <= app.profile_count) start = opt_inst - 1;
    app_select(&app, start);
    start_inst = app.current;
    instrument_set_slide(&app.inst, opt_s);
    for (i = 0; i < app.inst.profile->valve_count; i++) valve_set(&app.inst.valves, app.inst.profile, i, (opt_mask >> i) & 1);
    valve_snap(&app.inst.valves);
    if (opt_partial > 0) instrument_set_partial(&app.inst, opt_partial);

    if (opt_calmode) app_cal_toggle(&app);
    if (o_breath >= 0) app.play.breath = o_breath;
    if (o_tone >= 0) app.play.tone = o_tone;
    if (o_vib >= 0) app.play.vibrato = o_vib != 0;
    if (o_tongue >= 0) app.play.tongued = o_tongue != 0;
    if (o_att > 0) app.play.attack_ms = o_att;
    if (o_rel > 0) app.play.release_ms = o_rel;
    app.sound_latched = opt_sound;
    start_play = app.play;                      /* what the session started with: only real changes get saved */

    if (wav) return render_wav(&app, wav, opt_seconds, opt_rate) ? 1 : 0;

    if (ui_init(&ui, shot != NULL, err, sizeof err) != 0) {
        fprintf(stderr, "slidelab: %s\n", err);
        ui_shutdown(&ui);
        return 1;
    }

    if (shot && opt_run <= 0.0) {
        int rc;
        ui_draw(&ui, &app);
        ui_draw(&ui, &app);
        rc = ui_save_screenshot(&ui, shot);
        ui_shutdown(&ui);
        if (rc != 0) { fprintf(stderr, "slidelab: screenshot failed: %s\n", SDL_GetError()); return 1; }
        return 0;
    }

    if (opt_audio) {
        app.audio = audio_open(opt_rate, opt_buffer, err, sizeof err);
        if (!app.audio) fprintf(stderr, "slidelab: running without sound: %s\n", err);
    }

    if (opt_press) {                            /* scripted key presses, through the real event path */
        char list[512], *tok, *bar;
        snprintf(list, sizeof list, "%s", opt_press);
        for (tok = list; tok; tok = bar ? bar + 1 : NULL) {
            SDL_Keycode k;
            SDL_Event ev;
            bar = strchr(tok, '|');
            if (bar) *bar = '\0';
            if (!*tok) continue;
            k = SDL_GetKeyFromName(tok);
            if (k == SDLK_UNKNOWN) { fprintf(stderr, "slidelab: --press: unknown key \"%s\"\n", tok); continue; }
            SDL_zero(ev);
            ev.type = SDL_KEYDOWN; ev.key.state = SDL_PRESSED; ev.key.keysym.sym = k; ev.key.keysym.scancode = SDL_GetScancodeFromKey(k);
            SDL_PushEvent(&ev);
            ev.type = SDL_KEYUP; ev.key.state = SDL_RELEASED;
            SDL_PushEvent(&ev);
        }
    }

    prev = t_start = SDL_GetPerformanceCounter();
    freq = (double)SDL_GetPerformanceFrequency();
    while (app.running) {
        SDL_Event e;
        Uint64 now;
        double dt;
        while (SDL_PollEvent(&e)) input_handle_event(&app, &e);
        now = SDL_GetPerformanceCounter();
        dt = (double)(now - prev) / freq;
        prev = now;
        if (dt > 0.1) dt = 0.1;
        input_update(&app, dt);
        valve_animate(&app.inst.valves, dt);
        app_publish_audio(&app);
        ui_draw(&ui, &app);
        frames++;
        SDL_Delay(2);
        if (opt_run > 0.0 && (double)(SDL_GetPerformanceCounter() - t_start) / freq >= opt_run) app.running = 0;
    }
    if (shot && opt_run > 0.0 && ui_save_screenshot(&ui, shot) != 0)
        fprintf(stderr, "slidelab: screenshot failed: %s\n", SDL_GetError());
    if (opt_run > 0.0) {
        double secs = (double)(SDL_GetPerformanceCounter() - t_start) / freq;
        printf("video: %lu frames in %.1f s (%.0f fps)\n", frames, secs, secs > 0.0 ? frames / secs : 0.0);
    }
    if (opt_run > 0.0 && app.audio) {
        AudioDiag d;
        audio_get_diag(app.audio, &d);
        printf("audio: driver=%s %d Hz, %d-frame buffer (%.1f ms), callbacks=%lu overruns=%lu load=%.2f%% peak=%.2f%%\n",
               d.driver, d.sample_rate, d.buffer_frames, d.buffer_ms, d.callbacks, d.overruns, d.load_avg * 100.0, d.load_peak * 100.0);
    }
    if (opt_settings && (settings_differ(&app.play, &start_play) || app.current != start_inst) &&
        settings_path(cal_dir, path, sizeof path) == 0 &&
        settings_save(&app.play, app.profiles[app.current].short_name, path, err, sizeof err) != 0)
        fprintf(stderr, "slidelab: could not save settings: %s\n", err);
    audio_close(app.audio);
    ui_shutdown(&ui);
    return 0;
}

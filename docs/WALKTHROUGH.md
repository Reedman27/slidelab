# SlideLab walkthrough: from `main()` to the speaker

This follows one run of SlideLab through the real source, in the order things happen, and explains the C
along the way. Read it next to the code. Line numbers are as of December 2026 (branch
`overnight-2026-12-04`); if they drift, search for the function name.

Exercises that use this walkthrough are in [EXERCISES.md](EXERCISES.md).

## The map

```
            profiles/*.json
                  │ profile_load()            src/instrument_profile.c
                  ▼
main() ──▶ App (all state) ◀── input_handle_event() / input_update()   src/input.c   (keyboard, mouse)
  │            │
  │            │ instrument_pitch() → pitch_compute()                   src/instrument.c, src/pitch.c
  │            │      slide position + valves + partial → frequency
  │            ▼
  │       app_publish_audio() ── SynthParams ──▶ ParamQ (mailbox) ──▶ audio_callback()   src/audio.c
  │                                                                        │ synth_render()   src/synth.c
  │                                                                        ▼
  │                                                                   sound card
  └──▶ ui_draw() every frame                                            src/ui.c
```

Two threads run at the same time:

- the **main thread** (everything in `main.c`, input, drawing), about 60 times a second;
- the **audio thread**, created by SDL, which calls `audio_callback()` every time the sound card needs
  another buffer (512 samples at 48 kHz = every 10.7 ms).

They share exactly one thing: the `ParamQ` mailbox. That is the most important design decision in the
program, and section 6 explains why.

The code is split into three layers, and `CMakeLists.txt` enforces it:

| Library / target | Files | May use SDL? |
|---|---|---|
| `slidelab_core` | profile, slide, valve, pitch, instrument, synth, analysis, calibration, settings, configfile, wavio | **no**: pure C + math, tested offline |
| `slidelab_audio` | paramq, audio, keymap | SDL audio and atomics |
| `slidelab` (the program) | main, app, ui, input | everything, incl. SDL_ttf |

Keeping the acoustics free of SDL is why `tests/test_pitch.c` can check the physics without opening a
window or a sound card.

## 1. Where execution begins: `main()` (src/main.c:108)

A C program starts in `int main(int argc, char **argv)`.

- `int` is the **return type**: the number handed back to the operating system when the program ends.
  `0` means success; SlideLab returns `1` for "could not start" and `2` for "bad command line". You can see
  it in the shell with `echo $?` right after running it.
- `argc` is how many command-line words there are; `argv` is an **array of strings** with them. `char *` is
  "pointer to a character": C has no string type, a string is the address of its first character, and it
  ends at a zero byte. `char **argv` is "pointer to the first of several `char *`".

The first thing `main()` does is declare its variables, including:

```c
static App app;           /* static: App holds the profile array the Instrument points into */
```

`App` (include/app.h) is a **struct**: one block of memory holding every piece of state. `static` inside a
function means "one copy that lives for the whole program", not on the stack. The comment says why it
matters: `app.inst.profile` is a pointer *into* `app.profiles[]`, so the App must never move or be copied
(a copy would still point at the original's profiles).

### 1a. Command line (main.c, the `for (i = 1; i < argc; i++)` loop)

Each option is compared with `strcmp()`, which returns `0` when two strings are equal, hence the
`!strcmp(...)` idiom. Values are converted with `atoi()` / `atof()` (text → int / double). Right after the
loop, `--audio-buffer` is range-checked: see the `cli_audio_buffer` bug in the vault for why.

### 1b. Instrument profiles (`find_profile_dir()` main.c:29, `profile_load()` instrument_profile.c:147)

`find_profile_dir()` tries several folders and returns the first that contains `tenor_bb.json`. It returns
`const char *`: a pointer to a string the caller may read but must not change (and must not `free()`; it
points at `argv`, an environment variable or a string literal).

`profile_load(path, &app.profiles[n], err, sizeof err)` shows the C pattern used everywhere in SlideLab:

```c
int profile_load(const char *path, InstrumentProfile *out, char *err, size_t errcap);
```

- It **returns `int` as a status**: `0` = success, non-zero = failure. The real result is not returned;
  it is written into `*out`.
- `InstrumentProfile *out` is a **pointer parameter**: `main()` passes `&app.profiles[n]` (the address of
  one array element) so the function can fill that element in place. C passes arguments *by value* (the
  function gets a copy), so to let a function change your variable you give it the variable's address.
- `const char *path` has `const`: the function promises not to modify the text.
- `char *err, size_t errcap` is a caller-provided buffer for an error message plus its size, so the
  function can never write past its end (`snprintf` respects the size). This is how C reports *why*
  something failed without allocating memory.

Inside, the file is read into a `malloc`'d buffer, parsed with a tiny "flat JSON" reader (`find_key`,
`get_num`, `get_str`, `get_arr`), and `free(buf)` is called on **every** return path: in C, whoever
`malloc`s must `free`, and forgetting one path is a memory leak. Finally `profile_derive()` turns the
musician's numbers (fundamental frequency, valve semitones) into lengths in metres.

### 1c. User files (main.c, `keymap_*`, `app_cal_load_all`, `settings_load`)

Key bindings, calibration trims and sound settings come from `~/.config/slidelab/`. All three loaders
follow the same contract: **0 = loaded, 1 = no file (fine), -1 = bad file and nothing changed**. A broken
file prints a warning and the defaults stay. "All or nothing" is a design rule of the project
(CONTRIBUTING.md).

### 1d. Choosing the instrument (`app_select()` src/app.c:6)

```c
void app_select(App *a, int index)
```

`void` as a return type means **the function gives nothing back**. It exists only for its *effect*: it
changes the `App` that `a` points to (`a->current`, `a->inst`, ...). `a->current` is shorthand for
`(*a).current`: "follow the pointer, then take the field".

It starts with `if (index < 0 || index >= a->profile_count) return;`: an early `return` in a `void`
function just leaves. Checking an index before using it as an array subscript is essential in C: arrays
have no bounds checking, and `a->profiles[7]` with 5 profiles reads whatever memory happens to be there.

## 2. Opening the window: `ui_init()` (src/ui.c:211)

`ui_init(&ui, software, err, sizeof err)` calls `SDL_Init(SDL_INIT_VIDEO)`, `TTF_Init()`, creates a window
and a **renderer** (the object that draws; `SDL_RENDERER_PRESENTVSYNC` makes drawing wait for the
monitor's refresh, about 60 Hz, which keeps CPU use down), then searches for a font.

The `UI` struct (include/ui.h) holds the window, renderer, four font sizes and the text cache. Its type
`TTF_Font` comes from `<SDL_ttf.h>`; the header used to declare it by hand with a guessed internal name,
which stopped compiling on Fedora's SDL2_ttf 2.24 (see the bug note).

## 3. Opening the sound card: `audio_open()` (src/audio.c:66)

```c
Audio *audio_open(int sample_rate, int buffer_frames, char *err, size_t errcap);
```

Returns a **pointer to a newly allocated `Audio`**, or `NULL` on failure. `NULL` is how C functions that
return pointers say "nothing". The caller owns it and must later call `audio_close()`, which frees it.

`Audio` is an **opaque type**: include/audio.h only says `typedef struct Audio Audio;`. The fields are
defined in audio.c alone, so no other file can touch the audio thread's private data. Other files can only
hold an `Audio *` and call the functions declared in the header. This is C's version of encapsulation.

`SDL_OpenAudioDevice(..., &want, &a->spec, ...)` asks for mono 32-bit float at the requested rate and gets
back what the device actually gave (`a->spec`). From `SDL_PauseAudioDevice(a->dev, 0)` on, SDL's audio
thread calls `audio_callback()` repeatedly. If no device opens, `main()` prints a warning and keeps running
silently (`app.audio` stays `NULL`, and `audio_publish()` checks for that).

## 4. The main loop (main.c:254)

```c
while (app.running) {
    while (SDL_PollEvent(&e)) input_handle_event(&app, &e);   /* 1. react to keys, mouse, window */
    ... dt = seconds since last frame ...
    input_update(&app, dt);                                   /* 2. held keys move the slide */
    valve_animate(&app.inst.valves, dt);                      /* 3. animate the trigger drawing */
    app_publish_audio(&app);                                  /* 4. tell the audio thread the new note */
    ui_draw(&ui, &app);                                       /* 5. draw (waits for vsync) */
    frames++;
    SDL_Delay(2);
}
```

`dt` ("delta time") is why the slide moves at the same speed on a fast or slow computer:
`input_update()` moves it by `speed * dt`, a distance per second, not per frame. It is capped at 0.1 s so
a stall (e.g. dragging the window) does not make the slide jump.

### Input (src/input.c:53 and :98)

`input_handle_event(App *a, const SDL_Event *e)` takes the event as `const SDL_Event *`: a pointer
because an `SDL_Event` is a large union (copying it would be wasteful), `const` because input handling
reads it and never changes it. It is a `switch (e->type)` over event kinds. Key presses go through
`keymap_lookup()` (your bindings) to an `Action` **enum** (a named list of integers, include/keymap.h),
then to `do_action()`.

## 5. From slide position to pitch (the musical core)

`app_publish_audio()` (app.c:32) calls `instrument_pitch(&a->inst, &r)`, which calls
`pitch_compute()` (pitch.c:34). `PitchResult r` is a local struct; passing `&r` lets `pitch_compute()` fill
in all ten fields at once (a function can return only one value; an "out parameter" returns many).

The physics, step by step:

1. **Slide coordinate.** `s` runs from 0 (closed, 1st position) to 1 (7th position marker), linear in
   physical distance. `slide_clamp()` (slide.c:4) forces it into that range.
2. **Slide extension in metres**: `slide_acoustic_ext_m()` (slide.c:18). Without calibration it is
   `s * slide_travel_m`; with calibration, the seven position markers can be moved and the function
   interpolates between them piecewise-linearly.
3. **Total tube length**: `pitch_effective_length_m()` (pitch.c:7):
   `L = L_main + L_valves + 2 * extension`. *2* because a trombone slide has two legs: pulling it out
   10 cm adds 20 cm of tube.
4. **Valve tubing**: `valve_extra_length_m()` (valve.c:49) first asks `valve_effective_mask()` which
   valves the air actually goes through. The valve state is a **bitmask**: bit 0 (value 1) = F trigger,
   bit 1 (value 2) = G♭ trigger, so 3 = both. `mask & 1u` tests bit 0; `mask |= (1u << idx)` sets bit
   `idx`; `mask ^= (1u << idx)` flips it. On a *dependent* bass, the G♭ valve sits on the F tubing, so
   without F it does nothing; the function returns 0 in that case, and pitch, label and sound all agree
   because they all ask this one function.
5. **Frequency of partial n**: `pitch_partial_freq_hz()` (pitch.c:13): `f = n · c / (2L)`, with `c` the
   speed of sound (343.2 m/s). Longer tube → lower note; partial 2 is twice partial 1, an octave up.
6. **Naming the note**: `pitch_describe()` (pitch.c:19) converts Hz to a MIDI note number,
   `69 + 12·log2(f / 440)` (A4 = 440 Hz = MIDI 69; 12 semitones per doubling), rounds it to the nearest
   equal-tempered note and keeps the remainder as **cents** (1/100 of a semitone).

Why the 5th and 7th partials read −14 and −31 cents: a tube's natural resonances are exact integer
multiples of the fundamental, but equal temperament divides the octave into 12 equal steps. The 5th
harmonic is a "pure" major third, 13.7 cents below the tempered one; real trombonists adjust the slide for
exactly that, and SlideLab shows it honestly instead of hiding it.

## 6. Handing the note to the audio thread: `ParamQ` (src/paramq.c)

The main thread has the new frequency; the audio thread needs it. If both touched the same struct
directly, the audio thread could read it **halfway through** being written (a "torn read": new frequency,
old breath) and the result would be unpredictable. The usual fix, a lock (mutex), is dangerous in audio: if
the main thread holds the lock while the OS pauses it, the audio thread waits, misses its deadline, and
you hear a click.

`ParamQ` is a **triple buffer**: three copies of `SynthParams`. The writer fills its private copy, then
atomically swaps it into the "middle" slot (`paramq_publish()`, paramq.c:13); the reader atomically swaps
the middle slot for its own (`paramq_fetch()`, paramq.c:22). Each side only ever touches a buffer nobody
else is using, and the swap is a single atomic operation, so neither side ever waits. Old values are
simply overwritten: the audio thread only wants the newest note.

`SDL_MemoryBarrierRelease()` / `Acquire()` make sure the CPU has finished writing the buffer *before* the
other thread can see the swap (modern CPUs reorder memory operations otherwise).

## 7. Making the sound: `audio_callback()` → `synth_render()` (audio.c:30, synth.c:239)

```c
static void SDLCALL audio_callback(void *ud, Uint8 *stream, int len)
```

- `static` on a function means "only visible inside this .c file". SDL gets its address through
  `want.callback = audio_callback;` (a **function pointer**), so no other file needs its name.
- `void *ud` is "pointer to anything": SDL passes back whatever `want.userdata` was set to (our `Audio *`)
  without knowing its type. The first line casts it back: `Audio *a = (Audio *)ud;`.
- `Uint8 *stream, int len`: the buffer to fill, in bytes. SlideLab asked for floats, so it reinterprets
  the bytes as `float *out` and fills `len / sizeof(float)` samples.

It calls `paramq_fetch()` once (one consistent snapshot per buffer), then `synth_render()`, which works in
sub-blocks of 64 samples (`render_sub()`, synth.c:101). Per sub-block it:

1. handles note on/off/re-articulation (a small **state machine**: `SYN_IDLE → ATTACK → SUSTAIN → RELEASE`,
   enum `SynthState` in synth.h);
2. smooths the pitch toward the new target (line ~141: 6 ms normally, 20 ms for a jump of more than about
   0.7 semitone, which sounds like a lip slur);
3. computes the loudness of each harmonic (`synth_harmonic_amplitudes()`, synth.c:73: upper harmonics get
   stronger the harder you blow, the "brass rule");
4. per sample, adds up to 48 harmonics (additive synthesis) using a recurrence so that only one `sin` and
   one `cos` are computed per sample, adds a little filtered breath noise, and passes the result through a
   soft limiter so it can never exceed ±1.

The callback must never `malloc`, lock, print or read files: any of those can take unpredictable time, and
the sound card will not wait. That is why diagnostics use atomics (`SDL_AtomicSet`) and why the
`analysis.c` functions (which allocate) are only called from the UI thread.

## 8. Drawing a frame: `ui_draw()` (src/ui.c)

`ui_draw(UI *u, const App *app)`: `u` is not `const` because drawing changes the UI (the text cache, the
frame counter); `app` is `const` because drawing must never change the program state. The compiler
enforces that promise: writing `app->current = 0;` inside `ui_draw` would be a compile error.

Every string goes through `text()` (ui.c:114). Rendering text with FreeType and uploading it to the GPU is
expensive, so `text_lookup()` (ui.c:85) keeps each rendered string as a texture and reuses it next frame
(this cut the UI's CPU use from about 36 % to 16 % of one core).

## 9. Shutting down (main.c, after the loop)

When `app.running` becomes 0 (Esc or closing the window), `main()`:

1. saves sound settings, only if something changed (`settings_differ()`);
2. `audio_close(app.audio)`: `SDL_CloseAudioDevice()` stops the audio thread and **waits for it**, and
   only then is the `Audio` freed. Freeing first would let the callback use freed memory;
3. `ui_shutdown(&ui)`: destroys the cached textures, fonts, renderer and window, in that order, because
   each depends on the next;
4. `return 0;`: success.

The order is the reverse of creation. That is a general rule for cleaning up resources in C, where nothing
is freed for you.

## Header files, compiling and linking (how the pieces become one program)

Each `.c` file is compiled **separately** into an object file (`build/CMakeFiles/.../pitch.c.o`). To call a
function from another file, the compiler only needs its **declaration** (name, parameter types, return
type), which is what the `.h` files contain: `#include "pitch.h"` pastes that file in. The
`#ifndef SLIDELAB_PITCH_H / #define ...` lines ("include guards") stop a header being pasted twice.

Then the **linker** joins the object files and libraries (`libslidelab_core.a`, SDL2, SDL2_ttf, `libm`
for `sin`/`log2`) and connects every call to the function's actual code. Two different failures follow:

- a **compiler error** names a file and line (`ui.c:83: error: ...`): the code itself is wrong for the
  declarations it sees;
- a **linker error** says `undefined reference to ...` or `cannot find -l...` / `cannot find ....so`:
  the code compiled, but a function's code or a library file is missing.

Run `cmake --build build -v` to see the exact `cc` commands, including `-I` (where headers are searched)
and `-l` / library paths (what is linked).

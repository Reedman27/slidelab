# SlideLab exercises

Small exercises on the real SlideLab code, roughly in order of difficulty. Read
[WALKTHROUGH.md](WALKTHROUGH.md) first. You do not need to do them in one go, and getting one wrong is
part of the point: write down your prediction *before* checking.

Levels 1-2 have answers folded away at the end of each level. Levels 3-5 have hints only: try them, then
bring your attempt (and what the compiler said) for review.

Nothing here changes the program unless the exercise says so. For "change it and observe" exercises, use a
branch (`git switch -c practice`) and throw it away afterwards (`git switch overnight-2026-12-04` or `main`,
then `git branch -D practice`). The deliberately broken programs live in [exercises/](exercises/) and are
**not** part of the build.

## Level 1: reading declarations

1. Open `include/pitch.h`. What is the **return type** of `pitch_effective_length_m()`? What unit is the
   number it returns in (the name tells you)?
2. In the same header, `pitch_compute()` returns `void`. Where does its result go, then?
3. `include/slide.h`: which parameter of `slide_marker_s()` is a pointer, and can the function change the
   profile it points to? How can you tell from the declaration alone?
4. Find where `app_sounding()` is **declared** and where it is **defined** (`grep -rn app_sounding include src`).
   What does the `int` it returns mean: a count, an error code, or yes/no?

<details><summary>Answers, level 1</summary>

1. `double`; metres (`_m`).
2. Into the `PitchResult` that `out` points to: it is an "out parameter". The caller passes `&r`.
3. `const InstrumentProfile *p`. It cannot change the profile: `const` before the type means "read-only
   through this pointer"; the compiler rejects any write.
4. Declared in `include/app.h`, defined in `src/app.c`. It is yes/no (C99 code often uses `int` for
   booleans: 0 = false, anything else = true): 1 if the note is latched (Space) or held (Enter).
</details>

## Level 2: following data

5. Start at `ACT_TRIGGER_F` in `src/input.c` and follow a press of **F** all the way to the frequency the
   synth plays. List every function it passes through, with its file. (The walkthrough sections 4-6 help.)
6. `valve_effective_mask()` (src/valve.c). For the **dependent** bass profile, what does it return for
   mask 1, 2 and 3? Predict, then check with
   `./build/slidelab --instrument 5 --partial 2 --valves 2 --wav /tmp/x.wav --seconds 0.1`.
7. `pitch_describe()` (src/pitch.c) computes `pc = ((r->midi_note % 12) + 12) % 12;`. Why not just
   `r->midi_note % 12`? Hint: what is `-1 % 12` in C?
8. In `main.c`, `static App app;` has a comment about pointers. Which field points *into* `app`, and what
   would go wrong if someone wrote `App copy = app;` and then used `copy.inst`?

<details><summary>Answers, level 2</summary>

5. `input_handle_event()` → `keymap_lookup()` → `do_action()` → `valve_toggle()` (valve.c) changes
   `inst.valves.mask`; next frame `app_publish_audio()` (app.c) → `instrument_pitch()` → `pitch_compute()`
   → `pitch_effective_length_m()` → `valve_extra_length_m()` → `valve_effective_mask()`; the frequency
   goes into `a->play.freq_hz` → `audio_publish()` → `paramq_publish()`; on the audio thread
   `paramq_fetch()` → `synth_render()`.
6. 1 → 1 (F), 2 → 0 (G♭ alone does nothing on a dependent valve), 3 → 3 (both: D). The `--wav` line prints
   Bb2 for mask 2.
7. In C, `%` keeps the sign of the left operand: `-1 % 12` is `-1`, which would index `names[-1]`, outside
   the array. Adding 12 and taking `% 12` again maps every note to 0..11. (Real notes are never negative
   here, but the code is safe anyway.)
8. `app.inst.profile` points to `app.profiles[app.current]`. The copy's `inst.profile` would still point
   into the *original* `app`, so changes to `copy.profiles` (e.g. calibration) would not affect the copy's
   pitch: two objects silently sharing data.
</details>

## Level 3: predict, then change a constant

Do these on a practice branch.

9. `input_update()` (src/input.c) moves the slide at `0.6` slide units per second (`0.05` with Shift).
   How many seconds does holding Right take to go from 1st to 7th position? Change it to `1.2`, rebuild
   (`cmake --build build`), and check that it feels twice as fast.
10. `synth_params_default()` (src/synth.c) sets `vibrato_rate_hz = 5.3`. Predict what 8.0 sounds like
    (hint: think of a nervous singer). Change it, then render with `--vibrato 1 --wav vib.wav --seconds 3`
    and listen.
11. In `render_sub()` (src/synth.c, the line `tau = fabs(diff) > 0.0583 ? 0.020 : 0.006;`), what does
    `0.0583` mean in semitones? (`diff` is in octaves: multiply by 12.) Which musical action uses the
    20 ms branch? Hint: look at what `app_change_partial()` changes.

11b. Press **3** (tenor with F) and **F**. The gold ticks on the track get further apart toward the 7th
    position. Using the formula in `pitch_valve_position_s()` (src/pitch.c), explain why each F-side semitone
    needs *more* slide than the one before, and why the F-side positions are further apart than the grey Bb
    ones. Then: why does the function `return -1.0` for `semitones = 5` on this instrument? (Try
    `--instrument 3 --valves 1 --slide 1 --partial 2 --wav /tmp/x.wav --seconds 0.1`.)

## Level 4: the broken programs in `exercises/`

Each file says at the top how to build it and what it should print. For each one: build it, **copy the
first error or the wrong output into your notes**, explain it in your own words, fix it, and write one
sentence on how you would recognise the same mistake next time.

12. `exercises/ex1_missing_declaration.c`: a compiler error about a function.
13. `exercises/ex2_wrong_answer.c`: compiles cleanly, prints a wrong frequency. (Read the numbers first:
    which one is wrong, and by how much? That tells you where to look.)
14. `exercises/ex3_pointer.c`: a function that "does nothing".

## Level 5: write something small yourself

15. Add a function to `src/pitch.c` and declare it in `include/pitch.h`:

    ```c
    /* Frequency of the 12-TET note `midi` (A4 = 69 = 440 Hz). */
    double pitch_midi_to_hz(int midi);
    ```

    Then add a check to `tests/test_pitch.c` that `pitch_midi_to_hz(69)` is 440 and
    `pitch_midi_to_hz(57)` is 220 (use `CHECK_NEAR(value, expected, tolerance)` from `tests/test_common.h`,
    like the other checks in that file). Build and run
    `ctest --test-dir build -R pitch`. Bonus: `pitch_describe()` already contains this formula. Could it
    call your function instead?
16. **Design question, no code yet:** on a real trombone the F trigger is a thumb lever you *hold*; in
    SlideLab, **F** *toggles* it. Write down: what would change for a player if F were held instead? Which
    function in `src/input.c` would change, and which SDL event tells you that a key was released? What
    should happen if the window loses focus while F is held? (Compare how Enter / `ACT_SOUND_HOLD` is
    handled.)

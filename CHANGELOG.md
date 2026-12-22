# Changelog

## Unreleased
- **Fixed:** `--sample-rate` of 8000 Hz or less gave the wrong pitch. The synth quietly ran at 48000 Hz while the WAV
  header kept the requested rate, so Bb3 at 8000 Hz played six times too low (19.4 Hz instead of 233 Hz). 8000 now
  works, and rates outside 8000..192000 are refused with a clear message and exit code 2.
- **Fixed:** `--seconds nan` crashed and `--seconds inf` reported success. Values outside 0..3600 are now refused.
- **Fixed:** `--slide nan` rendered at "nan Hz"; it now counts as slide position 0.
- **Fixed:** a failed write of a settings, keys or calibration file left the temporary file open.
- **Fixed: did not compile on Fedora 45** (SDL2_ttf 2.24). `include/ui.h` declared
  `typedef struct _TTF_Font TTF_Font;` itself, guessing SDL_ttf's private struct name; SDL2_ttf 2.24 renamed it to
  `struct TTF_Font`, so the two declarations conflicted ("conflicting types for 'TTF_Font'"). `ui.h` now includes
  `<SDL_ttf.h>` and uses the library's own declaration. First build and full test run on Fedora: 11/11 suites pass.
- **Faster: the UI uses less than half the CPU.** Measured on a Ryzen 5 / Radeon 610M laptop at 60 fps with a note
  sounding: 35-37 % of one core before, 15-16 % after. Every string on screen (about 100 per frame) was rasterised
  with FreeType, uploaded to the GPU and destroyed again every frame; skipping text entirely dropped the load to 10 %,
  so text was ~70 % of the cost. Rendered strings are now cached as textures (256-entry least-recently-used cache in
  `UI`, see `text_lookup()` in `src/ui.c`). Output is pixel-identical (seven reference screenshots compared byte for
  byte, also with the cache forced down to 8 entries so that every frame evicts).
- `--run-seconds` also prints the frame count and rate (`video: N frames in S s (F fps)`).
- **Fixed:** `--audio-buffer` values above 65535 wrapped silently (SDL keeps the size in 16 bits: 70000 became 4464,
  65536 became SDL's default). Values outside 32..8192 frames are now refused with a clear message and exit code 2.
  New CTest `cli_audio_buffer` runs the real executable (12 suites).
- **New: valve-side positions.** With a trigger down, the position table now lists that combination's own in-tune
  positions ("F 1".."F 5" on the Bb/F tenor: F, E, Eb, D, Db) instead of the notes at the Bb markers, and gold ticks
  on the slide track show where they are. Positions past the 7th marker are shown greyed as "past 7" (e.g. low C on
  F, which only exists ~32 cents sharp at 7th). New `pitch_valve_position_s()` (src/pitch.c), tested for exact
  intonation with and without calibration trims; with no valve it equals the Bb markers, and the no-valve screen
  is pixel-identical to before.
- Docs: `docs/WALKTHROUGH.md` (startup to sound, through the real source) and `docs/EXERCISES.md` with three
  standalone practice programs in `docs/exercises/` (not built by CMake).

## 0.4.2 - the static is gone
- **Fixed: the sound was staticy.** Measured on a rendered note, the breath noise sat only ~26 dB under the tone and
  reached all the way up to 24 kHz: a steady hiss like radio static. It is now band-limited to roughly 400 Hz-2.5 kHz
  with steeper filters, pulsed by the lip vibration so it blends into the note, ~45 dB under the tone while sustaining
  and stronger only on a tongued attack.
- **Fixed: grit at full breath.** All partials started in phase, giving tall narrow peaks (crest factor 3.7) that drove
  the soft limiter on 9-16% of samples. Each partial now has a fixed phase offset (golden angle * k^2): crest 2.2, peak
  ~0.55 at full breath and default volume, limiter transparent. Steady tones sound the same; the ear does not hear phase.
- Output is ~1.3 dB quieter at the same volume setting (headroom for the above).
- Tests: `audio` gains a not-staticy check (crest factor, peak headroom, noise level sustain vs attack).

## 0.4.1 - fixes
- **Fixed:** the key-hint bar at the bottom of the window showed wrong keys for the last few actions ("Left calibrate",
  "Right quit", "Space/Return attack"...). `keymap_key_name()` reused 8 buffers but the hint lines ask for up to 14
  names at once. Now 32 (`KEYMAP_NAME_RING`), with a regression test that holds every action's name at once.
- **Fixed:** no text on Fedora. The font search did not know Fedora's font directories (`dejavu-sans-fonts/`,
  `google-noto/`, `liberation-sans/`).
- **Fixed:** the waveform panel's zero line ran through the "no audio output" message in silent mode.
- README: Fedora build instructions (Gentoo kept).

## 0.4.0 - configurable keys and saved sound settings (Milestone 6 items)
- **Key bindings** (`keymap.c`): every action except 1-9 (instrument select), the calibration-mode keys and the mouse
  is rebindable through `keys.conf`. `slidelab --dump-keys > ~/.config/slidelab/keys.conf` writes the current bindings
  as an editable starting point. Unlisted actions keep their default. A key bound twice, a reserved key, an unknown
  key or action, or a malformed line is rejected with the line number and the defaults stay in force. The on-screen help
  and the key hints in the Playing panel are generated from the live bindings, so they always match.
- **Saved sound settings** (`settings.c`): breath, tone, volume, attack, release, vibrato, articulation and the last
  instrument are restored on start and saved on exit, but only if you changed something during the session. Values are
  clamped to what the UI allows; bad files are ignored with a warning.
- **Fixed:** the default instrument was the alto (an off-by-one in `--instrument` handling since 0.1). It is now
  `--instrument N`, else the instrument used last time, else the tenor.
- **Fixed during development:** a use-after-free in the key-binding error messages was caught by the new tests
  before release (error text was formatted after the file buffer was freed).
- New `configfile.c`: shared per-user file plumbing (config directory, atomic write); calibration now uses it.
- Command line: `--config-dir DIR` (replaces `--calibration-dir`, which still works), `--no-settings`, `--dump-keys`,
  and `--press K1|K2|...` to feed key presses through the real input path for scripted smoke tests.
- Tests: new `settings` and `keymap` suites (11 total), clean under ASan/UBSan with leak detection, plus a scripted
  full-application session.

## 0.3.0 - persistent user calibration
- New `calibration.c` (no SDL): per-instrument calibration files that override the profile's trims, so measurements
  of a real horn survive restarts without editing the shipped JSON. Position trims (where positions 2-7 sit on the
  slide) and valve trims (attachment tubing length). Files live in `$SLIDELAB_CONFIG_DIR`, else
  `$XDG_CONFIG_HOME/slidelab`, else `~/.config/slidelab`, as `<instrument>.cal.json`; written atomically.
- Safe by construction: trims are limited (positions +-45 cents so neighbouring markers can never cross, valves
  +-50), a bad or empty file is rejected with a warning and leaves the profile untouched, edits that fail roll back.
- In-app calibration mode (**C**): PgUp/PgDn select a parameter (slide snaps to that marker), `,` `.` trim by 1 cent
  (Shift: 0.1), Backspace resets one, Delete resets all, **S** saves. The panel shows each marker's distance in cm
  and each valve's tubing length, plus saved / unsaved / nominal status. The instrument panel says "(calibrated)".
- Command line: `--no-calibration`, `--calibration-dir DIR`, `--calibrate`.
- Tests: new `calibration` (path, round trip, rollback on bad files, limits, parameter editing, marker behaviour)
  and `app_cal` (the whole player workflow incl. restart and unwritable directory). 9 suites, clean under
  ASan/UBSan with leak detection.

## 0.2.1 - dependent double-valve fix
- Dependent bass profile: the second (Gb) lever now does nothing unless the first (F) lever is also down, as on
  a real stacked/dependent horn (it sits on the F attachment's tubing). Previously it wrongly sounded a Gb on its
  own. Fixed centrally in `valve_effective_mask()`, so pitch, the configuration label and the synth all agree.
  The lever state is still remembered; the UI shows "no effect without F". Independent bass unchanged.
- Tests updated: valve and pitch suites assert the corrected dependent behaviour.

## 0.2.0 - Milestone 3: audio
- Additive brass synthesizer (`synth.c`): 48 phase-locked partials, brass-rule spectrum with bell model,
  breath/dynamics, tone, volume, attack/release envelopes, tongued vs legato articulation (onset chiff,
  re-articulation on partial change), vibrato with delayed fade-in, breath noise, soft limiter.
- SDL2 audio output (`audio.c`): mono float, configurable rate and buffer, callback with diagnostics
  (load, peak load, overruns), scope ring, graceful fallback to silent mode when no device opens.
- Wait-free UI-to-audio state transfer (`paramq.c`): triple buffer with atomics; consistent snapshot per callback.
- UI: playing-controls panel, live waveform (zero-crossing trigger), log-frequency spectrum with expected-partial
  ticks, audio diagnostics line. Window is now 1100x920.
- New keys: Space, Enter (hold), A/Z + wheel, comma/period, minus/equals, brackets, semicolon/quote, V, T.
- Command line: `--no-audio`, `--sample-rate`, `--audio-buffer`, `--sound`, `--breath`, `--tone`, `--vibrato`,
  `--tongued`, `--attack-ms`, `--release-ms`, `--wav`, `--seconds`, `--run-seconds`.
- Offline WAV render (`wavio.c`) using the same synth as the callback.
- `analysis.c`: FFT magnitude, Goertzel, frequency estimator, centroid (display and tests).
- Tests: new `audio`, `paramq`, `device` suites (7 total). Clean under ASan and UBSan.
- `app.c` split out of `input.c`.

## 0.1.0
- CMake project (C99, SDL2, SDL2_ttf), acoustics core in a separate static library.
- Five JSON instrument profiles: alto Eb, tenor Bb, tenor with F, bass independent, bass dependent.
- Pitch engine: effective length, partials 1-12, note name / octave / cents vs 12-TET.
- Continuous slide (mouse + keyboard), seven calibrated position markers, independent valve states.
- UI: schematic trombone, pitch readout and cents meter, partial table, seven-position table.
- Tests: pitch, slide, valve, profile (CTest).

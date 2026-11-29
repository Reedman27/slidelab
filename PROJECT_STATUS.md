# SlideLab project status

**Version:** 0.4.2 (Milestones 1, 2 core, 3 and 4 profiles)
**Updated:** 2026-11-29

## Decisions
- C99 only, SDL2 + SDL2_ttf, CMake/CTest. `slidelab_core` (pitch, synth, analysis, WAV) never touches SDL.
  `slidelab_audio` (SDL audio device + mailbox) sits on top of it; the UI executable sits on top of that.
- Slide coordinate `s` in [0,1] is linear in physical distance; s = 1 is the 7th-position marker.
- Valve state is a bitmask (bit0 = F, bit1 = Gb) read fresh every frame, never assumed constant between notes.
- Pitch = `n c / 2L`, `L = L_main + valves + 2 * slide`; calibration via trim cents in profiles.
- Profiles are flat JSON parsed by a tiny built-in reader. Note names are ASCII (Bb); the UI swaps in the flat sign.
- Audio: UI -> audio goes through a wait-free triple buffer of `SynthParams`; audio -> UI (diagnostics, scope) is
  atomics only. Callback does no allocation, I/O, logging or locking.
- Synth is additive with one master phase and Chebyshev recurrence; spectrum follows the brass rule + bell model.
  Pitch is locked to the pitch engine's frequency (no lip bending yet).
- Calibration is a per-user overlay on the profile (never edits shipped JSON): trims only, hard limits so markers
  cannot cross, bad files rejected whole, edits roll back on failure. 1 cent of position is about 1 mm of slide.
- Per-user files (`keys.conf`, `settings.json`, `<instrument>.cal.json`) share `configfile.c`: config directory resolution, atomic
  write (temp file + rename). Every loader is all-or-nothing: a bad file never leaves state half-applied and never stops the app.
- Tests are deterministic and offline except `paramq` (0.5 s stress) and `device` (SDL dummy driver, SKIPs if
  no driver).

## Done
0.4.2: static fixed (breath noise band-limited, pulsed, -45 dB; per-partial phase offsets, crest 3.7 -> 2.2). Player reported 0.4 as staticy on his system.
0.4.1: help-bar key names fixed, Fedora font paths and build steps. The player now uses Fedora (glibc); Gentoo stays documented.
0.4.0: configurable key bindings (`keys.conf`), saved sound settings + last instrument, default instrument fixed (was alto).
0.3.0: persistent user calibration (position + valve trims) with in-app editing and file storage.
0.2.1: dependent double valve corrected (second lever alone has no effect), verified against Wikipedia and Doug Yeo's valve FAQ.
Window, instrument selector, schematic trombone, mouse/keyboard slide, triggers, pitch/cents display, partial
table, five profiles, audio engine, playing controls, waveform + spectrum, diagnostics, WAV export, 7 test suites.

## Next
Prioritised from an external review of 0.2 (agreed): musical accuracy over features. Order: (a) embouchure / lip
bending and breath-to-pitch (flat when soft), (b) bore and bell influencing resonance and spectrum, (c) ~~tuning
adjustments + saved calibration~~ (done in 0.3.0, per-instrument sound settings not yet saved), (d) better bass double-trigger illustration, (e) validation by ear.
Points (a) and (b) need real playing/listening data to set magnitudes, so they wait for the validation checklist.
1. **Musical validation by ear (needs the player).** See checklist below.
2. Milestone 5 (acoustics lab): per-instrument tuning tendencies (`tuning.c`), real bore/bell influence on
   resonance, breath-to-pitch coupling (flat when soft), alternate-position display, lip-reed model experiments,
   spectrum refinements (harmonic display panel D).
3. Milestone 6 (polish) remaining: audio settings screen (device/rate/buffer picker), Fedora RPM spec / Gentoo ebuild packaging notes, user
   documentation pass. (Saved settings, calibration and key bindings are done.)

## Listening / validation checklist (tenor, no F attachment)
Run `./build/slidelab`, press **2**, **Space**, then:
- Slide 1st position, partial 2 should read Bb2 +0 cents; Up arrow gives Bb3, F4, Bb4 (partials 4, 6, 8) in tune.
- Walk positions 1-7 on partial 4 (Bb3, A3, Ab3, G3, Gb3, F3, E3): do the position markers feel like your slide?
- Partial 5 (D4) and partial 7 (Ab4) should be flat of 12-TET by ~14 and ~31 cents: right direction and size?
- Does breath 0.3 / 0.6 / 1.0 sound like p / mf / ff, or is the brightness change too small or too large?
- Do T (tongued vs legato), V (vibrato) and the attack/release keys behave like a real tenor?
- Is the sound too buzzy or too thin? Use `, / .` for tone. Tell me which direction to retune the spectrum model
  (`synth_harmonic_amplitudes()` in `src/synth.c`; the two numbers that matter are the dB-per-partial slope and
  the bell low-pass corner).
- Does a fast slide sweep sound like a smooth glissando with no zipper noise?

## Open items
- Verify the build on the player's Fedora machine (sdl2-compat), and on Gentoo.
- Bass double-trigger illustration: the schematic shows the trigger buttons but draws no attachment tubing.
- Real-instrument calibration of profile numbers (fundamental, valve semitones, position trims).
- SDL cannot report device-level underruns; "overruns" only counts callbacks that exceeded their time budget.

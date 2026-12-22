# SlideLab

> **If you are reading this on Forgejo, you cannot commit or do anything here, as these repositories are mirrors. Go to [https://github.com/Reedman27/slidelab](https://github.com/Reedman27/slidelab) instead.**

[![CI](https://github.com/Reedman27/slidelab/actions/workflows/ci.yml/badge.svg)](https://github.com/Reedman27/slidelab/actions/workflows/ci.yml)
[![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue.svg)](LICENSE)
![Version](https://img.shields.io/badge/version-0.4.2-blue)
![Language: C99 + SDL2](https://img.shields.io/badge/language-C99%20%2B%20SDL2-555555)

**SlideLab is a cross-platform trombone simulation and acoustics application**
written in C99 with SDL2. Work the slide, press the valves, push some air, and
hear (and see) what the horn does.

| | |
|---|---|
| **Play it** | Build on [Fedora](#build-on-fedora) or [Gentoo](#build-on-gentoo), then read [Playing it](#playing-it) and [Controls](#controls) |
| **Tune it** | [Calibrating to your own horn](#calibrating-to-your-own-horn) · [Instruments](#instruments-profilesjson) |
| **Build on it** | [Acoustic model](#acoustic-model) · [Contributing](CONTRIBUTING.md) · [Changelog](CHANGELOG.md) · [Project status](PROJECT_STATUS.md) |

What's in it today:

- **The instrument model** (0.1): continuous slide, independent valves, a pitch engine and five instrument profiles
  from alto to bass double-valve.
- **Sound** (0.2): an additive brass synthesizer on a real-time SDL2 audio callback, with breath, dynamics, tone,
  vibrato and articulation controls, a live waveform and spectrum display, and audio diagnostics. 0.4.2 removed the
  static and grit from the tone.
- **Calibration to your own horn** (0.3): per-instrument position and valve trims, saved between runs.
- **Your own keys and saved sound settings** (0.4): every key except 1-9 and the calibration keys can be rebound in `keys.conf`, and sound settings
  and the last instrument are remembered.

---

## Build on Fedora

```sh
sudo dnf install SDL2-devel SDL2_ttf-devel cmake ninja-build gcc dejavu-sans-fonts
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/slidelab
```

On current Fedora `SDL2-devel` is provided by `sdl2-compat` (SDL2 running on top of SDL3); SlideLab works with it unchanged.

## Build on Gentoo

```sh
doas emerge --ask media-libs/libsdl2 media-libs/sdl2-ttf dev-build/cmake dev-build/ninja media-fonts/dejavu
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/slidelab
```

Needs SDL 2.0.6 or newer (Fedora and Gentoo both ship far newer). A TTF font is needed for text. SlideLab searches `$SLIDELAB_FONT`,
`assets/fonts/DejaVuSans.ttf`, then the usual DejaVu / Noto / Liberation locations.
Profiles are found via `--profiles DIR`, `$SLIDELAB_PROFILES`, `./profiles`, the install prefix, then the source tree.

Install: `cmake --install build --prefix ~/.local`

If the sound is routed oddly (PipeWire / PulseAudio / ALSA), SDL picks the driver; override with
`SDL_AUDIODRIVER=pipewire|pulseaudio|alsa ./build/slidelab`. If the sound crackles or clicks (as opposed to a steady hiss), the buffer is probably running dry: try `--audio-buffer 1024`,
and `--run-seconds 10` prints the callback load and overrun count.

---

## Playing it

1. Pick an instrument (1-5).
2. Press **Space** (latches the note on) or hold **Enter** (sounds only while held, a new tongued note each press).
3. Move the slide with the mouse or Left/Right. The pitch glides continuously with it.
4. **Up/Down** change partial. In *tongued* mode a sounding note is re-articulated on the new partial;
   in *legato* mode it is a lip slur (a quick glide with no gap).

The note you hear is exactly the note shown in the pitch panel: the synthesizer is fed by the pitch engine.

## Controls

Every key below can be changed (see *Your own keys and saved settings*), except 1-9, the mouse controls, Shift = fine
movement, and the calibration-mode keys. In the Playing panel the first key of each pair increases and the second decreases.

| Input | Action |
| --- | --- |
| Mouse drag (slide area) | Continuous slide movement |
| Left / Right | Move slide (hold Shift for fine) |
| Up / Down | Change partial (harmonic) |
| F / G | Toggle F trigger / G-flat trigger (or click the trigger) |
| 1-5, Tab, or click tabs | Select instrument |
| R | Reset slide |
| **Space** | Latch sound on / off |
| **Enter** (hold) | Sound while held |
| **A / Z**, mouse wheel | Breath up / down |
| **, / .** | Tone darker / brighter |
| **- / =** | Master volume |
| **[ / ]** | Attack shorter / longer (3-500 ms) |
| **; / '** | Release shorter / longer (10-1500 ms) |
| **V** | Vibrato on / off |
| **T** | Tongued / legato articulation |
| **C** | Calibration mode on / off (see below) |
| Esc | Quit |

Below about 3 % breath the lips do not buzz and nothing sounds (the Breath bar turns red).

## Your own keys and saved settings

Everything personal lives in `~/.config/slidelab/` (or `$XDG_CONFIG_HOME/slidelab`, or `--config-dir DIR`). All files are
small text, safe to edit or delete, and a bad one is ignored with a warning on stderr rather than stopping the program.

| File | What it holds | Written when |
| --- | --- | --- |
| `keys.conf` | key bindings | by you |
| `settings.json` | breath, tone, volume, attack, release, vibrato, articulation, last instrument | on exit, if you changed something |
| `<instrument>.cal.json` | calibration trims | when you press S in calibration mode |

Key bindings: start from the current ones with

```sh
mkdir -p ~/.config/slidelab && ./build/slidelab --dump-keys > ~/.config/slidelab/keys.conf
```

then edit lines like `breath_up = W`. Names are SDL key names (`Space`, `Return`, `Tab`, `Left`, `A`, `,`, ...). You can list only
the actions you want to change, but two actions cannot share a key, so to swap A and Z list both. Errors are reported with
the line number, and the defaults stay in force until the file is valid.

Settings are restored at start-up. `--instrument` always wins for the instrument; options like `--breath` apply to that run.
`--no-settings` neither reads nor writes `settings.json`. With nothing saved, SlideLab starts on the tenor.

## Calibrating to your own horn

The shipped profiles are nominal (ideal tubing, ideal position spacing). Calibration records how *your* horn
differs, and it is remembered between runs.

Press **C**. Pick a parameter with **PgUp / PgDn**: positions 2-7, then each valve. Selecting a position moves the
slide onto that marker. Nudge with **,** and **.** (1 cent; hold Shift for 0.1). **S** saves, **Backspace** resets
the selected trim, **Delete** resets all of this instrument's trims, **C** leaves the mode.

- A *position trim* moves where that position sits on the slide. Rule of thumb: **1 cent is about 1 mm** of slide
  travel, and the panel shows the marker's distance in cm, so you can compare with a ruler on your own slide.
  The pitch at a marker always stays in tune (that is what a position *is*); what changes is where on the slide
  you reach it, and therefore the pitch everywhere in between.
- A *valve trim* lengthens or shortens that attachment's tubing, shifting every note played with it.
- Limits: positions +-45 cents, valves +-50. Edits are only kept if you press **S**.
- Files: `~/.config/slidelab/<instrument>.cal.json` (or `$XDG_CONFIG_HOME/slidelab`, or `$SLIDELAB_CONFIG_DIR`).
  They are small JSON and safe to edit or delete. A bad file is ignored with a warning on stderr.
- `--no-calibration` runs on the nominal profiles; `--calibration-dir DIR` uses another folder.

## Instruments (profiles/*.json)

| Key | Profile | Valves |
| --- | --- | --- |
| 1 | Alto Eb | none |
| 2 | Tenor Bb | none |
| 3 | Tenor Bb/F | F |
| 4 | Bass, independent double | F, Gb (both = D) |
| 5 | Bass, dependent double (alternate) | F, Gb (Gb works only with F down; both = exact D) |

## Command line

```
slidelab [--profiles DIR] [--instrument N] [--slide S] [--valves MASK] [--partial N]
         [--no-audio] [--sample-rate HZ] [--audio-buffer FRAMES] [--sound]
         [--breath B] [--tone T] [--vibrato 0|1] [--tongued 0|1] [--attack-ms MS] [--release-ms MS]
         [--wav FILE.wav [--seconds S]] [--run-seconds S] [--screenshot FILE.bmp]
         [--config-dir DIR] [--no-calibration] [--no-settings] [--dump-keys] [--calibrate] [--press 'K1|K2|...']
```

`--profiles DIR` loads instrument profiles from another directory instead of `profiles/`. `--valves` is a bitmask:
1 = F trigger, 2 = Gb trigger.

`--wav` renders the current note offline with the same synthesizer (no window, no sound card), which is handy for
listening tests and for diffing against recordings of a real horn. Example, tenor, 2nd partial, 1st position:

```sh
./build/slidelab --instrument 2 --partial 2 --breath 0.8 --wav bb2.wav --seconds 3
```

`--run-seconds S` runs the normal loop for S seconds and prints the frame rate and the audio diagnostics; combined with
`--screenshot` it captures a frame after the audio has been running. Headless smoke test (`--press` feeds key presses through the real input path, `|`-separated; use `--config-dir` so a test never touches your real files):

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build/slidelab --config-dir /tmp/sl --instrument 4 --press 'F|G|Space|A' --run-seconds 2 --screenshot out.bmp
```

---

## Acoustic model

Pitch (unchanged from 0.1):

- Effective length `L = L_main + L_valves + 2 * d_slide`; partial `n` sounds at `f = n c / (2L)`.
  Partial 1 is the pedal; partial 2 is the usual 1st-position note (Bb2 on a Bb tenor).
- Valve tubing is `L_main * (2^(semitones/12) - 1)`. The same slide distance lowers the pitch *less* with a valve
  engaged. Independent bass valves simply add, so the combined "D" is about 8 cents flat of nominal; the dependent
  profile sets an exact D.
- Calibration: `position_trim_cents[k]`, `valveN_trim_cents`. Cents are against 12-TET, A4 = 440 Hz.
- Valve-side positions (shown in gold when a trigger is down): the slide point where the tube with valves, `L_main +
  L_valves`, is `2^(k/12)` times longer, i.e. k semitones below that combination's open note. A Bb/F tenor fits 5 of them
  on the slide (F to Db); low C would need slide past the 7th position.

Sound (new):

- `x(t) = sum_k A_k sin(2 pi k f t)`, up to 48 partials, all phase-locked to one master phase, evaluated with a
  Chebyshev recurrence (one `sin` + one `cos` per sample). Partials stop short of the Nyquist limit, so a very high
  note cannot alias.
- Spectrum: each partial steps down by a number of dB that shrinks as you blow harder (the brass rule: upper
  partials grow faster than the fundamental), shaped by a bell model (weak radiation below ~180 Hz, a low-pass
  corner that rises with dynamics). *Tone* moves both. Output is normalised to a fixed RMS so loudness (breath,
  0 to -36 dB) is independent of brightness.
- Envelope: smoothstep attack and release. Tongued attacks add a short brightness burst ("chiff").
- Pitch: slide and valve motion is smoothed (6 ms); partial jumps take a 20 ms lip-slur glide.
- Vibrato: +/-22 cents at 5.3 Hz by default, fading in 0.18 s after the attack and out on release.
- A little band-limited breath noise (about -26 dB relative to the tone at the default).
- A transparent soft limiter keeps the output inside +/-1.

Real-time architecture:

- The UI publishes a `SynthParams` snapshot every frame into a wait-free triple buffer (`paramq`). The audio
  callback fetches one whole, consistent snapshot per callback. No locks, no allocation, no I/O, no logging in the
  callback; diagnostics and the scope ring use atomics only.
- `slidelab_core` (pitch + synth + analysis) has no SDL dependency and is tested offline.

## Tests

`ctest` runs twelve suites:

| Suite | Checks |
| --- | --- |
| `pitch`, `slide`, `valve`, `profile` | as in 0.1 |
| `audio` | silence, pitch accuracy to 0.5 cent across 58 Hz - 1.5 kHz, exact integer harmonic series, louder and brighter with breath, tone control, never exceeds full scale (incl. NaN), no aliasing at 3.7 kHz, attack/release shape, no clicks at the harshest envelope settings, continuous glide across an octave sweep, vibrato depth and off-state steadiness, tongued vs legato onset, re-articulation dip, slur has no gap, chunk-size independence, whole-chain check (profile -> slide/valves -> pitch engine -> synth), WAV writer, FFT self-check |
| `calibration` | calibration file path, save/load round trip, rollback on bad files, trim limits, parameter editing, that calibrating moves the marker and not the music |
| `app_cal` | the player's workflow end to end: toggle, select, nudge, save, restart, restore; selection stays valid across instruments; unwritable directory is reported |
| `settings` | save/load round trip, clamping to UI ranges, garbage and non-finite values rejected, hostile instrument names, unwritable location |
| `keymap` | defaults are consistent (no duplicate or reserved keys), file round trip for every default key name, partial files, every kind of error with line numbers, collision and swap handling |
| `paramq` | mailbox semantics, 0.5 s two-thread stress with no torn or out-of-order snapshots |
| `device` | opens the real SDL audio path (dummy driver), callback runs, sound reaches the output, release goes silent. Reports SKIPPED if no audio driver exists |
| `cli_audio_buffer` | the real executable refuses an out-of-range `--audio-buffer` instead of silently wrapping it |

## Learning the code

[docs/WALKTHROUGH.md](docs/WALKTHROUGH.md) follows one run of SlideLab from `main()` to the speaker through the real
source, explaining the C along the way (return types and `void`, pointers and `const`, structs, bitmasks, headers,
compiling and linking, the real-time audio rules). [docs/EXERCISES.md](docs/EXERCISES.md) has graded exercises on the
same code, including small deliberately broken programs in `docs/exercises/` (not part of the build).

---

## Known limitations

- **Nobody has listened to it yet.** The spectral model is based on the standard brass rule and checked by
  measurement, not by ear. Expect it to need tuning against a real tenor (see PROJECT_STATUS.md for a checklist).
- Pitch is locked to the partial: no lip bending, no embouchure control (the spec's "Embouchure" control is deferred
  to the lip-reed model). Breath does not yet shift pitch (real horns go flat when soft).
- Timbre is approximate (additive model; partial phases are fixed offsets chosen to keep peaks low, not measured).
- Mono output. Valve changes move the pitch instantly (no transition time).
- `overruns` counts callbacks that took longer than the buffer they produced. SDL does not report device-level
  underruns, so those are not counted.
- Bore and bell values in profiles are still informational. Profile numbers are nominal; use calibration mode to adapt them to a real horn (the trims you save are only as good as your measurements).
- Built and tested on Ubuntu 24.04 (SDL 2.30, GCC, incl. ASan/UBSan) and, since December 2026, on Fedora 45
  (GCC 16, sdl2-compat 2.32, SDL2_ttf 2.24): 12/12 test suites pass, the window runs on X11 with the DejaVu font,
  60 fps. On Fedora the sanitizer runtimes are separate packages (`sudo dnf install libasan libubsan`) and were not
  installed, so the Fedora build has not been checked under ASan/UBSan. Nobody has *listened* to it on Fedora yet
  (all audio checks so far used the dummy driver). Gentoo: not built.
- Deferred from the spec's source tree: `tuning.c`, `harmonics.c`.
- Calibration covers position and valve trims only. Sound settings are global, not per instrument. Key names follow SDL's
  naming and layout handling, so non-US keyboards may show different names for punctuation keys; `--dump-keys` always shows what SDL calls them on your machine.

---

## Development & AI Assistance

SlideLab was developed with substantial assistance from Anthropic's Claude AI
models, Claude Opus (including Opus 5.6).

These models assisted with software architecture, implementation, debugging,
code reviews, testing, documentation, and ongoing development.

The project is maintained by Reedman27, who directs development, makes project
decisions, reviews changes, and tests the results.

AI-assisted development is an important part of the project's workflow, with
changes subject to testing and review.

*SlideLab is an independent project. It is not affiliated with, sponsored by,
or endorsed by Anthropic.*

---

## Contributing

Bug reports, ideas and pull requests are welcome. See
[CONTRIBUTING.md](CONTRIBUTING.md) for the build, test and coding rules.
Version history is in [CHANGELOG.md](CHANGELOG.md) and the roadmap is in
[PROJECT_STATUS.md](PROJECT_STATUS.md). Reports from people who actually play
trombone are especially welcome.

## Bugs and support

- **Found a bug or have an idea?** [Open an issue](https://github.com/Reedman27/slidelab/issues).
- SlideLab is a personal project maintained in spare time. Help is best-effort
  and there's no support SLA.

## Project status

SlideLab is actively developed. The test suites pass on Ubuntu 24.04 and
Fedora 45, but nobody has listened to it critically yet; see
[Known limitations](#known-limitations).

## License and credits

SlideLab is released under the [GNU General Public License, version 2](LICENSE)
(`GPL-2.0-only`). © 2026 Reedman27.

- Window, input and audio by [SDL2](https://www.libsdl.org/) (zlib) and text
  rendering by SDL2_ttf (zlib).

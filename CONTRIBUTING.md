# Contributing to SlideLab

Thanks for taking a look. SlideLab is a small C99 / SDL2 project, so the workflow is simple.

## Build and test

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

For a headless run (no window, no sound card):

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ctest --test-dir build --output-on-failure
```

See `README.md` for per-distro dependency lists.

## Ground rules

- **C99 only**, no compiler extensions. The build uses `-Wall -Wextra` (and `-pedantic` for tests); keep it warning-free.
- `slidelab_core` (pitch, synth, analysis, WAV) must never depend on SDL.
- The audio callback must not allocate, lock, do I/O, or log. See the real-time notes in `README.md`.
- Per-user files are loaded all-or-nothing: a bad file must never leave state half-applied or stop the app.
- Add or update a test in `tests/` for any behaviour change, and keep tests deterministic and offline.

## Changes

1. Branch from `main`.
2. Keep commits focused, with a short imperative subject line ("Fix valve trim clamp").
3. Update `CHANGELOG.md` and, if relevant, `PROJECT_STATUS.md` and `README.md`.
4. Open a pull request; CI builds with GCC and Clang and runs the test suite.

## Reporting bugs

Please include your distro, SDL version, how you built it, the exact command line, and for audio problems the output of
`./build/slidelab --run-seconds 10`.

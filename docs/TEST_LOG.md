# TEST_LOG.md — CPU and latency per milestone

Per `CLAUDE.md` §6: logged here each milestone.

## M1 — repo, CMake, JUCE pinned, pass-through

- **Reported latency:** 0 samples, both before any `latencyMode` concept exists (M1 has no modules that add latency; `setLatencySamples(0)` is called explicitly in `prepareToPlay`).
- **CPU:** not meaningfully measurable yet — M1 is a multiply-by-a-smoothed-gain pass-through, no DSP of consequence. Will start logging real numbers from M3 (pitch detector) onward, where it matters.
- **Local sanity build (Linux, not part of CI):** configured and built with CMake + Ninja, GCC 13.3.0, JUCE 9.0.7. Built `YoVox_VST3` and `YoVox_Standalone` (Debug). Ran the `YoVoxTests` suite (5 tests: unity pass-through, bit-exact bypass, output-gain accuracy after smoothing settles, no NaN/Inf across block sizes 1/3/7/512/8192, mono bus support) — all passed. Ran `pluginval` v1.0.4 at `--strictness-level 5` against the built `.vst3` under Xvfb (no display otherwise available in this container) — **SUCCESS**, covering plugin scan, cold/warm open, editor open (incl. while processing), audio processing and automation at 44.1/48/96 kHz across block sizes 64–1024, state save/restore, and bus enable/disable.
- **Not yet done (needs Shayne, in Ableton):** the actual acceptance test from `CLAUDE.md`'s M1 row — "Loads in Ableton, passes audio, no clicks; pluginval passes" on a real Mac or Windows machine. The GitHub Actions workflow (`.github/workflows/build.yml`) builds and pluginval-validates on `macos-latest` and `windows-latest` on every push — check that run's result too.

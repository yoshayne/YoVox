# TEST_LOG.md — CPU and latency per milestone

Per `CLAUDE.md` §6: logged here each milestone.

## M1 — repo, CMake, JUCE pinned, pass-through

- **Reported latency:** 0 samples, both before any `latencyMode` concept exists (M1 has no modules that add latency; `setLatencySamples(0)` is called explicitly in `prepareToPlay`).
- **CPU:** not meaningfully measurable yet — M1 is a multiply-by-a-smoothed-gain pass-through, no DSP of consequence. Will start logging real numbers from M3 (pitch detector) onward, where it matters.
- **Local sanity build (Linux, not part of CI):** configured and built with CMake + Ninja, GCC 13.3.0, JUCE 9.0.7. Built `YoVox_VST3` and `YoVox_Standalone` (Debug). Ran the `YoVoxTests` suite (5 tests: unity pass-through, bit-exact bypass, output-gain accuracy after smoothing settles, no NaN/Inf across block sizes 1/3/7/512/8192, mono bus support) — all passed. Ran `pluginval` v1.0.4 at `--strictness-level 5` against the built `.vst3` under Xvfb (no display otherwise available in this container) — **SUCCESS**, covering plugin scan, cold/warm open, editor open (incl. while processing), audio processing and automation at 44.1/48/96 kHz across block sizes 64–1024, state save/restore, and bus enable/disable.
- **CI (real Mac + Windows, GitHub Actions):** green on both `macos-latest` and `windows-latest` — build, unit tests, and pluginval (strictness 5) all pass. Final green run for this milestone: https://github.com/yoshayne/YoVox/actions/runs/49428092803
- **Ableton acceptance test — PASSED (Shayne, 2026-12-14).** Loaded on a real machine running macOS Big Sur (11.7.10). Input Trim, Output Gain, and Bypass all confirmed working correctly; audio passes through cleanly. M1's acceptance test from `CLAUDE.md` is fully satisfied.
- **Two real-world issues hit and fixed along the way (not DSP bugs — packaging/build-config issues), logged here since they'll matter for every future milestone's release too:**
  1. Unsigned/non-notarized builds trigger macOS Gatekeeper ("can't be opened because Apple cannot check it for malicious software"). Workaround for now: `xattr -cr` on the downloaded `.vst3`/`.component`. Proper fix is Apple notarization, scoped to M9 (release engineering) — expected and not a concern before then.
  2. `CMAKE_OSX_DEPLOYMENT_TARGET` was being set *after* `project()` in `CMakeLists.txt`, which CMake silently ignores (the cache variable already exists by then, defaulted to the CI runner's installed SDK version). The plugin built and passed CI but could not actually run on Shayne's Big Sur machine. Fixed by moving the `set()` call before `project()`; see `docs/DSP_NOTES.md`. Added a CI step that inspects the compiled binary with `otool -l` and fails the build if the baked-in minimum macOS version is ever wrong again, since a build that merely *compiles* successfully isn't enough evidence on its own — this bug shipped once already despite a fully green CI run.

**M1 status: done.** Tagged `v0.1.0`.

## M2 — stable parameter IDs, APVTS, Quick/Studio shell, state round-trip, MacroEngine skeleton

- **Reported latency:** still 0 samples — no module adds latency yet.
- **CPU:** not meaningfully different from M1 — the new macro/module-bypass parameters aren't read in `processBlock` yet (see `docs/DSP_NOTES.md`), and the editor additions (`ChainStrip`, mode toggle, inert preset skeleton) are UI-thread only.
- **Local build (Linux, not part of CI), first pass:** configured and built with CMake + Ninja, GCC 13.3.0, JUCE 9.0.7 (Release). Ran `YoVoxTests` — now 13 tests total (the original 5 M1 `ProcessorTests`, 2 new M2 `ProcessorTests` covering full-state save/restore round-trip — every parameter plus `uiMode` — and uiMode-toggle bit-identical audio, and 6 new `MacroEngineTests` covering the neutral-identity requirement plus SPEC_DSP.md boundary/midpoint values for every macro) — all passed, exit code 0. Ran `pluginval` v1.0.4 at `--strictness-level 5` against the built `.vst3` under Xvfb — **SUCCESS**, including automation and editor-open checks against the new Quick/Studio editor.
- **Second pass, from a clean copy of the working tree (not just the one just built in place):** configured, built, and ran via `ctest` from scratch — build succeeded, `ctest` reported 100% passed (1/1, the `YoVoxTests` binary) — same discipline as M1's "verify from a fresh clone before committing."
- **CI (real Mac + Windows, GitHub Actions):** green on both `macos-latest` and `windows-latest`. Run: https://github.com/yoshayne/YoVox/actions/runs/49439555316
- **Manual Ableton test:** not yet done — per `CLAUDE.md`'s working style, stopping here for Shayne to test (see the M2 checklist in the reply to this milestone).

**M2 status: code complete, CI green. Awaiting Shayne's Ableton test before starting M3.**

## M3 — pitch detector (YIN), no correction; Studio live pitch display

- **Reported latency:** still 0 samples. The detector runs as a side analysis and never adds a sample of delay to the signal path (correction, which does add latency, starts M4).
- **CPU:** not measured yet with a real profiler (that's an M5 acceptance item), but the detector's only cost is one YIN analysis per hop (~every 5-6 ms at 48 kHz) plus a per-sample mono-sum - noticeably more than M1/M2 but still far from the vocal-mix chain's eventual full cost. Will start logging real numbers from M5 as `CLAUDE.md`'s table specifies.
- **Local build (Linux, not part of CI), first pass:** configured and built with CMake + Ninja, GCC 13.3.0, JUCE 9.0.7 (Release). Ran `YoVoxTests` — now 17 tests total (the 7 from M1/M2, 6 `MacroEngineTests`, and 4 new `PitchDetectorTests`: sines at 110/220/440/659 Hz each detected within ±5 cents, silence reported `UNVOICED` with `f0Hz == 0`, white-noise reported `UNVOICED` with `f0Hz == 0`, and a sine-to-noise transition correctly flips to `UNVOICED` with no fabricated pitch) — all passed, exit code 0. Ran `pluginval` v1.0.4 at `--strictness-level 5` against the built `.vst3` under Xvfb — **SUCCESS**, including automation across 44.1/48/96 kHz and block sizes 64-1024 with the detector running live during processing.
- **Second pass, from a clean copy of the working tree:** configured, built, and ran via `ctest` from scratch — build succeeded, `ctest` reported 100% passed.
- **CI (real Mac + Windows, GitHub Actions):** green on both `macos-latest` and `windows-latest`. Run: https://github.com/yoshayne/YoVox/actions/runs/49448204647
- **Manual Ableton test:** not yet done — stopping here for Shayne to test (see the M3 checklist in the reply to this milestone). This is also the first milestone where there's something genuinely new to *look at*: the Studio-mode Pitch tab now shows a real, live-updating note/cents/confidence/voicing readout instead of a placeholder.

**M3 status: code complete, CI green. Awaiting Shayne's Ableton test before starting M4.**

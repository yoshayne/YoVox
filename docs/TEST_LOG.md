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

## M4 — scale quantiser, TD-PSOLA pitch shifter, fixed latency, dry/wet alignment, target/correction display

- **Reported latency (at 48 kHz, from the `maxPeriodSamples = ceil(sampleRate/60)` formula in `docs/DSP_NOTES.md`):** Low = 1000 samples (~20.8 ms), High-Quality = 2000 samples (~41.7 ms). Verified by a new impulse test (see below) that an actual impulse through the processor appears exactly `getLatencySamples()` samples later in both modes — not just that the reported number looks reasonable.
- **CPU:** not measured with a real profiler yet (still an M5 acceptance item), but Pitch now does real per-sample work (PSOLA overlap-add) instead of M3's per-hop-only analysis. `pitchOn` off skips the per-sample analysis/synthesis marking and grain work entirely, not just crossfading it to silence - see `docs/DSP_NOTES.md`.
- **Local build (Linux, not part of CI), first pass:** configured and built with CMake + Ninja, GCC 13.3.0, JUCE 9.0.7 (Release). Ran `YoVoxTests` — now 22 test groups (the 17 from M1-M3, 2 new `ProcessorTests` M4 tests - impulse latency matches `getLatencySamples()` in both latency modes, and Mix at 50% with Pitch off reproduces the input delayed by exactly the reported latency with no comb-filtering - plus 4 new `PitchCorrectorTests`: `findNearestAllowedMidiNote` across key/scale and a Custom mask, quantiser hysteresis keeping D rather than flipping to a farther E then correctly switching to a clearly-closer E, and `getLatencySamples()` returning stable per-mode constants) — all passed, exit code 0. Also updated two pre-existing M1 gain-staging tests to explicitly turn `pitchOn` off and (for the unity-pass-through test) run a few warm-up blocks first, since Pitch's now-real fixed latency means a single untouched block no longer settles instantly — see `docs/DSP_NOTES.md`. Ran `pluginval` v1.0.4 at `--strictness-level 5` against the built `.vst3` under Xvfb — **SUCCESS**, including automation across 44.1/48/96 kHz and block sizes 64-1024 with the corrector running live during processing.
- **Second pass, from a clean copy of the working tree:** configured, built, and ran via `ctest` from scratch — build succeeded, `ctest` reported 100% passed.
- **CI (real Mac + Windows, GitHub Actions):** green on both `macos-latest` and `windows-latest`. Run: https://github.com/yoshayne/YoVox/actions/runs/49459188312 (Windows ~8.5 min; macOS ~35.5 min — expected, since the Mac job compiles a universal arm64+x86_64 binary, twice the compile work, plus the AU format Windows doesn't build at all).
- **Manual Ableton test:** not yet done — stopping here for Shayne to test (see the M4 checklist in the reply to this milestone). This is the first milestone where Pitch actually changes the audio: singing off-key with Key/Scale/Amount set should audibly pull toward the nearest note in the chosen scale, and the Studio Pitch tab now also shows the quantiser's **Target** note and the **correction** (in cents) actually being applied, alongside M3's detected note/cents/confidence/voicing.

- **First Ableton attempt (Shayne): could not test.** None of the M4 controls existed on screen: the parameters were only reachable through Ableton's generic parameter list. Fixed by adding the Pitch control panel and a global Mix knob (see `docs/DSP_NOTES.md`). Verified this time by running the Standalone build on a virtual display and screenshotting Quick mode, Studio mode and a non-Pitch tab before handing back. Unit tests (22 groups) and pluginval strictness 5 re-run and passed with the new editor.

- **CI for the controls fix:** green on both platforms. Run: https://github.com/yoshayne/YoVox/actions/runs/49467360165 (docs follow-up run 49468355488 also green).
- **Second Ableton attempt (Shayne): correction buzzed.** With Pitch on, the corrected signal was a buzz "separate from the incoming audio"; it disappeared with Bypass on or Mix at 0. Cause: the first-pass PSOLA cut almost every grain in half (see `docs/DSP_NOTES.md`, "M4 shifter rewrite"). Missed because no test ran voiced audio through the shifter.
- **Fix verified objectively before handing back.** New `PitchShiftQualityTests` feed an off-key harmonic tone through the whole processor with Pitch on (Chromatic, Correction 100%, Retune 0 ms) and measure the second 1.25-2.25 s:

  | Case | Output pitch vs target | Worst harmonic level change (2nd-6th) | Level change | Clean (harmonic vs everything else) |
  |---|---|---|---|---|
  | A3 +40 cents, Low | -0.00 cents | -0.26 dB | -0.10 dB | 53.1 dB |
  | A3 +40 cents, High-Quality | -0.00 cents | -0.26 dB | -0.10 dB | 53.1 dB |
  | E4 -35 cents, Low | +0.01 cents | -0.45 dB | -0.18 dB | 54.3 dB |
  | A4 +45 cents, Low | -0.06 cents | -0.97 dB | -0.19 dB | 52.9 dB |
  | A2 +30 cents, High-Quality | +0.04 cents | -0.47 dB | -0.16 dB | 53.6 dB |
  | A2 +30 cents, Low | +0.04 cents | -0.47 dB | -0.16 dB | 35.5 dB (narrower grains, see DSP_NOTES) |

  The clean input measures about 53 dB with the same ruler, so the shifter adds nothing measurable except in the deep-voice Low-latency case. **The same tests run against the old shifter fail every case** (11-16 dB clean, level -0.9 to -1.8 dB, zero-correction error 0.12), so they would have caught the buzz. With Correction at 0% the output equals the input delayed by the reported latency (max error 1.3e-7): Mix cannot comb-filter.
- **Rendered phrase (listening check):** a synthetic sung "ah" phrase (C4 E4 G4 E4 D4 C4, each 25-40 cents off, with vibrato) through C Major: median distance from the scale note 33.6 cents in the original, 6.1 cents at Retune 20 ms, 3.9 cents at Retune 0 ms; largest sample-to-sample step unchanged from the original (no clicks). The remaining few cents are mostly vibrato the detector's ~30 ms lag can't fully follow; the detector's lag is M5 work.
- **CPU (first real numbers, this Linux container, 48 kHz stereo, Release):** Pitch off 0.1%, Pitch on 13.4% of one core, of which the YIN detector is ~12% and the new shifter ~1.2-1.5%. The detector is the cost to cut in M5 (SPEC_DSP 6.1 allows downsampling to ~12 kHz for detection).
- **Local checks for the rewrite:** all unit tests (now including 8 audio-quality/CPU tests) passed, exit code 0; pluginval v1.0.4 strictness 5 on the new VST3 under Xvfb: **SUCCESS**; clean-copy rebuild from a fresh copy of the working tree + `ctest`: 100% passed.
- **CI for the shifter rewrite:** green on both platforms, including the new audio-quality tests. Run: https://github.com/yoshayne/YoVox/actions/runs/49474337763 (Windows ~9 min, macOS ~37 min).
- **Third Ableton attempt (Shayne): "works kinda", but not robotic at Retune 0 ms / Correction 100%.** Shayne wants heavy correction without having to push Retune to zero. Cause measured and fixed (per-cycle tracking; see `docs/DSP_NOTES.md`). New tests, all passing:

  | Test | Before | After |
  |---|---|---|
  | +-40 c vibrato on A3, residual wobble at Retune 0 ms (Low and HQ) | 29.4 c RMS | 0.1 c RMS |
  | same, Retune 20 ms | 38.1 c RMS | 2.2 c RMS |
  | same, Retune 50 ms | 38.1 c RMS | 7.3 c RMS |
  | C4 -> E4 jump, hard tune, time to settle on E4 | ~50 ms | within the first 20 ms measuring window |
  | breath-like noise right after a note | n/a | passes bit-exact (uncorrected) |

  All earlier quality results unchanged (pitch on target, harmonics within 1.1 dB, 53 dB clean; zero-correction error 4.5e-8). pluginval strictness 5: **SUCCESS**. CPU: Pitch on ~13.6% of one core, of which detector ~11%, shifter+tracker ~2.4%.

**M4 status: heavy/robotic correction fixed after the third Ableton test. Shayne asked to continue straight into M5.**

## M5 — Flex-Tune, Humanize, voice range in the tracker, live note view and keyboard

- **New tests (all passing), `PitchShiftQualityTests`:**

  | Test | Result |
  |---|---|
  | +-25 c vibrato sung +20 c, hard Retune: Flex 0 / 50 / 100 | 0.1 / 9.6 / 19.1 c RMS out (17.4 in); centre -0.1 to 0.0 c from A3 in all |
  | wide +-40 c vibrato sung +30 c (crosses the A/A# midpoint), Flex 100 | 30.6 c RMS out (27.9 in), centre -0.4 c: no note flipping |
  | steady note sung +25 c, Flex 0/100, Humanize 0/100 | 0.00 c wobble, centred 0.0 c (no warble) |
  | Humanize 0 vs 100, held note 1-3 s | 0.1 vs 23.2 c RMS; first 100 ms identical (10.6 vs 10.6) |
  | live pitch frames vs engine | 300 frames in 1.5 s (one per 5 ms); 150/150 steady-state frames match the engine's detected (57.4), target (57) and corrected (57.0) |
  | breath-like noise after a note | passes bit-exact (from M4, still passing) |
  | all M4 tests (pitch, harmonics, cleanliness, vibrato flattening, note jumps) | unchanged |

  State save/restore now also covers `flexTune` and `humanize`.
- **CPU (container, 48 kHz stereo, Release):** Pitch on ~12-13.6% of one core, almost all of it the YIN detector (~11-12%); shifter + per-cycle tracker + Flex/Humanize ~1.5-2.4%. The detector downsampling noted in `docs/DSP_NOTES.md` is the obvious next saving.
- **Latency:** unchanged from M4 (Low 1000, High-Quality 2000 samples at 48 kHz); impulse test still exact in both modes.
- **UI verified by screenshot:** Studio note view rendered offline after the sung test phrase (Major scale): lanes, keyboard, Original vs Corrected lines and Target bars all drawn from engine frames. Quick mode screenshotted from the Standalone under Xvfb: keyboard, Key/Scale, four knobs. The offline render exposed a one-frame wrong lock at a phrase's fading end, which was fixed (tracker level gate).
- **pluginval** v1.0.4 strictness 5 on the M5 VST3: **SUCCESS**.
- **Clean-copy rebuild + ctest:** 100% passed.

- **CI run 49549987336 (commit 6873365):** green on Windows and macOS. Unit tests and pluginval (VST3 + AU on Mac, VST3 on Windows) all passed. The Mac compile step took 58 min, against about 37 min for the whole previous Mac run; nothing failed, so this is most likely just a slow runner.

**M5 status: built, verified locally and green in CI. Awaiting Shayne's Ableton test of M4 + M5 together.**

### After M5 — Shayne's Ableton test: "works, but make it heavier"; "doesn't sound like it's correcting to the scales exclusively"

New test "Scale exclusivity" (PitchShiftQualityTests): out-of-scale pitches C#+30, F#-30, Bb+40 and D#+20 are sung in C major, each with a 100-cent scoop into the note, followed by a C4→E4 slide. The output is tracked every 5 ms against the nearest allowed note, and anything more than 15 cents off counts as off-scale.

| Finding | Before | After |
|---|---|---|
| F#-30 in C major goes to | G (wrong, 130 c away) | F (70 c away) |
| Pitches sent to a scale note that isn't the closest (all keys, C3–C6, 5-cent steps) | Major/Minor/Dorian 19.8% of all pitches (47% of those nearest an out-of-scale semitone); Pentatonic 11.9%; Blues 7.9%; Chromatic 0% | 0 |
| Chromatic → C major switched mid-note | held on C# (out of scale) | moves to the scale at once |
| Very breathy voice (breath −10 dB): sung time left uncorrected | 98% | 4% |
| Breathy voice (breath −16 dB) | 20% | 2% |
| Clean, natural (jitter + shimmer), and in a room | 1% | 1% |
| C major, Retune 0: off-scale time in 6 notes | — | 40 ms at note starts (the instant steps out of each scoop), 15 ms held |

All other results are unchanged: harmonic/residual 53 dB, 20 ms note jumps, Flex/Humanize figures and frames matching the engine. Vibrato left at Retune 0 went from 0.1 to 0.5 cents RMS. CPU is 14.05% of one core with Pitch on (detector 11.4%, shifter 2.6%).

- **Local build:** `YoVoxTests` exit code 0, no failures.
- **CI run 49682883707 (commit 0603aed):** all three jobs green, and the first Mac CI run with the 57a98dc scale and breath fixes.
  - **macos-latest** (Apple Silicon, 66 min): passed.
  - **macos-26-intel** (49 min): passed. The new "Register AU with macOS" step found the AU on its first check, and `auval -v` passed.
  - **windows-latest** (11 min): passed.
  - Unit tests, the universal-binary check and pluginval strictness 5 (VST3 + AU on Mac, VST3 on Windows) all passed.
  - The two earlier Intel runs (49612127170, 49646021251) failed only at AU pluginval, with "No types found": macOS had not yet registered the AU. Those failures are now fixed.

## M6 (a–d) — Tone EQ, compressor, de-esser, Studio EQ graph and analyzer

Built and verified locally on Linux. **No cloud build has been run:** the commits carry `[skip ci]` until Shayne asks for one.

- **New tests (all passing): `ToneDynamicsTests`, `ModuleViewTests`.**

  | Test | Result |
  |---|---|
  | Default EQ (all bands 0 dB, HP/LP off), random noise, block size 37 | bit-exact pass-through |
  | Bell +6 dB at 1 kHz | +6 dB at the centre (±0.1), flat at 60 Hz and 15 kHz (±0.2) |
  | Low shelf +6 dB at 200 Hz / high shelf −6 dB at 4 kHz | reach their gain (±0.3 / ±0.4), flat far away |
  | HP 200 Hz and LP 4 kHz, 12 and 24 dB/oct | −3.0 dB at the corner; match the textbook digital Butterworth curve within 0.15 dB; HP one octave below −12.3 / −24.1 dB |
  | Drawn curve vs measured audio (HP 24 + five bands) | within 0.1 dB at 60 Hz–12 kHz |
  | Zipper test: gain sweep −12→+12 dB, type switch, band off/on, on a 1 kHz tone | no clicks (2nd-difference bound) |
  | Compressor static curve, −40…0 dB, −20 dB threshold, 4:1 | measured gain reduction = gain computer within 0.5 dB; GR meter = measured drop within 0.5 dB |
  | Soft knee | continuous, never boosts, between hard knee and its textbook dip |
  | Quick Compression 0%; compressor off | bit-exact |
  | Loud entry + intensity sweep 0→100% | no jumps |
  | Auto release | recovers faster after a 20 ms burst than after 2 s of compression |
  | De-esser: 6.5 kHz vs 500 Hz at −10 dBFS | > 6 dB vs < 0.5 dB reduction |
  | Range 4 / 8 / 12 / 24 dB at 0 dBFS | never more than the range, capped at 12 dB |
  | Quick Sibilance 0%; de-esser off | bit-exact |
  | Split mode at maximum (12 dB, −60 dB threshold) | 250 Hz < 0.1 dB, 1 kHz < 0.3 dB change; 7 kHz −8 to −12 dB. Wideband ducks 250 Hz by > 6 dB, as it should |
  | De-ess readout vs measured drop | within 0.5 dB |
  | Bypass null: every module off, Mix 100%, Low and High-Quality | output = input delayed by exactly the reported latency, bit-exact |
  | Latency with Tone/Comp/De-Ess toggled and intensities moved | reported and measured latency unchanged |
  | Full chain, block sizes 1 / 37 / 512 / 1000 / 4096 | identical output (< 1e-5), finite |
  | Quick/Studio switched every block, whole default chain running | bit-identical audio |
  | Quick Low/Low Mid/High Mid/Air | the same parameters as EQ bands 1/2/3/5 gain, both ways |
  | Dragging the band-3 node in the Studio graph | changes `eqB3Freq`/`eqB3Gain`; Quick High Mid shows the new value |
  | Save/restore | every parameter (over 60, all M6 ones included) plus the analyzer/range UI state |

- **Older tests:** unchanged results. Harmonic quality 53 dB and the 20 ms note jump still pass, as do the scale exclusivity and Flex/Humanize figures.
- **CPU (container, 48 kHz stereo, Release):**
  - Tone, with HP + LP at 24 dB and all five bands active: 0.38% of one core.
  - Comp, with auto release: 0.21%.
  - De-Ess: 0.21%.
  - Pitch on: about 15.7% (detector 13.2%, shifter 2.3%), the same as before.
- **Latency:** unchanged (Low 1000, High-Quality 2000 samples at 48 kHz). The impulse test is exact, and toggling the new modules doesn't move it.
- **UI verified by screenshot:** all six new views (Tone, Comp and De-Ess, each in Quick and Studio), rendered with live audio through the engine under Xvfb. Engine values shown include the analyzer, gain-reduction meter, de-ess band highlight and level and reduction meters.
- **pluginval** v1.0.4, strictness 5, on the M6 VST3 (Linux, Xvfb): **SUCCESS**, with and without the editor tests.
- **Clean-copy rebuild + ctest:** 100% passed.

**M6 status: built and verified locally. Cloud build (Mac/Windows) not started — waiting for Shayne's go-ahead. Then: Ableton test.**

- **M6 cloud builds (2026-12-16):**
  - Run 49825350072: Windows passed; the Apple Silicon Mac job was cancelled twice for lack of a free machine.
  - Run 49839544644 (manual, `mac_machine = intel`): **passed** — build, unit tests, universal-binary check, pluginval VST3 + AU, and the `YoVox-macOS-built-on-Intel` download (17 MB).

## M7 — Saturate, Space (reverb, delay, ducking), safety limiter, Easy macros

Built and verified locally on Linux (2026-12-16). **No cloud build has been run:** the commit carries `[skip ci]` until Shayne asks for one.

| Test | Result |
|---|---|
| Saturation aliasing (4x oversampled), Tape / Tube / Soft Clip at 1, 2.5, 4 and 7 kHz, full drive | worst alias −76.9 dB below the fundamental (Soft Clip at 7 kHz); without oversampling the same sweep reaches −17.6 dB |
| Saturate off, Drive 0, Mix 0 | input delayed by exactly 61 samples, bit-exact |
| Reverb stability at maximum decay (10 s) | tail fell 120.9 dB over 20 s (ideal 120 dB); never grows |
| Reverb Decay 0.8 / 2.0 / 4.0 s | measured T60 0.79 / 2.00 / 3.77 s |
| Delay timing, feedback 95%, sync at 120 BPM, ping-pong | echo at the set time; no runaway; 1/4 = 500 ms; repeats alternate sides |
| Ducking, Duck 50% | reverb −6.02 dB while singing, −0.00 dB 1.5 s after the vocal stops; no steps (smoothed) |
| Space off; both Mixes 0 | bit-exact |
| Limiter on a hot signal | peak −0.300 dBFS (ceiling −0.3); quiet signal untouched bit for bit; returns to exactly unity after a peak |
| Chain bypass null (every module off, limiter off, Mix 100%) | output = input delayed by the reported latency, bit-exact |
| Global Bypass | output = input delayed by the reported latency, bit-exact, both channels identical |
| Latency, impulse test | Low 1109 samples (23.10 ms), High-Quality 2109 samples (43.94 ms) at 48 kHz; unchanged with every module and the limiter toggled and every macro moved |
| Easy macros at 50% vs macros disabled | bit-identical |
| Easy macros at 0% / 100% | each moves its target parameters the way SPEC_DSP 3 says |
| Full default chain at 44.1 / 96 / 192 kHz, mono and stereo | finite, bounded, limiter holds the ceiling |
| UI: Saturate and Space views | one view per mode, only the right one visible |
| UI: Easy Controls | visible in Quick only; the three knobs are the three macro parameters; user values untouched |
| UI: latency readout | equals the engine's reported latency |
| UI: Space Reverb/Delay selector | changes no parameter |

- **Older tests:** all pass (83 test groups). Pitch-only and gain-staging tests now also switch off Saturate, Space and the limiter, which would otherwise colour their test signals.
- **CPU (container, 48 kHz stereo, Release):** Saturate 2.4–3.3%, Space (reverb + delay + ducking) 0.7–1.0%, Limiter 0.1%. Whole default chain 18–27% of one core (pitch about 16% of that); this shared container's timing varies between runs.
- **UI verified by screenshot** under Xvfb with live audio: Saturate Quick/Studio, Space Quick (Reverb and Delay sides)/Studio, Pitch Quick with the Easy Controls row, latency readout, IN/OUT meters and the Limiter toggle.
- **pluginval** v1.0.4, strictness 5, on the M7 VST3 (Linux, Xvfb): **SUCCESS**.

- **M7 cloud build, run 49862133231** (manual, Intel Mac + Windows, commit e23b602):
  - **Windows: passed** (build, unit tests, pluginval). Download `YoVox-windows-latest`.
  - **Intel Mac: failed at one unit test, the pitch CPU check.** It measured "Pitch on 58.6%" of one core against a 50% limit (16% in this container). In the same run, the whole chain measured only 43.5%, which is less than the pitch engine on its own, so the shared runner was busy with other work. No pitch code changed in M7, and the earlier Intel run (49839544644) passed the same check. The build itself succeeded, but pluginval did not run on the Mac.
  - **Fix:** the pitch CPU test now times each case three times and keeps the fastest, the usual way to measure on a shared machine. The 50% limit is unchanged. Re-run started on the fixed commit.
- **M7 cloud build, run 49873417593** (manual, Intel Mac + Windows, commit 6009753): **both passed** (build, unit tests including the pitch CPU check, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal: runs on Intel and Apple Silicon Macs) and `YoVox-windows-latest`. Use these, not the downloads from run 49862133231.

**M7 status: built and verified locally; Mac and Windows cloud builds passed. Next: Shayne's Ableton test.**

## M8 — Vocal Cleanup (gate, plosives, breaths), EQ zones, compressor link, one-knob de-esser, strip summaries

Built and verified locally on Linux (2026-12-16). **No cloud build has been run:** the commit carries `[skip ci]` until Shayne asks for one.

| Test | Result |
|---|---|
| Every Cleanup amount at 0, and Cleanup off | bit-exact |
| Gate, Range 20 dB, on room noise between words | noise −20.00 dB; word tail untouched; opens within 2 ms; largest gain step 0.417 dB per sample |
| Plosives, Amount 100% | normal low end −21.4 dB; during a thump −17.0 dB in, −21.4 dB out after its first 10 ms; whole thump −3.2 dB; 50% sits in between |
| Plosives: steady deep voice, and a 220 Hz note onset | untouched |
| Breaths, reduction 12 dB, Sensitivity 50% | breath −11.92 dB; "sh" 0.00 dB; "s" 0.00 dB; sung notes untouched |
| Host buffer sizes 1 / 32 / 333 / 2048 | identical output |
| Cleanup switched off mid-stream | glides out without a click; bit-exact after 50 ms |
| Latency, impulse test | unchanged: Low 1109 samples (23.10 ms), High-Quality 2109 samples (43.94 ms) at 48 kHz, with Cleanup on, off or at maximum |
| Plugin with Cleanup at defaults vs Cleanup off | identical output |
| UI: Cleanup views | one per mode; Quick Noise / Plosives / Breaths are `gateRange` / `plosiveAmount` / `breathAmount` |
| UI: EQ zones | a band can't leave its zone by parameter, by graph drag (Band 2 stops at 2 kHz), or from an old project (4 kHz loads as 2 kHz) |
| UI: compressor link | effective ratio 2.95:1 at 65%; Quick text matches the engine; "Use these settings fully" sets 100% (ratio 4:1) and leaves the user's ratio unchanged |
| UI: De-Ess Studio | exactly one control (Sibilance), the same parameter as Quick |
| UI: Studio strip summaries | shown in Studio only; match the parameters and engine values |

- **Older tests:** all pass (100 test groups in total).
- **CPU (container, 48 kHz stereo, Release):** Cleanup 0.14–0.19% with all three parts working. Full default chain 19.6–20.3% of one core (unchanged; Cleanup is off by default).
- **UI verified by screenshot** under Xvfb: Cleanup Quick and Studio, Comp Quick (GR ring and link line) and Studio (effective note and button), De-Ess Studio, Tone Studio with the Low Mid zone shaded, strip summaries.
- **pluginval** v1.0.4, strictness 5, on the M8 VST3 (Linux, Xvfb): **SUCCESS**.

- **M8 cloud build, run 49892203914** (manual, Intel Mac + Windows, commit d22eed6):
  - **Windows: passed** (build, unit tests, pluginval).
  - **Intel Mac: the build succeeded, but 1 of 111 unit-test checks failed:** the on-screen "Latency 23.1 ms" readout was still blank when the test looked, 120 ms after opening the window. The label was only filled on the editor's first timer tick, and M8's extra views meant the busy shared Mac hadn't delivered that tick in time. Not a sound problem; pluginval did not run on the Mac.
  - **Fix:** the window now fills the latency label the moment it opens. Tests that wait for timer-driven displays (latency label, strip summaries) now wait until the value appears, for up to 3 s, instead of a fixed short wait. Re-run started on the fixed commit.

- **M8 cloud build, run 49898251693** (manual, Intel Mac + Windows, commit 55358e4): **both passed** (build, unit tests, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal: runs on Intel and Apple Silicon Macs) and `YoVox-windows-latest`. Use these, not the downloads from run 49892203914.

**M8 status: built and verified locally; Mac and Windows cloud builds passed. Next: Shayne's Ableton test (and the M7 one).**

## Exciter — the Excite knob in Saturate (after M8)

Built and verified locally on Linux (2026-12-16). Cloud build: run 49925925035 passed (see M9 below).

| Test | Result |
|---|---|
| Excite 0, at Drive 0 / 20 / 80 | Saturate output bit-exact |
| 4 kHz tone, Excite 20 / 50 / 100 | 2nd harmonic −33.6 / −21.8 / −13.9 dB below the tone; the tone itself 0.00 dB change |
| 200 Hz tone, Excite 100 | level change 0.000 dB; loudest added harmonic −124 dB |
| 7 kHz tone, Excite 100 | worst alias −71.2 dB |
| Excite swept and switched on/off | no clicks; identical at block sizes 1 / 32 / 333 / 2048 |
| In the plugin | works with Drive 0; Saturate off = input delayed by the latency, bit-exact; latency unchanged (1109 samples) |
| UI | Excite knob in Saturate Quick and Studio, same `satExcite` parameter; the type list is still Tape / Tube / Soft Clip; strip summary shows "Ex N" |

- All 107 test groups pass. Full default chain 21.8% of one core (Excite is off by default).

## M9 — Vocal Width (doubler, micro-pitch, stereo spread)

Built and verified locally on Linux (2026-12-16). Cloud build: see the end of this section.

| Test | Result |
|---|---|
| Double 0 (various settings), and Width off | bit-exact |
| Width switched off mid-stream | glides out without a click; bit-exact after 50 ms |
| Detune 8 / 20 cents | copy A +7.94 / +19.94 cents, copy B −8.00 / −20.00 cents |
| Delay 20 ms, Detune 0 | copy A at 20.00 ms, copy B at 28.00 ms (27.4 + wander) |
| Stereo width, Double 60% | L/R correlation 0.791 at Width 100% (input 1.000); 1.0000 at Width 0% |
| Width never changes the mono sum | largest difference between Width 0 and 100: 0.00000012 |
| Mono collapse, Double 50%, white noise, 300 Hz–8 kHz at 2.9 Hz resolution | ripple 1.38 dB at the defaults; 3.67 dB at Detune 0; plain fixed-delay double 9.00 dB |
| Host buffer sizes 1 / 32 / 333 / 2048 | identical output |
| Mono track | copies added to the one channel; correlation 1 |
| Latency, both modes | unchanged: 1109 / 2109 samples; impulse arrives exactly at the reported latency; Width at defaults identical to Width off |
| UI: Width views | one per mode; tab between Saturate and Space; Quick Double / Width and the Studio knobs are the same parameters |
| UI: mono-safety meter | shows the engine's correlation (0.875 engine, 0.875 shown) |
| UI: strip summary | "Dbl 60% · W 100" |

- **All tests pass** (120 test groups).
- **CPU (container, 48 kHz stereo, Release):** Width 0.75% at full Double. Full default chain 19.1% of one core (Width is silent by default).
- **UI verified by screenshot** under Xvfb with live audio: Width Quick and Studio, the eight-tab strip.
- **pluginval** v1.0.4, strictness 5, on the M9 VST3 (Linux, Xvfb): **SUCCESS**.

- **Exciter + M9 cloud build, run 49925925035** (manual, Intel Mac + Windows, commit b4eb438): **both passed** (build, unit tests, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal: runs on Intel and Apple Silicon Macs) and `YoVox-windows-latest`. This build also contains the Exciter and everything from M7 and M8.

**M9 status: built and verified locally; Mac and Windows cloud builds passed. Next: Shayne's Ableton test.**

## Key/scale picker (after M9), local Linux

- "Key and scale picker" tests: all pass. Old scale numbers unchanged; Harmonic Minor (A) = A B C D E F G#, Harmonic Major (C) = C D E F G Ab B; key and scale clicks set the parameters; automation moves the picker; Custom grid toggles notes and never changes the key; Flats changes names (G# to Ab) and the strip summary ("Ab Min") with 0 parameters and 0 audio samples changed; Flats is saved and restored on reload.
- Quantiser "nearest note" test now covers all 10 scales: 0 wrong.
- Screenshots of Pitch Quick, Studio and Custom reviewed.

## M10 — Dynamic EQ, local Linux (Release, 48 kHz)

- "Dynamic EQ - M10": all pass. Full suite 140 test groups, exit 0. pluginval strictness 5 on the VST3: SUCCESS.
- **Dynamic off = static band:** five bands with odd dynamic settings but Dynamic off are bit-identical to plain static bands. The same holds in the whole plugin. The default EQ is still a bit-exact pass-through.
- **Below the threshold:** a dynamic band is bit-identical to the static band.
- **Static curve (threshold −30, range −6, 2 kHz):**

  | Input (dBFS) | −60 | −36 | −33.5 | −32 | −30 | −28 | −26 | −24 | −18 | −6 | −1 |
  |---|---|---|---|---|---|---|---|---|---|---|---|
  | Change (dB) | 0.00 | 0.00 | 0.00 | −0.06 | −0.55 | −1.54 | −2.98 | −4.48 | −6.00 | −6.00 | −6.00 |

  The deepest cut is −6.00 dB, and the published value matches the measured one.
- **Boost:** Range +6 gives +6 dB above the threshold and 0 below.
- **Only its own region triggers it:** a loud 200 Hz tone changes a 4 kHz band by 0.000 dB. A loud 4 kHz tone is cut −6.00 dB, while 200 Hz moves −0.016 dB.
- **Timing at 10 ms / 150 ms:**
  - −3.77 dB at 10 ms and −5.70 dB at 30 ms after a loud note starts.
  - −3.59 dB at 100 ms and −0.009 dB at 1 s after it ends.
- **Never past the range:** fastest attack on noise bursts reaches −12.000 dB at range −12 and +9.000 dB at range +9.
- **No clicks:** toggling Dynamic on a loud tone gives a second difference of 0.0481, against 0.0484 for a clean sine. A sudden loud entry gives 0.0383, against 0.0341 for the input.
- **Buffer size:** 512- and 37-sample buffers give identical output.
- **Latency:** 1109 and 2109 samples with all five bands dynamic. An impulse arrives at the reported latency.
- **UI:** the band panel's Dynamic switch and its 4 knobs are the selected band's parameters. The graph shows the engine's live gain: engine −6.00 dB, graph −6.00 dB, panel "Now −6.0 dB". The Tone tab reads "Dyn 1". Screenshot reviewed.
- **CPU:** Tone with five dynamic bands uses 1.03% of one core. The M6 static figures are unchanged (Tone 0.46%, Comp 0.27%, De-Ess 0.25%).

## Shayne's Ableton tests, M7–M9 (2026-12-17)

- M7, M8 and M9 work in Ableton (Shayne). Feedback: the EQ should be more sensitive and the exciter more powerful; both changed, see below.

## After M10 — EQ ±18 dB, stronger exciter, local Linux

- Exciter, 4 kHz tone: 2nd harmonic at Excite 20 / 50 / 100 is −25.9 / −14.2 / −6.3 dB below the tone. Before, it was −33.6 / −21.8 / −13.9. The tone itself changes 0.00 dB.
- Exciter, 200 Hz tone: 0.000 dB change. Worst 7 kHz alias −63.6 dB.
- EQ band gain range ±18 dB.
- Full suite 140 test groups, exit 0.

- **Picker + M10 + EQ ±18 dB + stronger exciter, cloud build run 49940860668** (manual, Intel Mac + Windows, commit af77af2): **both passed** (build, unit tests, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal: runs on Intel and Apple Silicon Macs) and `YoVox-windows-latest`. The earlier run 49938806599 (commit 35ae550) was cancelled on purpose so the build would include the EQ and exciter changes.

## After M10 — de-esser at full strength, local Linux

- "De-esser Sibilance knob - after M10": the "s" sounds drop −8.8 / −7.1 / −5.0 / −2.6 / 0.0 dB at Sibilance 100 (the new default) / 75 / 50 / 25 / 0%. The sung note changes 0.00 dB at every setting. Before the fix it was −0.8 dB at 100%.
- All the M6d de-esser tests still pass: frequency selectivity, range cap, bit-exact at 0, no lisp at maximum, readout matches the drop.
- Full suite 142 test groups, exit 0.

## M11a — Compressor styles, local Linux (Release, 48 kHz)

- Clean bit-identical: output hash 90ddfede1aad5d78 before and after the change (8 settings, 37- and 256-sample blocks).
- Gain reduction in the 1st / 3rd ms after a −40 → −6 dBFS step: Clean 0.2/1.2, Opto + FET 1.9/3.5, Dense 0.0/0.3, Smooth 2.7/4.8, FET 1.1/5.0, VCA + FET 3.2/5.2, Vocal Bus 0.1/0.4, Tube + FET 1.7/3.2 dB.
- Reduction left 150 ms after a short burst vs. after a 3 s phrase: Clean 1.98 → 1.99, Opto + FET 3.12 → 4.44, Dense 2.95 → 4.42 dB (release memory).
- Vocal Bus at a 10:1 setting: 7.5 dB, vs. Clean 9.5 dB (Clean at 4:1: 7.9 dB). Dense on an 80 Hz tone: 0.4 dB, vs. Clean 5.5 dB.
- Harmonics (2nd / 3rd, dB below the fundamental): Clean −240 / −79, Opto + FET −137 / −44, Dense −44 / −90, Smooth −38 / −87, FET −50 / −33, VCA + FET −240 / −38, Vocal Bus −240 / −50, Tube + FET −32 / −48.
- Smooth: consonant-like bursts stand 5.3 dB above the tone, vs. 7.2 dB in Clean.
- Closest pair of styles differs by −25 dB. Every style gives the same output at 37- and 512-sample buffers.
- Switching style every 53 ms on a sustained tone: −68 dBFS above 3 kHz, no clicks. Latency unchanged across all styles.
- CPU (one core, 48 kHz stereo): Clean 0.17%, Opto + FET 0.28%, Dense 0.25%, Smooth 0.30%, FET 0.24%, VCA + FET 0.27%, Vocal Bus 0.27%, Tube + FET 0.29%.
- Full suite exit 0. pluginval strictness 5: SUCCESS.

## M11b — Saturate flavours and reverb types, local Linux (Release, 48 kHz)

- Old sounds bit-identical (hash before = after): Tape 25d12500b8e9dc16, Tube 65c3d7bb1818aedd, Soft Clip b64d2ebfa996e873, reverb c21550c96ae57920 / aeda16f3a63dcdc0.
- Harmonics of a 300 Hz tone at Drive 60 (2nd / 3rd / 4th–9th, dB below the fundamental): Tape −240 / −15.4 / −30.2, Tube −20.6 / −20.8 / −33.0, Soft Clip −240 / −21.4 / −48.4, Grit −26.5 / −18.2 / −32.9, Rich Tube −12.9 / −21.0 / −22.0, Warm Tape −28.1 / −19.1 / −34.9.
- Grit at 1 kHz: 4th–9th −14.3 dB (Tape −37.7, Tube −33.1). Grit distorts a 1.6 kHz tone far more than a 150 Hz one (−2.3 vs −15.8 dB).
- Warm Tape: 80 Hz distortion −5.2 dB (Tape −10.0); 10 kHz −0.1 dB (Tape +2.7); +5.0 dB at 100 Hz (low emphasis plus bump, small signal).
- Aliasing at full drive, all six types, 1–7 kHz: worst −68.2 dB (limit −60).
- Reverb at default settings (Decay 1.8 s), measured T60 / top-band share / low-band share: Room 1.50 s / −6.0 / −25.1, Large Room 1.82 / −5.1 / −25.4, Hall 2.19 / −4.3 / −28.3, Dark Hall 2.40 / −12.8 / −23.4, Plate 1.90 / −3.8 / −34.4, Digital 1.79 / −3.2 / −30.6, Ambience 0.56 / −7.0 / −22.3, Massive 2.78 / −4.1 / −28.2.
- Every type stable at maximum Size and Decay (tail falls, bounded, finite). Switching type every 160 ms: largest sample step 0.037 (types on their own 0.071), no clicks. Same output at any buffer size. Latency unchanged; types saved with the project.
- CPU (one core): Saturate 4x stereo, Tape 2.05%, Tube 2.04%, Soft Clip 1.45%, Grit 2.33%, Rich Tube 3.13%, Warm Tape 2.18%. Reverb 0.26–0.35% for every type.
- Full suite exit 0. pluginval strictness 5: SUCCESS.

## M11c — FX module, local Linux (Release, 48 kHz)

- Mix 0 (the default) and FX off: bit-exact against FX absent. Turning on and off mid-note: no clicks.
- Modulation spread off a steady 1 kHz tone (sidebands, dB): Chorus −12.9, Phaser −39.8, Telephone −50.3, Tape −24.0, Amp −50.3, Motion −48.8, Unison −4.1.
- Telephone at Amount 50: 100 Hz −49.1, 1 kHz +6.8, 8 kHz −33.3 dB. Tape: 10 kHz −4.7 dB with 1 kHz unchanged.
- Amp at Amount 80: THD −6.8 dB; alias −151.8 dB (300 Hz tone) and −64.6 dB (2.5 kHz tone); 1 kHz +9.6 dB, 10 kHz −23.6 dB.
- Phaser: the 900 Hz band moves 9.5 dB over a sweep. Motion: the left/right balance swings −5.5 to +5.5 dB. Left/right correlation: Chorus 0.76, Unison 0.49.
- Level at Mix 100 vs dry (voice-like test signal): Chorus +0.8, Phaser −2.2, Telephone −3.8, Tape −1.4, Amp −1.7, Motion 0.0, Unison −3.6 dB.
- Switching effect every 107 ms (with Amount jumping too): largest sample step 0.081 vs 0.083 steady, no clicks; loud input stays bounded. Same output at any buffer size. Latency unchanged (1109 / 2109); FX settings saved with the project.
- CPU (one core, stereo): Chorus 0.67%, Phaser 0.50%, Telephone 0.30%, Tape 0.50%, Amp 0.56%, Motion 0.27%, Unison 1.90%.
- Full suite exit 0.

## M11d — Module preset menus, local Linux (Release, 48 kHz)

- 55 presets across five menus (Dynamics 13, Tone 11, Saturate 10, Space 11, FX 10). Every value is in range and belongs to its own module; names unique; the groups don't overlap and leave the global, macro, pitch, cleanup and width controls alone.
- From a random state, every preset changed only its own module's parameters (plus turning that module on), set every one of them, and was recognised by its menu afterwards. A new instance shows Start Fresh in every menu; moving a control shows Custom.
- Recall: the same preset gives bit-identical audio whatever was loaded before it (first and last preset of every menu).
- Latency 1109 / 2109 samples with every preset in both latency modes. Presets survive save and reload.
- Switching preset every 250 ms while a vocal-like signal plays, largest sample step (single presets on their own in brackets): Dynamics 0.035 (0.039), Tone 0.040 (0.036), Saturate 0.054 (0.049), Space 0.031 (0.031), FX 0.039 (0.038). No clicks; output bounded.
- UI: the menu shows on Tone, Comp, De-Ess, Saturate, FX and Space in Quick and Studio (Comp and De-Ess share Dynamics) and hides on Cleanup, Pitch and Width; picking from it sets the parameters and the module view follows; next and previous step and wrap.
- Full suite exit 0. pluginval strictness 5: SUCCESS.

## M11 — Character pack, complete (2026-12-17)

- Compressor styles (M11a), Saturate flavours and reverb types (M11b), FX module (M11c), module presets (M11d), all tested above.
- Old sounds bit-identical: Clean compressor, Tape/Tube/Soft Clip, Room reverb (hashes in M11a/M11b). FX at Mix 0 or off: bit-exact.
- Latency unchanged through all of M11: 1109 samples Low (23.1 ms at 48 kHz), 2109 High Quality.
- Not yet tested in Ableton by Shayne; no cloud (Mac/Windows) build yet for M10 or M11.

## After M11 — Dynamics presets set the Compression knob, local Linux

- Every Dynamics preset except S Tamer sets Compression to 100%; Start Fresh restores 65% / 100%. Picking Punch Lane from the menu: Quick Compression 100%, Style VCA + FET; Studio Threshold −18, Ratio 5.0, Attack 1.5 ms, Makeup 4 dB; the engine's ratio 5.0.
- Full suite exit 0.

## After M11 — Presence slider in Quick Tone, local Linux

- Quick Tone: five sliders; each sets exactly its band's gain (bands 1–5), and Studio changes show on the matching Quick slider. Full suite exit 0.

## M12a — The new look, local Linux (Release, 48 kHz)

- New tests (`tests/LookTestsM12.cpp`): both palettes keep text readable on panels, screens, buttons and menus; the glow colours move the right way (Drive red-orange, Excite towards white, Tone brighter, EQ cut cool / boost warm); every knob and slider value box uses the look's text colour in Silver and Black; switching Silver ↔ Black with the editor open changes no parameter, no saved state and no sample of audio (bit-identical against a twin processor); Quick shows all eight module views (no overlaps), the orb, the key picker, Easy Macros and five preset buttons; Studio shows exactly one module view; Settings hides the chain and coming back restores it; at 75/90/100/125/150% every visible control stays inside the design canvas and the window, and the aspect ratio is fixed; Settings' Latency menu sets `latencyMode` both ways; Note names change no parameter; a Quick panel preset button applies exactly the same values as `ModulePresets::apply` and its menu ticks the match; the orb reads A3 for a 220 Hz tone and shows "--" / unvoiced for silence.
- Updated test: the M11d preset-menu test now expects the single preset bar in Studio only, and the panel's preset button in Quick.
- Existing UI tests unchanged and passing (Quick views are visible in Quick, the selected Studio view in Studio, Easy Macros Quick only, latency readout, mode switch bit-identical).
- Latency unchanged: 1109 samples Low (23.1 ms at 48 kHz), 2109 High Quality. No DSP changed, so CPU on the audio thread is as in M11.
- Full suite exit 0 (208 test groups). pluginval strictness 5 with GUI tests: SUCCESS.
- Screenshots (both looks): Quick, Studio Pitch, Studio Tone, Studio Space, Settings. Not yet tried in Ableton by Shayne.
- **M12a cloud build, run 50071420182** (manual, Intel Mac + Windows, commit e4a066c): **both passed** (build, unit tests, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal: runs on Intel and Apple Silicon Macs) and `YoVox-windows-latest`. The first try, run 50068113336 (Apple Silicon Mac + Windows), passed on Windows, but its Mac job never got a machine (GitHub had no free Apple Silicon Mac) and was cancelled after 15 minutes; it was re-run on the Intel Mac.

**M12a status: built and verified locally; Mac and Windows cloud builds passed. Next: Shayne's Ableton test.**

## M12b + M12c — Knobs follow, orb spectrum, Chain page, factory presets, local Linux (Release, 48 kHz)

- New tests (`tests/PresetAndChainTestsM12.cpp`, 16 groups): `MacroEngine::apply` is exact at neutral for every target and matches the engine's compressor; at Clean/Hype 100 the Drive knobs (Quick and Studio), Comp, De-Ess, Presence and Air follow while the stored parameter stays put, Hard-Tune moves Retune/Flex/Humanize, Wet 0 shows Reverb Mix 0, Excite never follows, no other parameter changes, and nothing follows at neutral; the EQ graph's engine settings lift Air while the user's gain stays 0; the orb's loudest band is 1 kHz for a 1 kHz tone, silence empties it and the feed turns off when hidden; Studio tabs are grouped in signal order with gaps; the Chain page hides the other pages, lists cards in order, its power button sets the module On parameter, and clicking a card opens that module in Studio.
- Presets: 70 factory presets with unique names, every style ≥ 8 and every part ≥ 5, every module-preset name exists, every value is in range, none sets a song setting; a load recalls exactly (two processors with different starting settings end up identical and render bit-identical audio), key and scale untouched; `*` mark on change and cleared on change back; the loaded preset is restored with the project; all 70 load and render with no NaN and bounded output; < and > step and wrap; own presets save and recall exactly (with Studio mode), and delete (factory ones can't); favourites survive a new plugin instance; Undo/Redo, including a preset load as one step; A/B keeps two settings and A>B copies; the drop-down lists every style, search narrows it, the heart sets a favourite (then Favourites comes first), a click loads and closes, the top-bar name shows `*` after a change; the Presets page's Save button makes a new preset.
- Full suite exit 0 (212 test groups). pluginval strictness 5 with GUI tests: SUCCESS.
- Latency unchanged: 1109 samples Low (23.1 ms at 48 kHz), 2109 High Quality. The only audio-thread addition is one extra analyzer copy while the orb is visible.
- Screenshots (both looks): Quick with macros moved, Studio Pitch piano roll, Studio Comp, Studio Tone, Chain page, Presets page, open drop-down. Not yet tried in Ableton by Shayne.



## M12c follow-up — Factory presets on a real recording, local Linux (Release, 48 kHz)

- Recording from Shayne (37 s, mono, about -17.6 LUFS, dark phone-style mic). Measured with `tests/PresetAuditionM12.cpp` (run with `YOVOX_TEST_FILTER="Preset audition"`).
- Before: loudness -23.4 to -15.7 LUFS (7.7 LU spread); all 12 bright presets 0.3 to 3.2 dB darker above 5 kHz than the recording; no clipping, limiter never acted, leads centred and doubles wide as designed.
- After the level match and bright fixes: all 70 presets -18.9 to -18.5 LUFS; highest peak -1.0 dBFS; limiter reduction 0.0 dB on every preset; the 12 bright presets 1.1 to 2.5 dB brighter than the recording.

## M12b + M12c cloud builds (2026-12-17)

- Run 50121125701 (Apple Silicon Mac + Windows, commit c8a8ee8): Windows passed; the Mac job sat in "Build plugin and tests" for 90 minutes and was cancelled. Run 50143087168 (Intel Mac + Windows, commit 6da5d47): Windows passed; the Mac machine "lost communication" after 56 minutes in the same step.
- Cause: the build step used a bare `--parallel`, which with the Makefile generator means unlimited jobs; after M12b/M12c added about ten source files, compiling them all at once overloaded the small Mac machines. Fix (commit 5568065): Mac builds 3 files at a time, Windows 4.
- **Run 50154322624 (Intel Mac + Windows, commit 5568065): both passed** (build, unit tests, pluginval). The Mac job took 27 minutes (was 52 for M12a). Downloads: `YoVox-macOS-built-on-Intel` (universal: Intel and Apple Silicon Macs) and `YoVox-windows-latest`. Includes the level-matched presets and the bright-preset fixes.

**M12b + M12c status: built and verified locally and in the cloud. Next: Shayne's Ableton test, then M12d.**

## After M12c — Default preset, centred macros, lit power buttons, local Linux (2026-12-18)

- New tests: Default is first in the list, a new YoVox shows it unmodified, and loading it sets every setting to its start value while keeping the key; every factory preset loads with the macros at 50% and Compression/De-Ess at 100% even after the macros were moved, and renders the same as the preset with its own macro positions (largest difference -67 dB, Lo-Fi Bars).
- Preset audition on Shayne's recording: loudness changed by at most 0.1 LU, brightness unchanged; all 70 still -18.9 to -18.5 LUFS.
- Full suite exit 0 (214 test groups). Screenshots checked in both looks: lit power buttons glow as a round halo (no clipping) on panels and Studio tabs; Default under "Start" in the drop-down.

## After M12c — Louder, cleaner presets; lighter de-ess and compression; distinct styles; working gate and plosives, local Linux (2026-12-18)

Measured on Shayne's recording (37 s, -17.6 LUFS, noise peaks near -30 dBFS) with `tests/PresetAuditionM12.cpp`, which now also takes a test tone (`YOVOX_AUDITION_SINE=220,-14`: harmonic distortion per preset) and reports gate reduction while singing, plosive cuts and the settings each preset really uses.

| | Before | After |
|---|---|---|
| Loudness, all 70 presets | -18.9 to -18.5 LUFS (about 1 dB below the dry vocal) | -15.7 to -15.5 LUFS (about 2 dB above it) |
| Peaks / limiter | highest -1.0 dBFS, limiter never acts | highest -0.3 dBFS, limiter at most 2.8 dB on peaks (median 0) |
| Distortion, -14 dBFS 220 Hz tone (median preset) | -29.1 dB (about 3.5%) | -34.6 dB (about 1.9%); the strongest left are the deliberate effects (Phone, Walkie Talkie, Lo-Fi, Drift) |
| Saturate Drive in use (median) | 30 | 10 |
| De-esser, average reduction while singing | 0.4 to 4.0 dB | 0.1 to 1.4 dB (median 0.6) |
| Brightness above 5 kHz vs the recording (median) | -1.3 dB | +1.1 dB |
| Gate, average reduction in the gaps | 0.0 to 0.5 dB (never closed: noise above the threshold) | median 2.9 dB, up to 3.8 dB with the presets' 4–8 dB ranges; 0.0 dB while singing |
| Plosive cuts | fixed rule found 3 pops in the take | about 23 pops found; cuts up to 9.5 dB |

- Compressor styles on the recording (Silk Pop, Space off, Compression 100%, level-matched against Clean): every style differs from Clean by -17 to -21 dB, with 1–2 dB of tone difference (FET +2.3 dB at 2–4 kHz, Smooth and Tube + FET about 1.3 dB darker above 8 kHz, Dense +1 dB presence and -0.5 dB lows). On the unit-test signal the closest pair of styles is -18.5 dB apart (was -25 dB). Harmonics: FET 3rd -29.6 dB, Tube + FET 2nd -28.3 dB, Clean below -79 dB.
- New test: the gate on a noisy, phone-like take (noise at -36 dB RMS, Threshold -50 dB, Range 10 dB): later gaps turned down by 10.0 dB, the phrases untouched within 0.05 dB. The existing gate test (quiet room, a word's tail fading out) still passes unchanged, as do the plosive tests (deep 100 Hz voice untouched; thump cut to -21.9 dB against a -21.4 dB normal low end).
- Full suite exit 0 (215 test groups). pluginval strictness 5 with GUI tests: SUCCESS. Latency unchanged: 1109 samples Low, 2109 High Quality.
- Not yet heard by Shayne in Ableton.

### Cloud builds for the sound changes (2026-12-18)

- Run 50244405176 (commit 2f8dead): Intel Mac passed; Windows built but the unit tests crashed with no output (JUCE logs to the debugger on Windows).
- The test program now prints every line to the console and, on a crash, the exception code and stack (debug symbols kept for the Windows test program only). Run 50256559074 showed exception C00000FD, a stack overflow, on entry to the M12 preset test group: MSVC reserves room for all ~24 processors (about 230 KB each) in that one function at once, over Windows' 1 MB default stack. Fix (commit 1a7a725): the Windows test program gets a 16 MB stack. Tests only; the plugin is unaffected.
- **Run 50258721481 (Intel Mac + Windows, commit 1a7a725): both passed** (build, unit tests, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal) and `YoVox-windows-latest`.

## After M12c — Auto Level and Comp Auto Makeup, local Linux (2026-12-18)

Shayne found many takes are recorded quieter than usual. Two new stages, both on by default and both with their own switch: **Auto Level** (bottom bar) brings a quiet take up toward a normal singing level before anything else in the chain, and **Auto Makeup** (Studio Comp) turns the output up by the loudness the compressor takes away, so more compression is louder instead of quieter. Design and reasons: `docs/DSP_NOTES.md`, the "Auto Level and Auto Makeup" section.

| Take through Silk Pop | Output | Auto Level boost (average while singing) |
|---|---|---|
| Shayne's recording as recorded | -12.1 LUFS | +0.1 dB (a normal take is left alone) |
| Same, 6 dB quieter | -12.9 LUFS | +4.5 dB |
| Same, 12 dB quieter | -13.0 LUFS | +10.1 dB |

- Noise in the gaps: the gap-to-singing ratio stayed the same or improved on all three takes. Auto Level only changes its gain while the voice is present and holds it through the gaps, so the room noise is not pumped up between phrases.
- New test group "Auto Level and Auto Makeup - after M12c" (all pass), which checks the following:
  - a take 11.5 dB below the target comes up to within 1 dB of it;
  - the gaps rise by no more than the singing (within 0.5 dB), and the gain moves less than 0.05 dB inside a gap;
  - takes at or above the target are bit-exact;
  - the boost never exceeds 18 dB, and noise at -59 dB is untouched;
  - with the switch off the output is bit-exact, and switching off returns to 0 dB within 30 ms;
  - any block size (17 to 1000) gives identical output;
  - Auto Makeup follows its formula (+1.25 dB at the default settings) and is 0 with Compression at 0%, with Auto Makeup off, or with the compressor off;
  - Auto Makeup is a pure output gain (it does not push more level into Saturate);
  - default chain loudness over Compression 0/25/50/75/100% is -19.85/-19.41/-18.79/-18.11/-17.42 dB, so it rises steadily;
  - a 12 dB quieter take comes out within 0.2 dB of a normal one (-18.75 vs -18.55 dB);
  - latency is unchanged.
- Factory presets re-trimmed with both stages on, in two passes (the second only for five limiter-heavy presets). All 70 measure -15.5 ± 0.2 LUFS on Shayne's recording (Gang Vocals -15.4, Digital Ad-libs -15.3). Peaks are at or below -0.3 dBFS, and the limiter works at most 2.7 dB on peaks (median 0). The Auto Makeup each preset adds ranges from +0.3 to +8.0 dB (median +3.3).
- Full suite exit 0 (225 test groups). pluginval strictness 5 with GUI tests: SUCCESS. Latency unchanged: 1109 samples Low, 2109 High Quality. Screenshots checked: the Auto Level button sits between the input meter and Input Trim; Auto Makeup sits next to Auto Release, with its readout under the Comp knobs.
- Not yet heard by Shayne in Ableton.
- **Cloud run 50380270909 (Intel Mac + Windows, commit 5ecc1f5): both passed** (build, unit tests, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal) and `YoVox-windows-latest`.

## After M12c — Exciter rebuilt, local Linux (2026-12-18)

Shayne asked for an Excite knob that adds sparkle the same way on quiet and loud words and doesn't sound like a treble boost, replacing the old exciter. Design: `docs/DSP_NOTES.md`, "Exciter rebuilt".

| Excite (Silk Pop, Shayne's recording, energy above 5 kHz vs Excite 0) | 20 | 35 | 50 | 70 | 100 |
|---|---|---|---|---|---|
| Old exciter | — | +0.0 dB | — | +0.3 dB | +1.2 dB |
| New exciter | +0.6 dB | +1.2 dB | +2.2 dB | +4.1 dB | +6.0 dB |

- Loudness within 0.1 LU at every setting; noise in the gaps relative to the singing within 0.2 dB; the limiter acts at most 0.2 dB (at Excite 100).
- Exciter test group (8 checks, all pass):
  - Excite 0 is bit-exact.
  - On a 4 kHz tone, the 2nd overtone rises with Excite (−8.9 / −2.9 / −1.6 dB below the tone at 20 / 50 / 100), and the tone itself changes by 0.00 dB.
  - No 3rd overtone at Excite 20 (−182 dB); at 100 it is −4.3 dB.
  - New check: a tone 40 dB quieter gets the same share of overtones (−1.8 vs −1.7 dB), and hiss-level signals get 23 dB less.
  - A 200 Hz tone is untouched (largest added overtone −77 dB).
  - Aliasing on a 7 kHz tone is −81.6 dB.
  - New click check: content above 18 kHz while Excite moves and switches is −81.8 dBFS (−90.4 held steady). It replaces the old jump limit, which the stronger overtones legitimately exceed.
  - Any block size gives identical output, and the plugin's latency is unchanged.
- Full suite exit 0 (227 test groups). pluginval strictness 5 with GUI tests: SUCCESS. Latency unchanged: 1109 samples Low, 2109 High Quality.
- **Cloud run 50392159574 (Intel Mac + Windows, commit 857a84b): both passed** (build, unit tests, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal) and `YoVox-windows-latest`.
- Not yet heard by Shayne in Ableton.

## After M12c — Exciter becomes a clean presence enhancer, local Linux (2026-12-19)

Shayne heard the overtone exciter as distorted and asked for it to enhance what EQ bands 3 and 4 do instead. Design: `docs/DSP_NOTES.md`, "Exciter becomes a clean presence enhancer".

| Excite | 35 | 50 | 100 |
|---|---|---|---|
| Shayne's recording (Silk Pop), energy above 5 kHz vs Excite 0 | +2.2 dB | +3.0 dB | +5.1 dB |
| Loudness | +0.2 LU | +0.2 LU | +0.5 LU |

- On the recording, the lows are unchanged, peaks stay at or below −2.0 dBFS, and the limiter never acts.
- Exciter test group (9 checks, all pass):
  - Excite 0 is bit-exact.
  - Lift at 2.5 / 5.5 kHz: +1.6/1.8 dB at Excite 25, +3.1/3.4 at 50, +5.6/5.9 at 100.
  - No added harmonics: the loudest is −97.0 dB at Excite 100 on a loud 2.5 kHz tone.
  - New check: it never dips anywhere from 100 Hz to 16 kHz (smallest lift +0.017 dB).
  - The lows are untouched (200 Hz: +0.06 dB).
  - The same lift 40 dB apart (3.94 vs 3.94 dB).
  - New check: a sudden 20 dB louder moment gets less lift (4.6 vs 6.0 dB).
  - No clicks when moving or switching (−101 dBFS above 18 kHz).
  - Any block size gives identical output, and the plugin's latency is unchanged.
- Full suite exit 0 (228 test groups). pluginval strictness 5 with GUI tests: SUCCESS. Latency unchanged: 1109 samples Low, 2109 High Quality.
- **Cloud run 50419088908 (Intel Mac + Windows, commit 65313b9): both passed** (build, unit tests, pluginval). Downloads: `YoVox-macOS-built-on-Intel` (universal) and `YoVox-windows-latest`.
- Not yet heard by Shayne in Ableton.

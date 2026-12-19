# DSP_NOTES.md — decisions made along the way

Per `CLAUDE.md` §8: decisions that didn't need to go back to Shayne, recorded here instead.

## M1

- **Plugin identity codes.** `PLUGIN_MANUFACTURER_CODE = Roms` (R.O. Media Studios), `PLUGIN_CODE = Yvx1` (YoVox). These are permanent once shipped (VST3/AU use them to identify the plugin) — don't change them later without a good reason.
- **Bundle ID.** `com.romediastudios.yovox`, a placeholder pending the trademark-clearance question already tracked in `CLAUDE.md`'s Open Questions. Easy to change later; not load-bearing for anything else in M1.
- **M1's "bypass" parameter.** A single top-level `bypass` APVTS bool parameter gives a bit-exact pass-through for testing (`CLAUDE.md` §6's bypass null test needs this). This is separate from the per-module bypass parameters (`pitchOn`, `toneOn`, etc.) that `SPEC_DSP.md` §1 defines — those arrive with their respective modules starting M2/M3. Once the full chain exists, whether this top-level `bypass` stays, gets removed, or becomes "bypass everything" is a decision for a later milestone, not M1.
- **Gain parameter smoothing.** 20 ms `juce::SmoothedValue` (multiplicative) on both `inTrim` and `outGain`, per `SPEC_DSP.md` §2's "about 20–50 ms" smoothing guidance for continuously changed parameters (that guidance is written for macros specifically, but the same reasoning — no zipper noise — applies here).
- **No `JuceHeader.h`.** `PluginProcessor.h`/`PluginEditor.h` include JUCE module headers directly (`<juce_audio_processors/juce_audio_processors.h>` etc.) instead of the CMake-generated `JuceHeader.h`. This keeps the same source files buildable both inside the real plugin target and inside the headless `YoVoxTests` console app without fighting over which target "owns" the generated header.
- **`getName()` returns a literal `"YoVox"`,** not the `JucePlugin_Name` macro — that macro only exists in plugin-wrapper targets (`juce_add_plugin`), and this file also compiles into the `YoVoxTests` console app, which doesn't define it.
- **Minimum macOS version: 11.0 (Big Sur), not 12.0.** `CMAKE_OSX_DEPLOYMENT_TARGET` started at 12.0 (matching the Projucer's new default as of JUCE 9.0.5 — see `docs/VERSIONS.md`), but Shayne's actual Ableton test machine runs Big Sur (macOS 11), which can't load a 12.0+-targeted binary at all (not a Gatekeeper issue — the OS refuses to load it outright). Lowered to 11.0 the first time this came up in real testing. If a future milestone needs a macOS API that only exists on 12+, raise this back deliberately and tell Shayne which machines that drops.
- **That first attempt didn't actually work, and shipped anyway.** `CMAKE_OSX_DEPLOYMENT_TARGET` was set *after* the `project()` call, which is a no-op in CMake: `project()` already creates that cache variable, defaulting it to whatever macOS version the CI runner's Xcode/SDK is (which turned out to be a much newer one than expected). The rebuilt plugin still wouldn't open on Big Sur, now reporting it needed a macOS version that doesn't even exist yet as a real release. Fixed by moving the `set()` call to before `project()`. Also added a CI step (`Verify macOS deployment target` in `.github/workflows/build.yml`) that inspects the actual built binary with `otool -l` and fails the build if the baked-in minimum doesn't match — this class of bug produced a CI run that looked completely green while the binary was still broken for its one real acceptance test (opens in Ableton on Shayne's machine), so a build-time check alone wasn't enough.
- **Local validation before committing M1:** since this session has no Mac or Windows machine, the plugin was also configured and built on Linux (Debug, VST3 + Standalone formats; AU is skipped automatically — JUCE only builds it on Apple) purely as a C++-correctness check, and run through `pluginval` v1.0.4 at strictness 5 under a virtual display (Linux CI isn't part of our matrix; this was a one-off local sanity check, not something added to `.github/workflows/build.yml`). Everything passed. This does **not** replace the real Mac/Windows CI runs or testing inside Ableton — see `docs/TEST_LOG.md`.

## M2

- **`uiMode` is a plain `ValueTree` property, not an `AudioProcessorParameter`.** `Params::uiModeProperty` is read/written directly on `apvts.state` (`YoVoxAudioProcessor::isStudioMode()`/`setStudioMode()`). This is the standard JUCE pattern for presentation-only state that should round-trip through `getStateInformation`/`setStateInformation` (because `apvts.copyState()`/`replaceState()` carries the whole `ValueTree`, properties included) without being host-automatable — it must never become an APVTS parameter, or it would show up as automation and contradict `CLAUDE.md` ground rule 5 ("UI mode is presentation only").
- **Macro and per-module bypass parameters are not yet cached as `std::atomic<float>*` in `PluginProcessor`.** Nothing in `processBlock` reads them yet in M2 (no module's DSP exists to bypass or to receive macro offsets before M3 onward), so caching pointers for them now would be dead code. They're added to the cached-pointer set in the milestone that actually reads them in the audio thread.
- **`MacroEngine::computeOffsets` is pure math with no audio-thread side effects yet.** It's called nowhere from `PluginProcessor` in M2 — it exists and is unit-tested (including the neutral-identity test `CLAUDE.md`'s M2 row requires) so the mapping formulas from `SPEC_DSP.md` §3–4 are locked in and verified before any module wires into it starting M6c/M6d/M7.
- **`ChainStrip`'s six tabs are real bypass toggles wired to live APVTS parameters**, not placeholders — toggling one right now changes `pitchOn`/`toneOn`/etc., which is saved/restored and automatable, even though no module reads it yet. The *main area* per tab is a placeholder ("coming in M#") until that module's milestone lands.
- **Resolved the "Quick Mode as default on first launch" open question: yes.** `Params::defaultIsStudioMode = false` makes a freshly-created (no saved state) processor start in Quick mode, matching `SPEC_UI.md` §2's existing statement that Quick is the default for new users. Removed from `CLAUDE.md`'s Open Questions list.

## M3

- **No downsampling to ~12 kHz for the detector (yet).** `SPEC_DSP.md` 6.1 lists this as optional ("optionally downsample"), and YIN's cost is dominated by the difference-function inner loop (`O(frameSize x maxTau)` per hop), which at a 2048-sample frame and ~1023-sample max lag is already cheap next to a 128-256 sample hop. Revisit if M5's CPU measurement pass shows the detector is a meaningful cost.
- **Frame/hop sizes scale with sample rate, not fixed in samples.** `frameSize = round(2048 * (sampleRate/48000) / 2) * 2` (clamped to 1024-4096), `hopSize = frameSize/8` (clamped to 64-1024). Keeps the analysis window's *duration* roughly constant (SPEC_DSP.md 6.1's "about 1024-2048 samples at 48 kHz") whether the host runs 44.1, 48, or 96 kHz.
- **YIN's window/lag split: `window = frameSize - maxTau`, `maxTau = frameSize/2 - 1`.** A common simplification (window and max lag roughly share the frame) that keeps every buffer access in `runAnalysis` within `frameBuffer`'s bounds by construction, instead of needing a separately-sized autocorrelation buffer.
- **Detection runs on the raw input, before the input-trim gain is applied**, as a second read-only pass over the same block (the existing combined trim+output-gain multiply loop is untouched). YIN's cumulative-mean-normalised difference is scale-invariant, so this makes no difference to detection; it was the simplest way to add M3 without touching M1/M2's already-tested gain code.
- **"Brief hold of the last good pitch for display continuity" (SPEC_DSP.md 6.1) is simplified for M3: not implemented.** The *voiced* flag and published `f0Hz` reflect the detector's immediate decision each hop (zeroed when unvoiced) rather than holding a stale value across a brief dropout. This is deliberately the simpler, more conservative choice for a first pass — it can never show a note during real silence/noise, which is the acceptance test that matters right now — and can be added later purely as a UI-side smoothing behaviour (it must never change what `voiced` means for the correction logic M4 adds).
- **Octave-jump rejection is a lightweight heuristic**, not a full implementation: it only compares the newest candidate to the median of the last 5 *voiced* f0 estimates, and only corrects clean ~2x/~0.5x ratios. History resets to empty on every unvoiced frame, so a dropout mid-phrase loses octave context (acceptable simplification - see `docs/TEST_LOG.md` for what was and wasn't tested).
- **`pitchOn` now actually gates something** (the detector runs only while it's true) - the first per-module bypass flag from M2's chain strip to have a real effect. It still can't change the audio output in M3 (no correction exists yet), so this doesn't touch the mode-switch/bypass bit-identical guarantees.
- **`JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR` suppresses the implicit default constructor.** Declaring the deleted copy constructor counts as a user-declared constructor under the standard's rules, so a class using this macro with no other constructor needs an explicit `ClassName() = default;` or it won't compile with "no matching function" at every default-construction site. Hit and fixed on `PitchDetector`; worth remembering for every future DSP class that uses the same macro pattern.

## M4

- **Detection now runs on the post-input-trim signal, superseding M3's note above.** Now that `PITCH` actually touches audio (correction + PSOLA), the real chain order (`Input Trim -> PITCH -> ...`) matters for more than analysis, so the trim gain loop runs first and `PitchDetector`/`PitchCorrector` both see the trimmed signal.
- **Fixed latency budget, derived from a 60 Hz floor.** `maxPeriodSamples = ceil(sampleRate / 60)`; `lowLatencySamples ~= 1.25x` that, `highLatencySamples ~= 2.5x` that (~21 ms / ~42 ms at 48 kHz). The margin above `1.0x` exists specifically so a PSOLA grain's lookahead (up to one period either side of its analysis mark) always lands *before* the delayed output read position — this is what keeps overlap-add's contributions complete by the time they're read out, not just an arbitrary safety margin. `SPEC_DSP.md` 5's aspirational ~15 ms / ~30 ms targets are close but not exact; per that section's "don't advertise unmeasured numbers," the actually-reported values are whatever this formula computes, not the spec's rough targets.
- **Buffers are always sized for High-Quality mode**, so switching `latencyMode` live never reallocates - only which precomputed constant `getLatencySamples()` returns changes. A live mode change is still a real host latency-change notification (`setLatencySamples()`), which a host is expected to glitch/flush around; it isn't glitch-free, just allocation-free.
- **`PitchCorrector` owns one delay line (`DryWetAligner`), used for both jobs.** The same latency-aligned history read back at `currentLatency` is handed out through `processSample`'s `dryDelayed` output parameter for the caller's own dry/wet blend *and* used internally as the PSOLA grain source and as the dry side the shifter fades to where there are no grains. Because both taps come from the exact same read, `PluginProcessor`'s global `Mix` control never needs a second delay line of its own, and can never drift out of alignment with what `PitchCorrector` is doing (this is also why Mix can't comb-filter - see the M4 "Mix does not comb-filter" test).
- **Mix's dry tap is only correct for as long as Pitch is the only module with latency.** Once M6/M7 add modules after Pitch in the chain, each with their own delay-matching, the global Mix dry tap will need to be delayed by the *total* chain latency, not just Pitch's. Revisit this wiring in `PluginProcessor::processBlock` when the next latency-adding module lands - noting it now so it isn't a surprise later.
- **M4 shifter rewrite (after Shayne's second Ableton test: "it just produces a buzzing sound").** The first-pass shifter centred every synthesis grain on "now" and drew it from the newest analysis mark, which lies 0..1 period *before* now - so the half of the grain after "now" needed input that didn't exist yet and was skipped. Almost every grain was cut off on one side; the overlap-added result was a train of half-windows at the target pitch, which is heard as a buzz on top of the voice (exactly Shayne's description: "the buzzing seems separate from the incoming audio"). No test caught it because every M4 audio test ran with Pitch off. Replaced with textbook TD-PSOLA (Moulines & Charpentier, 1990), clean-room, from the published method only:
  - *Analysis marks* one detected period apart (phase accumulator, now with fractional-sample positions), kept in a 128-entry ring.
  - *Synthesis marks* one corrected period apart on the same timeline. Each takes the **nearest** analysis mark, and its grain is a **complete, symmetric** Hann window of half-width = one synthesis period, placed only once all of its input exists. If the output tap would otherwise overtake it, it is placed early but **narrower and still symmetric**, never truncated.
  - Grains are read at **fractional** source positions (4-point Lagrange interpolation, weights computed once per grain): a voice's period is almost never a whole number of samples, and snapping to whole samples jittered the upper harmonics (measured: about 26 dB clean before, 31 dB after this step).
  - Each grain is made **zero-mean** before it is added: a two-period grain cut at an arbitrary phase carries a small average offset, which summed into a DC/sub-bass component the input never had (found with an FFT of the output; it was the largest remaining non-harmonic component).
  - Output is **normalised by the summed window weight**, so the level stays even for any grain spacing, and fades naturally to the latency-aligned dry signal where there are no grains (unvoiced audio, module off). The separate 5 ms voiced-gain crossfade is gone; the grain windows are the crossfade.
  - The synthesis timeline **starts exactly on an analysis mark** and advances by the exact mark spacing divided by the pitch ratio, so at zero correction every grain sits exactly on its source: wet equals delayed dry (measured error 1.3e-7) and Mix cannot comb-filter.
- **Per-cycle tracking for heavy/robotic correction (after Shayne's third Ableton test: "not robotic at 0 ms and 100%").** Measured first: a +-40 cent vibrato came out with all its wobble at Retune 0 ms (28 cents RMS in, 29 out) and *more* at 20 ms (38 out), because the correction came from YIN, which reports a 2048-sample frame plus a 5-frame median (30-40 ms late), so corrections landed out of step with the voice. Fix, all in `PitchCorrector`:
  - At every analysis mark, the period of the cycle just ended is measured directly by normalised cross-correlation (one-period window against the same length one candidate period earlier, parabolic refinement). Narrow +-6% search while tracking; wide 0.7-1.42x search after a jump; falls back to YIN below a correlation of 0.7.
  - The measurement taken one cycle after a mark is centred on that mark, so marks are *finalised* one cycle later and each grain uses the period and correction of the cycle it is cut from. Marks are placed exactly one measured period apart (no phase accumulator), so mark spacing equals each mark's stored period to the last bit and zero correction is still an exact pass-through.
  - Synthesis period = mark period / correction ratio. At Retune 0 this equals the target note's period whatever the input does, so the output is flat: vibrato 28 -> 0.1 cents RMS.
  - The quantiser also runs per cycle (YIN only seeds it at a voiced onset), so a note change is followed within a cycle or two (C4 -> E4 settles inside the first 20 ms measuring window; was ~50 ms).
  - While the per-cycle tracker holds a clear lock, shifting continues even if YIN briefly calls the audio unvoiced (it does so across a fast note change, which leaked the uncorrected note for ~30 ms). Without YIN's agreement the lock needs a correlation of 0.85; noise and breaths fall far below it (tested: noise after a note passes bit-exact).
  - Retune is now a one-pole smoother stepped per cycle (SPEC_DSP 6.2) with time constant = knob value / 5, so the knob reads roughly as "time for a correction to complete". It replaced a linear ramp that was re-started every block. The knob is skewed so its lower half covers 0-50 ms. Measured residual vibrato: 0 ms 0.1, 20 ms 2.2, 50 ms 7.3 cents RMS (from 28).
  - CPU of the shifter incl. tracking: ~1.6-2.4% of one core (container), vs ~11-12% for the YIN detector.
- **Deep voices in Low-latency mode get narrower grains.** A full grain needs about 2.5 periods of lookahead; Low mode's 1000 samples (48 kHz) covers that down to about 100 Hz. Below that the grain is narrowed instead of truncated: still clean, but measurably less so (A2/110 Hz: 35 dB in Low vs 54 dB in High-Quality, against a ruler floor of about 53 dB on the clean input). Recommend High-Quality for bass/baritone voices; revisit with M5's Low/High-Quality work.
- **Open-source tuners were checked for licence only, not read.** Shayne linked a resource gist and MXTune. MXTune is GPLv3 (it builds on Autotalent and SoundTouch, also copyleft), so per CLAUDE.md 1.1 none of their code was opened or used. The gist confirms the same overall architecture (pitch detector feeding a time-domain overlap-add shifter) that YoVox uses; only published, textbook methods were used for the fix.
- **Quantiser hysteresis margin: 0.15 semitones.** The previous target is kept unless a new candidate would be closer by more than this margin - picked to be clearly larger than typical vibrato/analysis jitter without being so large it feels sluggish. Not yet tuned by ear against real vocals; revisit if M5's Flex-Tune work suggests otherwise.
- **The retune-speed smoother's ramp length is only updated when the parameter value actually changes**, not every block - `juce::SmoothedValue::reset()` snaps the current value to the target, so calling it unconditionally every block would defeat the smoothing it exists to provide. The accepted tradeoff: moving the Retune Speed knob itself can cause one small step in an otherwise-smooth glide, exactly while the user is actively turning that knob.
- **`pitchOn` now has a real, audio-affecting CPU-saving effect, not just a cosmetic one.** When off, `PitchCorrector` still runs its fixed delay line (ground rule 3 requires the latency to stay constant), but skips all analysis/synthesis marking and PSOLA grain work entirely - it isn't just crossfaded to silent, the work itself doesn't happen.
- **M1's old gain-staging tests needed updating, not because gain-staging changed, but because Pitch now always has real latency in the path.** `ProcessorTests.cpp`'s "unity pass-through" and "output gain" tests now explicitly turn `pitchOn` off (isolating them from the quantiser/PSOLA's now-real effect on a non-periodic DC test signal) and the first one runs several warm-up blocks before checking a value, the same pattern the output-gain test already used for smoothing settle time.
- **Pitch controls ship with M4, not M8 (reversing a first-pass mistake).** M4 was first shipped with the new parameters but no on-screen controls, on the reasoning that widgets were "UI polish." That made M4's acceptance test impossible to run in Ableton: Shayne had no way to set Key, Scale, Retune Speed, Correction or Mix. Fixed by adding `ui/PitchControls` (Key, Scale, Retune Speed, Correction in both modes; Voice Range, Latency Mode and the 12-note custom mask in Studio) and a global Mix knob beside Output Gain. These are plain functional JUCE controls bound with APVTS attachments (so Quick and Studio edit the same parameters); the visual design pass remains M8. Lesson for later milestones: any parameter a milestone's acceptance test asks Shayne to adjust must have a control in the UI in that same milestone.
- **The live pitch readout now shows in Quick mode too**, beside the Pitch controls. SPEC_UI.md's Quick Pitch view calls for a note/target readout, and showing it in both modes makes the M4 test work whichever mode Shayne is in.

## M5

- **Started straight after M4's heavy-tune fix, at Shayne's request ("go ahead into m5 as well")**, without a separate Ableton sign-off of the M4 fix. Both are tested together in Ableton.
- **Flex-Tune (`flexTune`, 0-100, default 0).** Per cycle, the deviation from the target note is split into a slow part (two cascaded one-pole low-passes at 2.5 Hz: the note centre) and the fast remainder (vibrato, scoops). Correction = -(slow + (1 - flex) x fast) x amount. Flex 0 is exactly the M4 behaviour; Flex 100 tunes only the note centre and leaves vibrato intact. The slow filter restarts on every note change so a new note never inherits the old note's offset. The note itself is also chosen from that same blend, so at high Flex a wide vibrato near a note boundary doesn't flip between two notes. Original design from the spec's description (SPEC_DSP 6.2), not modelled on any product.
- **Humanize (`humanize`, 0-100, default 0).** After the first 150 ms of a note, the effective retune time rises by up to 250 ms over the next 350 ms (at 100). Note onsets snap at the Retune setting; long notes relax. Measured: held-note vibrato 0.1 -> 23.2 cents RMS kept at Humanize 100, first 100 ms unchanged.
- **Voice Range now bounds the per-cycle tracker** (0.9 x shortest to 1.1 x longest period of the selected range), as well as YIN, so the tracker can't lock onto an out-of-range octave.
- **Tracker level gate.** The per-cycle tracker ignores audio more than 30 dB below its recent level (slow 0.3 s decay). Found through the new note view: at the very end of a fading phrase it locked onto a wrong lag for one 5 ms frame.
- **Low / High-Quality modes stay as defined in M4** (1000 / 2000 samples at 48 kHz). High-Quality gives full-width grains down to 60 Hz (bass/baritone); Low gives full grains down to about 100 Hz and narrower, still clean, grains below. No further split was needed: per-cycle tracking made both modes equally accurate in pitch.
- **Live pitch frames.** `PitchCorrector` publishes one frame per ~5 ms (detected MIDI, corrected MIDI, target note, voiced) through a `juce::AbstractFifo` single-producer/single-consumer FIFO of 1024 frames. The audio thread never waits: if the editor is closed, frames are dropped. The detected/corrected values are the per-cycle measurement and correction actually used by the shifter, so the display shows engine truth (tested: all steady-state frames match).
- **Studio Pitch = scrolling note view (`ui/PitchNoteView`)**, per Shayne's direction in SPEC_UI 7: keyboard down the left (only in-scale keys lit, target brightest), lanes for allowed notes highlighted, 6 s of history right-to-left, subdued Original line, bright Corrected line, Target bars, legend and VOICED/UNVOICED status. Watch-only. Readouts in a strip under it; controls in a 290 px side panel. File name `PitchNoteView` rather than CLAUDE.md's `LivePitchDisplay`, which already holds the numeric readouts.
- **Quick Pitch** gains a one-octave scale-aware `ui/KeyboardWidget` and the Flex-Tune and Humanize knobs (SPEC_UI 2.2 lists Retune/Correction/Flex/Humanize). The decorative "orb" is left to the M8 visual pass; the numeric readout serves meanwhile.
- **Window size** raised to 960 x 760 by default (limits 760 x 700 to 1600 x 1200) so the Studio side panel fits.
- **Not done in M5, carried forward:** the YIN detector still costs ~11-12% of one core here; SPEC_DSP 6.1 allows detecting on a ~12 kHz downsampled copy, which would cut that sharply. Now that the per-cycle tracker does the precise work, YIN only needs to decide voicing and the coarse note, so this is low-risk. Planned for the M8 polish pass unless CPU becomes a problem sooner.

### After M5: Shayne's Ableton report ("make it heavier"; "not correcting to the scales exclusively")

- **Nearest-scale-note bug (fixed).** `findNearestAllowedMidiNote` searched outward from the *rounded* note and tried the note above first. So whenever the sung pitch rounded to an out-of-scale note, it went to the scale note above even when the one below was much closer. Example: C major, F# sung 30 cents flat (65.7) went to G (130 cents away) instead of F (70 cents away). Measured over every key and C3–C6 in 5-cent steps, the old search picked the wrong note for 19.8% of all sung pitches in Major/Minor/Dorian (47% of those nearest an out-of-scale semitone), 11.9% in the Pentatonic scales and 7.9% in Blues; Chromatic was unaffected. It now checks every allowed note within an octave either side and takes the closest. Exact ties still go to the upper note, as before. A new unit test sweeps every scale, every key and pitches C3–C6 in 5-cent steps.
- **Stale note after a scale change (fixed).** The note-change hysteresis kept the previous target even if the new key/scale no longer allowed it. Starting in Chromatic and then picking a scale could leave the voice pulled to an out-of-scale note until the singer moved well away from it. The previous note now only counts while it is still allowed.
- **Breathy voices were left uncorrected (fixed).** Breath noise lowers the periodicity score of both the YIN detector and the per-cycle tracker. On a synthetic voice with breath noise 10 dB below the voice, YIN confidence fell to 0.67, below the 0.85 needed to call it voiced, and 98% of the sung time passed through uncorrected. Both now analyse a low-passed copy of the voice: a 4th-order Butterworth (`AnalysisFilter`), cutoff max(1 kHz, 1.5 × the voice-range ceiling). Most breath and air noise sits above that cutoff, while the fundamental and the low harmonics that carry the pitch sit below it. Grains are still cut from the full-bandwidth audio, so the sound you hear is not filtered. After the change, uncorrected time on the very breathy voice is 4%; breath and fricative noise on its own still reads unvoiced (existing tests).
- Cost of the filter: residual vibrato at Retune 0 rose from 0.1 to 0.5 cents RMS (inaudible), and CPU rose from about 13.6% to 14% of one core.

## M6 (a–d): Tone EQ, compressor, de-esser

- **Built all of M6a–M6d in one pass, at Shayne's request**, while the post-M5 scale and breath fixes still wait for an Ableton test. No cloud (GitHub Actions) build was started: every M6 commit carries `[skip ci]` until Shayne asks for one.
- **Chain order now:** Input Trim → Pitch → Tone → Comp → De-Ess → global Mix (against the latency-aligned dry input) → Output Gain. Pitch still runs sample by sample. The stages after it run on chunks of up to 256 samples, using a preallocated dry buffer, so any host block size works with no allocation. Tested: block sizes 1, 37, 512, 1000 and 4096 give the same output.
- **No new latency.** EQ, compressor and de-esser are all zero-latency, so the reported latency is still only the pitch engine's (Low 1000 / High-Quality 2000 samples at 48 kHz). **The compressor has no lookahead in v1 M6.** SPEC_DSP 6.5 lists 0–5 ms lookahead as optional. Adding it would raise the fixed latency for everyone, so it waits until there is a clear need, and it would then be counted in the constant latency.
- **EQ design (SPEC_DSP 6.4).** Every filter uses the RBJ Audio EQ Cookbook biquads (Bell, Low Shelf, High Shelf, High-pass, Low-pass), run in double precision. 24 dB/oct is two Butterworth sections (Q 0.541 and 1.307). A shelf band's Q works as its steepness; the Studio panel calls it "Slope" for shelves.
- **EQ smoothing, no zipper noise.** Frequency, gain and Q glide over 30 ms, and the filter settings are recalculated every 16 samples.
  - A band changing type fades its gain to 0 dB, switches type, then fades back in.
  - HP/LP on/off and slope changes fade the filter in or out.
  - Turning the Tone module off fades every band to 0 dB.
  - Tested: a full gain sweep, type switches and band on/off over a 1 kHz tone show no clicks.
- **The default EQ is bit-exact.** A band at 0 dB (or switched off, or with Tone off) is skipped once its filter memory has died away. With every band at 0 dB and HP/LP off, the EQ changes no sample at all (tested). The defaults have every band at 0 dB, so the Tone module leaves new projects untouched until someone moves a slider.
- **The graph uses the same math as the audio.** The Studio curve and the Quick mini-curve come from `ToneEQ::responseDb()`, which uses the same design functions and the same parameter values as the audio. Tested: the measured audio matches the drawn curve within 0.1 dB at 7 frequencies on a busy 5-band + HP setting.
- **Compressor design.** This follows the published feed-forward, log-domain design in Giannoulis, Massberg & Reiss, "Digital Dynamic Range Compressor Design — A Tutorial and Analysis" (JAES 2012).
  - Sidechain high-pass: 2nd-order Butterworth at `scHPF`.
  - Stereo-linked detector: the louder channel drives both.
  - Detector level is an even blend of a peak envelope (20 ms release) and RMS (15 ms). This is a fixed design constant, not a control.
  - Soft-knee gain computer.
  - Attack and release smooth the gain reduction in dB.
  - Parallel `compMix`.
- **Auto release** is dual-stage. While the gain reduction is deeper than its own 1-second average (a short peak), it recovers fast (50 ms); otherwise it recovers slowly (600 ms), which avoids pumping on held notes. With Auto Release on, the Release knob is greyed out. Tested: after a 20 ms burst it recovers faster than after 2 s of steady compression.
- **Quick Compression (`quickCompIntensity`)** follows SPEC_DSP 4 exactly: effective ratio = 1 + (ratio − 1) × I, and effective makeup = makeup × I. At 0% the gain is exactly 1.0 and the audio is untouched bit for bit (tested). Studio shows the user's own values, plus a one-line note saying the engine scales Ratio and Makeup by the Quick setting.
- **Compressor defaults** are a general vocal setting, per SPEC_DSP 4: −18 dB threshold, 4:1, 10 ms attack, 80 ms release, 6 dB knee, +3 dB makeup, 100% mix, 80 Hz sidechain HPF. Quick Compression defaults to 65%. **Audible change for old projects:** an M5 project reopened in M6 gets these defaults, so compression and de-essing are now on.
- **De-esser design.**
  - **Detector:** a 4th-order band-pass (two RBJ 0 dB-peak band-pass sections, Q 1) centred on `dsFreq`, stereo-linked, with a peak envelope (10 ms release).
  - **Reduction:** 4:1 above `dsThresh` with a 6 dB soft knee, capped at the effective range. Attack 1 ms, release 50 ms.
  - **Split mode:** out = x − (1 − g)·bp(x), where bp is one RBJ band-pass at `dsFreq`, Q 1.4. Because 1 − bp is exactly the matching notch, this acts as a dynamic bell cut, depth g at `dsFreq`, that can never boost any frequency.
  - **Wideband mode:** out = x·g.
- **No lisping.** The de-ess range is capped at 12 dB (the parameter range is 0–12), and the fixed 4:1 ratio keeps the cut proportionate. Tested at maximum (12 dB range, −60 dB threshold, 7 kHz): 250 Hz moves less than 0.1 dB, 1 kHz less than 0.3 dB, while 7 kHz drops by about 12 dB.
- **Quick Sibilance (`quickDeEssIntensity`):** effective range = `dsRange` × I. At 0% there is no reduction, and the audio is bit-exact (tested).
- **The three Easy macros (Clean↔Hype, Natural↔Hard-Tune, Dry↔Wet Space) stay unwired until M7.** Clean↔Hype also drives saturation, and Dry↔Wet drives reverb and delay, none of which exist yet. The milestone table puts "the three Easy macros connected" in M7. MacroEngine is already called with them at their neutral 50%.
- **Analyzer threading.**
  - The audio thread pushes mono samples into a lock-free single-producer `AbstractFifo` (16384 samples) and never waits; if the FIFO is full, new samples are dropped.
  - Two FIFOs: the EQ feed (Pre or Post EQ, chosen by an atomic flag the graph sets) and the de-esser's input.
  - Each feed is only switched on while its view is on screen, so a closed editor costs the audio thread nothing.
  - The FFT (4096 points, Hann window, 75% overlap) and display smoothing run on the message thread.
- **The band panel is docked beside the EQ graph, not floating.** SPEC_UI 7 says a popup must not hide the axis labels, and docking it to the right side meets that every time.
- **Fixed five bands with "Add Band".** "Add Band" switches on the next band that is off; a band that is off has no node. A per-band On toggle sits in the panel.
- **EQ graph controls.** Node drag changes frequency and gain; the mouse wheel changes Q; double-click resets gain to 0 dB; HP/LP nodes drag sideways.
- **The analyzer, Pre/Post choice and display range (12/18/24 dB)** are saved with the project as UI state. They are not parameters and never change the sound.
- **Quick "customized" dot.** A Quick Tone slider shows a small gold dot when Studio has changed that band's frequency, type or Q from the default, or turned the band off (SPEC_UI 2.1).
- **Deferred to M8 polish:** the compact Quick-style cards for the other modules in a bottom row of Studio (SPEC_UI 2.3); the final visual styling.
- **Test-only build setting.** The test program is compiled with `JUCE_MODAL_LOOPS_PERMITTED=1`, so the view tests can run the message loop for a few milliseconds and let UI timers fire. The plugin itself is built without it.
- **Older tests adjusted.** Pitch-only tests and plain gain-staging tests now switch Tone/Comp/De-Ess off, because the default compressor would otherwise act on their DC or noise test signals. The Quick/Studio switch test is stronger: two processors with the whole default chain running, one switching mode every block, must give bit-identical audio.

## Plan change (2026-12-16): new phases M8–M10

- **Shayne added five capabilities to v1** and approved this plan:
  - **M7** gains ducking for reverb and delay.
  - **M8:** Vocal Cleanup (gate, plosive, breath).
  - **M9:** Vocal Width (doubler, micro-pitch, stereo spread).
  - **M10:** dynamic EQ bands.
  - The old M8 (polish and presets) is now **M11**, and the old M9 (release) is now **M12**. Notes above this entry use the old numbers.
- **Parallel processing needs no new phase.** It is covered by the compressor's Mix, M7's saturation Mix and the global Mix.
- **Moved to v1.1:** automatic resonance suppression (heavy on CPU and hard to get right) and the harmonizer, which needs formant control and larger pitch shifts. Both sit with `formantShift` on the v1.1 list.
- **Chain order:** Input Trim → Cleanup → Pitch → Tone → Comp → De-Ess → Saturate → Width → Space → Output → Limiter.
  - Cleanup runs before Pitch, so the pitch engine hears a cleaner signal.
  - Width runs after Saturate, so the doubles are saturated the same way as the lead, and before Space, so the reverb sees the widened image.
- **Preset library:** Shayne wants well beyond 30 presets, sorted by genre and vocal part, with names that play on artist sounds.
  - Naming guidance is recorded in `CLAUDE.md`'s open questions: no real artist names or other brands in the plugin, a private reference list, and a lawyer review before release.
  - WavMonopoly's packs were looked at only for their naming *approach* (puns on song titles or nicknames). None of their names may be reused.

## M7: Saturate, Space (reverb + delay + ducking), limiter, Easy macros

- **Chain order now:** Input Trim → Pitch → Tone → Comp → De-Ess → Saturate → Space → global Mix (against the latency-aligned dry input) → Output Gain → Safety Limiter → global Bypass blend. Cleanup (M8) and Width (M9) will slot in where the plan says.
- **Fixed latency = pitch engine + saturator oversampling + limiter lookahead.** At 48 kHz: Low 1000 + 61 + 48 = **1109 samples (23.1 ms)**; High-Quality 2000 + 61 + 48 = **2109 samples (43.9 ms)**. Both parts are always counted, even when Saturate or the limiter is off: an off module is a pure delay of the same length, so bypassing never moves timing (ground rule 3). The dry copy used by the global Mix is delayed by the saturator latency too, so Mix never comb-filters.
- **The latency test uses the loudest sample.** The oversampling filters are linear-phase, so an impulse rings slightly *before* its main peak. The old "first sample above 0.1" rule found that pre-ring 3 samples early; the test now looks for the peak.
- **Global Bypass is now delay-matched.** Before M7 it was a straight pass-through with no delay, which made the track jump in time when Bypass was clicked. Now Bypass outputs the input delayed by exactly the reported latency, crossfaded over 20 ms. The chain keeps running underneath, so un-bypassing is seamless. Tested: bypassed output = input delayed by the reported latency, bit-exact.
- **Saturation design.**
  - **Oversampling: fixed 4x** (JUCE `dsp::Oversampling`, linear-phase equiripple FIR, maximum quality, whole-sample latency). SPEC_DSP lists oversampling quality as optional; a quality switch would change the latency, so v1 has one setting.
  - **Tape:** tanh curve with a gentle low-shelf pre/de-emphasis (±6 dB at 250 Hz) and a −1.5 dB high shelf at 9 kHz, so the low mids saturate first like tape.
  - **Tube:** tanh with a 0.25 bias, which adds even harmonics; a DC blocker removes the offset.
  - **Soft Clip:** a quintic curve, C2-continuous (its slope and curvature are smooth where it meets the flat part). The first cubic version aliased at −59 dB on a 7 kHz sine; the quintic is at −77 dB.
  - **Drive** 0..100 maps to 0..24 dB. The first 10 points also fade the effect in, so Drive 0 is exactly clean and small values are subtle.
  - **Auto gain:** the output is scaled by 2·ref / (f(g·ref) − f(−g·ref)) with ref = 0.25, i.e. the average gain of both halves of the curve at a typical vocal level. That keeps loudness roughly level as Drive moves (Tube was 4.7 dB off before both halves were averaged).
  - **Tone:** a ±6 dB high shelf at 3 kHz after the shaper. **Mix** blends against a delayed dry copy, so parallel saturation is phase-aligned.
  - Off, Drive 0 or Mix 0 is the input delayed by the latency, bit-exact. A type change fades out and back in, so it never clicks.
- **Reverb design (SPEC_DSP 6.7):** an original 8-line feedback delay network.
  - Line lengths 29.7–73.1 ms (mutually prime in samples) scaled by Size (0.4x–1.6x); an 8x8 Hadamard matrix normalised by 1/√8.
  - Per-line decay gain from the textbook rule g = 10^(−3·L / (T60·fs)), so Decay is a real T60 in seconds. Measured: 0.8 / 2.0 / 4.0 s settings give 0.79 / 2.00 / 3.77 s.
  - Damping: one-pole low-pass in each line, from 20 kHz (0%) down to 1.5 kHz (100%).
  - Slow modulation (0.3 ms) on the lines to avoid metallic ringing; four allpass diffusers (g = 0.6) before the network; pre-delay up to 250 ms.
  - Size, Pre-Delay and Decay glide, so automation doesn't click. At the maximum 10 s decay the tail falls 120.9 dB in 20 s (stable).
- **Delay design.**
  - Up to 4 s. Synced time = beats × 60000 / BPM, from the host tempo (120 BPM if the host gives none). Two new parameters make sync work: `dlySync` (on by default) and `dlyNote` (1/32 to 1/1, with dotted and triplet values; default 1/4). `dlyTime` is used when Sync is off.
  - Time changes glide over 150 ms (a tape-like pitch bend) instead of clicking.
  - The feedback path has the Filter low-pass and a fixed 100 Hz high-pass, so repeats get darker and never build up mud. Feedback is capped at 95% (tested: no runaway at maximum).
  - Ping-pong (`dlyPingPong`) alternates repeats left and right.
- **Space mix law.** Each effect's Mix is wet/dry within the Space module: dry = min(1, 2·(1 − m)), wet = min(1, 2·m). So 0–50% adds the effect at full dry level, and above 50% the dry fades. An effect with Mix 0 isn't run at all; Space off, or both Mixes 0, is bit-exact.
- **Ducking (SPEC_DSP 1.7).** A level follower on the vocal (8 ms attack, `duckRelease` release) gives "presence": 0 below −46 dBFS, rising to 1 at −34 dBFS. Each effect's gain is 1 − duck × presence, smoothed over 10 ms, so it never clicks or pumps. Measured with Duck 50%: −6.02 dB while singing, back to 0 dB 1.5 s after the vocal stops. Studio shows each effect's live duck amount from the engine.
- **Safety limiter.** On by default, ceiling **−0.3 dBFS**, 1 ms lookahead (counted in the fixed latency), 50 ms release. The gain is the minimum needed over the lookahead window, released smoothly and then averaged over the window, so the gain is already down when a peak arrives. A final clamp guarantees the ceiling (measured peak −0.300 dBFS). The release runs in double precision: in single precision it got stuck at 0.99993 and never returned to exactly 1.0. Quiet material is untouched bit for bit. Turning it off makes it a pure delay; on/off crossfades over 20 ms.
- **Easy macros are now connected** through `MacroEngine::computeOffsets`, applied inside the engine on top of the user's values (ground rule 2): Clean↔Hype (compressor threshold and ratio, presence and air EQ, saturation drive, de-ess threshold), Natural↔Hard-Tune (retune speed, amount, Flex-Tune, Humanize), Dry↔Wet Space (reverb and delay mix, reverb decay), exactly per SPEC_DSP 3. At 50% every offset is exactly zero (tested bit-exact against macros disabled). Results are clamped to each parameter's range. Studio still shows the user's values, with a one-line note saying what the macro adds.
- **UI.** Saturate and Space have Quick and Studio views. Quick Space has a Reverb/Delay selector (saved with the project as UI state, not a parameter). Quick mode has an Easy Controls row with the three macros. The top bar shows the real reported latency. The right column has IN/OUT level meters; the bottom bar has a Limiter toggle with a live reduction readout.
- **Display fix.** JUCE's `String (value, 0)` means "default precision", not "no decimals", so the pitch readout showed "−46.3745 cents". Cents, delay time and several parameter labels are now rounded to whole numbers.
- **Audible change for old projects:** an M6 project reopened in M7 gets the new defaults: light Tape saturation (Drive 20), reverb Mix 15%, delay Mix 10% at 1/4, and the limiter on.

## UI decisions after M7 (2026-12-16)

From Shayne's review of the built plugin and the clickable mockup. Full wording in `SPEC_UI.md` §2.1–2.3.

- **EQ hard borders ("Option A").** Problem found: in Studio, Band 2 could be dragged into Band 3's area; back in Quick the "Low Mid" slider then moved a band sitting in the high mids. Fix: each band's frequency gets its own range (Low 20–400 Hz, Low Mid 150 Hz–2 kHz, High Mid 800 Hz–8 kHz, Presence 2–12 kHz, Air 5–20 kHz). The zones overlap so neighbours can still meet. This narrows the parameter ranges, so it must land before the M11 preset library; old projects with a band outside its zone are clamped into it on load (noted as an audible change when built).
- **Compressor link made visible.** Problem found: after Studio edits, the single Quick knob didn't seem to reflect them. The knob is a non-destructive intensity macro (ground rule 2), so the fix is display, not DSP: a live gain-reduction ring, a "Studio settings → effective now" note, effective values in Comp Studio, and a "Use these settings fully" button that resets intensity to neutral.
- **De-esser is one knob in both modes.** The detailed De-Ess Studio controls are removed from the UI; the parameters stay for presets and automation.
- **Studio has one module strip.** The bottom row of compact module cards (SPEC_UI 2.3 before this date) is dropped; strip tabs show a live summary instead.
- **Easy Controls stay at three.** Warm↔Bright and Narrow↔Wide were offered and declined.
- **Presets UI shows no artist names**, only YoVox's own preset names with "Category · Part".

## M8: Vocal Cleanup, plus the UI decisions after M7

Built 2026-12-16. Full algorithm in `SPEC_DSP.md` §6.10; parameter IDs in §1.8.

**Vocal Cleanup**
- **Position:** after Input Trim, before Pitch. The global Mix's dry signal is taken *after* Cleanup, so turning Mix down never brings removed room noise, thumps or breaths back.
- **Defaults are all 0** (gate Range, plosive Amount, breath reduction). A new instance, and every project saved before M8, sounds exactly as before. Tested bit-exact.
- **Zero latency.** No lookahead, so the reported latency is unchanged (Low 1109, High-Quality 2109 samples at 48 kHz). The trade-off: the first ~10 ms of a plosive thump passes before it is recognised (one cycle of a 60 Hz thump is 17 ms long). The body of the thump, which is where the "boom" is, is cut back to the normal low end. Adding lookahead would mean more latency for the whole plugin, so it was not done.
- **Plosive design changes found while testing.**
  - A "rest" band made by subtracting the low band (x − LP) still contained the thump, because of the low-pass phase shift, so it now uses its own high-pass at 2 × `plosiveFreq`.
  - A subtractive band split couldn't cut deeply enough, so the cut is now a dynamic low shelf.
  - Peak followers made the detection flicker, so it now uses mean-square envelopes.
  - A deep voice's note onset counted as a plosive when the low/rest ratio was 8 dB. 12 dB fixes that.
- **Breaths vs "s"/"sh".** Breaths and sibilants are both unvoiced. A sound only counts as a breath if it is neither low-heavy (voiced) nor high-heavy (sibilant) *and* is well below the recent singing level. Test: breath −11.9 dB at 12 dB setting, "s" and "sh" 0.00 dB. It takes about 0.1 s after a note ends abruptly to know the voice has stopped, so the start of a breath that follows a note with no gap may pass unreduced.
- **The gate opens in about 1 ms and steps at most 0.42 dB per sample**, so it doesn't click; it turns down by Range rather than muting, so word tails stay natural.
- **Switching Cleanup off mid-song glides out over 20 ms**, then is bit-exact.

**UI decisions after M7, now built** (decided earlier, see the section above)
- **EQ zones.** Each band's Freq parameter now only covers its zone (Low 20–400 Hz, Low Mid 150 Hz–2 kHz, High Mid 800 Hz–8 kHz, Presence 2–12 kHz, Air 5–20 kHz). The graph shades the selected band's zone, and a drag stops at its border. **Audible change for old projects:** a band saved outside its zone is moved to the nearest border on load (for example Band 2 at 4 kHz loads at 2 kHz). No factory presets exist yet, so nothing shipped is affected.
- **Compressor link.**
  - Quick Comp shows a live gain-reduction ring and the line "Studio: 4.0:1 at -18 dB -> 2.9:1 at -18 dB now".
  - Comp Studio shows "Effective now: ..." and a "Use these settings fully" button. The button sets Compression to 100%, so the engine uses exactly the Studio values.
  - The user's Studio values are never changed (ground rule 2).
- **De-esser:** one Sibilance knob in both modes (it is `quickDeEssIntensity`). `dsFreq`, `dsThresh`, `dsRange` and `dsMode` stay as parameters for presets and automation, but they have no on-screen controls.
- **Studio strip summaries:** each tab shows one live line, updated 5 times a second. "Off" means the module is bypassed. When more than one Cleanup control is set, the line drops the units so it fits the tab ("Gate 12 · Pops 50 · Br 8").
- **Exciter idea (Shayne, 2026-12-16):** raised alongside the EQ zones, not built. It is an open question in CLAUDE.md.

## Exciter (after M8, 2026-12-16)

- **Shayne's decision:** the exciter lives in Saturate, as **its own Excite knob**, not as a fourth saturation type. It works with any type, or alone with Drive at 0. Removed from the open questions.
- **Design** (`SPEC_DSP.md` 6.7): the top band (above 3 kHz) of the signal going into Saturate goes through an even curve, b·tanh(g·b), at 4x. The result is cleaned below 3 kHz and added onto the Saturate output. Excite sets both the drive into the curve and the amount added. New parameter `satExcite` (0..100%, default 0), added at the end of the parameter list.
- **Why an even curve, adding only harmonics:** the first try added a saturated *copy* of the top band. A copy filtered twice is out of step with the original, so it partly cancelled it: a 4 kHz tone came out 2.1 dB quieter. An even curve contains none of the original band, only new 2nd, 4th, … harmonics, so the note itself stays at its level. Measured: 0.00 dB change at every Excite setting.
- **Latency unchanged:** the Exciter uses the same oversampling filters as the saturator and adds onto its already-delayed output, so it needs no extra delay. Total stays 1109 / 2109 samples.
- **Not part of any Easy macro.** Clean/Hype still moves only Drive.
- **Tune by ear:** the 3 kHz band edge, the +12..+30 dB drive range and the 0.5 maximum level are starting values.

## M9: Vocal Width (doubler, micro-pitch, stereo spread)

Built 2026-12-16. Algorithm in `SPEC_DSP.md` §6.11; parameter IDs in §1.9.

- **Placement in the chain:** after Saturate (including the Exciter), before Space, as planned. Zero latency. The strip has eight tabs now.
- **New parameters at the end of the parameter list.** `widthOn` and the four Width parameters are added last, like Cleanup's, so no existing parameter moves in the host's list.
- **Mono-safe by design, not by luck.** Width only moves the copies between the centre and the sides; the formula keeps left + right identical at every Width setting (tested to 1e-7). What could still sound hollow in mono is the lead plus delayed copies (a comb filter). The detune and the slow timing wander keep those notches moving, so on average there is no fixed notch.
  - Measured over 300 Hz–8 kHz at 2.9 Hz resolution: 1.4 dB of ripple at the defaults.
  - At Detune 0 it is 3.7 dB, because the wander still moves the notches.
  - A plain fixed-delay double measures 9.0 dB (theory: 9.5 dB).
- **`widthMix` dropped.** Double already sets how much of the copies you hear, and the lead is never changed, so a mix knob would have been a second control for the same thing (ground rule 1).
- **"Width 0 = bit-exact" (acceptance test)** is met by Double 0, the default. With no copies there is nothing to spread. The Width knob at 0 puts existing copies in the centre, which is a real sound, not a bypass. Module off is also bit-exact.
- **Detune test detail.** The two read heads sit 10 ms apart. At frequencies where 10 ms is an odd number of half-cycles, the heads are out of step during a crossfade, and the copy dips briefly in level. That is a normal, mild trait of two-head shifters, and it's part of what makes a double sound "alive". The pitch test uses 500 Hz (heads in step), so it measures pitch only.
- **Not tied to any Easy macro.**
- **Tune by ear:** the 1.37 ratio between the copies, the 20 ms window, and the ±0.6 ms wander are starting values.

## Key/scale picker, Flats/Sharps, Harmonic scales (after M9)

Shayne asked for a key picker with a sharps/flats choice and showed a reference picture. Decisions:

- **Original look.** The function is the same idea (Flats | Sharps, 12 keys in a 3 × 4 grid, scale buttons), but the styling is YoVox's own gold-on-dark buttons (CLAUDE.md §1.1).
- **Flats/Sharps is presentation state, like `uiMode`.** It is a property on the saved state tree (`noteNamesFlats`), not an audio parameter, so it is never automated and can never change the sound. A test checks no parameter and no audio sample changes. Every place that prints a note name uses `Params::noteName()`: the live readout, the Pitch Studio note view, the strip summary and the picker.
- **Harmonic Major and Harmonic Minor** were added at the END of the scale list (index 8 and 9, after Custom). The scale parameter stores the index, so old projects keep the scale they had. The quantiser test that checks "nearest allowed note" for every key and scale now also covers these two.
- **The custom note mask is edited in the key grid** when Scale = Custom, which removes the separate row of 12 small buttons and frees room in the Studio side panel. The 12 `noteMask` parameters are unchanged.
- In Chromatic the grid is dimmed (the key does nothing there).

## M10 — Dynamic EQ

- **One engine for the de-esser and the dynamic bands.** The de-esser's detector, gain curve and attack/release moved into `dsp/DynamicBand.*`, and the de-esser now uses it. A fingerprint of the de-esser's exact output (two modes, a frequency change mid-stream) was identical before and after the move.
- **Range is signed:** negative cuts, positive boosts, ±18 dB. Below the threshold the band is exactly its set gain. A test checks this bit for bit, not just "close".
- **Smoothed as a fraction of the range,** not in dB. Moving Range through 0 dB then can't flip the gain from a cut to a boost in one step.
- **The detector listens to the EQ's input,** not to the output of the bands before it. Five dynamic bands can't chase each other.
- **Shelf detectors** use a fixed Q of 1.4 around the shelf frequency. A shelf's own "Q" is its steepness, not a listening width.
- **Coefficient grid that runs across blocks.** At first the 16-sample update counted from each block's start, so a 37-sample buffer and a 512-sample buffer differed by up to −40 dB with a fast band. Now updates are on one continuous grid and use the level measured up to that point: identical output for any buffer size. While any band is dynamic, the dynamic bands update every 4 samples; at 16 the fastest attack (0.5 ms) stepped by a few dB and the click check failed. Static bands keep their 16-sample updates. With block sizes that are multiples of 16 (every usual host size, 32..2048) the static EQ's update times are exactly the same as in M6. Only odd block sizes see the glide steps land at slightly different samples, and the result then no longer depends on the block size.
- **Total gain limit ±36 dB** (set gain ±18 plus range ±18).
- The graph treats a live change under 0.01 dB as "back at the set gain", so the live curve disappears after release instead of lingering for two seconds at 0.0001 dB.

## After M10 — more sensitive EQ, stronger exciter (Shayne, 2026-12-17)

Shayne tested M7, M8 and M9 in Ableton: they work. He asked for "the eq more sensitive and the exciter more powerful".

- **EQ band gain ±12 → ±18 dB.** The same slider or node movement now does 1.5 times as much, and each band can go further. The Quick mini graph is drawn at ±18 dB. Saved projects store dB values, so they sound the same. Automation already recorded in a host stores the slider position, so it now plays back 1.5 times stronger. That's fine before release.
- **Exciter added level 0.5 → 1.2 (+7.6 dB at every Excite setting).** Raising the top drive to +36 dB as well made the 7 kHz alias −52.9 dB, against the −60 dB limit. So the drive stays at +12..+30 dB and only the level went up: alias −63.6 dB.

## After M10 — the de-esser starts at full strength (Shayne, 2026-12-17)

Shayne could not hear the de-esser. He asked for it to start at maximum and for the knob to turn it down slowly. A new test measured a sung note with an "s" every half second. The cause was the split band, not only the default:

- **Split mode is now a dynamic high shelf** above 0.7 × `dsFreq` (4.55 kHz at the default 6.5 kHz). The old narrow bell around 6.5 kHz (Q 1.4) only turned down a slice of the "s", which spreads from about 5 to 20 kHz. Even at full strength it measured −0.8 dB. The shelf uses RBJ slope 1, so it never overshoots or boosts. Its coefficients follow the reduction every 8 samples, on a counter that runs across blocks, so any buffer size gives the same output.
- **New defaults:** Sibilance 100% (was 40%), `dsRange` 12 dB (the maximum, was 8), `dsThresh` −40 dB (was −30).
- **Below 100%, the knob also raises the threshold,** by up to 10 dB at 0%. Turning it down then means less cut and fewer "s" sounds caught. At 100% the Studio values are used exactly (macro rule).
- **Measured "s" reduction:** −8.8 / −7.1 / −5.0 / −2.6 / 0 dB at 100 / 75 / 50 / 25 / 0%. The sung note changes 0.00 dB at every setting.
- Saved projects keep the Sibilance value they were saved with. Only new instances start at 100%.

## M11a — Compressor styles (2026-12-17)

Shayne added the Character pack as M11 (polish and presets became M12, release M13). He also changed the clean-room rule (CLAUDE.md §1.1): a competitor's published description of what a style does may be the brief for how a YoVox style should sound. Their product and preset names, their wording, and competitor names stay out of the repository.

- **One new parameter, `compStyle`,** added at the end of the layout so older projects load unchanged (Clean). The Quick and Studio Style menus are views of it (ground rule 1).
- **A style works on top of the user's settings.** It scales attack/release, changes the knee and detector, and can add a fast catcher, release memory, transient control and colour. The Studio knobs always show the user's values. With Vocal Bus the Release knob is greyed out, because that style always uses auto release.
- **Clean is bit-identical** to the M6c compressor. The output hash of a mixed test signal (8 settings, two block sizes) is 90ddfede1aad5d78 both before and after. Every style-only step is skipped when its amount is exactly 0.
- **Colour follows the voice's own envelope,** so the harmonic level is the same for a quiet or a loud vocal. The first version used the absolute level and gave almost nothing (−63 dB) on a normal vocal.
- **Release memory** is updated on a 32-sample grid that runs on across blocks, so any host buffer size sounds the same (first draft read it once per block).
- **The Smooth transient path** reacts when the peak is more than 8 dB above the RMS. 6 dB would have nibbled at ordinary sung vowels.
- All values are first-pass starting points (SPEC_DSP 6.5.1). They will be tuned by ear once Shayne has listened in Ableton.

## M11b — Saturate flavours and reverb types (2026-12-17)

- **New choices are appended** to `satType` (Grit, Rich Tube, Warm Tape), so saved projects keep their type. New parameter `revType` at the end of the layout (default Room).
- **The old sounds are bit-identical.** Output hashes before and after: Tape 25d12500b8e9dc16, Tube 65c3d7bb1818aedd, Soft Clip b64d2ebfa996e873, reverb c21550c96ae57920 (default) and aeda16f3a63dcdc0 (size 90, decay 6 s).
- **Grit went through three versions.** A straight-then-tanh knee made fewer harmonics than Tape. A harder knee aliased at 4–7 kHz (−55 dB). The final version uses a smooth firm curve, a little extra drive and a top tilt around the curve: alias −68 dB, still much grittier than Tape.
- **The top tilt** (Grit and Rich Tube) is a high shelf down before the curve and the exact inverse after it. It keeps the small-signal response flat and stops the highest notes from aliasing, without changing the fixed oversampling (so the latency stays constant).
- **Rich Tube's first version** lost precision for very quiet signals, because it subtracted two nearly equal numbers. It now uses the tanh addition rule.
- **Reverb type changes fade out, clear and fade in** (30 ms). Morphing a running network into another type would glide every line length at once and smear the pitch.
- **Reverb Type menus** in Space Quick (Reverb side) and Studio (on the Reverb panel's title row). The Space tab shows the type when it isn't Room.
- All values are first-pass starting points, to be tuned by ear.

## M11c — FX module (2026-12-17)

- **New FX module between Width and Space**, its own tab and bypass. Seven effects: Chorus, Phaser, Telephone, Tape, Amp, Motion, Unison. Parameters appended at the end of the layout; `stateVersion` stays 1.
- **Mix defaults to 0**, so adding the module changes nothing for old projects or new instances, and the module is skipped entirely (bit-exact) at Mix 0 or when off.
- **Zero latency.** All seven effects read from a short history buffer or filter in place, so the total latency stays 1109 / 2109 samples. The history is written even when the effect is silent, so switching on never reads stale audio.
- **One shared Speed knob,** mapped exponentially around each effect's natural rate (50% = natural). Telephone and Amp don't move, so Speed is greyed out for them in Studio and the readout says so.
- **Amp uses first-order anti-derivative anti-aliasing** instead of oversampling, to keep the module at zero latency. The worst alias measured was −64.6 dB.
- **Telephone's make-up gain was raised from 1.4 to 2.2** after the first test. The narrow band removes most of a voice's low energy, and the effect came out 7.7 dB quieter than dry; it is now −3.8 dB.
- All values are first-pass starting points, to be tuned by ear.

## M11d — Module preset menus (2026-12-17)

- **Five menus** (Dynamics = Comp + De-Ess, Tone, Saturate, Space, FX), 55 presets, in `source/ModulePresets.*`; the menu is `ui/ModulePresetBar.*`, placed by the editor at the top of the six module panels in both modes.
- **A preset sets its whole module.** Values it doesn't name go to their defaults. Without that, the same preset would sound different depending on what was set before, and "recall exactly" would fail.
- **No new parameters and no extra saved state.** The menu works out which preset is loaded by comparing the module's parameters with each preset (within 0.2% of each control's range), a few times a second on the message thread. After any change it shows "Custom".
- **Picking a preset turns its module on**, so you hear it straight away. It never touches another module, the Easy macros, the intensity macros, Mix, the gains or pitch.
- **Each change is one host gesture**, so automation write records presets cleanly. Switching needs nothing new in the engine: the existing smoothing and the type fades (compressor style, saturation, reverb and FX types) keep it click-free.
- Values are first-pass starting points, to be tuned by ear.

## After M11 — Dynamics presets set the Compression knob (Shayne, 2026-12-17)

- **Shayne's Ableton test:** the compressor presets seemed to change nothing. In Quick mode the Comp panel's main control is the Compression knob (`quickCompIntensity`), which the presets didn't touch, so only the Style menu moved. The knob also sat at its 65% default, which scales the ratio and makeup, so presets didn't sound as designed (Rap Upfront's 8:1 ran at 5.2:1).
- **Fix:** the Dynamics group now includes the Comp and De-Ess Quick knobs (`quickCompIntensity`, `quickDeEssIntensity`). Every Dynamics preset sets Compression to 100% (S Tamer, a de-ess preset, leaves it at 65%); Start Fresh puts both back to their defaults. These are module intensity knobs, so presets still never touch the Easy macros.
- The Studio knobs did already follow the presets; a new UI test checks both the Quick knob and the Studio knobs, and that the engine then runs the preset's full ratio.

## After M11 — Presence slider in Quick Tone (Shayne, 2026-12-17)

- Shayne noticed Studio's EQ has five bands but Quick only four. Quick Tone now has five sliders: Low, Low Mid, High Mid, **Presence** (band 4, 2–12 kHz) and Air, each a view of its band's gain, so both modes stay one source of truth (ground rule 1). No parameters changed, so saved projects and presets sound the same.

## Look and feel for M12 (Shayne, 2026-12-17)

- **Design:** Option C from the design mockup (glowing Pitch Engine orb in the centre, module panels around it, Easy Macros bar, bottom meter bar), with textured materials: machined metal knobs, raised brushed panels with corner screws, dark recessed glass screens, metal bezel around the orb, fine grain. Only general material ideas were taken from the example images Shayne showed; no layouts, graphics or names (§1.1).
- **Two looks, silver is the default.** Settings has a Look switch: Silver (default) or Black. It changes only colours and textures, never the layout or the sound. It is a window preference remembered on the computer for every project (like window size), not an audio parameter and not saved in presets.
- **Bottom bar must fit the window** at every size (the first textured mockup ran the Output meter off the edge).
- **Studio Space:** Reverb and Delay controls sit in two separate labelled boxes (Reverb: Size, Decay, Pre-Delay, Damping, Mix, Duck; Delay: Note, Ping-Pong, Mix, Feedback, Filter, Duck), with the shared Duck Release in its own strip below, so it is always clear which effect a knob changes.
- **Knob glow follows the setting (Shayne, 2026-12-17).** Every knob's light ring and halo get brighter as the value goes up. Three knobs also change colour so you can see what they do: Saturate/Drive heats from gold to hot orange, Excite turns bright icy white (air), and Saturate Tone goes from dark amber to bright. Quick Tone sliders glow warm when boosted and cool when cut, stronger the further from 0.
- **Quick orb = round spectrum, Studio Pitch = piano roll (Shayne, 2026-12-17).** In Quick mode the orb no longer draws the pitch lines. It shows a circular spectrum (80 bars around the note, lows at the bottom, highs at the top) with a glowing core that pulses with the incoming voice; the note name and cents stay in the middle. In the plugin it is fed from the engine's existing analyzer FIFO (M6b), never simulated (ground rule 6). The detailed trace moves to Studio › Pitch, which becomes a piano roll: keys and note names down the side, scale notes shaded, the target note highlighted, grey = as sung, gold = corrected.
- **Preset name opens a drop-down (Shayne, 2026-12-17).** Clicking the preset name in the top bar opens a scrollable list right under it instead of switching to the Presets page: a search box, Favourites first, then every preset grouped by style (Pop, R&B, Hip-Hop, Trap, Hard Tune, Dream, Natural) with a ✓ on the current one and a heart on each row. Picking a preset loads it and closes the list; clicking outside closes it too. The ‹ › arrows still step through presets, and the left rail's Presets page stays as the full browser (button at the bottom of the list).

## M12a — The new look in the plugin (2026-12-17)

- **Theme** (`ui/Theme.*`): two palettes, Silver (default) and Black. Every interface colour comes from the palette by role (text, dim label, panel, well, glass screen, gold accent...), so one switch recolours the whole window, in every open YoVox window at once. The choice and the window size are saved in YoVox's own settings file on the computer (`R.O. Media Studios/YoVox.settings`), never in the project, presets or parameters. Tests switch looks with `persist = false` so they never write that file.
- **LookAndFeel** (`ui/YoVoxLookAndFeel.*`): machined knobs (knurled rim, turned cap, value arc and halo), recessed slider tracks with a metal thumb, raised buttons that turn gold when on, round power buttons, inset menu fields; helpers for the brushed panels with screws, dark glass screens and wells. Everything is drawn in code, so it is sharp at every size; the editor caches its painted background at the screen's pixel density.
- **Value glow** is a property on each knob/slider (`YoVoxTheme::setGlow`): heat (Drive), air (Excite), tone (Saturate Tone), bipolar (EQ gains, Input Trim, Output Gain: warm boost, cool cut); default gold.
- **Scaled window:** the editor lays everything out on a 1480 × 840 design canvas and gives each child the same scale transform, so the layout is identical at 75–150% and fixed in shape. The components stay direct children of the editor, so the host wrappers, tooltips and popups work as before.
- **Quick shows every module at once** (decision recorded with the Option C mockup). The single Studio preset bar became per-panel preset buttons in Quick (same `ModulePresets::apply`, ticked when matching). The chain strip, and so the selected module, is Studio's navigation only. The Easy Controls row is called Easy Macros and stays Quick-only (§2.2).
- **Pitch orb (Quick):** note, cents marker and target from the engine snapshots; the glass glows with the engine's input peak. The circular spectrum waits for M12b because the analyzer FIFO has one reader (the Studio EQ graph) and needs a second, separate feed for the orb.
- **Settings page:** Look, Latency mode (the `latencyMode` parameter, the same one Studio Pitch shows), Note names (the existing display property the key picker sets), Window size.
- **Moved to later parts of M12** (from the M12a plan): the top-bar preset drop-down with search and favourites needs the factory library, so it comes with it in M12c (with Save, A/B and Undo). Chain view and grouped Studio tabs come in M12b.
- **Fix found while building:** controls built before the editor attached its look kept JUCE's default white value text; the editor now refreshes the look once all children are added, and a test checks every value box in both looks.
- **Macros move the knobs (Shayne's decision after testing M12a, 2026-12-17):** Shayne wants to see the knobs turn while he moves a macro. Chosen over "the macro rewrites the knobs" (would lose the user's settings and fight Ableton automation) and "a moving glow arc only". Each affected control will show the engine's effective value, with a gold mark at the user's own value; the macro still never writes a parameter, so sound, presets, automation and the neutral tests are unchanged. CLAUDE.md §3.2 and SPEC_UI.md §5 updated; built in M12b. The earlier gold-tick plan (SPEC_UI §5) had never been drawn, which is why no dot showed.

## M12b — Knobs follow the macros, orb spectrum, piano roll, grouped tabs, Chain page (2026-12-17)

- **One macro formula for engine and screen.** `MacroEngine::apply (target, userValue, offsets)` now holds every macro calculation (the same clamps as before); the audio engine and the knobs both call it, so a knob shows exactly what is heard. A test checks the neutral identity for every target and that the engine's compressor values equal `apply`.
- **How knobs follow:** each attached control is tagged with its parameter ID. A 30 Hz timer in the editor (`ui/MacroFollower`) works out the shown value; when it differs from the user's value, the look draws the pointer, arc or slider thumb at the shown value with a gold mark at the user's value, the value box shows the shown value and the tooltip says "A macro moves this now: X (your setting: Y, the gold mark)". The slider itself keeps the user's value, so dragging edits the user's value and nothing is ever written by a macro (test: every other parameter is unchanged).
- **Studio EQ graph** draws the curve and nodes from the engine's effective settings (Hype lifts Presence and Air), with a gold diamond at the user's gain; dragging a node edits the user's gain.
- **Orb spectrum** has its own analyzer FIFO (the M6b one has a single reader, the Studio EQ graph). It is filled just before Tone, so it shows the cleaned, tuned voice, and only while the orb is on screen. 40 bands, 80 Hz–12 kHz, mirrored left and right (80 bars).
- **Studio Pitch piano roll:** keys down the left, scale notes marked gold, target key lit, target-note blocks, grey = as sung, gold = corrected, one-second grid. Same engine snapshots as before (ground rule 6).
- **Chain page** and grouped Studio tabs (SPEC_UI §4). The Chain page's power buttons are the same module On parameters as the tabs.

## M12c — Factory library and preset tools (2026-12-17)

- **70 factory presets**, 10 per style (Pop, R&B, Hip-Hop, Trap, Hard Tune, Dream, Natural), each tagged Lead, Hook, Doubles, Ad-libs or Background. Each is built from the M11d module presets (Dynamics, Tone, Saturate, Space, FX) plus its own pitch, cleanup, width and macro settings, and everything else at default, so a preset always sounds the same whatever was set before (tested bit-identical). Names: Shayne's 12 plus plain descriptive words; full list in `docs/PRESETS.md` for the lawyer review.
- **Presets never change the song settings:** key, scale, custom notes, reference tuning, latency mode and bypass stay as they are (changing latency in a preset would also make Ableton re-compensate).
- **Quick/Studio:** factory presets leave the mode alone; your own presets restore the mode they were saved in (the brief says presets include mode state).
- **Your presets and favourites live on the computer**, in `Documents/YoVox/Presets/*.yovoxpreset` (plain XML: name, style, part, stateVersion, mode, every parameter) and `Documents/YoVox/Favourites.txt`. The project saves which preset is loaded, so the name shows again after reopening.
- **Modified mark (`*`):** shown when any parameter differs from the loaded preset (small tolerance), cleared when changed back.
- **Undo/Redo:** up to 100 steps, checked 4 times a second; a burst of changes counts as one step once the settings are still for about half a second; a preset load or A/B switch is one step. Kept in memory only (not saved in the project).
- **A/B:** two complete settings; the first visit to B copies A. A>B / B>A copies the one you hear onto the other. In memory only.

## M12c follow-up — Presets measured on a real recording, level-matched, bright presets fixed (2026-12-17)

- **How the presets were checked:** Shayne sent a sung recording (a phone/laptop-style mic: dark, with a room-noise floor near -40 dB). `tests/PresetAuditionM12.cpp` runs it through every factory preset and measures loudness (integrated LUFS, ITU-R BS.1770 gating), peaks, gaps between phrases, brightness above 5 kHz, low end below 150 Hz, stereo width, compressor and de-esser activity, and the limiter. It is a tool, not a test: it runs only when named and given the recording; the recording is never stored in the repository.
- **Level match (Shayne's decision):** presets ranged from -23.4 to -15.7 LUFS on the same recording, so browsing favoured the loud ones. Each preset now sets Output Gain so it lands on the median preset's loudness (-18.7 LUFS on that recording); measured afterwards, all 70 are within -18.9 to -18.5 LUFS, the highest peak is -1.0 dBFS and the safety limiter never acts. The table is in `FactoryPresets.cpp` (`levelMatchDb`). It was tuned on one recording, so other voices and levels will differ a little (compression is not linear), but far less than the 7.7 LU spread before. Re-run the tool after changing any preset.
- **Bright presets (Shayne's decision):** all 12 presets described as bright or airy came out *darker* than the recording. Cause: the de-esser (default threshold -40 dB, range 12 dB) trimmed the top by about 3 dB all the time on this voice, not only on "s" sounds; with it off, Bright Hook was 2.5 dB brighter. Fixes: those 12 presets use a de-ess threshold of -33 dB (about 0.5 dB average reduction, still catching "s" peaks); the Air Lift tone preset moved from 5 kHz +1.5 / 12 kHz shelf +4 to 6 kHz +2 / 9 kHz shelf +5 (a dark mic holds little at 12 kHz); Airy Vocals, Floating Hook and Whisper Verse (lots of reverb) get Presence +3.5 and Air +7. All 12 now measure 1.1 to 2.5 dB brighter than the recording.
- **Noted, not changed:** the Excite knob adds little on a dark recording (its curve squares the top band, so a quiet top band makes very quiet harmonics); the de-esser's absolute threshold means it works harder on louder, more compressed signals; the presets' gates sit below a phone recording's noise floor (raise Cleanup Noise for those). Candidates for later tuning after Shayne listens.

## After M12c — Default preset, macros centred on preset load, lit power buttons (Shayne, 2026-12-18)

- **Default preset:** first in the preset list, under a "Start" heading: every setting at its starting value, the same as a new YoVox (song settings — key, scale, notes, tuning reference, latency, bypass — stay as they are, like every preset). A new YoVox now shows "Default" as its preset name. It is not one of the 70 factory sounds and has no level trim.
- **Macros centred on preset load:** Shayne noticed the macros seemed to stay put when changing presets. They did move, but most presets kept them within 5 points of the middle, so the knobs barely moved. Now every factory preset loads with Clean/Hype, Natural/Hard-Tune and Dry/Wet Space at 50% and the Compression and De-Ess knobs at 100% (their neutral). Each preset's own macro positions are built into the knobs they move (`PresetManager::bakeMacros`, using the same `MacroEngine::apply` the engine uses), so the presets sound the same: tested on every preset, the largest difference is -67 dB (rounding when values are stored), and the level match is unchanged. You always start turning the macros from the middle. Your own saved presets still restore the macro positions you saved. The per-module preset menus never touch the macros (they change only their own module).
- **Power buttons:** when on, the button is now a lit gold cap with a round glow; off is plain metal with a grey symbol, so on/off is clear at a glance in both looks. One drawing is used for every on/off button (Quick panels, Studio tabs, Chain page, Bypass).

## After M12c — Presets louder and cleaner, lighter de-ess and compression, distinct compressor styles, a gate that works on noisy recordings (Shayne, 2026-12-18)

Shayne's feedback after listening: the de-esser takes too much brightness out of every preset; compression starts too strong; the compressor styles sound alike; presets make the vocal quieter and distorted; Drive should start low unless the sound needs it; the gate does little and Plosives nothing (Breath works). Every point was measured on his recording (`tests/PresetAuditionM12.cpp`, now also with a test-tone distortion check, plosive and gate readings, and the settings each preset really uses) before changing anything.

- **Where the distortion came from:** Saturate. Drive ended up at 30–70 in most presets (module preset plus Hype), and every preset without a Saturate preset still had the default Drive 20. On a -14 dBFS test tone the typical preset made about 3.5% harmonic distortion (-29 dB). With Saturate off, only the FET-style presets kept some (-34 to -38 dB, the compressor's colour).
- **Drive starts low (Shayne's request):** default Drive 20 → 5. Saturate presets: Gentle Warmth 12 → 6, Tube Glow 30 → 8, Edge 40 → 18, Thick Harmonics 45 → 14, Vintage Reel 40 → 18, Sparkle 10 → 5, Shine and Grit 25 → 12. Hard Crunch (60) and Lo-Fi Heat (70) keep theirs: the crunch is the point. Typical preset distortion is now about 1.9% (-34.6 dB); what is left above that is deliberate (Phone, Walkie Talkie, Lo-Fi, the Drift and chorus effects, the thick trap flavours).
- **Compression and De-Ess start at 50% (Shayne's request):** both knobs' defaults are now 50% (Compression was 65%, De-Ess 100%; the neutral is still 100% = the full Studio settings). Factory presets load with the knobs at 50%, i.e. half the designed compression and de-essing, with room to turn up. Character presets start higher, where the compression is the sound: 100% for the squashed ones (Hype Ad-libs, Gang Vocals, Ad-lib Yelps, Digital Ad-libs), 75% for the upfront rap, trap and radio ones (Rap Upfront, Doubled Bars, Punchy Verse, Radio Rap, Boom Bap Lead, Trap Lead, Pluto Mode, Drill Verse, Rock Grit, Radio Ready, Stadium Lead). On his recording the de-esser now takes 0.1 dB on average (was 1–4 dB) and the presets measure about 2 dB brighter.
  - Preset loading builds only the three Easy macros into the knobs; the Compression and De-Ess knobs are then set to the preset's own starting point (`Preset::loadCompIntensity` / `loadDeEssIntensity`). Building them in as well would have applied them twice (caught by the preset test on Hard Tune).
- **Compressor styles made distinct:** the first settings were too subtle to hear (colour -32 to -50 dB, small timing changes). Now each style has stronger timing (for example FET attack ×0.2, Opto + FET attack ×3 with a longer memory, Vocal Bus attack ×3), about 6 dB more colour (FET 3rd harmonic about -30 dB, Tube + FET 2nd about -28 dB, still a seasoning: all below -18 dB), and its own gentle **voicing**: low shelf 200 Hz / bell 3 kHz / high shelf 10 kHz, at most ±2 dB (FET forward and biting, Tube + FET and Smooth warm and full, Dense and Vocal Bus open). Clean is still bit-identical. The closest pair of styles is now -18.5 dB apart on the test signal (was -25 dB); the test now asks for better than -22 dB. Table in SPEC_DSP §6.5.1.
- **Gate follows the room noise:** his recording's noise peaks near -30 dBFS, far above the -50 dB default threshold, so the gate never closed. The gate now estimates the room noise (the quietest of eight 0.25 s windows, each its average level) and opens at least 8 dB above it, never closer than 10 dB to the voice peaks and never above -20 dB, and only once the noise is 18 dB below the voice (so at the start of a take it can't mistake singing for noise). On a quiet studio recording the Threshold knob works as before. No new parameter: a gate threshold below the noise floor does nothing, so following the noise is always better there. The Studio gate meter shows the threshold in use (from the engine). Simulated on his recording: it closes in about two thirds of the gaps and in about 1 in 10 quiet moments inside phrases.
- **Plosives judged against the voice's own balance:** the detector needed the low band 12 dB above the rest of the voice; his dark, bass-heavy mic often sits 9–16 dB there anyway, and the fixed rule found 3 pops in 37 s. Now a pop must jump 6 dB above its recent average and stand 6 dB above this voice's usual low-to-rest balance (followed over about a second; it starts at 6 dB, so the first notes are judged at 12 dB as before). It now finds about 23 pops in the recording, and the deep-voice test (a steady 100 Hz voice is left untouched) still passes.
- **Presets louder than the dry vocal (Shayne's request):** see the level-match entry in TEST_LOG.md; the target moved from the median preset (-18.7 LUFS, about 1 dB below his dry recording) to about 2 LU above the dry recording.
- **A little more tone in the main Tone presets:** Pop Polish presence +2 → +3 dB and air +3.5 → +4.5; Rap Presence +3 → +4 dB; Warm Chest low +2.5 → +3 dB, so presets differ by more than their reverb and delay.
- **Changed tests (by decision, not to make them pass):** default Compression and Sibilance values (50%), the Sibilance default test now asks for at least 3 dB of "s" reduction at 50% (was 6 dB at 100%), the strip summary shows "Tape 5" and "50%", and factory presets load with the knobs at their own starting points.

## After M12c — Auto Level and Auto Makeup: quiet takes come up, more compression is louder (Shayne, 2026-12-18)

**Why.** Shayne tests on vocals that were recorded quieter than usual, and every preset then came out quiet: the presets' thresholds, gate and level trims were tuned on a take at about −17.6 LUFS. Putting a simple one-knob vocal compressor in front of YoVox fixed it for him ("it boosted without adding noise"). He also wanted the Compression knob to work the same way: more compression, louder vocal. Two changes:

1. **Auto Level** (`inputAutoLevel`, on), right after Input Trim. Boost only (up to +18 dB), towards −20.5 dB singing level (1 dB below the reference take's −19.5 dB, so a take at that level is left alone: measured +0.1 dB on average). It listens only while the voice is present and holds still in the gaps, so the noise between phrases rises no more than the voice, and the gate (which follows the room noise since earlier today) turns the gaps down. Ten-second averaging, a 1 s wait and a 1.5 dB/s ride after the first second, so it follows the take, not each phrase. Placed first so every module (gate, compressor, de-esser, saturation) sees the level it was tuned on.
2. **Comp Auto Makeup** (`compAutoMakeup`, on). The static curve's reduction at a loud sung note (−16 dB at the detector), for the settings in use: it follows Threshold, Ratio, Knee, style and the Compression knob, and is 0 at Compression 0%. From the settings rather than measured, so it never pumps (the way one-knob compressors work).
   - **Applied at the Output stage, not inside the compressor.** The first version added it inside the compressor; that pushed a hotter signal into Saturate, which would have brought back the distortion Shayne reported earlier today. At the output, every module keeps the level it was tuned on and only the final loudness follows the knob. Test: with the limiter off, Auto Makeup on and off differ by exactly one gain.
   - The Makeup knob is unchanged (inside the compressor, scaled by the Compression knob).
   - Reference level chosen so that on the reference take Auto Makeup equals the average reduction while singing (Silk Pop: 3.4 dB both).

**Presets.** Auto Makeup makes every preset louder by its makeup, so the level trims were re-matched (same target as before, −15.5 LUFS on the reference take, about 2 LU above the dry vocal). Loading a preset therefore sounds as loud as before on a normal take; the difference is that a quiet take now comes out at the same level, and turning Compression up gets louder instead of quieter.

**Measured (reference take and copies turned down 6 and 12 dB, Silk Pop):** −12.1 LUFS out for the normal take before re-trimming, −12.9 for −6 dB, −13.0 for −12 dB (Auto Level +4.5 and +10.1 dB on average). The gaps relative to the singing stayed the same or slightly lower (−16.2 dB normal, −16.8 dB for −12 dB). In the unit tests the default chain's output for a take 12 dB down is within 0.2 dB of a normal take; Compression 0% → 100% raises the output from −19.9 to −17.4 dB.

## After M12c — Exciter rebuilt: steady, clean sparkle (Shayne, 2026-12-18)

**Why.** Shayne asked whether YoVox's one Excite knob could do what a mastering-grade exciter does: add musically related overtones with little EQ colouring, at the same strength whatever the level. Its published description was used as the sound brief only (no name, text or design copied; §1.1). He then chose to replace the first exciter outright rather than keep it as a "Classic" option. Measured on Shayne's recording, the first design (even curve b·tanh(g·b) on the band above 3 kHz) added nothing above 5 kHz at Excite 35 and only +1.2 dB at 100. A fixed curve makes overtones that grow with the square of the level, so quiet words got almost none.

**Design** (details in SPEC_DSP §6.7):
- Focus band 3–9 kHz, taken before the saturator.
- The band is level-normalised by a smooth peak follower at 4x, so the overtones keep their share on quiet and loud words (checked 40 dB apart: −1.7 vs −1.8 dB).
- The overtones are exact 2nd and 3rd, from Chebyshev polynomials in a self-cancelling form that uses the running mean of u² in place of the constants. For a tone of any amplitude the band itself never leaks back in (the tone changes by 0.00 dB at Excite 100), so the effect does not read as a treble boost.
- A −70 dBFS knee leaves hiss alone (25 dB less share at hiss level).
- One knob: low settings add only the 2nd overtone (air); the 3rd (presence) fades in from 30.

**Problems found while building it, and the fixes:**

| Problem | Cause | Fix |
|---|---|---|
| Aliasing −53 dB | instant-attack follower corners | follower smoothed twice (0.4 ms) |
| Aliasing −56 dB | the normal-rate peak misses a high tone's top, so the band was clipped | follower at 4x, 1.25 headroom, self-cancelling forms (no clip needed) |
| Final aliasing | | −81.6 dB |
| Faint tick on switch-on (−64 dBFS above 18 kHz) | fading in over the band filters' own start-up | 5 ms extra warm-up; now −81.8 dBFS |

The old per-sample "no jump above 0.3" check no longer fits: the stronger overtones legitimately move further per sample. It was replaced by a click detector (8th-order high-pass at 18 kHz, where a 3.5 kHz tone and its overtones have nothing).

**Tuning on the vocal** (Silk Pop, energy above 5 kHz, compared with Excite 0):

| Excite | 20 | 35 | 50 | 70 | 100 |
|---|---|---|---|---|---|
| Lift above 5 kHz | +0.6 dB | +1.2 dB | +2.2 dB | +4.1 dB | +6.0 dB |

- The loudness stays within 0.1 LU, and the noise in the gaps relative to the singing stays within 0.2 dB.
- The limiter acts 0.2 dB at 100 (it was 3.1 dB with the first, stronger weights 1.4/0.7, which reached +8.6 dB).
- No factory preset uses Excite. The two Saturate module presets keep their values (Sparkle 35, Shine and Grit 25), which now actually lift the top.

## After M12c — Exciter becomes a clean presence enhancer (Shayne, 2026-12-19)

**Why.** Shayne heard the overtone exciter of 2026-12-18 as distorted. He asked for it to "almost enhance what bands 3 and 4 do on the EQ" instead, or else be removed. The exact 2nd and 3rd overtones it added (up to +6 dB above 5 kHz at 100, the 3rd from 30 up) are by nature a kind of distortion, so the overtone approach was dropped altogether.

**Design** (SPEC_DSP §6.7): no harmonics at all.
- Two parallel bell boosts centred on EQ band 3's and band 4's default frequencies (2.5 and 5.5 kHz, Q 1.0), taken from the voice before the saturator.
- Each area eases off when it gets louder than its own long-term average, only ever down, never below 35%. A pushed, harsh word gets less presence, while quiet detail and the normal level get the full lift.
- One knob as before (the `satExcite` ID and name are unchanged, so saved projects keep their setting; what the setting does changed).
- The areas are fixed at the EQ bands' default centres, not linked to where bands 3 and 4 are moved, so the knob behaves the same whatever the EQ is doing. Linking them is possible later if Shayne wants it.

**Problems found while building it, and the fixes:**

| Problem | Cause | Fix |
|---|---|---|
| A 200 Hz tone rose 0.15 dB | the band-passes' low tail | a 1 kHz, then 600 Hz, high-pass in front |
| That high-pass made a 2.7 dB dip at 600–800 Hz (would sound hollow) | it shifts the band-passes' phase | removed; Q 1.0 instead of 0.8 keeps the lows clean (+0.06 dB at 200 Hz) |

A band-pass added in parallel is exactly a peaking bell, so on its own it can never dip. A new test sweeps 100 Hz to 16 kHz and requires no dip (smallest lift +0.017 dB).

**Measured:**

| Excite | 35 | 50 | 100 |
|---|---|---|---|
| Lift above 5 kHz, Shayne's recording (Silk Pop) | +2.2 dB | +3.0 dB | +5.1 dB |
| Loudness | +0.2 LU | +0.2 LU | +0.5 LU |

- On the recording, low end and peaks are unchanged, and the limiter never acts.
- On test tones:
  - harmonics at Excite 100: −97 dB;
  - lift, the same at any steady level: +3.1/3.4 dB at Excite 50, +5.6/5.9 dB at 100 (2.5/5.5 kHz);
  - a sudden 20 dB louder moment gets 1.4 dB less lift than the normal level.

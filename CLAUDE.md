# CLAUDE.md — YoVox: All-in-One Vocal Plugin with Real-Time Pitch Correction

> Build brief for Claude Code. Product owner: Shayne, R. O. Media Studios. Shayne is a non-technical builder.
> Work **one milestone at a time**. Provide complete, paste-ready files (never fragments), explain every terminal command in one plain sentence, and stop after each milestone with a short "how to test it in Ableton" checklist.

**Brief version 2.** This file holds the rules, decisions, milestones, and tests. Details live in:

- `docs/SPEC_UI.md` — interface, Quick/Studio modes, live pitch display, mockups
- `docs/SPEC_DSP.md` — parameters, macro mapping, DSP algorithms, latency policy, real-time rules
- `docs/ui/mockup-quick.png`, `docs/ui/mockup-studio-eq.png` — visual references (see SPEC_UI.md §7)

Read this file plus the relevant sections of the two specs at the start of every milestone.

---

## 0. Before writing code (do this first in every new session)

1. **Verify current stable versions; do not rely on memory.** Check and report to Shayne:
   - Latest stable **JUCE** release tag at https://github.com/juce-framework/JUCE/releases. Read `BREAKING_CHANGES.md` for the selected tag and pin that exact tag in CMake.
   - Latest stable **CMake** (JUCE requires >= 3.22), **pluginval**, GitHub Actions runner images, and action versions.
   - Confirm the current **VST3 SDK** license and JUCE-bundled SDK details. Use the SDK bundled with JUCE; do not add a second copy unless there is a documented technical reason.
2. **Confirm the JUCE license tier** with Shayne before any commercial release. Check the current terms at https://juce.com/juce-licensing. Until a tier is confirmed, treat the project as private/non-distributed.
3. Write verified versions and license notes into `docs/VERSIONS.md` and keep it updated.
4. Re-read this brief and `docs/VERSIONS.md` before choosing the next milestone.

---

## 1. Product

**YoVox** is an all-in-one vocal processing plugin. One instance on a vocal track provides real-time monophonic pitch correction plus a complete vocal-mix chain in one resizable window.

**Primary hosts:** Ableton Live (VST3 on Windows and macOS; AU on macOS), Logic (AU), FL Studio, Reaper, Cubase, Studio One. Pro Tools/AAX is out of scope for v1.

**Core promise:** Quick Mode makes professional vocal processing approachable through a few musical controls. Studio Mode exposes detailed controls and visual feedback for engineers. Both modes use the same DSP engine and the same parameter state; **switching modes never changes the sound**.

**Signal chain (fixed order in v1; reorderable later):**

`Input Trim → CLEANUP (gate, plosive, breath) → PITCH → TONE (EQ, with optional dynamic bands) → COMP → DE-ESS → SATURATE → WIDTH (doubler, micro-pitch, stereo spread) → FX (from M11) → SPACE (reverb + delay, with ducking) → Output Gain → Safety Limiter → Meters`

CLEANUP, WIDTH, dynamic EQ bands and ducking were added to v1 by Shayne on 2026-12-16 (see the milestones in §4).

Each stage has bypass. Modules with a dedicated wet/dry control keep it. A global **Mix** control blends the fully processed signal with a latency-aligned dry input.

**Non-goals for v1:** polyphonic correction, MIDI-driven target notes (consider M12 or later), AI/ML voice models, mobile/iOS, AAX. See also the v1.1 backlog (§5).

### 1.1 Clean-room and legal rules

- YoVox must be an original product inspired by the general category of vocal-processing software. Never decompile, disassemble, or copy code, presets, graphics, names, layouts, or wording from commercial plugins. Do not use another product's name in YoVox UI, source files, or marketing.
- **Sound targets from other products (Shayne's decision, 2026-12-17):** a competitor's published description of what a style or preset does (for example "smooth like opto, punchy like FET") may be used as the brief for what a YoVox style should sound like, and the sound is then designed and tuned from textbook methods and listening. Still never use their product or preset names (they may be trademarks), never reuse their text word for word, and keep competitor names out of the repository.
- All DSP is implemented from published, textbook-level methods or from original listening and measurement notes.
- Dependencies must use permissive licenses: MIT, BSD, ISC, Apache, or zlib. No GPL/AGPL/LGPL code unless Shayne explicitly decides to open-source the whole project. Verify any optional library's license at the time of use.

---

## 2. Tech stack

| Item | Choice |
|---|---|
| Language | C++20 |
| Framework | JUCE, latest stable release pinned by tag through CMake `FetchContent` |
| Build | CMake (>= 3.22), `juce_add_plugin` |
| Formats | VST3, AU (macOS), Standalone (quick testing) |
| Parameters/state | `juce::AudioProcessorValueTreeState` (APVTS), XML state with a `stateVersion` field |
| DSP helpers | `juce::dsp` for filters, oversampling, smoothed values; custom code for pitch, dynamics, reverb, delay |
| Tests | JUCE `UnitTest` or Catch2 for DSP; `pluginval` for host compatibility |
| CI | GitHub Actions: macOS (universal arm64+x86_64) and Windows (x64) |
| Hosting | GitHub repository; installers attached to GitHub Releases |

### Repository layout

```text
/CMakeLists.txt
/CLAUDE.md
/docs/VERSIONS.md  DSP_NOTES.md  TEST_LOG.md  SPEC_UI.md  SPEC_DSP.md
/docs/ui/mockup-quick.png  mockup-studio-eq.png
/source/
  PluginProcessor.h/.cpp        // APVTS, signal chain, fixed latency reporting
  PluginEditor.h/.cpp           // mode navigation and main UI
  Parameters.h                  // stable parameter IDs, ranges, defaults, macro constants
  dsp/
    PitchDetector.*  PitchCorrector.*  ToneEQ.*  Compressor.*  DeEsser.*
    VocalCleanup.*  Saturator.*  Width.*  Reverb.*  Delay.*  Limiter.*  DryWetAligner.h  MacroEngine.*
  ui/
    LookAndFeel.*  PitchOrb.*  LivePitchDisplay.*  KeyboardWidget.*
    SpectrumAnalyzer.*  EqGraph.*  ModuleQuickViews.*  ModuleStudioViews.*  MeterComponents.*
/tests/   (DSP unit tests and offline render tests)
/.github/workflows/build.yml
```

---

## 3. Ground rules (decisions made in review; do not reverse without asking Shayne)

1. **One source of truth per control.** Every audio setting is one APVTS parameter. A Quick Mode control is either (a) a *view* of the same parameter a Studio control edits (for example Quick "Low" is the gain of EQ Band 1), or (b) one of the five declared **macro parameters** in `SPEC_DSP.md` §2. No other duplicate parameters.
2. **Macros are non-destructive offsets.** They are applied inside the audio engine on top of the user's values and never overwrite them. Macro position 50% (Easy macros) or the stated neutral (intensity macros) must give exactly the user's values. Knobs follow the macro (Shayne's decision, 2026-12-17, replacing "Studio always displays the user's values"): every control a macro affects shows the value the engine is really using, so it visibly moves while the macro turns, with a small gold mark at the user's own setting. Dragging a control still edits the user's own value. Display only: the stored parameter, presets and automation are never written by a macro.
3. **Constant reported latency.** Report one fixed latency per latency mode. Bypassing a module, switching Quick/Studio, or changing macros never changes it. Modules that add latency (compressor lookahead, oversampling, pitch engine, limiter lookahead) are delay-matched internally so bypass does not shift timing. Only `latencyMode` changes it, via a proper host latency-change notification.
4. **v1 EQ scope:** high-pass, low-pass, and five bands (bell, low shelf, high shelf). From M10 each band can optionally be dynamic (Shayne's decision, 2026-12-16). Deferred to v1.1: automatic resonance suppression, per-band solo, notch type, mid/side or stereo-mode EQ, extra slopes beyond 12/24 dB/oct.
5. **UI mode is presentation only.** Toggling Quick/Studio must produce bit-identical audio before and after (tested).
6. **Display values come from the engine.** Meters, pitch display, and analyzers show data published by the audio thread, never simulated values. Mockup numbers are placeholders.

---

## 4. Milestones (stop and test after each)

| # | Goal | Acceptance test |
|---|---|---|
| **M1** | Repository, CMake, JUCE pinned. Builds VST3 + AU + Standalone. Audio pass-through, input/output gain, bypass. CI builds on Mac + Windows. | Loads in Ableton, passes audio, no clicks; pluginval passes. |
| **M2** | Stable parameter IDs, APVTS, `stateVersion`, Quick/Studio shell with shared chain strip, state save/restore, preset menu skeleton, `MacroEngine` skeleton with the neutral-identity test. | Save a Live set, reopen, confirm settings and mode restore; automation works; toggling mode leaves audio bit-identical. |
| **M3** | Pitch detector and live detected-note/voicing data; no correction yet. Studio live pitch display with detected note, cents, confidence, voiced/unvoiced. | Sine/sung input shows correct note within ±5 cents; breath/fricative-like noise shows `UNVOICED` with no fabricated note; UI updates without audio glitches. Unit tests: sines, noise, voiced/unvoiced transitions. |
| **M4** | Scale quantiser, target-note calculation, retune smoothing, PSOLA shifter, fixed latency reporting, dry/wet alignment. Target and corrected traces added to the Studio display. | Off-key phrase pulled in tune; hard setting is robotic; Mix does not comb-filter; displayed target/cents/correction match engine state; reported latency equals measured latency; Ableton delay compensation correct. |
| **M5** | Flex-Tune, Humanize, Low/High-Quality modes, voice range, custom note mask, complete live pitch visualization and keyboard. | Vibrato survives at high Flex; no warble on sustained notes; unvoiced sounds pass uncorrected; graph distinguishes original/corrected; CPU measured. |
| **M6a** | Tone EQ engine: HP, LP, five bands. Quick four-slider EQ as views of bands 1, 2, 3, 5 (a fifth, Presence = band 4, added after M11 at Shayne's request). | Response tests match design; Quick sliders and band gains are the same values; no zipper noise. |
| **M6b** | Studio EQ workspace: draggable-node graph, band popup, spectrum analyzer (Pre/Post) fed by a lock-free FIFO. | Node drags change the same parameters as Quick; analyzer never blocks audio; mode switching preserves the curve. |
| **M6c** | Compressor with GR meter and `quickCompIntensity`. | Static-curve tests; GR meter matches engine; intensity 0% = no gain change; no abrupt jumps. |
| **M6d** | De-esser with activity display and `quickDeEssIntensity`. | Frequency/range tests; intensity 0% = no reduction; no lisping at maximum. |
| **M7** | Saturation (oversampled), Reverb (FDN), Delay, output limiter, the three Easy macros connected, **ducking for reverb and delay** (effects drop while the vocal is present and return between phrases), constant-latency verification across all modules. | No aliasing spikes on sweep; reverb stable at max decay; no runaway feedback; macros at 50% are exactly neutral; latency never changes on bypass; ducking lowers the effects by the set amount while singing and recovers smoothly in gaps, with no pumping clicks. |
| **M8** | **Vocal Cleanup** module at the start of the chain: noise gate, plosive reduction, breath control (may use the pitch detector's voicing). | Gate closes on room noise without chopping word ends; plosive thumps reduced while normal low end is untouched; breaths lowered but "s"/"sh" sounds are not; all at 0 = bit-exact; no added latency beyond the constant total. |
| **M9** | **Vocal Width** module after Saturate: doubler, micro-pitch detune, stereo spread. | Doubles sound wide on a stereo track and collapse cleanly to mono (no comb-filter hollowness at the stated settings); width 0 = bit-exact; latency unchanged. |
| **M10** | **Dynamic EQ:** each of the five Tone bands can optionally become dynamic (threshold, range, attack/release), reusing the de-esser's dynamic-band engine. | Static-band results unchanged when dynamic is off; a dynamic band cuts only above its threshold and never more than its range; graph shows the live dynamic gain from the engine. |
| **M11** | **Character pack** (added by Shayne, 2026-12-17): compressor styles (Clean plus seven characters: Opto + FET, a smooth dense vocal style, a smooth full-bodied style, FET, VCA + FET, Vocal Bus, Tube + FET); more Saturate flavours (analog grit, rich tube harmonics, warm tape); reverb types (Room, Large Room, Hall, Dark Hall, Plate, Digital, Ambience, Massive); a new **FX** module between Width and Space (Chorus, Phaser, Telephone, Tape, Amp, Motion, Unison); per-module preset menus (Dynamics, Tone, Saturate, Space, FX) with original names. | Existing sounds unchanged (Clean style and old reverb/saturation types bit-identical; FX off = bit-exact); each style measurably different in its stated way (attack/release behaviour, harmonics, decay, modulation); no aliasing spikes, no runaway feedback, no clicks when switching styles; latency unchanged; module presets change only their own module. |
| **M12** | UI polish, module navigation, Quick/Studio consistency, a large original factory preset library (Shayne wants well beyond 30; sorted by genre and vocal part, including macro and mode state), optional MIDI target-note input, optional CLAP. | Presets recall exactly; all modes resize cleanly; mode switch leaves audio identical; live pitch display responsive and accurate. |
| **M13** | Release engineering: Apple code signing/notarization, Windows signing, installers, license/activation decision, user manual. | Fresh Mac and Windows machines install and load without Gatekeeper/SmartScreen blocks. |

Milestones were renumbered on 2026-12-16 when M8–M10 were added (the old M8, polish and presets, became M11; the old M9, release, became M12), and again on 2026-12-17 when the character pack became M11: polish and presets is now **M12**, release is now **M13**. Older notes in `docs/DSP_NOTES.md` and `docs/TEST_LOG.md` use the old numbers.

---

## 5. v1.1 backlog (do not build in v1)

Per-band EQ solo; notch type; mid/side EQ; slopes beyond 12/24 dB/oct; `formantShift` and large creative pitch shifts (> ±5 semitones); linear-phase EQ; true-peak limiting; MIDI-driven target notes (unless pulled into M12); harmonizer (needs formant control and larger shifts); automatic resonance suppression; reorderable chain; editable note-based pitch editing (capture a take, show notes as editable blobs, drag pitch/timing/vibrato per note; in Ableton this needs ARA 2, which arrives with Live 13 — Shayne chose a watch-only live note view for v1 instead, 2026-12-15).

---

## 6. Testing and validation

- Run `pluginval` in CI on every build (strictness 5+, target 10 before release).
- **Pitch detector:** sines 80–1000 Hz, sine plus noise, silence, breath-like noise, fricative-like noise, voiced/unvoiced transitions.
- **Pitch display:** detected note, target note, cents, correction amount, corrected pitch, confidence, voicing state match engine-published data; stale-frame handling; UI responsiveness.
- **Quantiser:** every scale and custom mask, including midpoint hysteresis.
- **EQ:** filter responses against expected curves; Quick sliders and Studio band gains are the same parameter values.
- **Dynamics:** compressor static curve; GR meter; de-esser frequency/range; limiter ceiling never exceeded.
- **Bypass null test:** all modules bypassed, Mix 100%, limiter off: output equals input delayed by exactly the reported latency (bit-exact or within -120 dBFS).
- **Latency test:** feed an impulse; measured delay equals the value reported via `getLatencySamples()` in both latency modes, and does not change when any module is bypassed or any macro moves.
- **Macro neutral test:** Easy macros at 50% and intensity macros at their neutral produce output identical to macros disabled.
- **Mode-switch test:** toggling `uiMode` mid-stream leaves output bit-identical.
- **Offline render tests:** fixed WAVs through the processor; no NaN/Inf, bounded output, deterministic results.
- **Manual host tests each milestone:** Ableton Live (primary), plus Reaper and one more. Test 44.1/48/96 kHz, buffer sizes 32–2048, mono/stereo, freeze/flatten, offline export, project reload, automation, bypass toggling, rapid parameter sweeps, mode switching, UI resizing.
- Log CPU usage and measured latency per milestone in `docs/TEST_LOG.md`.

---

## 7. CI and release notes

- `.github/workflows/build.yml`: matrix `macos-latest` (Apple Silicon; the Mac plugin is still a universal binary) and `windows-latest` (Shayne's decision, 2026-12-16, from the M6 build on; the extra Intel Mac job `macos-26-intel` was dropped from pushes; a manual run with `mac_machine = intel` builds the Mac plugin on it when no Apple Silicon Mac is free); configure, build Release, run unit tests, run pluginval, upload artifacts.
- Apple: Developer ID certificate, hardened runtime, notarize with `notarytool`, staple. Windows: code-signing certificate (EV preferred). Store all certificates and passwords only in GitHub Secrets. Never commit secrets, certificates, or license keys.

---

## 8. Working style

- Start each session by re-reading this file, the relevant spec sections, and `docs/VERSIONS.md`.
- Before each milestone, restate the plan in five lines or fewer and list the files to create or change.
- One milestone at a time. Do not silently skip acceptance tests.
- Commit after each milestone with a clear message; tag releases `v0.M.0`.
- If a decision genuinely needs Shayne (name, pricing, licensing tier, major visual direction), ask once with 2–3 options and a recommendation. Otherwise decide, and record it in `docs/DSP_NOTES.md`.
- Keep the open-questions list below current.

## Open questions

- **Trademark clearance** for the name (it is close to an existing vocal-plugin brand; search before commercial release). Logo: a wordmark from the plugin's own top-bar text plus a waveform icon, in `assets/brand/` (Shayne, 2026-12-18); a modern variant in the Outfit typeface was added next to it (Shayne kept the classic one, asked for the variant and chose Outfit from five candidates, 2026-12-18); Shayne to choose which is the main logo.
- JUCE license tier and distribution model.
- Outside testers (producers/engineers): Shayne decided 2026-12-15 to wait for the release milestone (now M13), so they get a signed, notarized installer rather than an unsigned build plus an unblock script. JUCE license tier must be confirmed before the first copy goes out.
- Mac-only first, or Mac + Windows launch together?
- MIDI target-note input in v1 or v1.1?
- Pitch Studio screen: built in M5 as a watch-only scrolling note view (`ui/PitchNoteView`), restyled as a piano roll in M12b. Shayne to confirm the look in Ableton.
- Preset names: Shayne likes wordplay on artist names. Plays that contain an artist's real name or another brand (for example a trademark) are the risky kind; vibe words are safest. Keep the artist/song reference list private (not in the plugin or marketing), and have a lawyer review the final list before release. Never reuse another seller's preset names (§1.1). Working name list: `docs/PRESETS.md` (names and sound plans only; artist and song references are kept off the repository). The 55 module-preset names from M11d and the 70 factory-preset names from M12c are listed there too and go to the same review.

# SPEC_DSP.md — YoVox parameters, macros, and DSP

Companion to `CLAUDE.md`. Ground rules in `CLAUDE.md` §3 (single source of truth, non-destructive macros, constant latency) apply to everything here. Parameter IDs are stable once shipped; if state structure must change later, bump `stateVersion` and write migration code.

---

## 1. Parameters

### 1.1 Global
`inTrim` (-24..+24 dB), `inputAutoLevel` (on by default; added after M12c, see 6.0), `outGain` (-24..+12 dB), `mix` (0..100%), `limiterOn` (on by default from M7; ceiling −0.3 dBFS, 1 ms lookahead), `uiMode` (Quick/Studio; presentation state saved with the project, not an audio parameter), `stateVersion` (integer in saved XML, starts at 1), preset state if needed.

### 1.2 Pitch
`pitchOn`, `key` (C..B), `scale` (Chromatic, Major, Minor, Dorian, Pentatonic Major/Minor, Blues, Custom, Harmonic Major, Harmonic Minor; the two Harmonic scales were added after M9 at the end of the list so saved projects keep their scale), `noteMask[12]`, `retuneSpeed` (0 ms hard/robotic .. 400 ms very natural), `amount` (0..100%), `flexTune` (0..100), `humanize` (0..100), `voiceRange` (Low/Normal/High), `latencyMode` (Low/High-Quality), `refTuning` (A = 415..466 Hz, default 440). `formantShift` is v1.1.

### 1.3 Tone EQ (v1 scope)
- `eqHpOn`, `eqHpFreq` (20..300 Hz), `eqHpSlope` (12 or 24 dB/oct)
- `eqLpOn`, `eqLpFreq` (2..20 kHz), `eqLpSlope` (12 or 24 dB/oct)
- For n = 1..5: `eqB{n}On`, `eqB{n}Type` (Bell, LowShelf, HighShelf), `eqB{n}Freq` (each band has its own zone, built in M8: B1 Low 20–400 Hz, B2 Low Mid 150 Hz–2 kHz, B3 High Mid 800 Hz–8 kHz, B4 Presence 2–12 kHz, B5 Air 5–20 kHz; the zones overlap so neighbours can meet), `eqB{n}Gain` (±18 dB; ±12 until Shayne asked for a more sensitive EQ after M10), `eqB{n}Q` (0.3..10; acts as shelf steepness for shelf types)
- Defaults: B1 LowShelf 120 Hz, B2 Bell 350 Hz, B3 Bell 2.5 kHz, B4 Bell 5.5 kHz, B5 HighShelf 10 kHz, all 0 dB.
- Quick sliders: Low = `eqB1Gain`, Low Mid = `eqB2Gain`, High Mid = `eqB3Gain`, Presence = `eqB4Gain`, Air = `eqB5Gain` (views, not separate parameters). Band 4 was Studio-only until after M11 (Shayne, 2026-12-17).
- Analyzer/display state (`eqAnalyzerOn`, `eqAnalyzerSource` Pre/Post, `eqDisplayRange`) is UI state saved with the project and has no effect on audio.

### 1.4 Compressor
`compOn`, `compThresh`, `compRatio` (1:1..20:1), `compAttack` (0.1..100 ms), `compRelease` (10..1000 ms), `compAutoRelease`, `compKnee` (0..12 dB), `compMakeup`, `compAutoMakeup` (on by default; added after M12c, see 6.5), `compMix`, `scHPF`. Macro parameter: `quickCompIntensity`. From M11: `compStyle` (Clean, Opto + FET, Dense, Smooth, FET, VCA + FET, Vocal Bus, Tube + FET; default Clean), see 6.5.1.

### 1.5 De-esser
`deEssOn`, `dsThresh`, `dsFreq` (3..10 kHz), `dsRange`, `dsMode` (Wideband/Split). Macro parameter: `quickDeEssIntensity`.

### 1.6 Saturation
`saturateOn`, `satDrive`, `satType` (Tape, Tube, Soft Clip; from M11 also Grit, Rich Tube, Warm Tape, added at the end of the list), `satTone`, `satMix`, optional oversampling quality. (Built in M7 with fixed 4x oversampling and no quality switch, so the latency never changes; see DSP_NOTES M7.) `satExcite` (0..100%, default 0; added after M8, Shayne's decision 2026-12-16): the Exciter, its own knob in Saturate, independent of `satType`, `satTone` and `satMix`.

### 1.7 Space
`spaceOn`, `revSize`, `revDecay`, `revPreDelay`, `revDamp`, `revMix`, `dlyTime` (ms or synced), `dlyFeedback`, `dlyFilter`, `dlyMix`, optional ping-pong. Built in M7 as `dlyTime` (ms, used when sync is off), `dlySync` (on/off), `dlyNote` (note value when synced), and `dlyPingPong`. Ducking (added 2026-12-16, built in M7): `revDuck`, `dlyDuck` (amount, 0..100%; 0 = no ducking), shared `duckRelease` (how fast the effects return after the vocal stops). From M11: `revType` (Room, Large Room, Hall, Dark Hall, Plate, Digital, Ambience, Massive; default Room = the M7 reverb), see 6.8.1.

### 1.8 Vocal Cleanup (M8; added 2026-12-16)
First module in the chain, after Input Trim and before Pitch. Final IDs (built in M8):
- `cleanupOn` (module on/off)
- `gateThresh` −80..−20 dBFS, default −50 (the gate opens here and closes 6 dB lower)
- `gateRange` 0..40 dB, default 0 (how far the gate turns down; 0 = gate does nothing). Quick "Noise".
- `gateRelease` 20..1000 ms, default 150
- `plosiveAmount` 0..100%, default 0. Quick "Plosives".
- `plosiveFreq` 80..250 Hz, default 150 (upper edge of the thump band)
- `breathAmount` 0..24 dB, default 0 (how far breaths are turned down). Quick "Breaths".
- `breathSensitivity` 0..100%, default 50 (higher = louder breaths count as breaths)
- Every amount defaults to 0, so a new instance and old projects sound exactly as before.

### 1.9 Vocal Width (M9; added 2026-12-16)
After Saturate, before Space. Final IDs (built in M9):
- `widthOn` (module on/off)
- `dblAmount` 0..100%, default 0 (level of each doubled copy; 100% = as loud as the lead; 0 = off, bit-exact). Quick "Double".
- `dblDetune` 0..25 cents, default 8 (copy A this much up, copy B this much down)
- `dblDelay` 12..40 ms, default 20 (copy A's average offset; copy B sits 1.37x further)
- `stereoSpread` 0..100%, default 100 (0 = copies in the centre, 100 = hard left/right). Quick "Width".
- The planned `widthMix` was dropped: `dblAmount` already sets how much of the copies is heard, and the lead is never changed, so a separate mix would duplicate it (ground rule 1).

### 1.10 Dynamic EQ bands (M10; added 2026-12-16)
Per Tone band n = 1..5 (final IDs, M10): `eqB{n}Dyn` (on/off, default off), `eqB{n}DynThresh` (−60..0 dBFS, default −24), `eqB{n}DynRange` (−18..+18 dB, default −6; negative cuts, positive boosts), `eqB{n}DynAttack` (0.5..200 ms, default 10), `eqB{n}DynRelease` (10..2000 ms, default 150). Appended at the end of the parameter list. With `eqB{n}Dyn` off the band is exactly the static M6 band.

### 1.11 FX (M11c; added 2026-12-17)
`fxOn` (default on), `fxType` (Chorus, Phaser, Telephone, Tape, Amp, Motion, Unison; default Chorus), `fxAmount` (0..100%, default 50), `fxSpeed` (0..100%, default 50 = the effect's natural speed), `fxTone` (0..100%, default 50 = flat; ±8 dB high shelf at 2.5 kHz), `fxMix` (0..100%, **default 0**, so a new instance and every old project sound exactly as before). Appended at the end of the parameter list.

Every module has a bypass parameter (`pitchOn`, `toneOn`, `compOn`, `deEssOn`, `saturateOn`, `spaceOn`, plus `cleanupOn`, `widthOn` and `fxOn` from M8/M9/M11). New parameters are only ever added, never renamed, so saved projects keep loading. All audio parameters are automatable.

---

## 2. The five macro parameters

| ID | Range | Neutral (exact user values) | Default |
|---|---|---|---|
| `macroCleanHype` | 0..100% | 50% | 50% |
| `macroNaturalHardTune` | 0..100% | 50% | 50% |
| `macroDryWetSpace` | 0..100% | 50% | 50% |
| `quickCompIntensity` | 0..100% | 100% = full Studio settings | 50% (was 65% until 2026-12-18) |
| `quickDeEssIntensity` | 0..100% | 100% = full Studio settings | 50% (was 40% until after M10, then 100% until 2026-12-18) |

**Application order inside the engine:** user parameter value → Easy macro offsets (§3) → module intensity scaling (§4) → clamp to the parameter's valid range → smoothing. Smooth every macro change (`juce::SmoothedValue`, about 20–50 ms). The UI always displays the user's own values.

Macro values and mapping constants live in `Parameters.h` as named constants so they can be tuned by ear in M7–M12 without touching DSP code.

---

## 3. Easy macro mapping (starting values; tune by ear)

Offsets are linear from the neutral 50% to each end. At exactly 50% every offset is 0 (or multiplier 1). Results are clamped to each parameter's range.

### Clean ↔ Hype (0% Clean, 100% Hype)
| Target | At 0% | At 100% |
|---|---|---|
| `compThresh` | +4 dB | -6 dB |
| `compRatio` | -1.0 | +1.5 |
| `eqB4Gain` (presence) | -1 dB | +2 dB |
| `eqB5Gain` (air) | -2 dB | +3 dB |
| `satDrive` (0..100 scale) | -10 points | +20 points |
| `dsThresh` | +2 dB | -3 dB |

### Natural ↔ Hard-Tune (0% Natural, 100% Hard)
| Target | At 0% | At 100% |
|---|---|---|
| `retuneSpeed` | +60 ms | -30 ms (clamped to 0) |
| `amount` | -15 points | +15 points |
| `flexTune` | +15 points | -20 points |
| `humanize` | +15 points | -15 points |

### Dry ↔ Wet Space (0% Dry, 100% Wet)
- Below 50%: `revMix` and `dlyMix` are multiplied by `macro / 50` (at 0% both are fully dry).
- Above 50%: `revMix` +25 points and `dlyMix` +15 points at 100%, and `revDecay` ×1.25 at 100%.

---

## 4. Module intensity macros

- **`quickCompIntensity` (I = value / 100):** effective ratio = `1 + (ratio − 1) × I`; effective makeup = `makeup × I`; threshold, attack, release, knee unchanged. At 0% the compressor applies no gain change; at 100% the full Studio settings apply. Defaults for the Studio values must be a good general vocal compressor (for example threshold -18 dB, ratio 4:1, attack 10 ms, release 80 ms) so Quick Mode sounds right with no Studio edits.
- **`quickDeEssIntensity` (I = value / 100):** effective range = `dsRange × I`, and the threshold rises by (1 − I) × 10 dB. Frequency and mode are unchanged. At 0% there is no reduction; at 100% the Studio values are used exactly. After M10 the default is 100% with `dsRange` 12 dB and `dsThresh` −40 dB, so a new instance de-esses at full strength and the knob turns it down.

Both are smooth, bounded, and cannot cause abrupt jumps or unsafe gain changes.

---

## 5. Latency policy (constant latency)

- Report one latency per `latencyMode` via `setLatencySamples()`. Total = pitch engine + compressor lookahead (if enabled) + oversampling + limiter lookahead, computed once in `prepareToPlay`.
- Every module is delay-matched internally so that bypassing it, moving a macro, or switching Quick/Studio never changes timing or the reported latency. The dry path used by `mix` is delayed by the same total.
- When `latencyMode` changes, update the reported latency and notify the host (`updateHostDisplay` with latency-changed details). Record in `docs/TEST_LOG.md` how Ableton, Reaper, and one more host react. Treat this switch as a rare event, not an automation target.
- Measure latency with an impulse test; log measured values in `docs/TEST_LOG.md`. Initial targets: Low ≈ 15 ms or less, High-Quality ≈ 30 ms or less. Do not advertise unmeasured numbers. Zero latency is not possible for this detection approach.

---

## 6. DSP specifications

### 6.0 Auto Level (added after M12c, Shayne 2026-12-18)
Right after Input Trim, before Cleanup (`dsp/AutoLevel`). Brings a quietly recorded vocal up to the level the presets were tuned on, so the gate, compressor and de-esser work as designed at any recording level. Boost only: 0 to +18 dB; a vocal at or above the target passes untouched (bit-exact). Detector: 100 Hz high-pass, 50 ms mean square, stereo-linked, on a fixed 32-sample control grid (any host buffer size gives the same result). The singing level is a power average of the detector while the voice is present (louder than −50 dBFS, within 15 dB of the recent voice peaks with a 3 dB/s decay, and 10 dB above the room noise: the quietest 0.5 s window of the last 4 s); the plain average for the first 10 s of singing, then a 10 s moving average. Target −20.5 dB: 1 dB below Shayne's reference take, which sings at −19.5 dB. The gain waits for 1 s of singing, moves at up to 12 dB/s for the next second, then 1.5 dB/s, and holds still whenever the voice is not present, so the noise between phrases comes up no more than the voice (the gate then turns it down). Off: back to 0 dB in about 20 ms, then untouched. No latency.

### 6.1 Pitch detection (`PitchDetector`)
- **YIN** (de Cheveigné & Kawahara, 2002) first; keep the interface swappable for MPM.
- Detect on a mono sum. Frame about 1024–2048 samples at 48 kHz, hop 128–256. Optionally downsample to about 12 kHz for the detector.
- Cumulative-mean-normalised difference, absolute threshold about 0.10–0.15, parabolic interpolation.
- Publish per hop: `f0`, confidence (0..1), voiced/unvoiced, analysis sample position.
- Robustness: median filter (3–5 frames) on f0, octave-jump rejection, hysteresis on voicing, brief hold of the last good pitch for display continuity only. Never apply correction to unvoiced audio.
- Unvoiced sounds (breaths, S, T) pass through uncorrected and are displayed as `UNVOICED`/`NO PITCH`.
- `voiceRange`: Low 60–400 Hz, Normal 80–800 Hz, High 150–1200 Hz (starting values).
- Define and test the confidence threshold and hysteresis. Display smoothing must not change detector decisions.

### 6.2 Correction logic (`PitchCorrector`)
- f0 → fractional MIDI note: `69 + 12 * log2(f0 / refTuning)`.
- Nearest allowed note from key/scale/noteMask, with hysteresis near midpoints to prevent flipping.
- Correction in cents = `(target − detected) × amount`.
- Retune speed: one-pole or critically damped smoothing of the correction curve; time constant follows `retuneSpeed`; 0 ms is as fast as the engine permits.
- Flex-Tune: reduce or skip correction when deviation exceeds its threshold so vibrato and intentional slides survive.
- Humanize: lengthen effective retune time on sustained notes.
- Publish (lock-free) detected pitch, nearest target note, cents deviation, correction amount, corrected pitch, confidence, voiced/unvoiced.

### 6.3 Pitch shifting
- Primary engine: **TD-PSOLA** driven by detector pitch marks. Grain about two periods, Hann-windowed, overlap-add at the target period. Largely preserves formants for correction-sized shifts (roughly ±3–4 semitones).
- Voiced frames only; crossfade to/from pass-through at voicing boundaries.
- Same pitch map applied to both channels of a stereo input.

### 6.4 Tone EQ
RBJ-cookbook biquads for high-pass, low-pass, bell, low shelf, high shelf; 24 dB/oct slopes use two cascaded sections. Smooth coefficient changes. The EQ graph curve is computed from the same coefficients the audio uses. Analyzer: the audio thread pushes samples (pre-EQ or post-EQ) into a lock-free FIFO; the message thread runs the FFT and display smoothing. Linear-phase mode is v1.1.

### 6.5 Compressor
Feed-forward, log-domain gain computer; soft knee; peak/RMS blend detector; dual-stage auto-release (fast + slow); sidechain high-pass; parallel `compMix`; optional lookahead (0–5 ms; counted in constant latency). Publish a gain-reduction value for the UI via an atomic.

**Auto Makeup (`compAutoMakeup`, added after M12c, Shayne 2026-12-18):** the reduction the static curve gives at −16 dB (a loud sung note at the detector; 3.5 dB above the reference take's singing level, where it matches the average reduction while singing), for the effective threshold, ratio (after the Compression knob, and the style's ratio cap) and knee (with the style's knee change), times the Comp Mix. So more compression always sounds fuller and louder, never quieter, and Compression 0% adds nothing. It is worked out from the settings, not measured over time, so it never pumps. It is added at the Output Gain stage (smoothed with it), not inside the compressor, so Saturate and every later module get the level they were tuned on. The Makeup knob still adds on top, inside the compressor, scaled by the Compression knob as in §4. Module off: 0.

### 6.5.1 Compressor styles (M11)
A style changes how the compressor reacts and what colour it adds. It works on top of the user's Studio values and never rewrites them; Studio always shows the user's values. Clean is the M6c compressor, bit-identical (same output hash before and after M11). The tools a style can use:
- **Timing:** attack and release multiplied (with a minimum attack), a different peak/RMS detector blend, a wider or harder knee, a ratio cap, a higher sidechain high-pass, forced auto release.
- **Release memory (opto-like):** the release slows by up to (1 + amount)× once about 6 dB of long-term reduction has built up, so long phrases are held smoothly and short bursts let go quickly. Updated on a fixed 32-sample grid that runs on across blocks.
- **Fast catcher (the "+ FET" styles):** a second, very fast peak path (0.1–0.3 ms attack). The applied reduction is a blend: (1 − share) × main + share × fast.
- **Transient control (Smooth):** when the peak stands more than 8 dB above the 15 ms RMS, extra reduction (0.5 ms attack, 40 ms release, at most 6 dB) is added.
- **Colour:** a gentle polynomial shaper on the compressed signal divided by its own envelope (50 ms release), so the amount is the same at any input level. Odd (t³, FET-like) and even (t², tube-like, with its DC removed at 10 Hz). It grows with the gain reduction: 30% at none, full at 10 dB.
Colour, the fast-catcher share and the transient amount glide over 50 ms, so switching styles never clicks.

- **Voicing (added 2026-12-18):** each style also has its own gentle tone on the compressed signal: a low shelf at 200 Hz, a broad bell at 3 kHz (Q 0.8) and a high shelf at 10 kHz, at most ±2 dB, scaled by Mix. The gains glide at 20 dB/s, so switching styles never jumps the tone. Shayne heard no difference between the styles at their first, very subtle settings; the voicing, stronger timing and about 6 dB more colour make them clearly different (closest pair of styles −18.5 dB apart on the test signal, was −25 dB).

| Style | Sound target | How | Voicing (200 Hz / 3 kHz / 10 kHz) |
|---|---|---|---|
| Clean | Transparent | Exactly M6c | none |
| Opto + FET | Smooth levelling, detailed even at heavy reduction | Attack ×3 (≥ 8 ms), release ×2, memory 2.5, mostly RMS, knee +8 dB; 35% fast catcher (0.3 / 60 ms); 3rd about −38 dB | +0.5 / +1 / −1 |
| Dense | Very smooth and dense, without weight | Attack ×1.5, release ×1.2, memory 0.8, RMS, knee +12 dB, sidechain HP ≥ 150 Hz; 2nd about −38 dB | −1 / +1.5 / +0.5 |
| Smooth | Body and power, transients in check | Attack ×1.3, memory 0.8, knee +6 dB, transient control ×1.5; 2nd about −32 dB | +1.5 / −0.5 / −1 |
| FET | Fast, punchy, colourful, presence | Attack ×0.2, release ×0.5, peak detector, knee ×0.5; 3rd about −30 dB | +0.5 / +2 / +1 |
| VCA + FET | Fast, reactive, vocal to the front | Attack ×0.6, release ×0.5, knee ×0.2; 40% fast catcher (0.1 / 40 ms); 3rd about −35 dB | +1 / +1.5 / 0 |
| Vocal Bus | Glue for stacks, subtle | Attack ×3 (≥ 15 ms), ratio at most 4:1, knee +4 dB, auto release; 3rd about −44 dB | 0 / +0.5 / +1 |
| Tube + FET | Full-bodied and warm, with punch | Attack ×1.5, release ×1.3, memory 0.6, knee +12 dB; 30% fast catcher (0.3 / 80 ms); 2nd about −28 dB | +1.5 / +0.5 / −1.5 |

Harmonic levels are at full colour (10 dB of reduction); measured on the test tone they are within the stated values (see TEST_LOG). They stay a seasoning: the test keeps every style below −18 dB.

The sound targets were briefed from published style descriptions (CLAUDE.md §1.1, 2026-12-17); the methods are textbook ones and the values are starting points to tune by ear.

### 6.6 De-esser
Band-pass detector (4th-order) around `dsFreq`. Split mode turns down everything above 0.7 × `dsFreq` with a dynamic high shelf (RBJ, slope 1, never boosts; coefficients follow the reduction every 8 samples on a counter that runs across blocks). Until after M10 Split was a narrow bell at `dsFreq`, which took only about 0.8 dB off a real "s". Wideband mode ducks the full signal. Limit ratio/range so it never lisps. Publish activity and reduction data for the UI.

### 6.7 Saturation
Waveshapers: `tanh` (tube-like), asymmetric (even harmonics), soft clip, plus a simple tape-style LF-emphasis/HF-roll-off pair. Wrap in `juce::dsp::Oversampling` (2×–4×); DC blocker after asymmetric shapers; oversampling latency counted in the constant latency.
Exciter (`dsp/Exciter.*`, the Excite knob; since 2026-12-19 a clean presence enhancer, at Shayne's request: "it should enhance what bands 3 and 4 do on the EQ". The first even-curve exciter only woke up on loud peaks, and the overtone version of 2026-12-18 sounded distorted). Two RBJ band-passes (0 dB peak, Q 1.0) at 2.5 kHz (EQ band 3's default) and 5.5 kHz (band 4's) take the signal going into Saturate, so the saturator's own overtones are never boosted. Each area, delayed by the saturator's latency so it lines up with the saturator output, is added back on, 0.8 × Excite/100 of it. A band-pass added in parallel is exactly a peaking bell (Regalia-Mitra form), so the result can only add, never dip: a plateau of +5.5 to +6 dB from 2 to 7 kHz at Excite 100 (about +3 dB at 50), +0.3 dB at 400 Hz, nothing below. Each area has a short level follower (5 ms attack, 80 ms release) and a long-term average (rises over 0.4 s, falls over 4 s); when the area is louder than its average its boost eases off by (short/long)^−0.25 in power terms, never below 35% of the setting. It never turns up, so gaps and hiss get no more than a plain EQ boost would give. The followers see the voice the saturator's delay early, so the boost eases off just before a loud word. Only gain and fixed filters: no added harmonics (−97 dB at Excite 100), nothing to alias. Excite 0 or Saturate off adds nothing (bit-exact); switching on waits the delay plus 5 ms so the boost fades in on settled filters.

#### 6.7.1 Saturate flavours (M11)
Tape, Tube and Soft Clip are unchanged (same output hash before and after M11). The new types use the same 4x oversampling, auto gain, Tone and Mix:
- **Grit** (analog grit): a +6 dB bell at 1.6 kHz before the curve and the exact inverse after it, so the mids saturate harder. The curve is v / cbrt (1 + |v|³), firmer than tanh, driven 1.6 dB harder, with the negative half flattening at 0.75 (even harmonics). Measured at Drive 60, 1 kHz: 4th–9th harmonics −14 dB (Tape −38). 
- **Rich Tube** (rich tube harmonics): two stages, a strongly biased tanh (bias 1.2) into a gentle second tanh. At Drive 60, 300 Hz: 2nd −12.9 dB (Tube −20.6), 4th–9th −22 dB (Tube −33).
- **Warm Tape** (warm tape): a +9 dB low shelf at 140 Hz before and its inverse after (the lows saturate much harder), a slightly lopsided tanh (bias 0.1), a +1.5 dB bump at 100 Hz and a −4 dB shelf at 6 kHz. 80 Hz distortion 4.8 dB more than Tape; 10 kHz 2.8 dB darker.
- Grit and Rich Tube make many harmonics, so the top is tilted down before the curve (high shelf at 5 kHz, −6 / −8 dB) and back up after it. A 7 kHz tone then drives the curve less, and the worst alias at full drive stays below −60 dB (measured −68 dB).
- Asymmetric curves (Tube, Grit, Rich Tube, Warm Tape) are followed by the 10 Hz DC blocker. Rich Tube and Warm Tape compute their biased curve as u / (1 + tanh(b)·u), u = tanh(x), which is exact and keeps full precision for tiny signals.

### 6.8 Space
Reverb: 8-line feedback delay network (Householder/Hadamard matrix), per-line damping, modulated delay lines, pre-delay, size/decay/damp/mix. Do not ship stock `juce::Reverb` as the final reverb. Delay: tempo sync from host BPM, feedback, filtered feedback path, optional ping-pong.

#### 6.8.1 Reverb types (M11)
Every type reshapes the same network, on top of the user's Size, Decay and Damping (the knobs always show the user's values). Room is the M7 reverb, bit-identical.

| Type | Lines × | Decay × | Damping | Diffusion | Drift | Output |
|---|---|---|---|---|---|---|
| Room | 1 | 1 | ±0 | 0.6 | 0.3 ms | none |
| Large Room | 1.35 | 1.3 | ±0 | 0.65 | 0.35 ms | none |
| Hall | 1.8 | 1.8 | +5 | 0.7 | 0.5 ms | low cut 80 Hz |
| Dark Hall | 1.8 | 2.0 | +35 | 0.7 | 0.5 ms | low cut 80 Hz, high cut 4.5 kHz |
| Plate | 0.7 | 1.4 | −45 | 0.75 | 0.15 ms | low cut 180 Hz, +5 dB shelf at 4 kHz |
| Digital | 1.1 | 1.2 | −50 | 0.5 | none | +3 dB shelf at 4 kHz |
| Ambience | 0.45 | 0.35 | +10 | 0.7 | 0.2 ms | none |
| Massive | 2.2 | 2.5 | −5 | 0.75 | 0.8 ms | low cut 60 Hz |

- Decay after the type's multiplier is kept at or below 30 s. Every line gain stays below 1, so every type is stable at maximum Size and Decay (tested).
- Shorter lines pass through the damping more often per second, so the bright types need much less damping.
- Changing type fades the reverb out over 30 ms, clears it, switches and fades back in. The old tail stops instead of morphing, and nothing clicks.

### 6.10 Vocal Cleanup (M8)
Zero latency. Detection is linked across channels; decisions are made every 8 samples and the gains glide per sample, so nothing steps.
- **Noise gate:** peak level follower (10 ms release). Opens at `gateThresh`, closes 6 dB below it after a 40 ms hold, and turns down by `gateRange` rather than to silence, so word ends are not chopped. Opens over about 1 ms; closes over `gateRelease`. **Room-noise following (added 2026-12-18):** the room noise is the quietest of the last eight 0.25 s windows (2 seconds), each measured as its average gate level in dB. The threshold in use is the larger of `gateThresh` and noise + 8 dB, but never closer than 10 dB below the recent voice peaks (which fall 1 dB/s) and never above −20 dB (the knob's maximum). The noise estimate is used only once it is at least 18 dB below the voice peaks, so at the start of a take, before the gate has heard a gap, it can't mistake the singing for noise and cut a word's quiet end. On Shayne's phone recording the noise peaks sit near −30 dBFS, above the −50 dB default, so the gate never closed before. The Studio gate meter shows the threshold in use.
- **Plosive reduction:** a thump band (low-pass at `plosiveFreq`) and a "rest" band (high-pass at 2 × `plosiveFreq`) with fast (3 ms) mean-square envelopes, plus a slow 400 ms baseline of the thump band, frozen during a thump. A plosive is a jump of 6 dB above the baseline while the low band stands 6 dB above the rest *beyond this voice's usual low-to-rest balance* (followed over about 1 s while the voice sounds and no plosive is found; it starts at 6 dB, so the first notes are judged at 12 dB as before). Until 2026-12-18 it was a fixed 9 dB jump and 12 dB ratio, which found 3 pops in Shayne's 37 s recording (a dark mic where the low band often sits 9–16 dB above the rest); it now finds about 23; it holds while those stay roughly true, for at most 150 ms. The cut is a dynamic low shelf at 0.75 × `plosiveFreq`, which takes the thump back down to the normal low end (at most 24 dB, scaled by `plosiveAmount`), attack 1 ms, release 30 ms. When no thump is detected the shelf is out of the signal path.
- **Breath control:** 8 ms mean-square envelopes of the whole signal, a voiced band (below 1.2 kHz) and a sibilant band (above 5 kHz). Voiced = more than 65% of the energy below 1.2 kHz; sibilant ("s", "sh") = more than 50% above 5 kHz. A vocal reference level follows the voiced singing and falls 3 dB/s in gaps. A breath is a sound that is neither voiced nor sibilant and is more than 32 dB (Sensitivity 0%) to 12 dB (100%) below that reference; it is turned down by `breathAmount` (attack 25 ms, release 10 ms). The pitch detector's voicing is not used: Cleanup runs before it, and its own band test is faster.
- When every gain is back at exactly 0 dB, the samples are passed through untouched (bit-exact).

### 6.11 Vocal Width (M9)
Zero latency. Built from the centre of the input, (L+R)/2.
- **Two copies.** Copy A is `dblDelay` behind the lead on average, copy B 1.37 times further, so the two never line up.
- **Micro-pitch.** Each copy goes through a two-head delay-line pitch shifter. Two read heads sweep through a 20 ms window at the rate that gives ±`dblDetune` cents (A up, B down). They crossfade with sin²/cos² gains, which always add up to 1, so each head is silent at the moment its delay jumps. At 0 cents the heads stand still and the copy is a single clean tap.
- **Wander.** Each copy's timing also wanders slowly, ±0.6 ms at 0.13 Hz and 0.21 Hz, so it breathes like a second take.
- **Placement:**
  - left += Double × ((1+w)/2·A + (1−w)/2·B)
  - right += Double × ((1−w)/2·A + (1+w)/2·B)

  So left + right = lead + Double·(A+B) at any Width: **Width never changes the mono sum**.
- **Mono safety.** Because the detune and wander keep moving the comb notches between the lead and the copies, the long-term mono response stays flat. Measured ripple at the defaults is 1.4 dB, against 9.0 dB for a plain fixed-delay double.
- **The lead is untouched.** On a mono track the copies are added to the one channel.
- **Correlation meter.** The left/right correlation of the output (0.3 s average) is published for the mono-safety meter.

### 6.12 Dynamic EQ (M10)
A band switched to dynamic changes its gain with the level in its own frequency region. Built in M10:
- **Detector:** the shared `DynamicBand` engine (`dsp/DynamicBand.*`), which the de-esser also uses: a 4th-order band-pass at the band's (gliding) frequency, stereo-linked peak envelope with a 10 ms release. Bells listen with their own Q (kept within 0.5..6); shelves listen to a fixed region (Q 1.4) at the shelf frequency. The detector hears the EQ's input, so bands never react to each other.
- **Gain law:** below the threshold the band is exactly its set gain. Above it the change rises at 4:1 with a 6 dB soft knee (the de-esser's curve) and stops at Range. It is smoothed as a fraction of the range, with the band's attack and release, so moving Range (even through 0 dB) never jumps. Total gain is kept within ±36 dB.
- **Applying it:** through the EQ's own coefficient updates. These sit on a fixed grid that continues across blocks: every 16 samples, and every 4 samples for dynamic bands while any band is dynamic. So any buffer size gives the same output, and fast attacks don't step audibly. Coefficients use the level measured up to each grid point (at most 4 samples behind). Switching Dynamic on or off glides over 30 ms.
- **Display:** the engine publishes each band's live change once per block; the Studio graph draws the live curve and a marker from the set gain to the live gain, and the band panel reads "Now −3.2 dB".
Automatic resonance suppression is v1.1.

### 6.13 FX (M11c)
One effect at a time, between Width and Space, with **zero latency**. Mix 0 or FX off is bit-exact (the module is skipped). Built in M11c (`dsp/FxModule.*`):
- **Chorus:** three voices read from a short history at 10/15/20 ms, each swept by up to 3 ms × Amount at slightly different rates and phases, left and right in opposite phase. Speed 0.1–4 Hz (natural 0.8).
- **Phaser:** six first-order allpass stages swept 300 Hz × 2^(sweep) over up to 3 octaves, feedback 0.2–0.7 with Amount, left and right a quarter-cycle apart. Speed 0.04–2 Hz (natural 0.3).
- **Telephone:** 4th-order high-pass 300→700 Hz and low-pass 3.4→2.1 kHz (narrower with Amount), gentle tanh drive and make-up. Doesn't move, so Speed does nothing.
- **Tape:** a tiny delay modulated by wow (slow, up to 1.2 ms) and flutter (6.3 Hz, 0.06 ms), soft saturation, and a top roll-off 12→6 kHz. Speed 0.15–2.5 Hz (natural 0.6).
- **Amp:** high-pass 110 Hz, drive 6–36 dB into an anti-aliased (first-order ADAA) biased tanh, a speaker voicing (4th-order low-pass 4.8 kHz, +3 dB bell at 1.6 kHz, high-pass 90 Hz) and level normalisation. Doesn't move.
- **Motion:** an equal-power left/right drift (up to ±70% × Amount) plus a soft bell (+5 dB × Amount) sweeping 700–2800 Hz, with the opposite channel moving the other way. Speed 0.04–2 Hz (natural 0.25).
- **Unison:** four small pitch shifters (30 ms windows) at ±25 cents × Amount with slow drift, centred at 9/14/19/25 ms and panned −1, +1, −0.5, +0.5. Speed changes the drift, 0.03–1.5 Hz (natural 0.2).
- **Tone:** a 2.5 kHz high shelf on the effect, skipped when flat.
- **Switching:** the type changes by fading the effect out (25 ms), clearing it and fading the new one in. Turning FX on or off fades too. Mix glides over 30 ms and Amount over 50 ms. Filters update on a 32-sample grid that continues across blocks, so any buffer size gives the same output.
- **Output:** dry + fade × mix × (effect − dry). At Mix 100 each effect stays within about ±4.5 dB of the dry level.

### 6.9 Output
Output gain and optional brickwall safety limiter with short lookahead (counted in constant latency). Publish input, output, and gain-reduction meters via lock-free paths.

---

## 7. Real-time audio rules (non-negotiable)

In `processBlock` and anything it calls: no memory allocation, locks/mutexes, file or network I/O, `std::vector` resizing, exceptions, or logging. Preallocate everything in `prepareToPlay`. Use `juce::SmoothedValue` for continuously changed parameters. Use `juce::ScopedNoDenormals`. Read APVTS parameters through cached `std::atomic<float>*` pointers. Communicate with the UI only through lock-free structures (atomics, `juce::AbstractFifo`). Never run analysis or visualization DSP in the audio callback beyond pushing samples/data into those structures. Support 44.1–192 kHz, any block size including 1 and very large, mono and stereo, and clean handling of sample-rate and block-size changes.

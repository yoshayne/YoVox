#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

// Stable parameter IDs, ranges, and defaults for YoVox.
//
// Per CLAUDE.md ground rule #1: every audio setting is exactly one APVTS
// parameter here. Quick Mode controls later milestones add are either a view
// of one of these parameters, or one of the five macro parameters from
// SPEC_DSP.md Section 2 (declared below).
//
// Parameter IDs are stable once shipped (see SPEC_DSP.md Section intro): do
// not rename or remove an ID below without bumping stateVersion and writing
// migration code in PluginProcessor.
namespace Params
{
    // --- Global (SPEC_DSP.md 1.1) -------------------------------------------
    static const juce::String inTrim  { "inTrim" };
    static const juce::String outGain { "outGain" };
    static const juce::String bypass  { "bypass" };
    static const juce::String mix     { "mix" };

    constexpr float inTrimMinDb  = -24.0f;
    constexpr float inTrimMaxDb  =  24.0f;

    // Auto Level (added after M12c, Shayne 2026-12-18): right after Input
    // Trim, slowly lifts a quietly recorded vocal to the level the presets
    // were tuned on. It only ever adds gain (up to autoLevelMaxBoostDb), only
    // moves while the voice is present and holds still in the gaps, so the
    // noise between phrases is not pulled up (the gate then turns it down).
    // Target: the singing level of the recording the presets were tuned on.
    static const juce::String inputAutoLevel { "inputAutoLevel" };
    // Singing level (short-term RMS power average while singing). Shayne's
    // reference take, on which the presets were tuned, sings at -19.5 dB
    // (10 s stretches from -18.8 to -21.1); the target sits 1 dB below it,
    // so a take at that level is left alone (docs/DSP_NOTES.md).
    constexpr float autoLevelTargetDb = -20.5f;
    constexpr float autoLevelMaxBoostDb = 18.0f;
    constexpr float outGainMinDb = -24.0f;
    constexpr float outGainMaxDb =  12.0f;
    constexpr float mixDefaultPercent = 100.0f; // fully wet by default

    // latencyMode (SPEC_DSP.md 1.2, 5): exactly two fixed total-latency
    // configurations. Buffers that depend on it are always sized for the
    // larger (High-Quality) one in prepare(), so switching modes live never
    // needs to allocate (SPEC_DSP.md Section 7) - see PitchCorrector.
    enum class LatencyMode { Low = 0, HighQuality = 1 };
    static const juce::String latencyMode { "latencyMode" };
    static const juce::StringArray latencyModeChoices { "Low", "High-Quality" };
    constexpr int latencyModeDefaultIndex = static_cast<int> (LatencyMode::Low);

    // uiMode (Quick/Studio) is presentation state saved with the project, NOT
    // an audio parameter (SPEC_DSP.md 1.1) - it must never affect processBlock
    // (CLAUDE.md ground rule 5: mode switch is bit-identical). So it isn't an
    // APVTS RangedAudioParameter at all; it's a plain property stored directly
    // on apvts.state, which getStateInformation/setStateInformation already
    // serialise as part of the same ValueTree - see PluginProcessor's
    // isStudioMode()/setStudioMode(). Quick is the default (SPEC_UI.md 2).
    static const juce::Identifier uiModeProperty { "uiMode" };
    constexpr bool defaultIsStudioMode = false;

    // --- Module bypass flags (SPEC_DSP.md 1, footer) ------------------------
    // One per chain-strip module (CLAUDE.md Section 1's signal chain order).
    // The modules themselves don't exist yet - these flags back the chain
    // strip's per-tab bypass toggle now, ahead of each module's own milestone,
    // so the strip (and its saved/automated state) is real from M2 on instead
    // of being rebuilt later.
    // Cleanup (M8) is first in the chain, so it is first here; its
    // parameter is still added at the END of the layout (see
    // createParameterLayout) so existing parameters keep their positions.
    // Width (M9) sits between Saturate and Space in the chain; its parameter
    // is also added at the end, for the same reason.
    // FX (M11) sits between Width and Space; its parameters are added at the
    // end too.
    enum class ModuleSlot { Cleanup, Pitch, Tone, Comp, DeEss, Saturate, Width, Fx, Space, count };
    constexpr int numModuleSlots = static_cast<int> (ModuleSlot::count);

    static const std::array<juce::String, numModuleSlots> moduleOnParamIds {
        juce::String ("cleanupOn"), juce::String ("pitchOn"), juce::String ("toneOn"), juce::String ("compOn"),
        juce::String ("deEssOn"), juce::String ("saturateOn"), juce::String ("widthOn"), juce::String ("fxOn"), juce::String ("spaceOn")
    };

    static const std::array<juce::String, numModuleSlots> moduleDisplayNames {
        juce::String ("Cleanup"), juce::String ("Pitch"), juce::String ("Tone"), juce::String ("Comp"),
        juce::String ("De-Ess"), juce::String ("Saturate"), juce::String ("Width"), juce::String ("FX"), juce::String ("Space")
    };

    // What to show in the module's work area until its real milestone lands.
    // Every module has a real view since M7, so these entries are never
    // shown; they're kept only so the array stays indexed by ModuleSlot.
    static const std::array<juce::String, numModuleSlots> moduleComingInMilestone {
        juce::String ("M8"), juce::String ("M4"), juce::String ("M6a"), juce::String ("M6c"),
        juce::String ("M6d"), juce::String ("M7"), juce::String ("M9"), juce::String ("M11"), juce::String ("M7")
    };

    inline const juce::String& moduleOnParamId (ModuleSlot slot)
    {
        return moduleOnParamIds[static_cast<size_t> (slot)];
    }

    // --- The five macro parameters (SPEC_DSP.md 2) ---------------------------
    static const juce::String macroCleanHype        { "macroCleanHype" };
    static const juce::String macroNaturalHardTune  { "macroNaturalHardTune" };
    static const juce::String macroDryWetSpace      { "macroDryWetSpace" };
    static const juce::String quickCompIntensity    { "quickCompIntensity" };
    static const juce::String quickDeEssIntensity   { "quickDeEssIntensity" };

    constexpr float macroMin = 0.0f;
    constexpr float macroMax = 100.0f;
    constexpr float macroNeutral = 50.0f; // Easy macros: exact user values at 50%

    constexpr float macroCleanHypeDefault       = 50.0f;
    constexpr float macroNaturalHardTuneDefault = 50.0f;
    constexpr float macroDryWetSpaceDefault     = 50.0f;
    // Compression and De-Ess (Sibilance): 100% = full Studio settings, the
    // neutral. Both start at 50% (Shayne, 2026-12-18: the de-esser took too
    // much brightness out and both started too strong; Compression was 65%,
    // De-Ess 100% after M10 and 40% before).
    constexpr float macroIntensityNeutral       = 100.0f;
    constexpr float quickCompIntensityDefault   = 50.0f;
    constexpr float quickDeEssIntensityDefault  = 50.0f;

    // --- Macro mapping constants (SPEC_DSP.md 3-4) ---------------------------
    // Named here, not buried in MacroEngine.cpp, so they can be tuned by ear
    // in M7-M11 without touching DSP code (SPEC_DSP.md 2).
    namespace MacroMapping
    {
        // Clean (0%) <-> Hype (100%), linear from neutral 50% to each end.
        constexpr float compThreshAt0Db   =  4.0f,  compThreshAt100Db   = -6.0f;
        constexpr float compRatioAt0      = -1.0f,  compRatioAt100      =  1.5f;
        constexpr float eqB4GainAt0Db     = -1.0f,  eqB4GainAt100Db     =  2.0f; // presence
        constexpr float eqB5GainAt0Db     = -2.0f,  eqB5GainAt100Db     =  3.0f; // air
        constexpr float satDriveAt0Pts    = -10.0f, satDriveAt100Pts    = 20.0f;
        constexpr float dsThreshAt0Db     =  2.0f,  dsThreshAt100Db     = -3.0f;

        // Sibilance (quickDeEssIntensity): below 100% the threshold also rises,
        // by up to this much at 0%, so turning the knob down makes the
        // de-esser both cut less and catch fewer, louder "s" sounds.
        constexpr float dsThreshRiseAtZeroIntensityDb = 10.0f;

        // Natural (0%) <-> Hard-Tune (100%), linear from neutral 50% to each end.
        constexpr float retuneSpeedAt0Ms  =  60.0f, retuneSpeedAt100Ms  = -30.0f; // clamped to 0 by caller
        constexpr float amountAt0Pts      = -15.0f, amountAt100Pts      =  15.0f;
        constexpr float flexTuneAt0Pts    =  15.0f, flexTuneAt100Pts    = -20.0f;
        constexpr float humanizeAt0Pts    =  15.0f, humanizeAt100Pts    = -15.0f;

        // Dry (0%) <-> Wet Space (100%). Asymmetric: below 50% is a multiplier
        // toward fully dry, above 50% is an additive boost (SPEC_DSP.md 3).
        constexpr float revMixOffsetAt100Pts   = 25.0f;
        constexpr float dlyMixOffsetAt100Pts   = 15.0f;
        constexpr float revDecayMultiplierAt100 = 1.25f;

        // Module intensity macros (SPEC_DSP.md 4): I = value / 100, applied as
        // a straight scale. 100% = identity (full Studio settings/range).
    }

    // --- Pitch (SPEC_DSP.md 1.2) ---------------------------------------------
    // formantShift is v1.1 scope.
    static const juce::String refTuning { "refTuning" };
    static const juce::String voiceRange { "voiceRange" };

    static const juce::String key         { "key" };
    static const juce::String scale       { "scale" };
    static const juce::String retuneSpeed { "retuneSpeed" };
    static const juce::String amount      { "amount" };
    static const juce::String flexTune    { "flexTune" };
    static const juce::String humanize    { "humanize" };

    static const juce::StringArray keyChoices {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    constexpr int keyDefaultIndex = 0; // C

    // Harmonic Major and Harmonic Minor were added after M9 (Shayne's key
    // picker request). They come AFTER Custom so every older project keeps
    // its scale (the saved value is the index).
    enum class Scale { Chromatic = 0, Major = 1, Minor = 2, Dorian = 3,
                        PentatonicMajor = 4, PentatonicMinor = 5, Blues = 6, Custom = 7,
                        HarmonicMajor = 8, HarmonicMinor = 9 };
    static const juce::StringArray scaleChoices {
        "Chromatic", "Major", "Minor", "Dorian", "Pentatonic Major", "Pentatonic Minor", "Blues", "Custom",
        "Harmonic Major", "Harmonic Minor"
    };
    constexpr int numScales = 10;

    // Note names. Which spelling the UI uses (C# or Db) is presentation
    // state saved with the project (never an audio parameter); the Key
    // parameter's own choice names stay as above for hosts.
    static const juce::Identifier noteNamesFlatsProperty { "noteNamesFlats" };
    static const juce::StringArray noteNamesSharps { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const juce::StringArray noteNamesFlats  { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };

    inline juce::String noteName (int pitchClass, bool flats)
    {
        return (flats ? noteNamesFlats : noteNamesSharps)[((pitchClass % 12) + 12) % 12];
    }

    inline bool prefersFlats (const juce::ValueTree& state)
    {
        return (bool) state.getProperty (noteNamesFlatsProperty, false);
    }
    constexpr int scaleDefaultIndex = static_cast<int> (Scale::Chromatic);

    // Allowed scale-degree semitone offsets from the key's root, for every
    // scale except Custom (SPEC_DSP.md 6.2's quantiser). Custom uses the
    // noteMask below directly instead (absolute pitch classes, not
    // transposed by key - the usual meaning of a "custom note mask").
    // Indexed by Scale; the Custom entry is unused (Custom reads noteMask).
    static const std::array<std::vector<int>, numScales> scaleIntervals { {
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, // Chromatic
        { 0, 2, 4, 5, 7, 9, 11 },                 // Major
        { 0, 2, 3, 5, 7, 8, 10 },                 // Minor (natural)
        { 0, 2, 3, 5, 7, 9, 10 },                 // Dorian
        { 0, 2, 4, 7, 9 },                        // Pentatonic Major
        { 0, 3, 5, 7, 10 },                       // Pentatonic Minor
        { 0, 3, 5, 6, 7, 10 },                    // Blues (minor blues)
        {},                                       // Custom: uses the note mask
        { 0, 2, 4, 5, 7, 8, 11 },                 // Harmonic Major (major with a flat 6th)
        { 0, 2, 3, 5, 7, 8, 11 }                  // Harmonic Minor (minor with a raised 7th)
    } };

    constexpr int numNoteMaskSlots = 12;
    static const std::array<juce::String, numNoteMaskSlots> noteMaskParamIds {
        juce::String ("noteMask0"), juce::String ("noteMask1"), juce::String ("noteMask2"), juce::String ("noteMask3"),
        juce::String ("noteMask4"), juce::String ("noteMask5"), juce::String ("noteMask6"), juce::String ("noteMask7"),
        juce::String ("noteMask8"), juce::String ("noteMask9"), juce::String ("noteMask10"), juce::String ("noteMask11")
    };

    constexpr float retuneSpeedMinMs     = 0.0f;
    constexpr float retuneSpeedMaxMs     = 400.0f;
    constexpr float retuneSpeedDefaultMs = 20.0f;
    constexpr float retuneSpeedKnobCentreMs = 50.0f; // value at the knob's half-way point

    constexpr float amountDefaultPercent = 100.0f;
    constexpr float flexTuneDefault = 0.0f;  // 0 = flatten everything; 100 = keep all vibrato/slides
    constexpr float humanizeDefault = 0.0f;  // 0 = same retune throughout; 100 = loosest on long notes

    // Given a fractional MIDI note's pitch class, is it allowed under the
    // current key/scale/mask? Shared by PitchCorrector and its tests so the
    // quantiser's rules live in exactly one place.
    inline bool isPitchClassAllowed (int pitchClass, int keyIndex, int scaleIndex, const std::array<bool, 12>& noteMask)
    {
        pitchClass = ((pitchClass % 12) + 12) % 12;

        if (scaleIndex == static_cast<int> (Scale::Custom))
            return noteMask[static_cast<size_t> (pitchClass)];

        const auto& intervals = scaleIntervals[static_cast<size_t> (juce::jlimit (0, numScales - 1, scaleIndex))];
        const int degreeFromKey = ((pitchClass - keyIndex) % 12 + 12) % 12;
        return std::find (intervals.begin(), intervals.end(), degreeFromKey) != intervals.end();
    }

    constexpr float refTuningMinHz     = 415.0f;
    constexpr float refTuningMaxHz     = 466.0f;
    constexpr float refTuningDefaultHz = 440.0f;

    // Indices match the AudioParameterChoice order added in createParameterLayout().
    enum class VoiceRange { Low = 0, Normal = 1, High = 2 };
    static const juce::StringArray voiceRangeChoices { "Low", "Normal", "High" };
    constexpr int voiceRangeDefaultIndex = static_cast<int> (VoiceRange::Normal);

    // Starting bounds (SPEC_DSP.md 6.1) the pitch detector searches within.
    struct VoiceRangeBoundsHz { float minHz; float maxHz; };
    static const std::array<VoiceRangeBoundsHz, 3> voiceRangeBoundsHz {
        VoiceRangeBoundsHz { 60.0f, 400.0f },   // Low
        VoiceRangeBoundsHz { 80.0f, 800.0f },   // Normal
        VoiceRangeBoundsHz { 150.0f, 1200.0f }  // High
    };

    inline VoiceRangeBoundsHz voiceRangeBoundsForIndex (int index)
    {
        return voiceRangeBoundsHz[static_cast<size_t> (juce::jlimit (0, 2, index))];
    }

    // --- Tone EQ (SPEC_DSP.md 1.3, 6.4; CLAUDE.md ground rule 4) -----------
    // High-pass, low-pass and five bands (Bell / Low Shelf / High Shelf).
    // Quick's five sliders are views of eqB1Gain..eqB5Gain (SPEC_UI.md 2.1).
    // Band 4 (Presence) was Studio-only until Shayne asked for it in Quick
    // after M11.
    static const juce::String eqHpOn    { "eqHpOn" };
    static const juce::String eqHpFreq  { "eqHpFreq" };
    static const juce::String eqHpSlope { "eqHpSlope" };
    static const juce::String eqLpOn    { "eqLpOn" };
    static const juce::String eqLpFreq  { "eqLpFreq" };
    static const juce::String eqLpSlope { "eqLpSlope" };

    static const juce::StringArray eqSlopeChoices { "12 dB/oct", "24 dB/oct" };
    enum class EqSlope { Db12 = 0, Db24 = 1 };

    enum class EqBandType { Bell = 0, LowShelf = 1, HighShelf = 2 };
    static const juce::StringArray eqBandTypeChoices { "Bell", "Low Shelf", "High Shelf" };

    constexpr int numEqBands = 5;

    // IDs are eqB{n}On / Type / Freq / Gain / Q for n = 1..5 (SPEC_DSP.md 1.3).
    inline juce::String eqBandParamId (int bandIndex, const char* suffix)
    {
        return "eqB" + juce::String (bandIndex + 1) + suffix;
    }

    struct EqBandDefaults { EqBandType type; float freqHz; float q; };
    static const std::array<EqBandDefaults, numEqBands> eqBandDefaults {
        EqBandDefaults { EqBandType::LowShelf,  120.0f,   0.707f },
        EqBandDefaults { EqBandType::Bell,      350.0f,   1.0f   },
        EqBandDefaults { EqBandType::Bell,      2500.0f,  1.0f   },
        EqBandDefaults { EqBandType::Bell,      5500.0f,  1.0f   },
        EqBandDefaults { EqBandType::HighShelf, 10000.0f, 0.707f }
    };

    constexpr float eqHpMinHz = 20.0f,   eqHpMaxHz = 300.0f,   eqHpDefaultHz = 80.0f;
    constexpr float eqLpMinHz = 2000.0f, eqLpMaxHz = 20000.0f, eqLpDefaultHz = 18000.0f;
    constexpr float eqBandMinHz = 20.0f, eqBandMaxHz = 20000.0f; // the graph's whole axis

    // Hard frequency borders per band (Shayne's "Option A", 2026-12-16;
    // SPEC_UI.md 2.1). Each band can only move inside its own zone, so a
    // Quick slider always works on the part of the sound its label names.
    // The zones overlap, so neighbouring bands can still meet. A saved
    // project with a band outside its zone is clamped into it on load.
    struct EqBandZone { float minHz; float maxHz; };
    static const std::array<EqBandZone, 5> eqBandZones {
        EqBandZone { 20.0f,   400.0f },    // Band 1: Low
        EqBandZone { 150.0f,  2000.0f },   // Band 2: Low Mid
        EqBandZone { 800.0f,  8000.0f },   // Band 3: High Mid
        EqBandZone { 2000.0f, 12000.0f },  // Band 4: Presence
        EqBandZone { 5000.0f, 20000.0f }   // Band 5: Air
    };
    static const juce::StringArray eqBandZoneNames { "Low", "Low Mid", "High Mid", "Presence", "Air" };
    // ±18 dB per band (was ±12 until Shayne asked for a more sensitive EQ
    // after M10). Saved projects store the dB value, so they sound the same.
    constexpr float eqGainRangeDb = 18.0f;
    constexpr float eqQMin = 0.3f, eqQMax = 10.0f;

    // Quick Tone sliders (SPEC_UI.md 2.1): which band each one is a view of.
    constexpr int numQuickToneSliders = 5;
    static const std::array<int, numQuickToneSliders> quickToneBands { 0, 1, 2, 3, 4 };
    static const juce::StringArray quickToneNames { "Low", "Low Mid", "High Mid", "Presence", "Air" };

    // EQ display state saved with the project (SPEC_DSP.md 1.3). Like uiMode
    // these are plain apvts.state properties, never audio parameters.
    static const juce::Identifier eqAnalyzerOnProperty     { "eqAnalyzerOn" };
    static const juce::Identifier eqAnalyzerSourceProperty { "eqAnalyzerSource" }; // 0 = Pre, 1 = Post
    static const juce::Identifier eqDisplayRangeProperty   { "eqDisplayRange" };   // 12, 18 or 24 dB

    // --- Compressor (SPEC_DSP.md 1.4, 4, 6.5) ---------------------------------
    static const juce::String compThresh      { "compThresh" };
    static const juce::String compRatio       { "compRatio" };
    static const juce::String compAttack      { "compAttack" };
    static const juce::String compRelease     { "compRelease" };
    static const juce::String compAutoRelease { "compAutoRelease" };
    static const juce::String compKnee        { "compKnee" };
    static const juce::String compMakeup      { "compMakeup" };
    static const juce::String compMix         { "compMix" };
    static const juce::String scHPF           { "scHPF" };

    // Defaults are a good general vocal compressor (SPEC_DSP.md 4), so Quick
    // mode sounds right with no Studio edits.
    constexpr float compThreshMinDb = -60.0f, compThreshMaxDb = 0.0f,  compThreshDefaultDb = -18.0f;
    constexpr float compRatioMin = 1.0f,      compRatioMax = 20.0f,    compRatioDefault = 4.0f;
    constexpr float compAttackMinMs = 0.1f,   compAttackMaxMs = 100.0f, compAttackDefaultMs = 10.0f;
    constexpr float compReleaseMinMs = 10.0f, compReleaseMaxMs = 1000.0f, compReleaseDefaultMs = 80.0f;
    constexpr float compKneeMaxDb = 12.0f,    compKneeDefaultDb = 6.0f;
    constexpr float compMakeupMaxDb = 24.0f,  compMakeupDefaultDb = 3.0f;

    // Auto Makeup (added after M12c, Shayne 2026-12-18): adds back the
    // reduction the compressor's curve gives at a loud sung note, so more
    // compression (Threshold, Ratio or the Compression knob) always sounds
    // fuller and louder, never quieter. Worked out from the settings, not
    // measured over time, so it never pumps. Added at the Output stage, so
    // Saturate and the rest get the level they were tuned on. The Makeup
    // knob still adds on top, inside the compressor.
    static const juce::String compAutoMakeup { "compAutoMakeup" };
    // A loud sung note at the compressor's detector: 3.5 dB above the
    // reference take's singing level. On that take, Auto Makeup then matches
    // the compressor's average reduction while singing (Silk Pop: 3.4 dB).
    constexpr float compAutoMakeupReferenceDb = -16.0f;
    constexpr float scHpfMinHz = 20.0f,       scHpfMaxHz = 300.0f,     scHpfDefaultHz = 80.0f;

    // Compressor styles (M11 character pack; SPEC_DSP.md 6.5.1). Each style
    // changes how the compressor reacts and the colour it adds, on top of the
    // user's Studio values. Clean is the original M6 compressor, unchanged.
    // Stored as an index: new styles are only ever added at the end.
    static const juce::String compStyle { "compStyle" };
    enum class CompStyle { Clean = 0, OptoFet, Dense, Smooth, Fet, VcaFet, VocalBus, TubeFet };
    static const juce::StringArray compStyleChoices { "Clean", "Opto + FET", "Dense", "Smooth", "FET", "VCA + FET", "Vocal Bus", "Tube + FET" };
    constexpr int numCompStyles = 8;
// One line per style, for the menus' tooltips and the Quick description (our own words).
static const juce::StringArray compStyleDescriptions {
    "Transparent: exactly your settings, no added colour.",
    "Smooth levelling that remembers how hard it has worked, plus a fast catcher for peaks. Stays detailed even when working hard.",
    "Very smooth and dense: thickens the voice without weighing it down. Ignores the low end.",
    "Smooth with body and power, and keeps sharp consonants and peaks in check.",
    "Fast, punchy and colourful: firm control and presence.",
    "Fast and reactive with extra punch: pushes the vocal to the front.",
    "Gentle glue for stacks and backing vocals: slower attack, gentle ratio, automatic release.",
    "Full-bodied and warm, with punch on the peaks." };

    // --- De-esser (SPEC_DSP.md 1.5, 4, 6.6) -----------------------------------
    static const juce::String dsThresh { "dsThresh" };
    static const juce::String dsFreq   { "dsFreq" };
    static const juce::String dsRange  { "dsRange" };
    static const juce::String dsMode   { "dsMode" };

    enum class DeEssMode { Wideband = 0, Split = 1 };
    static const juce::StringArray deEssModeChoices { "Wideband", "Split" };

    constexpr float dsThreshMinDb = -60.0f, dsThreshMaxDb = 0.0f, dsThreshDefaultDb = -40.0f; // was -30 (after M10)
    constexpr float dsFreqMinHz = 3000.0f,  dsFreqMaxHz = 10000.0f, dsFreqDefaultHz = 6500.0f;
    // Range is capped at 12 dB so even at full intensity a de-essed "s"
    // never turns into a lisp (SPEC_DSP.md 6.6).
    constexpr float dsRangeMaxDb = 12.0f,   dsRangeDefaultDb = 12.0f; // was 8 (after M10)

    // --- Saturation (SPEC_DSP.md 1.6, 6.7) -----------------------------------
    static const juce::String satDrive { "satDrive" };
    static const juce::String satType  { "satType" };
    static const juce::String satTone  { "satTone" };
    static const juce::String satMix   { "satMix" };
    static const juce::String satExcite { "satExcite" };   // Exciter amount (added after M8)

    // Grit, Rich Tube and Warm Tape were added in M11 (at the end, so saved
    // projects keep their type).
    enum class SatType { Tape = 0, Tube = 1, SoftClip = 2, Grit = 3, RichTube = 4, WarmTape = 5 };
    static const juce::StringArray satTypeChoices { "Tape", "Tube", "Soft Clip", "Grit", "Rich Tube", "Warm Tape" };
    constexpr int numSatTypes = 6;
    static const juce::StringArray satTypeDescriptions {
        "Tape: smooth, the lows saturate a little more, a gentle top roll-off.",
        "Tube: asymmetric, adds even harmonics.",
        "Soft Clip: firmer, flattens out completely at full level.",
        "Grit: analog-style grit. The mids drive harder into a firmer, lopsided curve; edgy and forward.",
        "Rich Tube: two tube stages; dense, rich even and odd harmonics.",
        "Warm Tape: heavier tape; fat low end, a soft low bump and a rounder, darker top." };

    constexpr float satDriveDefault = 5.0f;     // 0..100 points
    constexpr float satDriveMaxDb = 24.0f;      // drive 100 = +24 dB into the shaper
    constexpr float satDriveFadeInPts = 10.0f;  // the first 10 points fade the effect in from clean
    constexpr float satToneDefault = 50.0f;     // 0 = darker, 50 = flat, 100 = brighter
    constexpr float satToneMaxDb = 6.0f;        // tone shelf range at the ends
    constexpr float satToneShelfHz = 3000.0f;
    constexpr float satMixDefault = 100.0f;
    // Exciter (its own Excite knob in Saturate; see dsp/Exciter.h). Rebuilt
    // after M12c at Shayne's request (2026-12-18): the old even-curve exciter
    // only woke up on loud peaks. The new one takes the satExciterHz to
    // satExciterTopHz part of the voice, follows its level so the overtones
    // stay in the same proportion on quiet and loud words, and adds exact
    // 2nd (air) and 3rd (presence) overtones with no copy of the band itself.
    // Excite 0..100 scales both; the 3rd joins in from satExcite3rdFromPts.
    // A voice's top band holds many partials at once, so it reaches the
    // overtone curves less fully than a pure tone: the weights are set by
    // measuring on a real vocal (DSP_NOTES), not on a tone.
    // Default 0 = off (bit-exact).
    constexpr float satExciteDefault = 0.0f;
    constexpr float satExciterHz = 3000.0f;        // focus band, low edge (and the output high-pass)
    constexpr float satExciterTopHz = 9000.0f;     // focus band, high edge
    constexpr float satExcite2ndAt100 = 0.90f;     // 2nd overtone, relative to the band's peak level, at Excite 100
    constexpr float satExcite3rdAt100 = 0.45f;     // 3rd overtone, relative to the band's peak level, at Excite 100
    constexpr float satExcite2ndCurve = 0.60f;     // 2nd weight = (Excite/100)^0.6, so low settings already lift
    constexpr float satExcite3rdFromPts = 30.0f;   // the 3rd fades in from 30 to 100
    constexpr float satExciteFloorDb = -70.0f;     // band levels well below this are left alone (hiss)
    constexpr float satExciteReleaseMs = 20.0f;    // level follower release
    constexpr int satOversamplingOrder = 2;     // 2^2 = 4x oversampling (fixed in v1)

    // --- Space: reverb, delay, ducking (SPEC_DSP.md 1.7, 6.8) ----------------
    static const juce::String revSize     { "revSize" };
    static const juce::String revDecay    { "revDecay" };
    static const juce::String revPreDelay { "revPreDelay" };
    static const juce::String revDamp     { "revDamp" };
    static const juce::String revMix      { "revMix" };

    static const juce::String dlyTime     { "dlyTime" };
    static const juce::String dlySync     { "dlySync" };
    static const juce::String dlyNote     { "dlyNote" };
    static const juce::String dlyFeedback { "dlyFeedback" };
    static const juce::String dlyFilter   { "dlyFilter" };
    static const juce::String dlyMix      { "dlyMix" };
    static const juce::String dlyPingPong { "dlyPingPong" };

    static const juce::String revDuck     { "revDuck" };
    static const juce::String revType     { "revType" };      // M11

    // --- FX (M11; SPEC_DSP.md 1.11, 6.13) -------------------------------------
    static const juce::String fxType   { "fxType" };
    static const juce::String fxAmount { "fxAmount" };
    static const juce::String fxSpeed  { "fxSpeed" };
    static const juce::String fxTone   { "fxTone" };
    static const juce::String fxMix    { "fxMix" };

    enum class FxType { Chorus = 0, Phaser, Telephone, Tape, Amp, Motion, Unison };
    static const juce::StringArray fxTypeChoices { "Chorus", "Phaser", "Telephone", "Tape", "Amp", "Motion", "Unison" };
    constexpr int numFxTypes = 7;
    static const juce::StringArray fxTypeDescriptions {
        "Chorus: three gently moving copies around the voice for a lush, shimmering widening.",
        "Phaser: a sweeping notch filter, left and right moving apart.",
        "Telephone: a narrow, slightly driven lo-fi band, like a voice on a phone line.",
        "Tape: wow and flutter, soft saturation and a rolled-off top, like an old tape machine.",
        "Amp: a driven guitar-amp style tone with a speaker-cabinet voicing.",
        "Motion: the voice drifts gently across the stereo field while a soft filter sweeps.",
        "Unison: four detuned copies spread across the stereo field, like a section singing along." };
    constexpr float fxAmountDefault = 50.0f;
    constexpr float fxSpeedDefault = 50.0f;   // 50 = the effect's natural speed
    constexpr float fxToneDefault = 50.0f;    // 50 = neutral
    constexpr float fxMixDefault = 0.0f;      // like Double: nothing until you turn it up
    constexpr float fxToneMaxDb = 8.0f;

    // Reverb types (M11). Room is the original M7 reverb.
    enum class ReverbType { Room = 0, LargeRoom, Hall, DarkHall, Plate, Digital, Ambience, Massive };
    static const juce::StringArray revTypeChoices { "Room", "Large Room", "Hall", "Dark Hall", "Plate", "Digital", "Ambience", "Massive" };
    constexpr int numReverbTypes = 8;
    static const juce::StringArray revTypeDescriptions {
        "Room: the original YoVox room, natural and even.",
        "Large Room: a bigger room with a longer, open tail.",
        "Hall: a big, smooth concert-hall tail.",
        "Dark Hall: a big hall with a soft, darker top.",
        "Plate: dense and bright, builds fast; a classic vocal sheen with a light low end.",
        "Digital: clean and crisp, no movement in the tail.",
        "Ambience: a short sense of space without an obvious tail.",
        "Massive: huge and long, with a slow, wide movement." };
    static const juce::String dlyDuck     { "dlyDuck" };
    static const juce::String duckRelease { "duckRelease" };

    constexpr float revSizeDefault = 50.0f;
    constexpr float revDecayMinS = 0.3f, revDecayMaxS = 10.0f, revDecayDefaultS = 1.8f;
    constexpr float revPreDelayMaxMs = 250.0f, revPreDelayDefaultMs = 20.0f;
    constexpr float revDampDefault = 50.0f;
    constexpr float revMixDefault = 15.0f;

    constexpr float dlyTimeMinMs = 1.0f, dlyTimeMaxMs = 2000.0f, dlyTimeDefaultMs = 250.0f;
    constexpr float dlySyncedMaxMs = 4000.0f;   // a synced note at a slow tempo may be longer than dlyTimeMaxMs
    constexpr float dlyFeedbackMax = 95.0f, dlyFeedbackDefault = 25.0f; // never 100%: no runaway feedback
    constexpr float dlyFilterMinHz = 1000.0f, dlyFilterMaxHz = 20000.0f, dlyFilterDefaultHz = 5000.0f;
    constexpr float dlyFeedbackHighPassHz = 100.0f; // fixed low cut on the echoes (keeps repeats from getting muddy)
    constexpr float dlyMixDefault = 10.0f;

    // Tempo-synced note values, in beats (quarter notes). T = triplet, D = dotted.
    static const juce::StringArray dlyNoteChoices {
        "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/1"
    };
    static const std::array<double, 12> dlyNoteBeats {
        0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 4.0
    };
    constexpr int dlyNoteDefaultIndex = 8; // 1/4
    constexpr double defaultBpm = 120.0;   // used when the host gives no tempo

    // Ducking (added to M7 on 2026-12-16): the effects drop while the vocal
    // is present and come back between phrases. The amount is how far they
    // drop (100% = silent while singing). "Present" is judged from the
    // Space module's input level: fully ducked at duckFullDb and above,
    // not ducked at duckFullDb - duckKneeDb and below.
    constexpr float revDuckDefault = 30.0f;
    constexpr float dlyDuckDefault = 50.0f;
    constexpr float duckReleaseMinMs = 50.0f, duckReleaseMaxMs = 2000.0f, duckReleaseDefaultMs = 400.0f;
    constexpr float duckAttackMs = 8.0f;
    constexpr float duckFullDb = -34.0f;
    constexpr float duckKneeDb = 12.0f;

    // Which effect the Quick Space knobs edit (0 = Reverb, 1 = Delay).
    // Presentation state saved with the project, never an audio parameter.
    static const juce::Identifier spaceQuickSideProperty { "spaceQuickSide" };

    // --- Vocal Cleanup (M8; SPEC_DSP.md 1.8, 6.10) ---------------------------
    // First in the chain. Every amount defaults to 0, so a new instance (and
    // an older project reopened in M8) sounds exactly as before until you
    // turn something up; each amount at 0 is bit-exact.
    static const juce::String gateThresh        { "gateThresh" };
    static const juce::String gateRange         { "gateRange" };
    static const juce::String gateRelease       { "gateRelease" };
    static const juce::String plosiveAmount     { "plosiveAmount" };
    static const juce::String plosiveFreq       { "plosiveFreq" };
    static const juce::String breathAmount      { "breathAmount" };
    static const juce::String breathSensitivity { "breathSensitivity" };

    constexpr float gateThreshMinDb = -80.0f, gateThreshMaxDb = -20.0f, gateThreshDefaultDb = -50.0f;
    constexpr float gateRangeMaxDb = 40.0f, gateRangeDefaultDb = 0.0f;          // 0 = gate off
    constexpr float gateReleaseMinMs = 20.0f, gateReleaseMaxMs = 1000.0f, gateReleaseDefaultMs = 150.0f;
    constexpr float gateHysteresisDb = 6.0f;  // closes this far below the threshold (no chatter)
    constexpr float gateHoldMs = 40.0f;       // stays open this long after the level drops
    constexpr float gateAttackMs = 1.0f;      // how fast it opens

    constexpr float plosiveAmountDefault = 0.0f;                                 // 0..100 %, 0 = off
    constexpr float plosiveFreqMinHz = 80.0f, plosiveFreqMaxHz = 250.0f, plosiveFreqDefaultHz = 150.0f;
    constexpr float plosiveJumpDb = 6.0f;     // the thump band must jump this far above its recent average...
    constexpr float plosiveRatioDb = 6.0f;    // ...and sit this far above the rest of the voice, beyond its usual balance
    constexpr float plosiveMaxReductionDb = 24.0f;

    constexpr float breathAmountMaxDb = 24.0f, breathAmountDefaultDb = 0.0f;   // 0 = off
    constexpr float breathSensitivityDefault = 50.0f;
    // A breath is unvoiced and at least this far below the recent singing
    // level: 32 dB at sensitivity 0%, 12 dB at 100% (22 dB at the default).
    constexpr float breathBelowVocalAt0Db = 32.0f, breathBelowVocalAt100Db = 12.0f;

    // --- Vocal Width (M9; SPEC_DSP.md 1.9, 6.11) -------------------------------
    // After Saturate, before Space. Two doubled copies of the voice, each a
    // little later and detuned by a few cents (one up, one down), placed
    // between the centre (Width 0) and hard left/right (Width 100). The lead
    // itself stays as it is. Double 0 (the default) adds nothing: bit-exact.
    static const juce::String dblAmount    { "dblAmount" };
    static const juce::String dblDetune    { "dblDetune" };
    static const juce::String dblDelay     { "dblDelay" };
    static const juce::String stereoSpread { "stereoSpread" };

    constexpr float dblAmountDefault = 0.0f;       // 0..100 %; 100 = each copy as loud as the lead
    constexpr float dblDetuneMaxCents = 25.0f, dblDetuneDefaultCents = 8.0f;
    constexpr float dblDelayMinMs = 12.0f, dblDelayMaxMs = 40.0f, dblDelayDefaultMs = 20.0f; // average offset of the first copy
    constexpr float stereoSpreadDefault = 100.0f;  // 0 = copies in the centre, 100 = hard left/right
    // The second copy is this much later than the first, so the two never line up.
    constexpr float dblSecondDelayRatio = 1.37f;
    // The pitch shifter's window: its two crossfading read heads sweep from
    // half this much before to half after the copy's average offset.
    constexpr float dblShifterWindowMs = 20.0f;
    // A slow wander of each copy's timing (+/- this much), so the doubles
    // breathe like a second take instead of sitting at a fixed offset.
    constexpr float dblWanderMs = 0.6f;
    constexpr float dblWanderHzLeft = 0.13f, dblWanderHzRight = 0.21f;

    // --- Dynamic EQ bands (M10; SPEC_DSP.md 1.10, 6.12) -----------------------
    // Each Tone band can become dynamic: its gain then moves with the level in
    // its own frequency region. Below the threshold the band is exactly its
    // set gain; above it the gain moves by up to Range (negative = cut,
    // positive = boost) at a fixed 4:1 slope with a 6 dB soft knee, the same
    // curve as the de-esser. IDs are eqB{n}Dyn / DynThresh / DynRange /
    // DynAttack / DynRelease. Dynamic off (the default) is the static M6 band.
    constexpr float eqDynThreshMinDb = -60.0f, eqDynThreshMaxDb = 0.0f, eqDynThreshDefaultDb = -24.0f;
    constexpr float eqDynRangeMaxDb = 18.0f, eqDynRangeDefaultDb = -6.0f;
    constexpr float eqDynAttackMinMs = 0.5f, eqDynAttackMaxMs = 200.0f, eqDynAttackDefaultMs = 10.0f;
    constexpr float eqDynReleaseMinMs = 10.0f, eqDynReleaseMaxMs = 2000.0f, eqDynReleaseDefaultMs = 150.0f;
    constexpr float eqDynRatio = 4.0f, eqDynKneeDb = 6.0f;
    // Bell detectors use the band's own Q (kept within these limits); shelf
    // detectors listen to a fixed one-octave-wide region at the shelf frequency.
    constexpr float eqDynDetectorQMin = 0.5f, eqDynDetectorQMax = 6.0f, eqDynShelfDetectorQ = 1.4f;
    // The band's total gain (set gain + dynamic change) is kept within this.
    constexpr float eqDynTotalGainLimitDb = 36.0f;

    // --- Output safety limiter (SPEC_DSP.md 1.1, 6.9) -------------------------
    static const juce::String limiterOn { "limiterOn" };
    constexpr float limiterCeilingDb = -0.3f;
    constexpr double limiterLookaheadSeconds = 0.001; // 1 ms, counted in the constant latency
    constexpr double limiterReleaseSeconds = 0.05;

    // The XML state's stateVersion attribute (CLAUDE.md Section 2, SPEC_DSP.md
    // 1.1). Bump this and write migration code in PluginProcessor if the saved
    // state's structure ever needs to change.
    constexpr int currentStateVersion = 1;

    inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

        auto addDbFloat = [&params] (const juce::String& id, const juce::String& name,
                                      float minDb, float maxDb, float defaultDb)
        {
            params.push_back (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, currentStateVersion },
                name,
                juce::NormalisableRange<float> (minDb, maxDb, 0.01f),
                defaultDb,
                juce::AudioParameterFloatAttributes()
                    .withLabel ("dB")
                    .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })));
        };

        auto addPercentFloat = [&params] (const juce::String& id, const juce::String& name, float defaultValue)
        {
            params.push_back (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, currentStateVersion },
                name,
                juce::NormalisableRange<float> (macroMin, macroMax, 0.1f),
                defaultValue,
                juce::AudioParameterFloatAttributes()
                    .withLabel ("%")
                    .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)); })));
        };

        auto addBool = [&params] (const juce::String& id, const juce::String& name, bool defaultValue)
        {
            params.push_back (std::make_unique<juce::AudioParameterBool> (
                juce::ParameterID { id, currentStateVersion }, name, defaultValue));
        };

        addDbFloat (inTrim, "Input Trim", inTrimMinDb, inTrimMaxDb, 0.0f);
        addDbFloat (outGain, "Output Gain", outGainMinDb, outGainMaxDb, 0.0f);
        addBool (bypass, "Bypass", false);
        addPercentFloat (mix, "Mix", mixDefaultPercent);

        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { latencyMode, currentStateVersion }, "Latency Mode",
            latencyModeChoices, latencyModeDefaultIndex));

        // cleanupOn, widthOn and fxOn are added at the end of the layout instead.
        for (int i = 1; i < numModuleSlots; ++i)
            if (i != static_cast<int> (ModuleSlot::Width) && i != static_cast<int> (ModuleSlot::Fx))
                addBool (moduleOnParamIds[static_cast<size_t> (i)], moduleDisplayNames[static_cast<size_t> (i)] + " On", true);

        addPercentFloat (macroCleanHype, "Clean / Hype", macroCleanHypeDefault);
        addPercentFloat (macroNaturalHardTune, "Natural / Hard-Tune", macroNaturalHardTuneDefault);
        addPercentFloat (macroDryWetSpace, "Dry / Wet Space", macroDryWetSpaceDefault);
        addPercentFloat (quickCompIntensity, "Compression Intensity", quickCompIntensityDefault);
        addPercentFloat (quickDeEssIntensity, "De-Ess Intensity", quickDeEssIntensityDefault);

        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { refTuning, currentStateVersion }, "Reference Tuning",
            juce::NormalisableRange<float> (refTuningMinHz, refTuningMaxHz, 0.1f), refTuningDefaultHz,
            juce::AudioParameterFloatAttributes()
                .withLabel ("Hz")
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })));

        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { voiceRange, currentStateVersion }, "Voice Range",
            voiceRangeChoices, voiceRangeDefaultIndex));

        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { key, currentStateVersion }, "Key", keyChoices, keyDefaultIndex));

        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { scale, currentStateVersion }, "Scale", scaleChoices, scaleDefaultIndex));

        for (int i = 0; i < numNoteMaskSlots; ++i)
            addBool (noteMaskParamIds[static_cast<size_t> (i)], "Note Mask " + juce::String (i), true);

        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { retuneSpeed, currentStateVersion }, "Retune Speed",
            // Skewed so the heavy end gets most of the knob's travel: the
            // lower half covers 0-50 ms (Shayne, 2026-12-15: "heavy without
            // having to push it to zero").
            [] { juce::NormalisableRange<float> r (retuneSpeedMinMs, retuneSpeedMaxMs, 0.1f);
                 r.setSkewForCentre (retuneSpeedKnobCentreMs);
                 return r; }(), retuneSpeedDefaultMs,
            juce::AudioParameterFloatAttributes()
                .withLabel ("ms")
                .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)); })));

        addPercentFloat (amount, "Correction Amount", amountDefaultPercent);
        addPercentFloat (flexTune, "Flex-Tune", flexTuneDefault);
        addPercentFloat (humanize, "Humanize", humanizeDefault);

        // Frequency parameters use a skewed range so the knob/graph moves
        // evenly per octave around the given centre.
        auto addHzFloat = [&params] (const juce::String& id, const juce::String& name,
                                     float minHz, float maxHz, float centreHz, float defaultHz)
        {
            juce::NormalisableRange<float> range (minHz, maxHz, 0.1f);
            range.setSkewForCentre (centreHz);
            params.push_back (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, currentStateVersion }, name, range, defaultHz,
                juce::AudioParameterFloatAttributes()
                    .withLabel ("Hz")
                    .withStringFromValueFunction ([] (float v, int)
                    {
                        return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " k" : juce::String (juce::roundToInt (v));
                    })));
        };

        auto addSkewedFloat = [&params] (const juce::String& id, const juce::String& name, float minValue, float maxValue,
                                         float centre, float defaultValue, const juce::String& label, int decimals)
        {
            juce::NormalisableRange<float> range (minValue, maxValue, 0.01f);
            range.setSkewForCentre (centre);
            params.push_back (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, currentStateVersion }, name, range, defaultValue,
                juce::AudioParameterFloatAttributes()
                    .withLabel (label)
                    .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })));
        };

        // Tone EQ
        addBool (eqHpOn, "HP On", false);
        addHzFloat (eqHpFreq, "HP Freq", eqHpMinHz, eqHpMaxHz, 80.0f, eqHpDefaultHz);
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { eqHpSlope, currentStateVersion }, "HP Slope", eqSlopeChoices, 0));
        addBool (eqLpOn, "LP On", false);
        addHzFloat (eqLpFreq, "LP Freq", eqLpMinHz, eqLpMaxHz, 7000.0f, eqLpDefaultHz);
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { eqLpSlope, currentStateVersion }, "LP Slope", eqSlopeChoices, 0));

        for (int band = 0; band < numEqBands; ++band)
        {
            const auto& d = eqBandDefaults[(size_t) band];
            const auto bandName = "Band " + juce::String (band + 1) + " ";
            addBool (eqBandParamId (band, "On"), bandName + "On", true);
            params.push_back (std::make_unique<juce::AudioParameterChoice> (
                juce::ParameterID { eqBandParamId (band, "Type"), currentStateVersion }, bandName + "Type",
                eqBandTypeChoices, static_cast<int> (d.type)));
            const auto& zone = eqBandZones[(size_t) band];
            addHzFloat (eqBandParamId (band, "Freq"), bandName + "Freq", zone.minHz, zone.maxHz,
                        std::sqrt (zone.minHz * zone.maxHz), d.freqHz);
            addDbFloat (eqBandParamId (band, "Gain"), bandName + "Gain", -eqGainRangeDb, eqGainRangeDb, 0.0f);
            addSkewedFloat (eqBandParamId (band, "Q"), bandName + "Q", eqQMin, eqQMax, 1.0f, d.q, {}, 2);
        }

        // Compressor
        addDbFloat (compThresh, "Comp Threshold", compThreshMinDb, compThreshMaxDb, compThreshDefaultDb);
        addSkewedFloat (compRatio, "Comp Ratio", compRatioMin, compRatioMax, 4.0f, compRatioDefault, ":1", 1);
        addSkewedFloat (compAttack, "Comp Attack", compAttackMinMs, compAttackMaxMs, 10.0f, compAttackDefaultMs, "ms", 1);
        addSkewedFloat (compRelease, "Comp Release", compReleaseMinMs, compReleaseMaxMs, 120.0f, compReleaseDefaultMs, "ms", 0);
        addBool (compAutoRelease, "Comp Auto Release", false);
        addDbFloat (compKnee, "Comp Knee", 0.0f, compKneeMaxDb, compKneeDefaultDb);
        addDbFloat (compMakeup, "Comp Makeup", 0.0f, compMakeupMaxDb, compMakeupDefaultDb);
        addPercentFloat (compMix, "Comp Mix", 100.0f);
        addHzFloat (scHPF, "Comp Sidechain HPF", scHpfMinHz, scHpfMaxHz, 80.0f, scHpfDefaultHz);

        // De-esser
        addDbFloat (dsThresh, "De-Ess Threshold", dsThreshMinDb, dsThreshMaxDb, dsThreshDefaultDb);
        addHzFloat (dsFreq, "De-Ess Freq", dsFreqMinHz, dsFreqMaxHz, 6000.0f, dsFreqDefaultHz);
        addDbFloat (dsRange, "De-Ess Range", 0.0f, dsRangeMaxDb, dsRangeDefaultDb);
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { dsMode, currentStateVersion }, "De-Ess Mode", deEssModeChoices,
            static_cast<int> (DeEssMode::Split)));

        // Saturation
        addPercentFloat (satDrive, "Saturate Drive", satDriveDefault);
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { satType, currentStateVersion }, "Saturate Type", satTypeChoices,
            static_cast<int> (SatType::Tape)));
        addPercentFloat (satTone, "Saturate Tone", satToneDefault);
        addPercentFloat (satMix, "Saturate Mix", satMixDefault);

        // Space: reverb
        addPercentFloat (revSize, "Reverb Size", revSizeDefault);
        addSkewedFloat (revDecay, "Reverb Decay", revDecayMinS, revDecayMaxS, 2.0f, revDecayDefaultS, "s", 2);
        addSkewedFloat (revPreDelay, "Reverb Pre-Delay", 0.0f, revPreDelayMaxMs, 40.0f, revPreDelayDefaultMs, "ms", 0);
        addPercentFloat (revDamp, "Reverb Damping", revDampDefault);
        addPercentFloat (revMix, "Reverb Mix", revMixDefault);

        // Space: delay
        addSkewedFloat (dlyTime, "Delay Time", dlyTimeMinMs, dlyTimeMaxMs, 300.0f, dlyTimeDefaultMs, "ms", 0);
        addBool (dlySync, "Delay Sync", true);
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { dlyNote, currentStateVersion }, "Delay Note", dlyNoteChoices, dlyNoteDefaultIndex));
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { dlyFeedback, currentStateVersion }, "Delay Feedback",
            juce::NormalisableRange<float> (0.0f, dlyFeedbackMax, 0.1f), dlyFeedbackDefault,
            juce::AudioParameterFloatAttributes()
                .withLabel ("%")
                .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)); })));
        addHzFloat (dlyFilter, "Delay Filter", dlyFilterMinHz, dlyFilterMaxHz, 5000.0f, dlyFilterDefaultHz);
        addPercentFloat (dlyMix, "Delay Mix", dlyMixDefault);
        addBool (dlyPingPong, "Delay Ping-Pong", false);

        // Space: ducking
        addPercentFloat (revDuck, "Reverb Duck", revDuckDefault);
        addPercentFloat (dlyDuck, "Delay Duck", dlyDuckDefault);
        addSkewedFloat (duckRelease, "Duck Release", duckReleaseMinMs, duckReleaseMaxMs, 400.0f, duckReleaseDefaultMs, "ms", 0);

        // Output safety limiter
        addBool (limiterOn, "Limiter On", true);

        // Vocal Cleanup (M8). Added last so every older parameter keeps its
        // place in the host's parameter list.
        addBool (moduleOnParamId (ModuleSlot::Cleanup), "Cleanup On", true);
        addDbFloat (gateThresh, "Gate Threshold", gateThreshMinDb, gateThreshMaxDb, gateThreshDefaultDb);
        addDbFloat (gateRange, "Gate Range", 0.0f, gateRangeMaxDb, gateRangeDefaultDb);
        addSkewedFloat (gateRelease, "Gate Release", gateReleaseMinMs, gateReleaseMaxMs, 150.0f, gateReleaseDefaultMs, "ms", 0);
        addPercentFloat (plosiveAmount, "Plosive Amount", plosiveAmountDefault);
        addHzFloat (plosiveFreq, "Plosive Freq", plosiveFreqMinHz, plosiveFreqMaxHz, 150.0f, plosiveFreqDefaultHz);
        addDbFloat (breathAmount, "Breath Reduction", 0.0f, breathAmountMaxDb, breathAmountDefaultDb);
        addPercentFloat (breathSensitivity, "Breath Sensitivity", breathSensitivityDefault);

        // Exciter (added after M8), last for the same reason.
        addPercentFloat (satExcite, "Saturate Excite", satExciteDefault);

        // Vocal Width (M9), last for the same reason.
        addBool (moduleOnParamId (ModuleSlot::Width), "Width On", true);
        addPercentFloat (dblAmount, "Double Amount", dblAmountDefault);
        addSkewedFloat (dblDetune, "Double Detune", 0.0f, dblDetuneMaxCents, 8.0f, dblDetuneDefaultCents, "cents", 1);
        addSkewedFloat (dblDelay, "Double Delay", dblDelayMinMs, dblDelayMaxMs, 20.0f, dblDelayDefaultMs, "ms", 1);
        addPercentFloat (stereoSpread, "Stereo Spread", stereoSpreadDefault);

        // Dynamic EQ (M10), added at the end so saved projects keep loading.
        for (int band = 0; band < numEqBands; ++band)
        {
            const auto bandName = "Band " + juce::String (band + 1) + " ";
            addBool (eqBandParamId (band, "Dyn"), bandName + "Dynamic", false);
            addDbFloat (eqBandParamId (band, "DynThresh"), bandName + "Dyn Threshold", eqDynThreshMinDb, eqDynThreshMaxDb, eqDynThreshDefaultDb);
            addDbFloat (eqBandParamId (band, "DynRange"), bandName + "Dyn Range", -eqDynRangeMaxDb, eqDynRangeMaxDb, eqDynRangeDefaultDb);
            addSkewedFloat (eqBandParamId (band, "DynAttack"), bandName + "Dyn Attack", eqDynAttackMinMs, eqDynAttackMaxMs, 10.0f, eqDynAttackDefaultMs, "ms", 1);
            addSkewedFloat (eqBandParamId (band, "DynRelease"), bandName + "Dyn Release", eqDynReleaseMinMs, eqDynReleaseMaxMs, 150.0f, eqDynReleaseDefaultMs, "ms", 0);
        }

        // Compressor style (M11), added at the end so saved projects keep loading.
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { compStyle, currentStateVersion }, "Comp Style", compStyleChoices, 0));

        // Reverb type (M11), at the end for the same reason.
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { revType, currentStateVersion }, "Reverb Type", revTypeChoices, 0));

        // FX module (M11), at the end for the same reason.
        addBool (moduleOnParamId (ModuleSlot::Fx), "FX On", true);
        params.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { fxType, currentStateVersion }, "FX Type", fxTypeChoices, 0));
        addPercentFloat (fxAmount, "FX Amount", fxAmountDefault);
        addPercentFloat (fxSpeed, "FX Speed", fxSpeedDefault);
        addPercentFloat (fxTone, "FX Tone", fxToneDefault);
        addPercentFloat (fxMix, "FX Mix", fxMixDefault);

        // Auto Level and Comp Auto Makeup (after M12c), at the end for the
        // same reason. Both on: a quiet take comes up to level, and more
        // compression is always louder.
        addBool (inputAutoLevel, "Auto Level", true);
        addBool (compAutoMakeup, "Comp Auto Makeup", true);

        return { params.begin(), params.end() };
    }
}

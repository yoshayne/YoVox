#pragma once

#include <algorithm>
#include <array>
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
    enum class ModuleSlot { Pitch, Tone, Comp, DeEss, Saturate, Space, count };
    constexpr int numModuleSlots = static_cast<int> (ModuleSlot::count);

    static const std::array<juce::String, numModuleSlots> moduleOnParamIds {
        juce::String ("pitchOn"), juce::String ("toneOn"), juce::String ("compOn"),
        juce::String ("deEssOn"), juce::String ("saturateOn"), juce::String ("spaceOn")
    };

    static const std::array<juce::String, numModuleSlots> moduleDisplayNames {
        juce::String ("Pitch"), juce::String ("Tone"), juce::String ("Comp"),
        juce::String ("De-Ess"), juce::String ("Saturate"), juce::String ("Space")
    };

    // What to show in the module's work area until its real milestone lands.
    // Pitch has had a real view in both modes since M4 (live readout plus
    // PitchControls), so its entry is never shown; it's kept only so the
    // array stays indexed by ModuleSlot.
    static const std::array<juce::String, numModuleSlots> moduleComingInMilestone {
        juce::String ("M4"), juce::String ("M6a"), juce::String ("M6c"),
        juce::String ("M6d"), juce::String ("M7"), juce::String ("M7")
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
    constexpr float quickCompIntensityDefault   = 65.0f;
    constexpr float quickDeEssIntensityDefault  = 40.0f; // 100% = full Studio range/settings for these two

    // --- Macro mapping constants (SPEC_DSP.md 3-4) ---------------------------
    // Named here, not buried in MacroEngine.cpp, so they can be tuned by ear
    // in M7/M8 without touching DSP code (SPEC_DSP.md 2).
    namespace MacroMapping
    {
        // Clean (0%) <-> Hype (100%), linear from neutral 50% to each end.
        constexpr float compThreshAt0Db   =  4.0f,  compThreshAt100Db   = -6.0f;
        constexpr float compRatioAt0      = -1.0f,  compRatioAt100      =  1.5f;
        constexpr float eqB4GainAt0Db     = -1.0f,  eqB4GainAt100Db     =  2.0f; // presence
        constexpr float eqB5GainAt0Db     = -2.0f,  eqB5GainAt100Db     =  3.0f; // air
        constexpr float satDriveAt0Pts    = -10.0f, satDriveAt100Pts    = 20.0f;
        constexpr float dsThreshAt0Db     =  2.0f,  dsThreshAt100Db     = -3.0f;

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

    enum class Scale { Chromatic = 0, Major = 1, Minor = 2, Dorian = 3,
                        PentatonicMajor = 4, PentatonicMinor = 5, Blues = 6, Custom = 7 };
    static const juce::StringArray scaleChoices {
        "Chromatic", "Major", "Minor", "Dorian", "Pentatonic Major", "Pentatonic Minor", "Blues", "Custom"
    };
    constexpr int scaleDefaultIndex = static_cast<int> (Scale::Chromatic);

    // Allowed scale-degree semitone offsets from the key's root, for every
    // scale except Custom (SPEC_DSP.md 6.2's quantiser). Custom uses the
    // noteMask below directly instead (absolute pitch classes, not
    // transposed by key - the usual meaning of a "custom note mask").
    static const std::array<std::vector<int>, 7> scaleIntervals { {
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, // Chromatic
        { 0, 2, 4, 5, 7, 9, 11 },                 // Major
        { 0, 2, 3, 5, 7, 8, 10 },                 // Minor (natural)
        { 0, 2, 3, 5, 7, 9, 10 },                 // Dorian
        { 0, 2, 4, 7, 9 },                        // Pentatonic Major
        { 0, 3, 5, 7, 10 },                       // Pentatonic Minor
        { 0, 3, 5, 6, 7, 10 }                     // Blues (minor blues)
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

        const auto& intervals = scaleIntervals[static_cast<size_t> (juce::jlimit (0, 6, scaleIndex))];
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
                    .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 0); })));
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

        for (int i = 0; i < numModuleSlots; ++i)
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
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 0); })));

        addPercentFloat (amount, "Correction Amount", amountDefaultPercent);
        addPercentFloat (flexTune, "Flex-Tune", flexTuneDefault);
        addPercentFloat (humanize, "Humanize", humanizeDefault);

        return { params.begin(), params.end() };
    }
}

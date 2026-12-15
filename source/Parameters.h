#pragma once

#include <array>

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

    constexpr float inTrimMinDb  = -24.0f;
    constexpr float inTrimMaxDb  =  24.0f;
    constexpr float outGainMinDb = -24.0f;
    constexpr float outGainMaxDb =  12.0f;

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
    // Pitch's Studio view is real as of M3 (detection + live display); its
    // Quick-mode controls (Key/Scale/Retune/Correction) arrive with the
    // quantiser in M4.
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

    // --- Pitch (SPEC_DSP.md 1.2) - M3 scope: detection only, no correction --
    // key/scale/noteMask/retuneSpeed/amount/flexTune/humanize/latencyMode
    // arrive with the quantiser and corrector starting M4.
    static const juce::String refTuning { "refTuning" };
    static const juce::String voiceRange { "voiceRange" };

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

        return { params.begin(), params.end() };
    }
}

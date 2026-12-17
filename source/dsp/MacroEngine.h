#pragma once

#include <juce_core/juce_core.h>

// Pure-math skeleton for the five macro parameters (SPEC_DSP.md Sections 2-4).
//
// This computes the *offsets and scale factors* the macros should apply to
// module parameters, exactly as the spec's tables describe. It does not yet
// apply anything to real DSP - the target parameters (compThresh, eqB4Gain,
// retuneSpeed, revMix, ...) don't exist until their own modules' milestones
// (M6a-M7). Wiring this into the audio engine is scoped to those milestones.
//
// Ground rule (CLAUDE.md Section 3.2): macros are non-destructive offsets
// applied on top of the user's own values, and at the stated neutral
// position every offset is 0 and every scale factor is 1 - i.e. identical to
// macros being disabled. MacroEngineTests.cpp checks this directly.
class MacroEngine
{
public:
    struct Offsets
    {
        // From Clean <-> Hype (macroCleanHype)
        float compThreshDb   = 0.0f;
        float compRatio      = 0.0f;
        float eqB4GainDb     = 0.0f; // presence
        float eqB5GainDb     = 0.0f; // air
        float satDrivePts    = 0.0f;
        float dsThreshDb     = 0.0f;

        // From Natural <-> Hard-Tune (macroNaturalHardTune)
        float retuneSpeedMs  = 0.0f;
        float amountPts      = 0.0f;
        float flexTunePts    = 0.0f;
        float humanizePts    = 0.0f;

        // From Dry <-> Wet Space (macroDryWetSpace)
        float revMixMultiplier   = 1.0f;
        float dlyMixMultiplier   = 1.0f;
        float revMixOffsetPts    = 0.0f;
        float dlyMixOffsetPts    = 0.0f;
        float revDecayMultiplier = 1.0f;

        // From the two module intensity macros
        float compRatioIntensityScale  = 1.0f; // quickCompIntensity
        float compMakeupIntensityScale = 1.0f; // quickCompIntensity
        float dsRangeIntensityScale    = 1.0f; // quickDeEssIntensity
    };

    // All five inputs are 0..100 (the macros' own parameter range).
    static Offsets computeOffsets (float macroCleanHype,
                                    float macroNaturalHardTune,
                                    float macroDryWetSpace,
                                    float quickCompIntensity,
                                    float quickDeEssIntensity);

    // The user parameters a macro moves (M12b). apply() is the single place
    // that turns a user value plus the offsets into the value the engine
    // uses: the audio engine calls it, and so does the UI's knob display
    // ("knobs follow the macros", CLAUDE.md ground rule 2), so the two can
    // never disagree. At every macro's neutral apply() returns userValue.
    enum class Target
    {
        none,
        compThresh, compRatio, compMakeup,
        eqB4Gain, eqB5Gain,
        satDrive,
        dsThresh, dsRange,
        retuneSpeed, amount, flexTune, humanize,
        revMix, dlyMix, revDecay
    };

    static float apply (Target target, float userValue, const Offsets& offsets) noexcept;

    // Which Target a parameter ID is (Target::none if no macro moves it).
    static Target targetForParameter (const juce::String& parameterID);
};

#include "../source/dsp/MacroEngine.h"
#include "../source/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

// M2 acceptance test named explicitly in CLAUDE.md's milestone table: "the
// neutral-identity test". Also spot-checks the boundary values against
// SPEC_DSP.md's tables directly, to catch transcription mistakes in
// Parameters.h::MacroMapping.
class MacroEngineTests final : public juce::UnitTest
{
public:
    MacroEngineTests() : juce::UnitTest ("MacroEngine", "YoVox") {}

    void runTest() override
    {
        beginTest ("At neutral (50%/50%/50%/100%/100%), every offset is 0 and every scale is 1");
        {
            const auto o = MacroEngine::computeOffsets (
                Params::macroNeutral, Params::macroNeutral, Params::macroNeutral, 100.0f, 100.0f);

            expectWithinAbsoluteError (o.compThreshDb, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.compRatio, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.eqB4GainDb, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.eqB5GainDb, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.satDrivePts, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.dsThreshDb, 0.0f, 1.0e-6f);

            expectWithinAbsoluteError (o.retuneSpeedMs, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.amountPts, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.flexTunePts, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.humanizePts, 0.0f, 1.0e-6f);

            expectWithinAbsoluteError (o.revMixMultiplier, 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.dlyMixMultiplier, 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.revMixOffsetPts, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.dlyMixOffsetPts, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.revDecayMultiplier, 1.0f, 1.0e-6f);

            expectWithinAbsoluteError (o.compRatioIntensityScale, 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.compMakeupIntensityScale, 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (o.dsRangeIntensityScale, 1.0f, 1.0e-6f);
        }

        beginTest ("Default macro values: Compression and Sibilance both start at 50% (half strength, room to turn up)");
        {
            // Sanity check that the neutral test above isn't vacuously true -
            // the actual shipped defaults for the two intensity macros are
            // meant to apply real scaling, not 1.0.
            const auto o = MacroEngine::computeOffsets (
                Params::macroNeutral, Params::macroNeutral, Params::macroNeutral,
                Params::quickCompIntensityDefault, Params::quickDeEssIntensityDefault);

            // Shayne, 2026-12-18: the de-esser took too much brightness out
            // and both started too strong; both now start at 50%.
            expectWithinAbsoluteError (o.compRatioIntensityScale, 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (o.dsRangeIntensityScale, 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (o.dsThreshDb, 5.0f, 1.0e-6f, "Sibilance 50% raises the Studio threshold by 5 dB");
        }

        beginTest ("Sibilance below 100% cuts less and raises the threshold");
        {
            const auto half = MacroEngine::computeOffsets (Params::macroNeutral, Params::macroNeutral, Params::macroNeutral, 100.0f, 50.0f);
            expectWithinAbsoluteError (half.dsRangeIntensityScale, 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (half.dsThreshDb, 5.0f, 1.0e-6f);
            const auto zero = MacroEngine::computeOffsets (Params::macroNeutral, Params::macroNeutral, Params::macroNeutral, 100.0f, 0.0f);
            expectWithinAbsoluteError (zero.dsThreshDb, Params::MacroMapping::dsThreshRiseAtZeroIntensityDb, 1.0e-6f);
        }

        beginTest ("Clean <-> Hype boundary values match SPEC_DSP.md Section 3");
        {
            const auto clean = MacroEngine::computeOffsets (0.0f, Params::macroNeutral, Params::macroNeutral, 100.0f, 100.0f);
            expectWithinAbsoluteError (clean.compThreshDb, 4.0f, 1.0e-6f);
            expectWithinAbsoluteError (clean.compRatio, -1.0f, 1.0e-6f);
            expectWithinAbsoluteError (clean.eqB4GainDb, -1.0f, 1.0e-6f);
            expectWithinAbsoluteError (clean.eqB5GainDb, -2.0f, 1.0e-6f);
            expectWithinAbsoluteError (clean.satDrivePts, -10.0f, 1.0e-6f);
            expectWithinAbsoluteError (clean.dsThreshDb, 2.0f, 1.0e-6f);

            const auto hype = MacroEngine::computeOffsets (100.0f, Params::macroNeutral, Params::macroNeutral, 100.0f, 100.0f);
            expectWithinAbsoluteError (hype.compThreshDb, -6.0f, 1.0e-6f);
            expectWithinAbsoluteError (hype.compRatio, 1.5f, 1.0e-6f);
            expectWithinAbsoluteError (hype.eqB4GainDb, 2.0f, 1.0e-6f);
            expectWithinAbsoluteError (hype.eqB5GainDb, 3.0f, 1.0e-6f);
            expectWithinAbsoluteError (hype.satDrivePts, 20.0f, 1.0e-6f);
            expectWithinAbsoluteError (hype.dsThreshDb, -3.0f, 1.0e-6f);
        }

        beginTest ("Natural <-> Hard-Tune boundary values match SPEC_DSP.md Section 3");
        {
            const auto natural = MacroEngine::computeOffsets (Params::macroNeutral, 0.0f, Params::macroNeutral, 100.0f, 100.0f);
            expectWithinAbsoluteError (natural.retuneSpeedMs, 60.0f, 1.0e-6f);
            expectWithinAbsoluteError (natural.amountPts, -15.0f, 1.0e-6f);
            expectWithinAbsoluteError (natural.flexTunePts, 15.0f, 1.0e-6f);
            expectWithinAbsoluteError (natural.humanizePts, 15.0f, 1.0e-6f);

            const auto hard = MacroEngine::computeOffsets (Params::macroNeutral, 100.0f, Params::macroNeutral, 100.0f, 100.0f);
            expectWithinAbsoluteError (hard.retuneSpeedMs, -30.0f, 1.0e-6f);
            expectWithinAbsoluteError (hard.amountPts, 15.0f, 1.0e-6f);
            expectWithinAbsoluteError (hard.flexTunePts, -20.0f, 1.0e-6f);
            expectWithinAbsoluteError (hard.humanizePts, -15.0f, 1.0e-6f);
        }

        beginTest ("Dry <-> Wet Space boundary and midpoint values match SPEC_DSP.md Section 3");
        {
            const auto dry = MacroEngine::computeOffsets (Params::macroNeutral, Params::macroNeutral, 0.0f, 100.0f, 100.0f);
            expectWithinAbsoluteError (dry.revMixMultiplier, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (dry.dlyMixMultiplier, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (dry.revMixOffsetPts, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (dry.revDecayMultiplier, 1.0f, 1.0e-6f);

            const auto wet = MacroEngine::computeOffsets (Params::macroNeutral, Params::macroNeutral, 100.0f, 100.0f, 100.0f);
            expectWithinAbsoluteError (wet.revMixMultiplier, 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (wet.dlyMixMultiplier, 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (wet.revMixOffsetPts, 25.0f, 1.0e-6f);
            expectWithinAbsoluteError (wet.dlyMixOffsetPts, 15.0f, 1.0e-6f);
            expectWithinAbsoluteError (wet.revDecayMultiplier, 1.25f, 1.0e-6f);

            // 75% is the documented halfway point of the "above 50%" additive half.
            const auto threeQuarters = MacroEngine::computeOffsets (Params::macroNeutral, Params::macroNeutral, 75.0f, 100.0f, 100.0f);
            expectWithinAbsoluteError (threeQuarters.revMixOffsetPts, 12.5f, 1.0e-6f);
            expectWithinAbsoluteError (threeQuarters.revDecayMultiplier, 1.125f, 1.0e-6f);
        }

        beginTest ("Module intensity macros scale linearly and are bounded by 0..1");
        {
            const auto zero = MacroEngine::computeOffsets (Params::macroNeutral, Params::macroNeutral, Params::macroNeutral, 0.0f, 0.0f);
            expectWithinAbsoluteError (zero.compRatioIntensityScale, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (zero.compMakeupIntensityScale, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (zero.dsRangeIntensityScale, 0.0f, 1.0e-6f);
        }
    }
};

static MacroEngineTests macroEngineTests;

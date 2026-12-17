#include "MacroEngine.h"
#include "../Parameters.h"

namespace
{
    // Linear from the neutral 50% position to each end (SPEC_DSP.md Section 3):
    // at exactly 50% this is 0; at 0% it's atZero; at 100% it's atHundred.
    float offsetFromNeutral (float atZero, float atHundred, float macroValue)
    {
        if (macroValue <= Params::macroNeutral)
            return atZero * (1.0f - macroValue / Params::macroNeutral);

        return atHundred * ((macroValue - Params::macroNeutral) / Params::macroNeutral);
    }
}

MacroEngine::Offsets MacroEngine::computeOffsets (float macroCleanHype,
                                                    float macroNaturalHardTune,
                                                    float macroDryWetSpace,
                                                    float quickCompIntensity,
                                                    float quickDeEssIntensity)
{
    using namespace Params::MacroMapping;

    Offsets o;

    // Clean <-> Hype
    o.compThreshDb = offsetFromNeutral (compThreshAt0Db, compThreshAt100Db, macroCleanHype);
    o.compRatio    = offsetFromNeutral (compRatioAt0, compRatioAt100, macroCleanHype);
    o.eqB4GainDb   = offsetFromNeutral (eqB4GainAt0Db, eqB4GainAt100Db, macroCleanHype);
    o.eqB5GainDb   = offsetFromNeutral (eqB5GainAt0Db, eqB5GainAt100Db, macroCleanHype);
    o.satDrivePts  = offsetFromNeutral (satDriveAt0Pts, satDriveAt100Pts, macroCleanHype);
    o.dsThreshDb   = offsetFromNeutral (dsThreshAt0Db, dsThreshAt100Db, macroCleanHype);

    // Natural <-> Hard-Tune
    o.retuneSpeedMs = offsetFromNeutral (retuneSpeedAt0Ms, retuneSpeedAt100Ms, macroNaturalHardTune);
    o.amountPts     = offsetFromNeutral (amountAt0Pts, amountAt100Pts, macroNaturalHardTune);
    o.flexTunePts   = offsetFromNeutral (flexTuneAt0Pts, flexTuneAt100Pts, macroNaturalHardTune);
    o.humanizePts   = offsetFromNeutral (humanizeAt0Pts, humanizeAt100Pts, macroNaturalHardTune);

    // Dry <-> Wet Space: below 50% is a multiplier toward fully dry (0 at 0%,
    // 1 - i.e. neutral - at 50%); above 50% is an additive boost (0 at 50%,
    // the spec's "at 100%" value at 100%). Each half is identity outside its
    // own range, so adding them together covers 0..100 correctly.
    if (macroDryWetSpace <= Params::macroNeutral)
    {
        const float m = macroDryWetSpace / Params::macroNeutral; // 0..1
        o.revMixMultiplier = m;
        o.dlyMixMultiplier = m;
        o.revMixOffsetPts = 0.0f;
        o.dlyMixOffsetPts = 0.0f;
        o.revDecayMultiplier = 1.0f;
    }
    else
    {
        const float t = (macroDryWetSpace - Params::macroNeutral) / Params::macroNeutral; // 0..1
        o.revMixMultiplier = 1.0f;
        o.dlyMixMultiplier = 1.0f;
        o.revMixOffsetPts = revMixOffsetAt100Pts * t;
        o.dlyMixOffsetPts = dlyMixOffsetAt100Pts * t;
        o.revDecayMultiplier = 1.0f + (revDecayMultiplierAt100 - 1.0f) * t;
    }

    // Module intensity macros: I = value / 100, 100% = identity.
    const float compI = quickCompIntensity / 100.0f;
    o.compRatioIntensityScale  = compI;
    o.compMakeupIntensityScale = compI;

    const float deEssI = quickDeEssIntensity / 100.0f;
    o.dsRangeIntensityScale = deEssI;
    o.dsThreshDb += (1.0f - deEssI) * dsThreshRiseAtZeroIntensityDb; // exactly 0 at 100%

    return o;
}

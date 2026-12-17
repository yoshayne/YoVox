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

float MacroEngine::apply (Target target, float u, const Offsets& o) noexcept
{
    using namespace Params;

    switch (target)
    {
        case Target::compThresh: return juce::jlimit (compThreshMinDb, compThreshMaxDb, u + o.compThreshDb);
        case Target::compRatio:
        {
            // SPEC_DSP.md Section 4: ratio_eff = 1 + (ratio - 1) * I.
            const float ratio = juce::jlimit (compRatioMin, compRatioMax, u + o.compRatio);
            const float compI = o.compRatioIntensityScale;
            return juce::exactlyEqual (compI, 1.0f) ? ratio : 1.0f + (ratio - 1.0f) * compI;
        }
        case Target::compMakeup:  return u * o.compMakeupIntensityScale;
        case Target::eqB4Gain:    return juce::jlimit (-eqGainRangeDb, eqGainRangeDb, u + o.eqB4GainDb);
        case Target::eqB5Gain:    return juce::jlimit (-eqGainRangeDb, eqGainRangeDb, u + o.eqB5GainDb);
        case Target::satDrive:    return juce::jlimit (0.0f, 100.0f, u + o.satDrivePts);
        case Target::dsThresh:    return juce::jlimit (dsThreshMinDb, dsThreshMaxDb, u + o.dsThreshDb);
        case Target::dsRange:     return u * o.dsRangeIntensityScale;
        case Target::retuneSpeed: return juce::jlimit (retuneSpeedMinMs, retuneSpeedMaxMs, u + o.retuneSpeedMs);
        case Target::amount:      return juce::jlimit (0.0f, 100.0f, u + o.amountPts);
        case Target::flexTune:    return juce::jlimit (0.0f, 100.0f, u + o.flexTunePts);
        case Target::humanize:    return juce::jlimit (0.0f, 100.0f, u + o.humanizePts);
        case Target::revMix:      return juce::jlimit (0.0f, 100.0f, u * o.revMixMultiplier + o.revMixOffsetPts);
        case Target::dlyMix:      return juce::jlimit (0.0f, 100.0f, u * o.dlyMixMultiplier + o.dlyMixOffsetPts);
        case Target::revDecay:    return juce::jlimit (revDecayMinS, revDecayMaxS, u * o.revDecayMultiplier);
        case Target::none:        break;
    }

    return u;
}

MacroEngine::Target MacroEngine::targetForParameter (const juce::String& id)
{
    using namespace Params;

    if (id == compThresh)               return Target::compThresh;
    if (id == compRatio)                return Target::compRatio;
    if (id == compMakeup)               return Target::compMakeup;
    if (id == eqBandParamId (3, "Gain")) return Target::eqB4Gain;
    if (id == eqBandParamId (4, "Gain")) return Target::eqB5Gain;
    if (id == satDrive)                 return Target::satDrive;
    if (id == dsThresh)                 return Target::dsThresh;
    if (id == dsRange)                  return Target::dsRange;
    if (id == retuneSpeed)              return Target::retuneSpeed;
    if (id == amount)                   return Target::amount;
    if (id == flexTune)                 return Target::flexTune;
    if (id == humanize)                 return Target::humanize;
    if (id == revMix)                   return Target::revMix;
    if (id == dlyMix)                   return Target::dlyMix;
    if (id == revDecay)                 return Target::revDecay;
    return Target::none;
}

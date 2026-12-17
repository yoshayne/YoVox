#include "ModulePresets.h"

namespace ModulePresets
{
namespace
{
    using P = Params::ModuleSlot;

    float idx (int i) { return static_cast<float> (i); }
    float style (Params::CompStyle s) { return idx (static_cast<int> (s)); }
    float sat (Params::SatType t) { return idx (static_cast<int> (t)); }
    float rev (Params::ReverbType t) { return idx (static_cast<int> (t)); }
    float fx (Params::FxType t) { return idx (static_cast<int> (t)); }
    float band (Params::EqBandType t) { return idx (static_cast<int> (t)); }
    constexpr float on = 1.0f, off = 0.0f;

    // Delay note indices (Params::dlyNoteChoices).
    constexpr int note8th = 5, note8thDotted = 6, noteQuarter = 8, noteHalf = 10;

    juce::String eq (int bandNumber, const char* suffix) { return Params::eqBandParamId (bandNumber - 1, suffix); }

    //==========================================================================
    juce::StringArray makeIds (Group g)
    {
        using namespace Params;
        juce::StringArray ids;
        switch (g)
        {
            case Group::Dynamics:
                ids.addArray ({ compStyle, compThresh, compRatio, compAttack, compRelease, compAutoRelease,
                                compKnee, compMakeup, compMix, scHPF,
                                dsThresh, dsFreq, dsRange, dsMode,
                                quickCompIntensity, quickDeEssIntensity });   // the Comp and De-Ess Quick knobs
                break;

            case Group::Tone:
                ids.addArray ({ eqHpOn, eqHpFreq, eqHpSlope, eqLpOn, eqLpFreq, eqLpSlope });
                for (int b = 0; b < numEqBands; ++b)
                    for (auto* suffix : { "On", "Type", "Freq", "Gain", "Q", "Dyn", "DynThresh", "DynRange", "DynAttack", "DynRelease" })
                        ids.add (eqBandParamId (b, suffix));
                break;

            case Group::Saturate:
                ids.addArray ({ satType, satDrive, satTone, satMix, satExcite });
                break;

            case Group::Space:
                ids.addArray ({ revType, revSize, revDecay, revPreDelay, revDamp, revMix,
                                dlyTime, dlySync, dlyNote, dlyFeedback, dlyFilter, dlyMix, dlyPingPong,
                                revDuck, dlyDuck, duckRelease });
                break;

            case Group::Fx:
                ids.addArray ({ fxType, fxAmount, fxSpeed, fxTone, fxMix });
                break;

            case Group::count: break;
        }
        return ids;
    }

    //==========================================================================
    std::vector<Preset> makeDynamics()
    {
        using namespace Params;
        using S = CompStyle;
        return {
            { "Start Fresh", {} },
            { "Light Touch",   { { compStyle, style (S::Clean) },   { compThresh, -16.0f }, { compRatio, 2.0f }, { compAttack, 15.0f }, { compRelease, 120.0f }, { compKnee, 8.0f }, { compMakeup, 1.5f } } },
            { "Silk Leveler",  { { compStyle, style (S::OptoFet) }, { compThresh, -22.0f }, { compRatio, 3.0f }, { compAttack, 12.0f }, { compRelease, 150.0f }, { compMakeup, 4.0f } } },
            { "Velvet Wall",   { { compStyle, style (S::Dense) },   { compThresh, -26.0f }, { compRatio, 4.0f }, { compAttack, 8.0f },  { compRelease, 100.0f }, { compMakeup, 5.0f } } },
            { "Full Body",     { { compStyle, style (S::Smooth) },  { compThresh, -22.0f }, { compRatio, 3.5f }, { compAttack, 10.0f }, { compRelease, 120.0f }, { compMakeup, 4.0f } } },
            { "Up Front",      { { compStyle, style (S::Fet) },     { compThresh, -20.0f }, { compRatio, 6.0f }, { compAttack, 2.0f },  { compRelease, 60.0f },  { compMakeup, 5.0f }, { dsThresh, -42.0f } } },
            { "Punch Lane",    { { compStyle, style (S::VcaFet) },  { compThresh, -18.0f }, { compRatio, 5.0f }, { compAttack, 1.5f },  { compRelease, 50.0f },  { compMakeup, 4.0f } } },
            { "Stack Glue",    { { compStyle, style (S::VocalBus) },{ compThresh, -24.0f }, { compRatio, 2.0f }, { compAttack, 30.0f }, { compRelease, 200.0f }, { compAutoRelease, on }, { compMakeup, 3.0f } } },
            { "Warm Pressure", { { compStyle, style (S::TubeFet) }, { compThresh, -22.0f }, { compRatio, 4.0f }, { compAttack, 8.0f },  { compRelease, 100.0f }, { compMakeup, 4.0f } } },
            { "Rap Upfront",   { { compStyle, style (S::Fet) },     { compThresh, -24.0f }, { compRatio, 8.0f }, { compAttack, 1.0f },  { compRelease, 50.0f },  { compMakeup, 7.0f }, { dsThresh, -44.0f }, { dsFreq, 7000.0f } } },
            { "Soft Ballad",   { { compStyle, style (S::OptoFet) }, { compThresh, -20.0f }, { compRatio, 2.5f }, { compAttack, 20.0f }, { compRelease, 250.0f }, { compKnee, 10.0f }, { compMakeup, 3.0f }, { dsThresh, -38.0f } } },
            { "Parallel Squash", { { compStyle, style (S::Fet) },   { compThresh, -36.0f }, { compRatio, 12.0f }, { compAttack, 0.5f }, { compRelease, 60.0f },  { compMakeup, 12.0f }, { compMix, 35.0f } } },
            { "S Tamer",       { { dsThresh, -46.0f }, { dsFreq, 7500.0f }, { dsRange, 12.0f }, { quickCompIntensity, quickCompIntensityDefault } } },
        };
    }

    // The Compression knob scales the ratio and makeup, so a preset sets it
    // to 100% (the preset's settings exactly) unless the preset says
    // otherwise. Start Fresh puts it back to its default like everything else.
    std::vector<Preset> withFullCompression (std::vector<Preset> list)
    {
        for (size_t i = 1; i < list.size(); ++i)
        {
            bool named = false;
            for (const auto& value : list[i].values)
                named = named || value.first == Params::quickCompIntensity;
            if (! named)
                list[i].values.push_back ({ Params::quickCompIntensity, 100.0f });
        }
        return list;
    }

    std::vector<Preset> makeTone()
    {
        using namespace Params;
        using T = EqBandType;
        return {
            { "Start Fresh", {} },
            { "Clean Low End", { { eqHpOn, on }, { eqHpFreq, 100.0f }, { eqHpSlope, idx (1) },
                                 { eq (2, "Freq"), 300.0f }, { eq (2, "Gain"), -2.0f }, { eq (2, "Q"), 1.2f } } },
            { "Mud Cut",       { { eqHpOn, on }, { eqHpFreq, 80.0f },
                                 { eq (2, "Freq"), 350.0f }, { eq (2, "Gain"), -4.0f }, { eq (2, "Q"), 1.4f } } },
            // Air Lift: lowered from 5 kHz +1.5 / 12 kHz +4 after a test on a
            // real (dark, phone) recording, where 12 kHz held almost nothing.
            { "Air Lift",      { { eqHpOn, on }, { eqHpFreq, 80.0f },
                                 { eq (4, "Freq"), 6000.0f }, { eq (4, "Gain"), 2.0f }, { eq (4, "Q"), 0.8f },
                                 { eq (5, "Freq"), 9000.0f }, { eq (5, "Gain"), 5.0f } } },
            { "Warm Chest",    { { eq (1, "Freq"), 150.0f }, { eq (1, "Gain"), 2.5f },
                                 { eq (3, "Freq"), 3000.0f }, { eq (3, "Gain"), -1.5f },
                                 { eq (5, "Gain"), 1.0f } } },
            { "Pop Polish",    { { eqHpOn, on }, { eqHpFreq, 90.0f },
                                 { eq (2, "Freq"), 300.0f }, { eq (2, "Gain"), -2.5f },
                                 { eq (3, "Freq"), 3000.0f }, { eq (3, "Gain"), 2.0f },
                                 { eq (5, "Freq"), 11000.0f }, { eq (5, "Gain"), 3.5f } } },
            { "Rap Presence",  { { eqHpOn, on }, { eqHpFreq, 100.0f },
                                 { eq (1, "Gain"), 1.5f },
                                 { eq (2, "Freq"), 400.0f }, { eq (2, "Gain"), -3.0f },
                                 { eq (3, "Freq"), 2500.0f }, { eq (3, "Gain"), 3.0f }, { eq (3, "Q"), 1.2f },
                                 { eq (5, "Gain"), 2.0f } } },
            { "Smooth Top",    { { eqHpOn, on }, { eqHpFreq, 80.0f },
                                 { eq (4, "Freq"), 5000.0f }, { eq (4, "Q"), 2.0f },
                                 { eq (4, "Dyn"), on }, { eq (4, "DynThresh"), -30.0f }, { eq (4, "DynRange"), -6.0f },
                                 { eq (4, "DynAttack"), 5.0f }, { eq (4, "DynRelease"), 120.0f },
                                 { eq (5, "Gain"), 2.0f } } },
            { "Boom Control",  { { eq (2, "Freq"), 300.0f }, { eq (2, "Q"), 1.5f },
                                 { eq (2, "Dyn"), on }, { eq (2, "DynThresh"), -28.0f }, { eq (2, "DynRange"), -5.0f } } },
            { "Thin Backing",  { { eqHpOn, on }, { eqHpFreq, 180.0f }, { eqHpSlope, idx (1) },
                                 { eq (1, "Gain"), -3.0f },
                                 { eq (2, "Freq"), 500.0f }, { eq (2, "Gain"), -2.0f },
                                 { eq (5, "Gain"), 3.0f } } },
            { "Dark Vintage",  { { eqLpOn, on }, { eqLpFreq, 9000.0f },
                                 { eq (3, "Freq"), 1500.0f }, { eq (3, "Gain"), 1.5f }, { eq (3, "Q"), 0.8f },
                                 { eq (5, "Type"), band (T::HighShelf) }, { eq (5, "Freq"), 8000.0f }, { eq (5, "Gain"), -3.0f } } },
        };
    }

    std::vector<Preset> makeSaturate()
    {
        using namespace Params;
        using T = SatType;
        return {
            { "Start Fresh", {} },
            { "Gentle Warmth",   { { satType, sat (T::Tape) },     { satDrive, 12.0f } } },
            { "Tube Glow",       { { satType, sat (T::Tube) },     { satDrive, 30.0f } } },
            { "Edge",            { { satType, sat (T::Grit) },     { satDrive, 40.0f }, { satTone, 55.0f } } },
            { "Thick Harmonics", { { satType, sat (T::RichTube) }, { satDrive, 45.0f } } },
            { "Vintage Reel",    { { satType, sat (T::WarmTape) }, { satDrive, 40.0f }, { satTone, 40.0f } } },
            { "Sparkle",         { { satType, sat (T::Tape) },     { satDrive, 10.0f }, { satExcite, 35.0f } } },
            { "Shine and Grit",  { { satType, sat (T::Grit) },     { satDrive, 25.0f }, { satExcite, 25.0f } } },
            { "Hard Crunch",     { { satType, sat (T::SoftClip) }, { satDrive, 60.0f }, { satMix, 60.0f } } },
            { "Lo-Fi Heat",      { { satType, sat (T::Grit) },     { satDrive, 70.0f }, { satTone, 35.0f }, { satMix, 70.0f } } },
        };
    }

    std::vector<Preset> makeSpace()
    {
        using namespace Params;
        using T = ReverbType;
        return {
            { "Start Fresh", {} },
            { "Small Room",     { { revType, rev (T::Room) },      { revSize, 30.0f }, { revDecay, 0.8f }, { revPreDelay, 10.0f }, { revMix, 12.0f }, { dlyMix, 0.0f } } },
            { "Big Room",       { { revType, rev (T::LargeRoom) }, { revDecay, 1.6f }, { revMix, 18.0f }, { dlyMix, 0.0f } } },
            { "Ballad Hall",    { { revType, rev (T::Hall) },      { revDecay, 2.8f }, { revPreDelay, 40.0f }, { revMix, 22.0f }, { dlyNote, idx (noteQuarter) }, { dlyMix, 8.0f } } },
            { "Night Hall",     { { revType, rev (T::DarkHall) },  { revDecay, 4.0f }, { revPreDelay, 30.0f }, { revDamp, 60.0f }, { revMix, 25.0f }, { dlyMix, 0.0f } } },
            { "Vocal Plate",    { { revType, rev (T::Plate) },     { revDecay, 1.6f }, { revPreDelay, 25.0f }, { revMix, 18.0f }, { dlyNote, idx (note8th) }, { dlyMix, 6.0f } } },
            { "Clean Digital",  { { revType, rev (T::Digital) },   { revDecay, 1.2f }, { revPreDelay, 15.0f }, { revMix, 15.0f }, { dlyMix, 0.0f } } },
            { "Tight Ambience", { { revType, rev (T::Ambience) },  { revSize, 40.0f }, { revMix, 18.0f }, { dlyMix, 0.0f } } },
            { "Slap Back",      { { revType, rev (T::Room) },      { revDecay, 0.6f }, { revMix, 6.0f },
                                  { dlySync, off }, { dlyTime, 110.0f }, { dlyFeedback, 5.0f }, { dlyFilter, 4000.0f }, { dlyMix, 20.0f }, { dlyDuck, 0.0f } } },
            { "Wide Echo",      { { revType, rev (T::Ambience) },  { revMix, 10.0f },
                                  { dlyNote, idx (note8thDotted) }, { dlyFeedback, 35.0f }, { dlyPingPong, on }, { dlyMix, 18.0f } } },
            { "Dream Wash",     { { revType, rev (T::Massive) },   { revDecay, 8.0f }, { revPreDelay, 60.0f }, { revMix, 35.0f }, { revDuck, 50.0f },
                                  { dlyNote, idx (noteHalf) }, { dlyFeedback, 40.0f }, { dlyMix, 12.0f } } },
        };
    }

    std::vector<Preset> makeFx()
    {
        using namespace Params;
        using T = FxType;
        return {
            { "Start Fresh", {} },
            { "Soft Chorus",   { { fxType, fx (T::Chorus) },    { fxAmount, 35.0f }, { fxMix, 35.0f } } },
            { "Slow Phase",    { { fxType, fx (T::Phaser) },    { fxAmount, 50.0f }, { fxSpeed, 35.0f }, { fxMix, 40.0f } } },
            { "Phone Call",    { { fxType, fx (T::Telephone) }, { fxAmount, 50.0f }, { fxMix, 100.0f } } },
            { "Walkie Talkie", { { fxType, fx (T::Telephone) }, { fxAmount, 90.0f }, { fxTone, 65.0f }, { fxMix, 100.0f } } },
            { "Old Cassette",  { { fxType, fx (T::Tape) },      { fxAmount, 60.0f }, { fxMix, 100.0f } } },
            { "Wobble Tape",   { { fxType, fx (T::Tape) },      { fxAmount, 85.0f }, { fxSpeed, 40.0f }, { fxMix, 100.0f } } },
            { "Dirty Amp",     { { fxType, fx (T::Amp) },       { fxAmount, 60.0f }, { fxTone, 40.0f }, { fxMix, 70.0f } } },
            { "Drift",         { { fxType, fx (T::Motion) },    { fxAmount, 50.0f }, { fxMix, 50.0f } } },
            { "Section Stack", { { fxType, fx (T::Unison) },    { fxAmount, 60.0f }, { fxMix, 45.0f } } },
        };
    }

    const std::vector<Preset>& table (Group g)
    {
        static const std::array<std::vector<Preset>, numGroups> tables {
            withFullCompression (makeDynamics()), makeTone(), makeSaturate(), makeSpace(), makeFx()
        };
        return tables[static_cast<size_t> (juce::jlimit (0, numGroups - 1, static_cast<int> (g)))];
    }

    // The normalised value the preset wants for one parameter.
    float targetFor (const juce::RangedAudioParameter& param, const Preset& preset, const juce::String& id)
    {
        for (const auto& [presetId, value] : preset.values)
            if (presetId == id)
                return param.convertTo0to1 (value);
        return param.getDefaultValue();
    }
}

//==============================================================================
juce::String groupName (Group g)
{
    static const juce::StringArray names { "Dynamics", "Tone", "Saturate", "Space", "FX" };
    return names[static_cast<int> (g)];
}

const juce::StringArray& parameterIds (Group g)
{
    static const std::array<juce::StringArray, numGroups> ids {
        makeIds (Group::Dynamics), makeIds (Group::Tone), makeIds (Group::Saturate), makeIds (Group::Space), makeIds (Group::Fx)
    };
    return ids[static_cast<size_t> (juce::jlimit (0, numGroups - 1, static_cast<int> (g)))];
}

juce::StringArray onParameterIds (Group g)
{
    switch (g)
    {
        case Group::Dynamics: return { Params::moduleOnParamId (P::Comp), Params::moduleOnParamId (P::DeEss) };
        case Group::Tone:     return { Params::moduleOnParamId (P::Tone) };
        case Group::Saturate: return { Params::moduleOnParamId (P::Saturate) };
        case Group::Space:    return { Params::moduleOnParamId (P::Space) };
        case Group::Fx:       return { Params::moduleOnParamId (P::Fx) };
        case Group::count:    break;
    }
    return {};
}

const std::vector<Preset>& presets (Group g) { return table (g); }

juce::StringArray presetNames (Group g)
{
    juce::StringArray names;
    for (const auto& p : table (g))
        names.add (p.name);
    return names;
}

std::optional<Group> groupForSlot (Params::ModuleSlot slot)
{
    switch (slot)
    {
        case P::Tone:     return Group::Tone;
        case P::Comp:
        case P::DeEss:    return Group::Dynamics;
        case P::Saturate: return Group::Saturate;
        case P::Fx:       return Group::Fx;
        case P::Space:    return Group::Space;
        default:          return std::nullopt;
    }
}

void apply (juce::AudioProcessorValueTreeState& apvts, Group g, int presetIndex)
{
    const auto& list = table (g);
    if (! juce::isPositiveAndBelow (presetIndex, (int) list.size()))
        return;

    const auto& preset = list[static_cast<size_t> (presetIndex)];

    auto set = [] (juce::RangedAudioParameter& param, float normalised)
    {
        if (std::abs (param.getValue() - normalised) < 1.0e-7f)
            return;
        param.beginChangeGesture();
        param.setValueNotifyingHost (normalised);
        param.endChangeGesture();
    };

    for (const auto& id : parameterIds (g))
        if (auto* param = apvts.getParameter (id))
            set (*param, targetFor (*param, preset, id));

    for (const auto& id : onParameterIds (g))
        if (auto* param = apvts.getParameter (id))
            set (*param, 1.0f);
}

int findMatch (juce::AudioProcessorValueTreeState& apvts, Group g)
{
    const auto& list = table (g);
    for (int i = 0; i < (int) list.size(); ++i)
    {
        bool matches = true;
        for (const auto& id : parameterIds (g))
        {
            auto* param = apvts.getParameter (id);
            if (param == nullptr)
                continue;
            if (std::abs (param->getValue() - targetFor (*param, list[static_cast<size_t> (i)], id)) > 0.002f)
            {
                matches = false;
                break;
            }
        }
        if (matches)
            return i;
    }
    return -1;
}
}

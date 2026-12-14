#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Stable parameter IDs, ranges, and defaults for YoVox.
//
// Per CLAUDE.md ground rule #1: every audio setting is exactly one APVTS
// parameter here. Quick Mode controls later milestones add are either a view
// of one of these parameters, or one of the five macro parameters from
// SPEC_DSP.md Section 2 (also declared here once that milestone starts).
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

    // The XML state's stateVersion attribute (CLAUDE.md Section 2, SPEC_DSP.md
    // 1.1). Bump this and write migration code in PluginProcessor if the saved
    // state's structure ever needs to change.
    constexpr int currentStateVersion = 1;

    inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { inTrim, currentStateVersion },
            "Input Trim",
            juce::NormalisableRange<float> (inTrimMinDb, inTrimMaxDb, 0.01f),
            0.0f,
            juce::AudioParameterFloatAttributes()
                .withLabel ("dB")
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })));

        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { outGain, currentStateVersion },
            "Output Gain",
            juce::NormalisableRange<float> (outGainMinDb, outGainMaxDb, 0.01f),
            0.0f,
            juce::AudioParameterFloatAttributes()
                .withLabel ("dB")
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })));

        params.push_back (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { bypass, currentStateVersion },
            "Bypass",
            false));

        return { params.begin(), params.end() };
    }
}

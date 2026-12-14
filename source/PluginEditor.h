#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

// M1 scope: the smallest possible working editor so the plugin loads and is
// testable in a host. The real Quick/Studio UI from SPEC_UI.md is built in
// later milestones (M2 shell, M8 polish) on top of this same processor and
// the same parameters, per CLAUDE.md ground rule 5 (UI mode is presentation
// only).
class YoVoxAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit YoVoxAudioProcessorEditor (YoVoxAudioProcessor&);
    ~YoVoxAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    YoVoxAudioProcessor& processorRef;

    juce::Label titleLabel;

    juce::Slider inTrimSlider;
    juce::Label  inTrimLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inTrimAttachment;

    juce::Slider outGainSlider;
    juce::Label  outGainLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outGainAttachment;

    juce::ToggleButton bypassButton { "Bypass" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YoVoxAudioProcessorEditor)
};

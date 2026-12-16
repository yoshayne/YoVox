#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../Parameters.h"

// Pitch module controls (SPEC_UI.md Section 2). Every control is a direct
// view of one APVTS parameter through a JUCE attachment, so Quick and Studio
// edit exactly the same values (CLAUDE.md ground rule 1).
//
// Both modes show Key, Scale, Retune, Correction, Flex-Tune and Humanize
// (SPEC_UI.md 2.2). Studio adds Voice Range, Latency Mode, and the 12-note
// custom mask (used when Scale = Custom). Lays itself out in a wide area
// (Quick) or a narrow side panel (Studio).
// Functional layout only - the visual design pass is M11.
class PitchControls final : public juce::Component
{
public:
    explicit PitchControls (juce::AudioProcessorValueTreeState& apvts);

    void setStudioMode (bool studio);

    void resized() override;

private:
    void updateNoteMaskEnablement();

    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    juce::ComboBox keyBox, scaleBox, voiceRangeBox, latencyModeBox;
    juce::Label keyLabel, scaleLabel, voiceRangeLabel, latencyModeLabel;

    juce::Slider retuneSlider, amountSlider, flexSlider, humanizeSlider;
    juce::Label retuneLabel, amountLabel, flexLabel, humanizeLabel;

    juce::Label noteMaskLabel;
    std::array<juce::TextButton, Params::numNoteMaskSlots> noteMaskButtons;

    std::unique_ptr<ComboAttachment> keyAttachment, scaleAttachment, voiceRangeAttachment, latencyModeAttachment;
    std::unique_ptr<SliderAttachment> retuneAttachment, amountAttachment, flexAttachment, humanizeAttachment;
    std::array<std::unique_ptr<ButtonAttachment>, Params::numNoteMaskSlots> noteMaskAttachments;

    bool studioMode = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchControls)
};

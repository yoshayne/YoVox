#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../Parameters.h"
#include "KeyScalePicker.h"

// Pitch module controls (SPEC_UI.md Section 2). Every control is a direct
// view of one APVTS parameter through a JUCE attachment, so Quick and Studio
// edit exactly the same values (CLAUDE.md ground rule 1).
//
// Both modes show the key/scale picker (Flats/Sharps, 12 keys, scales; with
// Scale = Custom the key grid edits the custom note mask) and the Retune,
// Correction, Flex-Tune and Humanize knobs. Studio adds Voice Range and
// Latency Mode. Lays itself out in a wide area (Quick: picker on the left,
// knobs beside it) or a narrow side panel (Studio: picker on top).
class PitchControls final : public juce::Component
{
public:
    explicit PitchControls (juce::AudioProcessorValueTreeState& apvts);

    void setStudioMode (bool studio);

    // Quick (M12a): the knobs sit in two columns either side of the pitch
    // orb and the picker uses its compact one-row layout underneath. The
    // areas are in this component's own coordinates.
    void setQuickAreas (juce::Rectangle<int> leftKnobs, juce::Rectangle<int> rightKnobs, juce::Rectangle<int> pickerArea);

    KeyScalePicker& getPicker() noexcept { return picker; }

    void resized() override;

private:
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    KeyScalePicker picker;

    juce::ComboBox voiceRangeBox, latencyModeBox;
    juce::Label voiceRangeLabel, latencyModeLabel;

    juce::Slider retuneSlider, amountSlider, flexSlider, humanizeSlider;
    juce::Label retuneLabel, amountLabel, flexLabel, humanizeLabel;

    std::unique_ptr<ComboAttachment> voiceRangeAttachment, latencyModeAttachment;
    std::unique_ptr<SliderAttachment> retuneAttachment, amountAttachment, flexAttachment, humanizeAttachment;

    bool studioMode = false;
    juce::Rectangle<int> quickLeft, quickRight, quickPicker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchControls)
};

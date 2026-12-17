#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../Parameters.h"

// Key and scale picker for pitch correction (added after M9 at Shayne's
// request). Every button is a view of a real parameter (CLAUDE.md ground
// rule 1):
//   - Flats / Sharps: how note names are spelled everywhere in the UI
//     (presentation state saved with the project, never audio).
//   - 12 key buttons in a 3 x 4 grid: pick the Key. The key is filled
//     gold, the other notes of the scale are shown in gold text, notes
//     outside the scale are dimmed. With Scale = Custom the same grid turns
//     each note of the custom mask on or off. With Chromatic the key is not
//     used, so the grid is dimmed.
//   - Scale buttons: Major, Minor, Pent Maj, Pent Min, Harm Maj, Harm Min,
//     Dorian, Blues, Chromatic, Custom.
// A line underneath spells out the notes the voice is tuned to.
class KeyScalePicker final : public juce::Component,
                             private juce::ValueTree::Listener
{
public:
    explicit KeyScalePicker (juce::AudioProcessorValueTreeState& apvts);
    ~KeyScalePicker() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override { refresh(); }

    // Compact (Quick, M12a): flats/sharps and the 12 keys on one row, the
    // scales in two rows of five, the notes line under them.
    void setCompact (bool shouldBeCompact);

    // For tests.
    juce::TextButton& getKeyButton (int pitchClass) { return keyButtons[(size_t) pitchClass]; }
    juce::TextButton& getScaleButton (Params::Scale s) { return scaleButtons[(size_t) s]; }
    juce::TextButton& getFlatsButton() { return flatsButton; }
    juce::TextButton& getSharpsButton() { return sharpsButton; }
    juce::String getNotesText() const { return notesLabel.getText(); }

    // The order the scale buttons appear in (two per row).
    static constexpr std::array<Params::Scale, Params::numScales> scaleOrder {
        Params::Scale::Major, Params::Scale::Minor,
        Params::Scale::PentatonicMajor, Params::Scale::PentatonicMinor,
        Params::Scale::HarmonicMajor, Params::Scale::HarmonicMinor,
        Params::Scale::Dorian, Params::Scale::Blues,
        Params::Scale::Chromatic, Params::Scale::Custom
    };

private:
    void refresh();
    void keyClicked (int pitchClass);
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { refresh(); } // project reload swaps the state tree

    juce::AudioProcessorValueTreeState& apvts;

    juce::TextButton flatsButton { "Flats" }, sharpsButton { "Sharps" };
    std::array<juce::TextButton, 12> keyButtons;
    std::array<juce::TextButton, Params::numScales> scaleButtons;
    juce::Label notesLabel;

    std::unique_ptr<juce::ParameterAttachment> keyAttachment, scaleAttachment;
    std::array<std::unique_ptr<juce::ParameterAttachment>, Params::numNoteMaskSlots> maskAttachments;

    bool compact = false;
    int currentKey = Params::keyDefaultIndex;
    int currentScale = Params::scaleDefaultIndex;
    std::array<bool, 12> mask {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyScalePicker)
};

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../ModulePresets.h"

// The per-module preset menu (M11d), shown at the top of the Tone, Comp,
// De-Ess, Saturate, FX and Space panels in both Quick and Studio mode
// (Comp and De-Ess share the Dynamics menu). Picking a preset sets that
// module's parameters only. While the module's settings still match a
// preset, the menu shows its name; after any change it shows "Custom".
// Presentation only: it never touches the audio thread directly.
class ModulePresetBar final : public juce::Component,
                              private juce::Timer
{
public:
    explicit ModulePresetBar (juce::AudioProcessorValueTreeState&);
    ~ModulePresetBar() override;

    // Which group's menu to show; none hides the bar's contents.
    void setGroup (std::optional<ModulePresets::Group>);
    std::optional<ModulePresets::Group> getGroup() const { return group; }

    juce::ComboBox& getBox() { return box; }
    void refreshSelection();     // also runs a few times a second on its own

    void resized() override;

private:
    void timerCallback() override { refreshSelection(); }
    void step (int delta);

    juce::AudioProcessorValueTreeState& apvts;
    std::optional<ModulePresets::Group> group;

    juce::Label label;
    juce::ComboBox box;
    juce::TextButton prevButton { "<" }, nextButton { ">" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulePresetBar)
};

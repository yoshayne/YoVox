#pragma once

#include <functional>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../ModulePresets.h"
#include "Theme.h"

// Small pieces of the M12a editor shell.

//==============================================================================
// The small button in a Quick panel's header that opens that module's
// preset menu (the M11d module presets). A tick marks the preset that
// still matches the module's settings. Picking one sets that module's
// controls only, exactly like the Studio preset bar.
class ModulePresetButton final : public juce::Button
{
public:
    ModulePresetButton (juce::AudioProcessorValueTreeState&, ModulePresets::Group);

    ModulePresets::Group getGroup() const noexcept { return group; }
    juce::PopupMenu buildMenu() const;      // the menu it shows (for tests)
    void choose (int presetIndex);          // what a menu pick does

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void clicked() override;

private:
    juce::AudioProcessorValueTreeState& apvts;
    ModulePresets::Group group;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulePresetButton)
};

//==============================================================================
// A page button on the left rail: an icon over a caption, gold when active.
class RailButton final : public juce::Button
{
public:
    enum class Icon { vocal, chain, presets, settings };
    RailButton (const juce::String& name, Icon);

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Icon icon;
};

//==============================================================================
// The Settings page (M12a): Look (Silver / Black), Latency mode, Note
// names and Window size. Look and Window size are per-computer
// preferences; Latency mode is the plugin's latencyMode parameter and Note
// names the presentation property that the key picker also sets.
class SettingsView final : public juce::Component,
                           private juce::ValueTree::Listener,
                           private juce::ChangeListener
{
public:
    SettingsView (juce::AudioProcessorValueTreeState&, std::function<void (double)> setWindowScale,
                  std::function<double()> getWindowScale);
    ~SettingsView() override;

    static const juce::Array<double>& windowScales();   // 0.75 .. 1.5

    juce::TextButton& getSilverButton() { return silverButton; }
    juce::TextButton& getBlackButton() { return blackButton; }
    juce::ComboBox& getSizeBox() { return sizeBox; }
    juce::ComboBox& getLatencyBox() { return latencyBox; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { refresh(); }

    // Tests switch the look without writing the settings file.
    bool persistLook = true;

private:
    void refresh();
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { refresh(); }

    juce::AudioProcessorValueTreeState& apvts;
    std::function<void (double)> setScale;
    std::function<double()> getScale;

    juce::TextButton silverButton { "Silver" }, blackButton { "Black" };
    juce::TextButton sharpsButton { "Sharps (C#)" }, flatsButton { "Flats (Db)" };
    juce::ComboBox latencyBox, sizeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> latencyAttachment;

    struct Row { juce::String title, note; juce::Rectangle<int> area; };
    std::array<Row, 4> rows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsView)
};

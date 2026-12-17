#include "ModulePresetBar.h"

ModulePresetBar::ModulePresetBar (juce::AudioProcessorValueTreeState& state) : apvts (state)
{
    setComponentID ("modulePresetBar");

    label.setJustificationType (juce::Justification::centredRight);
    label.setFont (juce::FontOptions (14.0f));
    addAndMakeVisible (label);

    box.setComponentID ("modulePresetBox");
    box.setTextWhenNothingSelected ("Custom");
    box.setTooltip ("Module presets: set this module's controls only. The rest of the chain stays as it is.");
    box.onChange = [this]
    {
        const int index = box.getSelectedId() - 1;
        if (group.has_value() && index >= 0)
            ModulePresets::apply (apvts, *group, index);
    };
    addAndMakeVisible (box);

    prevButton.setComponentID ("modulePresetPrev");
    nextButton.setComponentID ("modulePresetNext");
    prevButton.setTooltip ("Previous preset");
    nextButton.setTooltip ("Next preset");
    prevButton.onClick = [this] { step (-1); };
    nextButton.onClick = [this] { step (+1); };
    addAndMakeVisible (prevButton);
    addAndMakeVisible (nextButton);

    startTimerHz (5);
}

ModulePresetBar::~ModulePresetBar()
{
    stopTimer();
}

void ModulePresetBar::setGroup (std::optional<ModulePresets::Group> newGroup)
{
    if (newGroup == group)
        return;

    group = newGroup;
    box.clear (juce::dontSendNotification);

    if (group.has_value())
    {
        box.addItemList (ModulePresets::presetNames (*group), 1);
        label.setText (ModulePresets::groupName (*group) + " presets", juce::dontSendNotification);
    }
    else
    {
        label.setText ({}, juce::dontSendNotification);
    }

    refreshSelection();
}

void ModulePresetBar::refreshSelection()
{
    if (! group.has_value())
        return;

    const int match = ModulePresets::findMatch (apvts, *group);
    if (box.getSelectedId() != match + 1)
        box.setSelectedId (match + 1, juce::dontSendNotification);  // 0 = nothing selected = "Custom"
}

void ModulePresetBar::step (int delta)
{
    if (! group.has_value())
        return;

    const int count = box.getNumItems();
    if (count == 0)
        return;

    int index = box.getSelectedId() - 1;
    if (index < 0)
        index = delta > 0 ? -1 : 0;           // from "Custom": next is the first, previous is the last
    index = (index + delta + count) % count;
    box.setSelectedId (index + 1, juce::sendNotificationSync);
}

void ModulePresetBar::resized()
{
    auto area = getLocalBounds();
    auto right = area.removeFromRight (juce::jmin (area.getWidth(), 300));
    nextButton.setBounds (right.removeFromRight (26));
    box.setBounds (right.removeFromRight (right.getWidth() - 26));
    prevButton.setBounds (right);
    label.setBounds (area.withTrimmedRight (8));
}

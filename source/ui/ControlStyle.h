#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "MeterComponents.h"

// Shared look for the module views' knobs, sliders, labels and buttons
// (functional styling; the visual design pass is M11).
namespace ControlStyle
{
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    inline void label (juce::Component& owner, juce::Label& l, juce::Component& attachTo, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (juce::Font (juce::FontOptions (14.0f)));
        l.setColour (juce::Label::textColourId, YoVoxColours::textDim);
        l.setJustificationType (juce::Justification::centred);
        l.attachToComponent (&attachTo, false);
        owner.addAndMakeVisible (l);
    }

    inline void knob (juce::Component& owner, juce::Slider& s, juce::Label& l, const juce::String& text, int textBoxWidth = 80)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textBoxWidth, 20);
        s.setColour (juce::Slider::rotarySliderFillColourId, YoVoxColours::gold);
        owner.addAndMakeVisible (s);
        label (owner, l, s, text);
    }

    inline void verticalSlider (juce::Component& owner, juce::Slider& s, juce::Label& l, const juce::String& text)
    {
        s.setSliderStyle (juce::Slider::LinearVertical);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 20);
        s.setColour (juce::Slider::trackColourId, YoVoxColours::gold);
        s.setColour (juce::Slider::thumbColourId, YoVoxColours::gold.brighter (0.2f));
        owner.addAndMakeVisible (s);
        label (owner, l, s, text);
    }

    inline void toggle (juce::Component& owner, juce::TextButton& b, const juce::String& text)
    {
        b.setButtonText (text);
        b.setClickingTogglesState (true);
        b.setColour (juce::TextButton::buttonOnColourId, YoVoxColours::gold);
        b.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        owner.addAndMakeVisible (b);
    }

    inline void combo (juce::Component& owner, juce::ComboBox& box, const juce::StringArray& choices)
    {
        box.addItemList (choices, 1); // IDs 1..N in parameter order (ComboBoxAttachment)
        owner.addAndMakeVisible (box);
    }

    // Lay out a row of knobs evenly, leaving room for the label above each.
    inline void layoutRow (juce::Rectangle<int> area, std::initializer_list<juce::Component*> items, int maxWidth = 110)
    {
        const int count = (int) items.size();
        if (count == 0)
            return;

        area.removeFromTop (20);   // attached labels
        area.removeFromBottom (6); // gap before the next row's labels
        const int width = juce::jmin (maxWidth, area.getWidth() / count);
        auto row = area.withSizeKeepingCentre (width * count, area.getHeight());

        for (auto* c : items)
            c->setBounds (row.removeFromLeft (width).reduced (4, 0));
    }
}

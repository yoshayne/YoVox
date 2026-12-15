#include "PitchControls.h"

namespace
{
    constexpr int labelHeight = 18;
    constexpr int comboHeight = 26;
    const juce::Colour gold { 0xffD4A85A };
}

PitchControls::PitchControls (juce::AudioProcessorValueTreeState& apvts)
{
    auto setUpLabel = [this] (juce::Label& label, juce::Component& owner, const juce::String& text)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (juce::Font (juce::FontOptions (13.0f)));
        label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
        label.attachToComponent (&owner, false);
        addAndMakeVisible (label);
    };

    auto setUpCombo = [this, &setUpLabel] (juce::ComboBox& box, juce::Label& label,
                                           const juce::String& text, const juce::StringArray& choices)
    {
        // Item IDs must run 1..N in parameter order for ComboBoxAttachment.
        box.addItemList (choices, 1);
        addAndMakeVisible (box);
        setUpLabel (label, box, text);
    };

    auto setUpKnob = [this, &setUpLabel] (juce::Slider& slider, juce::Label& label,
                                          const juce::String& text, const juce::String& suffix)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        slider.setTextValueSuffix (suffix);
        slider.setColour (juce::Slider::rotarySliderFillColourId, gold);
        addAndMakeVisible (slider);
        setUpLabel (label, slider, text);
        label.setJustificationType (juce::Justification::centred);
    };

    setUpCombo (keyBox, keyLabel, "Key", Params::keyChoices);
    setUpCombo (scaleBox, scaleLabel, "Scale", Params::scaleChoices);
    setUpCombo (voiceRangeBox, voiceRangeLabel, "Voice Range", Params::voiceRangeChoices);
    setUpCombo (latencyModeBox, latencyModeLabel, "Latency", Params::latencyModeChoices);

    setUpKnob (retuneSlider, retuneLabel, "Retune Speed", " ms");
    setUpKnob (amountSlider, amountLabel, "Correction", " %");

    keyAttachment         = std::make_unique<ComboAttachment> (apvts, Params::key, keyBox);
    scaleAttachment       = std::make_unique<ComboAttachment> (apvts, Params::scale, scaleBox);
    voiceRangeAttachment  = std::make_unique<ComboAttachment> (apvts, Params::voiceRange, voiceRangeBox);
    latencyModeAttachment = std::make_unique<ComboAttachment> (apvts, Params::latencyMode, latencyModeBox);
    retuneAttachment      = std::make_unique<SliderAttachment> (apvts, Params::retuneSpeed, retuneSlider);
    amountAttachment      = std::make_unique<SliderAttachment> (apvts, Params::amount, amountSlider);

    noteMaskLabel.setText ("Custom notes (used when Scale = Custom)", juce::dontSendNotification);
    noteMaskLabel.setFont (juce::Font (juce::FontOptions (13.0f)));
    noteMaskLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    addAndMakeVisible (noteMaskLabel);

    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
    {
        auto& button = noteMaskButtons[static_cast<size_t> (i)];
        button.setButtonText (Params::keyChoices[i]);
        button.setClickingTogglesState (true);
        button.setColour (juce::TextButton::buttonOnColourId, gold);
        button.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        addAndMakeVisible (button);

        noteMaskAttachments[static_cast<size_t> (i)] = std::make_unique<ButtonAttachment> (
            apvts, Params::noteMaskParamIds[static_cast<size_t> (i)], button);
    }

    // The attachment drives the combo through its own listener, so onChange
    // is free for us and also fires when automation or a state reload
    // changes the scale.
    scaleBox.onChange = [this] { updateNoteMaskEnablement(); };
    updateNoteMaskEnablement();

    setStudioMode (false);
}

void PitchControls::setStudioMode (bool studio)
{
    studioMode = studio;

    voiceRangeBox.setVisible (studio);
    latencyModeBox.setVisible (studio);
    noteMaskLabel.setVisible (studio);
    for (auto& button : noteMaskButtons)
        button.setVisible (studio);

    resized();
}

void PitchControls::updateNoteMaskEnablement()
{
    const bool custom = scaleBox.getSelectedItemIndex() == static_cast<int> (Params::Scale::Custom);

    for (auto& button : noteMaskButtons)
        button.setEnabled (custom);

    noteMaskLabel.setAlpha (custom ? 1.0f : 0.5f);
}

void PitchControls::resized()
{
    auto area = getLocalBounds();

    // Row 1: Key and Scale (labels sit in the strip above each control).
    area.removeFromTop (labelHeight);
    auto row1 = area.removeFromTop (comboHeight);
    keyBox.setBounds (row1.removeFromLeft (80));
    row1.removeFromLeft (10);
    scaleBox.setBounds (row1.removeFromLeft (150));

    // Row 2: the two knobs, then (Studio) Voice Range and Latency stacked.
    area.removeFromTop (8 + labelHeight);
    auto row2 = area.removeFromTop (90);
    retuneSlider.setBounds (row2.removeFromLeft (100));
    amountSlider.setBounds (row2.removeFromLeft (100));

    if (studioMode)
    {
        row2.removeFromLeft (16);
        auto column = row2.removeFromLeft (130);
        voiceRangeBox.setBounds (column.removeFromTop (comboHeight));
        column.removeFromTop (8 + labelHeight);
        latencyModeBox.setBounds (column.removeFromTop (comboHeight));

        // Row 3: the custom note mask.
        area.removeFromTop (6);
        noteMaskLabel.setBounds (area.removeFromTop (labelHeight));
        auto row3 = area.removeFromTop (comboHeight);
        const int buttonWidth = juce::jmin (36, row3.getWidth() / Params::numNoteMaskSlots);

        for (auto& button : noteMaskButtons)
            button.setBounds (row3.removeFromLeft (buttonWidth).reduced (1, 0));
    }
}

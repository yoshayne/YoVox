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
    setUpKnob (flexSlider, flexLabel, "Flex-Tune", "");
    setUpKnob (humanizeSlider, humanizeLabel, "Humanize", "");

    keyAttachment         = std::make_unique<ComboAttachment> (apvts, Params::key, keyBox);
    scaleAttachment       = std::make_unique<ComboAttachment> (apvts, Params::scale, scaleBox);
    voiceRangeAttachment  = std::make_unique<ComboAttachment> (apvts, Params::voiceRange, voiceRangeBox);
    latencyModeAttachment = std::make_unique<ComboAttachment> (apvts, Params::latencyMode, latencyModeBox);
    retuneAttachment      = std::make_unique<SliderAttachment> (apvts, Params::retuneSpeed, retuneSlider);
    amountAttachment      = std::make_unique<SliderAttachment> (apvts, Params::amount, amountSlider);
    flexAttachment        = std::make_unique<SliderAttachment> (apvts, Params::flexTune, flexSlider);
    humanizeAttachment    = std::make_unique<SliderAttachment> (apvts, Params::humanize, humanizeSlider);

    flexSlider.setTooltip ("Keeps this much of your vibrato and scoops while the note centre is still tuned. 0 = flatten everything.");
    humanizeSlider.setTooltip ("Relaxes correction the longer a note is held; note starts stay tight.");
    retuneSlider.setTooltip ("How long a correction takes. 0 ms = instant, robotic hard-tune.");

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
    const bool narrow = area.getWidth() < 420;

    // Row 1: Key and Scale (labels sit in the strip above each control).
    area.removeFromTop (labelHeight);
    auto row1 = area.removeFromTop (comboHeight);
    keyBox.setBounds (row1.removeFromLeft (80));
    row1.removeFromLeft (10);
    scaleBox.setBounds (row1.removeFromLeft (juce::jmin (150, row1.getWidth())));

    // Knobs: one row of four when wide, a 2 x 2 grid when narrow.
    juce::Slider* knobs[] = { &retuneSlider, &amountSlider, &flexSlider, &humanizeSlider };
    const int knobWidth = narrow ? juce::jmin (110, area.getWidth() / 2) : 100;
    constexpr int knobHeight = 86;

    area.removeFromTop (8 + labelHeight);
    auto knobRow = area.removeFromTop (knobHeight);
    for (int i = 0; i < 4; ++i)
    {
        if (narrow && i == 2)
        {
            area.removeFromTop (6 + labelHeight);
            knobRow = area.removeFromTop (knobHeight);
        }
        knobs[i]->setBounds (knobRow.removeFromLeft (knobWidth));
    }

    if (! studioMode)
        return;

    // Voice Range and Latency side by side.
    area.removeFromTop (8 + labelHeight);
    auto comboRow = area.removeFromTop (comboHeight);
    const int comboWidth = juce::jmin (130, (comboRow.getWidth() - 10) / 2);
    voiceRangeBox.setBounds (comboRow.removeFromLeft (comboWidth));
    comboRow.removeFromLeft (10);
    latencyModeBox.setBounds (comboRow.removeFromLeft (comboWidth));

    // The custom note mask: one row of 12, or two rows of 6 when narrow.
    area.removeFromTop (8);
    noteMaskLabel.setBounds (area.removeFromTop (labelHeight));
    const int perRow = area.getWidth() >= 12 * 30 ? 12 : 6;
    const int buttonWidth = juce::jmin (36, area.getWidth() / perRow);

    juce::Rectangle<int> maskRow;
    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
    {
        if (i % perRow == 0)
            maskRow = area.removeFromTop (comboHeight + 2);
        noteMaskButtons[(size_t) i].setBounds (maskRow.removeFromLeft (buttonWidth).reduced (1, 1));
    }
}

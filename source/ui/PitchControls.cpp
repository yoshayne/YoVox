#include "PitchControls.h"
#include "Theme.h"

namespace
{
    constexpr int labelHeight = 18;
    constexpr int comboHeight = 26;
}

PitchControls::PitchControls (juce::AudioProcessorValueTreeState& apvts) : picker (apvts)
{
    addAndMakeVisible (picker);

    auto setUpLabel = [this] (juce::Label& label, juce::Component& owner, const juce::String& text)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (juce::Font (juce::FontOptions (13.0f)));
        YoVoxTheme::setRole (label, YoVoxTheme::Role::dim);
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
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 20);
        slider.setTextValueSuffix (suffix);
        addAndMakeVisible (slider);
        setUpLabel (label, slider, text);
        label.setJustificationType (juce::Justification::centred);
    };

    setUpCombo (voiceRangeBox, voiceRangeLabel, "Voice Range", Params::voiceRangeChoices);
    setUpCombo (latencyModeBox, latencyModeLabel, "Latency", Params::latencyModeChoices);

    setUpKnob (retuneSlider, retuneLabel, "Retune", " ms");
    setUpKnob (amountSlider, amountLabel, "Correction", " %");
    setUpKnob (flexSlider, flexLabel, "Flex-Tune", "");
    setUpKnob (humanizeSlider, humanizeLabel, "Humanize", "");

    voiceRangeAttachment  = std::make_unique<ComboAttachment> (apvts, Params::voiceRange, voiceRangeBox);
    latencyModeAttachment = std::make_unique<ComboAttachment> (apvts, Params::latencyMode, latencyModeBox);
    retuneAttachment      = std::make_unique<SliderAttachment> (apvts, Params::retuneSpeed, retuneSlider);
    amountAttachment      = std::make_unique<SliderAttachment> (apvts, Params::amount, amountSlider);
    flexAttachment        = std::make_unique<SliderAttachment> (apvts, Params::flexTune, flexSlider);
    humanizeAttachment    = std::make_unique<SliderAttachment> (apvts, Params::humanize, humanizeSlider);

    flexSlider.setTooltip ("Keeps this much of your vibrato and scoops while the note centre is still tuned. 0 = flatten everything.");
    humanizeSlider.setTooltip ("Relaxes correction the longer a note is held; note starts stay tight.");
    retuneSlider.setTooltip ("How long a correction takes. 0 ms = instant, robotic hard-tune.");

    setStudioMode (false);
}

void PitchControls::setStudioMode (bool studio)
{
    studioMode = studio;
    picker.setCompact (! studio);
    voiceRangeBox.setVisible (studio);
    latencyModeBox.setVisible (studio);
    resized();
}

void PitchControls::setQuickAreas (juce::Rectangle<int> leftKnobs, juce::Rectangle<int> rightKnobs, juce::Rectangle<int> pickerArea)
{
    quickLeft = leftKnobs;
    quickRight = rightKnobs;
    quickPicker = pickerArea;
    resized();
}

void PitchControls::resized()
{
    auto area = getLocalBounds();
    juce::Slider* knobs[] = { &retuneSlider, &amountSlider, &flexSlider, &humanizeSlider };
    constexpr int knobHeight = 86;

    if (! studioMode && ! quickPicker.isEmpty())
    {
        // Quick (M12a): two knobs either side of the orb, picker below.
        picker.setBounds (quickPicker);
        for (auto [column, first] : { std::pair { quickLeft, 0 }, std::pair { quickRight, 2 } })
        {
            auto col = column;
            const int h = col.getHeight() / 2;
            for (int k = 0; k < 2; ++k)
            {
                auto cell = col.removeFromTop (h);
                cell.removeFromTop (labelHeight);
                const int size = juce::jmin (cell.getWidth(), cell.getHeight() - 6);
                knobs[first + k]->setBounds (cell.withSizeKeepingCentre (cell.getWidth(), size));
            }
        }
        return;
    }

    if (! studioMode)
    {
        // Quick: the picker on the left, the four knobs in a 2 x 2 grid beside it.
        picker.setBounds (area.removeFromLeft (juce::jmin (240, area.getWidth() / 2)));
        area.removeFromLeft (16);

        const int knobWidth = juce::jmin (110, area.getWidth() / 2);
        auto grid = area.withSizeKeepingCentre (knobWidth * 2, juce::jmin (area.getHeight(), 2 * (labelHeight + knobHeight) + 12));
        for (int row = 0; row < 2; ++row)
        {
            grid.removeFromTop (labelHeight);
            auto r = grid.removeFromTop (knobHeight);
            knobs[row * 2]->setBounds (r.removeFromLeft (knobWidth));
            knobs[row * 2 + 1]->setBounds (r);
            grid.removeFromTop (12);
        }
        return;
    }

    // Studio side panel: picker on top, then one row of four knobs, then
    // Voice Range and Latency side by side.
    const int pickerHeight = juce::jlimit (200, 290, area.getHeight() - (labelHeight + knobHeight + 8 + labelHeight + comboHeight + 8));
    picker.setBounds (area.removeFromTop (pickerHeight));

    area.removeFromTop (8 + labelHeight);
    auto knobRow = area.removeFromTop (knobHeight);
    const int knobWidth = knobRow.getWidth() / 4;
    for (auto* k : knobs)
        k->setBounds (knobRow.removeFromLeft (knobWidth));

    area.removeFromTop (8 + labelHeight);
    auto comboRow = area.removeFromTop (comboHeight);
    const int comboWidth = juce::jmin (130, (comboRow.getWidth() - 10) / 2);
    voiceRangeBox.setBounds (comboRow.removeFromLeft (comboWidth));
    comboRow.removeFromLeft (10);
    latencyModeBox.setBounds (comboRow.removeFromLeft (comboWidth));
}

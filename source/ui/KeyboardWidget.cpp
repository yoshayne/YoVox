#include "KeyboardWidget.h"

#include <cmath>

namespace
{
    const juce::Colour gold { 0xffD4A85A };

    // Pitch classes of the white keys, left to right, and where each black
    // key sits (as a fraction of the white-key width from the left edge).
    constexpr int whiteKeys[] = { 0, 2, 4, 5, 7, 9, 11 };
    constexpr std::pair<int, float> blackKeys[] = { { 1, 1.0f }, { 3, 2.0f }, { 6, 4.0f }, { 8, 5.0f }, { 10, 6.0f } };
}

KeyboardWidget::KeyboardWidget (YoVoxAudioProcessor& processor)
    : processorRef (processor)
{
    startTimerHz (30);
}

KeyboardWidget::~KeyboardWidget()
{
    stopTimer();
}

void KeyboardWidget::timerCallback()
{
    auto& apvts = processorRef.apvts;
    const int key = (int) std::round (apvts.getRawParameterValue (Params::key)->load());
    const int scale = (int) std::round (apvts.getRawParameterValue (Params::scale)->load());

    std::array<bool, 12> mask {};
    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
        mask[(size_t) i] = apvts.getRawParameterValue (Params::noteMaskParamIds[(size_t) i])->load() > 0.5f;

    std::array<bool, 12> newAllowed {};
    for (int pc = 0; pc < 12; ++pc)
        newAllowed[(size_t) pc] = Params::isPitchClassAllowed (pc, key, scale, mask);

    int newTarget = -1;
    const auto snapshot = processorRef.getPitchCorrectorSnapshot();
    if (snapshot.targetF0Hz > 0.0f)
    {
        const float refHz = apvts.getRawParameterValue (Params::refTuning)->load();
        const int targetMidi = juce::roundToInt (69.0f + 12.0f * std::log2 (snapshot.targetF0Hz / refHz));
        newTarget = ((targetMidi % 12) + 12) % 12;
    }

    if (newAllowed != allowed || newTarget != targetPitchClass)
    {
        allowed = newAllowed;
        targetPitchClass = newTarget;
        repaint();
    }
}

void KeyboardWidget::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    const float whiteWidth = bounds.getWidth() / 7.0f;

    auto keyColour = [this] (int pc, bool black)
    {
        if (pc == targetPitchClass && allowed[(size_t) pc])
            return gold;                                   // the note being aimed for
        if (allowed[(size_t) pc])
            return black ? gold.withAlpha (0.55f) : gold.withAlpha (0.4f); // in the scale
        return black ? juce::Colour (0xff15161a) : juce::Colour (0xff3a3d45); // outside the scale: never lit
    };

    for (int i = 0; i < 7; ++i)
    {
        const int pc = whiteKeys[i];
        auto key = juce::Rectangle<float> (bounds.getX() + (float) i * whiteWidth, bounds.getY(), whiteWidth, bounds.getHeight()).reduced (1.0f, 0.0f);
        g.setColour (keyColour (pc, false));
        g.fillRoundedRectangle (key, 3.0f);

        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.drawText (Params::keyChoices[pc], key.removeFromBottom (16.0f), juce::Justification::centred);
    }

    const float blackWidth = whiteWidth * 0.6f;
    const float blackHeight = bounds.getHeight() * 0.58f;
    for (auto [pc, position] : blackKeys)
    {
        auto key = juce::Rectangle<float> (bounds.getX() + position * whiteWidth - blackWidth * 0.5f, bounds.getY(), blackWidth, blackHeight);
        g.setColour (juce::Colour (0xff0d0e10));
        g.fillRoundedRectangle (key.expanded (1.0f), 3.0f);
        g.setColour (keyColour (pc, true));
        g.fillRoundedRectangle (key.reduced (2.0f), 2.0f);
    }
}

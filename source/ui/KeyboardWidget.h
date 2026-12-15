#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"

// One-octave, scale-aware keyboard for Quick mode (SPEC_UI.md 2.2 and 3).
// Lights only the notes the active key/scale/mask allows; the note the
// engine is currently aiming for is brightest. Notes outside the scale are
// never lit. Reads published engine data on a timer; never simulated.
class KeyboardWidget final : public juce::Component,
                              private juce::Timer
{
public:
    explicit KeyboardWidget (YoVoxAudioProcessor& processor);
    ~KeyboardWidget() override;

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processorRef;
    int targetPitchClass = -1;
    std::array<bool, 12> allowed {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyboardWidget)
};

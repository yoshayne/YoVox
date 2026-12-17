#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"

// The Quick-mode pitch orb (SPEC_UI.md 1, M12a): a machined bezel around a
// dark glass sphere. The centre shows the note being sung, how many cents
// it is off and the note it is being tuned to; the ring of ticks marks
// -50..+50 cents with a live marker. The glass glows with the input level,
// read from the engine (CLAUDE.md ground rule 6). The circular spectrum
// that pulses with the voice replaces the glow in M12b.
class PitchOrb final : public juce::Component,
                       public juce::SettableTooltipClient,
                       private juce::Timer
{
public:
    explicit PitchOrb (YoVoxAudioProcessor&);
    ~PitchOrb() override;

    void paint (juce::Graphics&) override;

    // What the orb is showing now (for tests).
    juce::String getNoteText() const { return noteText; }
    juce::String getTargetText() const { return targetText; }
    bool isShowingVoiced() const { return voiced; }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;

    juce::String noteText { "--" }, centsText, targetText, scaleText;
    float cents = 0.0f;
    float glow = 0.0f;        // smoothed input level, 0..1
    bool voiced = false;
    bool pitchOn = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchOrb)
};

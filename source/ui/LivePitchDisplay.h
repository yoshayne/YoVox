#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"

// Studio-mode live pitch display (SPEC_UI.md Section 3). M3 scope: detected
// note, cents (from the nearest equal-tempered semitone - there is no scale
// target yet, that arrives with the quantiser in M4), confidence, and
// voicing state. Driven entirely by PitchDetector's published data via a
// timer poll - never simulated (CLAUDE.md ground rule 6).
class LivePitchDisplay final : public juce::Component,
                                private juce::Timer
{
public:
    explicit LivePitchDisplay (YoVoxAudioProcessor& processor);
    ~LivePitchDisplay() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processorRef;

    juce::Label noteLabel;
    juce::Label centsLabel;
    juce::Label confidenceLabel;
    juce::Label voicingLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LivePitchDisplay)
};

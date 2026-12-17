#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"
#include "SpectrumAnalyzer.h"

// The Quick-mode pitch orb (SPEC_UI.md 1, M12a): a machined bezel around a
// dark glass sphere. The centre shows the note being sung, how many cents
// it is off and the note it is being tuned to; the ring of ticks marks
// -50..+50 cents with a live marker. M12b: around the note, a circular
// spectrum of the incoming voice (80 bars: 40 bands mirrored left and
// right, lows at the bottom, highs at the top) and a glowing core that
// pulses with the voice's level. Both come from the engine (its own
// analyzer feed and input peak), never simulated (CLAUDE.md ground rule 6).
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

    // The circular spectrum (for tests): bar levels 0..1, one per band,
    // lows first; the band a frequency falls in.
    static constexpr int numBands = 40;
    float getBandLevel (int band) const { return bandLevels[(size_t) juce::jlimit (0, numBands - 1, band)]; }
    static int bandForFrequency (float hz);
    static float bandCentreHz (int band);

    // Pull the latest audio from the engine's orb feed now (tests; the
    // timer does it 30 times a second while the orb is on screen).
    void updateSpectrum (bool force = false);

private:
    void timerCallback() override;
    void visibilityChanged() override;
    void drawSpectrum (juce::Graphics&, juce::Point<float> centre, float glassRadius, juce::Colour);

    YoVoxAudioProcessor& processor;

    juce::String noteText { "--" }, centsText, targetText, scaleText;
    float cents = 0.0f;
    float glow = 0.0f;        // smoothed input level, 0..1
    SpectrumAnalyzer analyzer;
    std::array<float, numBands> bandLevels {};
    bool voiced = false;
    bool pitchOn = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchOrb)
};

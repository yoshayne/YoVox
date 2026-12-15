#include "LivePitchDisplay.h"

#include <array>
#include <cmath>

namespace
{
    constexpr std::array<const char*, 12> noteNames {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };

    // f0Hz -> nearest equal-tempered note name/octave and signed cents
    // deviation from that note (SPEC_DSP.md 6.2's note formula, M3 scope: no
    // scale target yet, just the nearest chromatic note).
    struct NoteReading
    {
        juce::String name;
        float cents = 0.0f;
    };

    NoteReading nearestNote (float f0Hz, float refTuningHz)
    {
        const float midiFloat = 69.0f + 12.0f * std::log2 (f0Hz / refTuningHz);
        const int nearestMidi = (int) std::round (midiFloat);
        const float cents = (midiFloat - (float) nearestMidi) * 100.0f;

        const int noteIndex = ((nearestMidi % 12) + 12) % 12;
        const int octave = nearestMidi / 12 - 1;

        NoteReading reading;
        reading.name = juce::String (noteNames[static_cast<size_t> (noteIndex)]) + juce::String (octave);
        reading.cents = cents;
        return reading;
    }

    constexpr int pollHz = 30;
}

LivePitchDisplay::LivePitchDisplay (YoVoxAudioProcessor& processor)
    : processorRef (processor)
{
    auto setUpLabel = [this] (juce::Label& label, float fontSize)
    {
        label.setJustificationType (juce::Justification::centred);
        label.setFont (juce::Font (juce::FontOptions (fontSize, juce::Font::bold)));
        addAndMakeVisible (label);
    };

    setUpLabel (noteLabel, 36.0f);
    setUpLabel (centsLabel, 16.0f);
    setUpLabel (confidenceLabel, 14.0f);
    setUpLabel (voicingLabel, 14.0f);

    startTimerHz (pollHz);
    timerCallback();
}

LivePitchDisplay::~LivePitchDisplay()
{
    stopTimer();
}

void LivePitchDisplay::timerCallback()
{
    const auto snapshot = processorRef.getPitchSnapshot();
    const float refTuningHz = processorRef.apvts.getRawParameterValue (Params::refTuning)->load();

    if (snapshot.voiced && snapshot.f0Hz > 0.0f)
    {
        const auto reading = nearestNote (snapshot.f0Hz, refTuningHz);

        noteLabel.setText (reading.name, juce::dontSendNotification);
        centsLabel.setText ((reading.cents >= 0.0f ? "+" : "") + juce::String (reading.cents, 0) + " cents",
                             juce::dontSendNotification);
        voicingLabel.setText ("VOICED", juce::dontSendNotification);

        const auto gold = juce::Colour (0xffD4A85A);
        noteLabel.setColour (juce::Label::textColourId, gold);
        voicingLabel.setColour (juce::Label::textColourId, gold);
    }
    else
    {
        noteLabel.setText ("--", juce::dontSendNotification);
        centsLabel.setText ("", juce::dontSendNotification);
        voicingLabel.setText ("UNVOICED", juce::dontSendNotification);

        const auto dim = juce::Colours::white.withAlpha (0.5f);
        noteLabel.setColour (juce::Label::textColourId, dim);
        voicingLabel.setColour (juce::Label::textColourId, dim);
    }

    confidenceLabel.setText (juce::String ((int) std::round (snapshot.confidence * 100.0f)) + "% confidence",
                              juce::dontSendNotification);
}

void LivePitchDisplay::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff23262e));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
}

void LivePitchDisplay::resized()
{
    auto area = getLocalBounds().reduced (8);

    noteLabel.setBounds (area.removeFromTop (48));
    centsLabel.setBounds (area.removeFromTop (24));
    voicingLabel.setBounds (area.removeFromTop (22));
    confidenceLabel.setBounds (area.removeFromTop (22));
}

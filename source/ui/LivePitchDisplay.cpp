#include "LivePitchDisplay.h"
#include "YoVoxLookAndFeel.h"

#include <array>
#include <cmath>

namespace
{
    // f0Hz -> nearest equal-tempered note name/octave and signed cents
    // deviation from that note (SPEC_DSP.md 6.2's note formula, M3 scope: no
    // scale target yet, just the nearest chromatic note).
    struct NoteReading
    {
        juce::String name;
        float cents = 0.0f;
    };

    NoteReading nearestNote (float f0Hz, float refTuningHz, bool flats)
    {
        const float midiFloat = 69.0f + 12.0f * std::log2 (f0Hz / refTuningHz);
        const int nearestMidi = (int) std::round (midiFloat);
        const float cents = (midiFloat - (float) nearestMidi) * 100.0f;

        const int noteIndex = ((nearestMidi % 12) + 12) % 12;
        const int octave = nearestMidi / 12 - 1;

        NoteReading reading;
        reading.name = Params::noteName (noteIndex, flats) + juce::String (octave);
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
        label.setColour (juce::Label::textColourId, juce::Colour (0xffeceef2)); // always on the dark screen
        addAndMakeVisible (label);
    };

    setUpLabel (noteLabel, 36.0f);
    setUpLabel (centsLabel, 16.0f);
    setUpLabel (confidenceLabel, 14.0f);
    setUpLabel (voicingLabel, 14.0f);
    setUpLabel (targetLabel, 16.0f);
    setUpLabel (correctionLabel, 14.0f);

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
    const auto correction = processorRef.getPitchCorrectorSnapshot();
    const float refTuningHz = processorRef.apvts.getRawParameterValue (Params::refTuning)->load();

    if (snapshot.voiced && snapshot.f0Hz > 0.0f)
    {
        const auto reading = nearestNote (snapshot.f0Hz, refTuningHz, Params::prefersFlats (processorRef.apvts.state));

        noteLabel.setText (reading.name, juce::dontSendNotification);
        centsLabel.setText ((reading.cents >= 0.0f ? "+" : "") + juce::String (juce::roundToInt (reading.cents)) + " cents",
                             juce::dontSendNotification);
        voicingLabel.setText ("VOICED", juce::dontSendNotification);

        const auto gold = juce::Colour (0xffD4A85A);
        noteLabel.setColour (juce::Label::textColourId, gold);
        voicingLabel.setColour (juce::Label::textColourId, gold);

        if (correction.targetF0Hz > 0.0f)
        {
            // Target comes from the quantiser, already snapped to an allowed
            // note - its own nearest-note cents are always ~0 and not shown.
            const auto targetReading = nearestNote (correction.targetF0Hz, refTuningHz, Params::prefersFlats (processorRef.apvts.state));
            targetLabel.setText ("Target: " + targetReading.name, juce::dontSendNotification);
            correctionLabel.setText ((correction.correctionCents >= 0.0f ? "+" : "")
                                          + juce::String (juce::roundToInt (correction.correctionCents)) + " cents applied",
                                      juce::dontSendNotification);
        }
        else
        {
            targetLabel.setText ("Target: --", juce::dontSendNotification);
            correctionLabel.setText ("", juce::dontSendNotification);
        }

        const auto bright = juce::Colours::white.withAlpha (0.75f);
        targetLabel.setColour (juce::Label::textColourId, bright);
        correctionLabel.setColour (juce::Label::textColourId, bright);
    }
    else
    {
        noteLabel.setText ("--", juce::dontSendNotification);
        centsLabel.setText ("", juce::dontSendNotification);
        voicingLabel.setText ("UNVOICED", juce::dontSendNotification);
        targetLabel.setText ("Target: --", juce::dontSendNotification);
        correctionLabel.setText ("", juce::dontSendNotification);

        const auto dim = juce::Colours::white.withAlpha (0.5f);
        noteLabel.setColour (juce::Label::textColourId, dim);
        voicingLabel.setColour (juce::Label::textColourId, dim);
        targetLabel.setColour (juce::Label::textColourId, dim);
        correctionLabel.setColour (juce::Label::textColourId, dim);
    }

    confidenceLabel.setText (juce::String ((int) std::round (snapshot.confidence * 100.0f)) + "% confidence",
                              juce::dontSendNotification);
}

void LivePitchDisplay::paint (juce::Graphics& g)
{
    YoVoxLookAndFeel::drawScreen (g, getLocalBounds().toFloat(), 6.0f);
}

void LivePitchDisplay::resized()
{
    auto area = getLocalBounds().reduced (8);

    if (getWidth() > 3 * getHeight())
    {
        // Strip layout (Studio, under the note view): note on the left, the
        // other readouts in two rows of three.
        noteLabel.setBounds (area.removeFromLeft (110));
        const int columnWidth = area.getWidth() / 3;
        auto top = area.removeFromTop (area.getHeight() / 2);
        centsLabel.setBounds (top.removeFromLeft (columnWidth));
        voicingLabel.setBounds (top.removeFromLeft (columnWidth));
        confidenceLabel.setBounds (top);
        targetLabel.setBounds (area.removeFromLeft (columnWidth));
        correctionLabel.setBounds (area.removeFromLeft (columnWidth));
        return;
    }

    noteLabel.setBounds (area.removeFromTop (48));
    centsLabel.setBounds (area.removeFromTop (24));
    voicingLabel.setBounds (area.removeFromTop (22));
    targetLabel.setBounds (area.removeFromTop (22));
    correctionLabel.setBounds (area.removeFromTop (20));
    confidenceLabel.setBounds (area.removeFromTop (22));
}

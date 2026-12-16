#include "PitchNoteView.h"

#include <cmath>

namespace
{
    const juce::Colour gold { 0xffD4A85A };
    const juce::Colour background { 0xff1e2026 };
    constexpr float keyboardWidth = 54.0f;
    constexpr float minRowHeight = 11.0f;
    constexpr int maxVisibleNotes = 30;

    bool isBlackKey (int pitchClass)
    {
        return pitchClass == 1 || pitchClass == 3 || pitchClass == 6 || pitchClass == 8 || pitchClass == 10;
    }

    juce::String noteName (int midi, bool flats)
    {
        return Params::noteName (midi, flats) + juce::String (midi / 12 - 1);
    }
}

PitchNoteView::PitchNoteView (YoVoxAudioProcessor& processor)
    : processorRef (processor),
      history ((size_t) historyFrames)
{
    setOpaque (true);
    setComponentID ("pitchNoteView");
    startTimerHz (30);
}

PitchNoteView::~PitchNoteView()
{
    stopTimer();
}

void PitchNoteView::updateAllowedNotes()
{
    auto& apvts = processorRef.apvts;
    const int key = (int) std::round (apvts.getRawParameterValue (Params::key)->load());
    const int scale = (int) std::round (apvts.getRawParameterValue (Params::scale)->load());

    std::array<bool, 12> mask {};
    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
        mask[(size_t) i] = apvts.getRawParameterValue (Params::noteMaskParamIds[(size_t) i])->load() > 0.5f;

    for (int pc = 0; pc < 12; ++pc)
        allowed[(size_t) pc] = Params::isPitchClassAllowed (pc, key, scale, mask);
}

void PitchNoteView::pollEngine()
{
    updateAllowedNotes();

    // Drain everything the engine published since the last tick.
    for (;;)
    {
        const int got = processorRef.popPitchFrames (incoming.data(), (int) incoming.size());
        for (int i = 0; i < got; ++i)
        {
            history[(size_t) historyWrite] = incoming[(size_t) i];
            historyWrite = (historyWrite + 1) % historyFrames;
        }
        if (got < (int) incoming.size())
            break;
    }

    // Ease the visible range towards the last second of corrected pitch.
    float sum = 0.0f;
    int count = 0;
    for (int age = 0; age < 200; ++age)
    {
        const auto& frame = history[(size_t) ((historyWrite - 1 - age + 2 * historyFrames) % historyFrames)];
        if (frame.voiced)
        {
            sum += frame.correctedMidi;
            ++count;
        }
    }

    if (count > 0)
    {
        const float recentCentre = sum / (float) count;
        viewCentreMidi = hasCentre ? viewCentreMidi + (recentCentre - viewCentreMidi) * 0.08f : recentCentre;
        hasCentre = true;
    }
}

void PitchNoteView::paint (juce::Graphics& g)
{
    g.fillAll (background);

    const auto bounds = getLocalBounds().toFloat();
    const auto plot = bounds.withTrimmedLeft (keyboardWidth);

    // Vertical scale: as many notes as fit at a readable row height.
    const int visibleNotes = juce::jlimit (12, maxVisibleNotes, (int) (bounds.getHeight() / minRowHeight));
    const float rowHeight = bounds.getHeight() / (float) visibleNotes;
    const float topMidi = viewCentreMidi + (float) visibleNotes * 0.5f;
    auto yForMidi = [&] (float midi) { return bounds.getY() + (topMidi - midi) * rowHeight; };

    const int lowestNote = (int) std::floor (topMidi - (float) visibleNotes) - 1;
    const int highestNote = (int) std::ceil (topMidi) + 1;

    const auto& newest = history[(size_t) ((historyWrite - 1 + historyFrames) % historyFrames)];
    const int currentTarget = newest.voiced ? newest.targetMidi : -1;

    // Lanes and keyboard.
    for (int note = lowestNote; note <= highestNote; ++note)
    {
        const int pc = ((note % 12) + 12) % 12;
        const float yTop = yForMidi ((float) note + 0.5f);
        const juce::Rectangle<float> lane (plot.getX(), yTop, plot.getWidth(), rowHeight);
        const juce::Rectangle<float> key (bounds.getX(), yTop, keyboardWidth, rowHeight);

        if (allowed[(size_t) pc])
        {
            g.setColour (gold.withAlpha (note == currentTarget ? 0.16f : 0.06f));
            g.fillRect (lane);
        }

        g.setColour (juce::Colours::white.withAlpha (pc == 0 ? 0.10f : 0.04f));
        g.drawHorizontalLine ((int) (yTop + rowHeight), plot.getX(), plot.getRight());

        // Keys: in-scale keys are lit, the current target brightest; keys
        // outside the scale are never lit (SPEC_UI.md 3).
        juce::Colour keyColour = isBlackKey (pc) ? juce::Colour (0xff121316) : juce::Colour (0xff4a4d55);
        if (allowed[(size_t) pc])
            keyColour = note == currentTarget ? gold : (isBlackKey (pc) ? gold.withAlpha (0.45f) : gold.withAlpha (0.35f));
        g.setColour (keyColour);
        g.fillRect (key.reduced (0.0f, 0.5f).withTrimmedRight (isBlackKey (pc) ? keyboardWidth * 0.35f : 2.0f));

        if (pc == 0 || note == currentTarget)
        {
            g.setColour (note == currentTarget ? juce::Colours::black : juce::Colours::white.withAlpha (0.75f));
            g.setFont (juce::Font (juce::FontOptions (juce::jmin (11.0f, rowHeight - 1.0f))));
            g.drawText (noteName (note, Params::prefersFlats (processorRef.apvts.state)), key.withTrimmedRight (4.0f), juce::Justification::centredRight);
        }
    }

    // Time axis: newest frame at the right edge, oldest at the left.
    const float pixelsPerFrame = plot.getWidth() / (float) historyFrames;
    auto xForAge = [&] (int age) { return plot.getRight() - (float) age * pixelsPerFrame; };
    auto frameAt = [&] (int age) -> const PitchCorrector::PitchFrame&
    {
        return history[(size_t) ((historyWrite - 1 - age + 2 * historyFrames) % historyFrames)];
    };

    // Target bars: one bar per run of voiced frames aiming at the same note.
    g.setColour (gold.withAlpha (0.28f));
    for (int age = 0; age < historyFrames;)
    {
        const auto& frame = frameAt (age);
        if (! frame.voiced)
        {
            ++age;
            continue;
        }

        int end = age;
        while (end + 1 < historyFrames && frameAt (end + 1).voiced && frameAt (end + 1).targetMidi == frame.targetMidi)
            ++end;

        const float yTop = yForMidi ((float) frame.targetMidi + 0.5f);
        g.fillRoundedRectangle (juce::Rectangle<float> (xForAge (end), yTop + rowHeight * 0.15f,
                                                        xForAge (age) - xForAge (end) + pixelsPerFrame, rowHeight * 0.7f), 3.0f);
        age = end + 1;
    }

    // Original (subdued) and Corrected (bright) pitch lines; gaps where unvoiced.
    auto drawLine = [&] (bool corrected, juce::Colour colour, float thickness)
    {
        juce::Path path;
        bool drawing = false;
        for (int age = historyFrames - 1; age >= 0; --age)
        {
            const auto& frame = frameAt (age);
            if (! frame.voiced)
            {
                drawing = false;
                continue;
            }

            const juce::Point<float> point (xForAge (age), yForMidi (corrected ? frame.correctedMidi : frame.detectedMidi));
            if (drawing)
                path.lineTo (point);
            else
                path.startNewSubPath (point);
            drawing = true;
        }

        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    drawLine (false, juce::Colours::white.withAlpha (0.45f), 1.5f);
    drawLine (true, gold, 2.5f);

    // Legend and status, top of the plot.
    auto header = plot.reduced (8.0f, 6.0f).removeFromTop (18.0f);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));

    auto legendItem = [&] (const juce::String& text, juce::Colour colour, bool bar)
    {
        auto item = header.removeFromRight (90.0f);
        auto swatch = item.removeFromLeft (20.0f).withSizeKeepingCentre (16.0f, bar ? 8.0f : 3.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (swatch, bar ? 2.0f : 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.drawText (text, item.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
    };

    legendItem ("Target", gold.withAlpha (0.4f), true);
    legendItem ("Corrected", gold, false);
    legendItem ("Original", juce::Colours::white.withAlpha (0.45f), false);

    g.setColour (newest.voiced ? gold : juce::Colours::white.withAlpha (0.5f));
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText (newest.voiced ? "VOICED  -  target " + noteName (newest.targetMidi, Params::prefersFlats (processorRef.apvts.state)) : "UNVOICED / NO PITCH",
                header, juce::Justification::centredLeft);

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRect (bounds, 1.0f);
}

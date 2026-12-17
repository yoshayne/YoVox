#include "PitchNoteView.h"
#include "YoVoxLookAndFeel.h"

#include <cmath>

namespace
{
    constexpr float keyboardWidth = 74.0f;
    constexpr float minRowHeight = 12.0f;
    constexpr int maxVisibleNotes = 30;
    constexpr float secondsPerFrame = 0.005f;   // the engine publishes a frame every 5 ms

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
    // M12b piano roll: a dark glass screen, a piano down the left with note
    // names, scale notes shaded, the target note lit; grey = as sung, gold =
    // corrected, soft gold blobs = the notes YoVox aims for.
    const auto& p = YoVoxTheme::palette();
    const auto gold = p.accent;
    const auto sung = juce::Colour (0xffa9adb5);
    const bool flats = Params::prefersFlats (processorRef.apvts.state);

    g.fillAll (p.panel);
    const auto bounds = getLocalBounds().toFloat();
    YoVoxLookAndFeel::drawScreen (g, bounds, 10.0f);

    const auto inner = bounds.reduced (6.0f);
    const auto plot = inner.withTrimmedLeft (keyboardWidth + 4.0f).withTrimmedBottom (18.0f);
    const auto keys = juce::Rectangle<float> (inner.getX(), plot.getY(), keyboardWidth, plot.getHeight());

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (inner.toNearestInt());

    // Vertical scale: as many notes as fit at a readable row height.
    const int visibleNotes = juce::jlimit (12, maxVisibleNotes, (int) (plot.getHeight() / minRowHeight));
    const float rowHeight = plot.getHeight() / (float) visibleNotes;
    const float topMidi = viewCentreMidi + (float) visibleNotes * 0.5f;
    auto yForMidi = [&] (float midi) { return plot.getY() + (topMidi - midi) * rowHeight; };

    const int lowestNote = (int) std::floor (topMidi - (float) visibleNotes) - 1;
    const int highestNote = (int) std::ceil (topMidi) + 1;

    const auto& newest = history[(size_t) ((historyWrite - 1 + historyFrames) % historyFrames)];
    const int currentTarget = newest.voiced ? newest.targetMidi : -1;

    // Lanes.
    for (int note = lowestNote; note <= highestNote; ++note)
    {
        const int pc = ((note % 12) + 12) % 12;
        const float yTop = yForMidi ((float) note + 0.5f);
        const juce::Rectangle<float> lane (plot.getX(), yTop, plot.getWidth(), rowHeight);

        if (note == currentTarget)
            g.setColour (gold.withAlpha (0.22f));
        else if (allowed[(size_t) pc])
            g.setColour (gold.withAlpha (0.07f));
        else
            g.setColour (juce::Colours::black.withAlpha (isBlackKey (pc) ? 0.22f : 0.10f));
        g.fillRect (lane);

        g.setColour (p.screenGrid.withAlpha (pc == 0 ? 0.40f : 0.13f));
        g.drawHorizontalLine ((int) std::round (yTop + rowHeight), plot.getX(), plot.getRight());
    }

    // The piano: white keys full width, black keys shorter and dark; keys in
    // the scale get a gold edge, the target key is lit gold (SPEC_UI.md 3).
    for (int note = lowestNote; note <= highestNote; ++note)
    {
        const int pc = ((note % 12) + 12) % 12;
        const float yTop = yForMidi ((float) note + 0.5f);
        const auto row = juce::Rectangle<float> (keys.getX(), yTop, keys.getWidth(), rowHeight).reduced (0.0f, 0.5f);
        const bool black = isBlackKey (pc);
        const bool isTarget = note == currentTarget;

        auto key = black ? row.withWidth (keys.getWidth() * 0.62f) : row;
        juce::Colour face = black ? juce::Colour (0xff17181c) : juce::Colour (0xffdfe1e5);
        if (isTarget)
            face = gold;
        g.setColour (face);
        g.fillRoundedRectangle (key, 2.0f);
        if (! black && ! isTarget)
        {
            g.setColour (juce::Colours::black.withAlpha (0.12f));
            g.fillRect (key.removeFromRight (6.0f));
        }

        if (allowed[(size_t) pc] && ! isTarget)
        {
            g.setColour (gold);
            g.fillRect (juce::Rectangle<float> (keys.getRight() - 3.0f, row.getY(), 3.0f, row.getHeight()));
        }

        // Names on every C, the target and (when there's room) scale notes.
        if (pc == 0 || isTarget || (allowed[(size_t) pc] && rowHeight >= 15.0f))
        {
            g.setColour (isTarget ? juce::Colours::black : (black ? p.screenText : juce::Colour (0xff2a2c31)));
            g.setFont (juce::Font (juce::FontOptions (juce::jmin (11.5f, rowHeight - 1.0f), isTarget || pc == 0 ? juce::Font::bold : juce::Font::plain)));
            const auto labelArea = black ? juce::Rectangle<float> (keys.getX() + keys.getWidth() * 0.64f, yTop, keys.getWidth() * 0.32f, rowHeight)
                                         : row.withTrimmedRight (8.0f);
            g.drawText (noteName (note, flats), labelArea, juce::Justification::centredRight);
        }
    }

    // Time axis: newest frame at the right edge, a line every second.
    const float pixelsPerFrame = plot.getWidth() / (float) historyFrames;
    auto xForAge = [&] (int age) { return plot.getRight() - (float) age * pixelsPerFrame; };
    auto frameAt = [&] (int age) -> const PitchCorrector::PitchFrame&
    {
        return history[(size_t) ((historyWrite - 1 - age + 2 * historyFrames) % historyFrames)];
    };

    const int framesPerSecond = juce::roundToInt (1.0f / secondsPerFrame);
    g.setFont (juce::Font (juce::FontOptions (10.5f)));
    for (int age = 0; age < historyFrames; age += framesPerSecond)
    {
        const float x = xForAge (age);
        g.setColour (p.screenGrid.withAlpha (age == 0 ? 0.0f : 0.25f));
        g.drawVerticalLine ((int) std::round (x), plot.getY(), plot.getBottom());
        g.setColour (p.screenTextDim);
        g.drawText (age == 0 ? juce::String ("now") : "-" + juce::String (age / framesPerSecond) + " s",
                    juce::Rectangle<float> (x - 40.0f, plot.getBottom() + 2.0f, 38.0f, 14.0f), juce::Justification::centredRight);
    }

    // Target blobs: one per run of voiced frames aiming at the same note.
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
        const auto blob = juce::Rectangle<float> (xForAge (end), yTop + rowHeight * 0.12f,
                                                  xForAge (age) - xForAge (end) + pixelsPerFrame, rowHeight * 0.76f);
        g.setColour (gold.withAlpha (0.22f));
        g.fillRoundedRectangle (blob, rowHeight * 0.35f);
        g.setColour (gold.withAlpha (0.55f));
        g.drawRoundedRectangle (blob, rowHeight * 0.35f, 1.0f);
        age = end + 1;
    }

    // As sung (grey) and corrected (gold) pitch lines; gaps where unvoiced.
    auto pathFor = [&] (bool corrected)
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
        return path;
    };

    const juce::PathStrokeType thin (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const juce::PathStrokeType thick (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const juce::PathStrokeType glowStroke (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const auto sungPath = pathFor (false);
    const auto correctedPath = pathFor (true);
    g.setColour (sung.withAlpha (0.75f));
    g.strokePath (sungPath, thin);
    g.setColour (gold.withAlpha (0.18f));
    g.strokePath (correctedPath, glowStroke);
    g.setColour (gold.brighter (0.15f));
    g.strokePath (correctedPath, thick);

    // "Now" edge.
    g.setColour (gold.withAlpha (0.5f));
    g.drawVerticalLine ((int) plot.getRight() - 1, plot.getY(), plot.getBottom());

    // Legend and status, top of the plot.
    auto header = plot.reduced (10.0f, 6.0f).removeFromTop (18.0f);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));

    auto legendItem = [&] (const juce::String& text, juce::Colour colour, bool bar)
    {
        auto item = header.removeFromRight (96.0f);
        auto swatch = item.removeFromLeft (20.0f).withSizeKeepingCentre (16.0f, bar ? 8.0f : 3.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (swatch, bar ? 3.0f : 1.0f);
        g.setColour (p.screenText);
        g.drawText (text, item.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
    };

    legendItem ("Target note", gold.withAlpha (0.45f), true);
    legendItem ("Corrected", gold, false);
    legendItem ("As sung", sung, false);

    g.setColour (newest.voiced ? gold : p.screenTextDim);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText (newest.voiced ? "VOICED  -  target " + noteName (newest.targetMidi, flats) : "UNVOICED / NO PITCH",
                header, juce::Justification::centredLeft);
}

#include "MeterComponents.h"
#include "YoVoxLookAndFeel.h"

ReductionMeter::ReductionMeter (juce::String t, float max) : title (std::move (t)), maxDb (max) {}

void ReductionMeter::setValueDb (float reductionDb)
{
    const float v = juce::jlimit (0.0f, maxDb, reductionDb);

    if (std::abs (v - displayedDb) < 0.01f && peakHoldFrames == 0)
        return;

    displayedDb = v;

    if (v >= peakDb)
    {
        peakDb = v;
        peakHoldFrames = 45; // about 1.5 s at the 30 Hz UI timer
    }
    else if (peakHoldFrames > 0 && --peakHoldFrames == 0)
    {
        peakDb = v;
    }

    repaint();
}

void ReductionMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    auto titleArea = area.removeFromTop (18.0f);
    auto valueArea = area.removeFromBottom (20.0f);

    g.setColour (YoVoxColours::textDim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawFittedText (title, titleArea.toNearestInt(), juce::Justification::centred, 1);

    auto bar = area.reduced (juce::jmax (2.0f, (area.getWidth() - 22.0f) * 0.5f), 2.0f);
    YoVoxLookAndFeel::drawWell (g, bar, 3.0f);

    const float fill = displayedDb / maxDb;
    g.setColour (YoVoxColours::gold);
    g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * fill), 3.0f);

    if (peakDb > 0.05f)
    {
        const float y = bar.getY() + bar.getHeight() * (peakDb / maxDb);
        g.setColour (YoVoxColours::gold.brighter (0.4f));
        g.drawLine (bar.getX(), y, bar.getRight(), y, 1.5f);
    }

    // Scale ticks every 6 dB.
    g.setColour (YoVoxColours::textFaint);
    for (float db = 6.0f; db < maxDb; db += 6.0f)
    {
        const float y = bar.getY() + bar.getHeight() * (db / maxDb);
        g.drawLine (bar.getRight() + 2.0f, y, bar.getRight() + 6.0f, y, 1.0f);
    }

    g.setColour (YoVoxColours::text);
    g.setFont (juce::Font (juce::FontOptions (14.0f)));
    // Below 0.05 dB the readout would round to "-0.0": show a plain 0.0.
    const juce::String reductionText = displayedDb < 0.05f ? juce::String ("0.0 dB")
                                                           : "-" + juce::String (displayedDb, 1) + " dB";
    g.drawFittedText (reductionText, valueArea.toNearestInt(), juce::Justification::centred, 1);
}

LevelMeter::LevelMeter (juce::String t, float min, float max) : title (std::move (t)), minDb (min), maxDb (max) {}

void LevelMeter::setLevelDb (float db)
{
    if (std::abs (db - levelDb) < 0.05f)
        return;
    levelDb = db;
    repaint();
}

void LevelMeter::setThresholdDb (float db)
{
    if (std::abs (db - thresholdDb) < 0.01f)
        return;
    thresholdDb = db;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    auto titleArea = area.removeFromTop (18.0f);
    auto valueArea = area.removeFromBottom (20.0f);

    g.setColour (YoVoxColours::textDim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawFittedText (title, titleArea.toNearestInt(), juce::Justification::centred, 1);

    auto bar = area.reduced (juce::jmax (2.0f, (area.getWidth() - 22.0f) * 0.5f), 2.0f);
    YoVoxLookAndFeel::drawWell (g, bar, 3.0f);

    auto proportion = [this] (float db) { return juce::jlimit (0.0f, 1.0f, (db - minDb) / (maxDb - minDb)); };

    const float level = proportion (levelDb);
    const bool over = levelDb > thresholdDb;
    g.setColour (over ? YoVoxColours::gold : juce::Colours::white.withAlpha (0.45f));
    g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * level), 3.0f);

    const float ty = bar.getBottom() - bar.getHeight() * proportion (thresholdDb);
    g.setColour (YoVoxColours::goldText);
    g.drawLine (bar.getX() - 4.0f, ty, bar.getRight() + 4.0f, ty, 1.5f);

    g.setColour (YoVoxColours::text);
    g.setFont (juce::Font (juce::FontOptions (14.0f)));
    g.drawFittedText (levelDb <= minDb ? juce::String ("--") : juce::String (levelDb, 1) + " dB",
                      valueArea.toNearestInt(), juce::Justification::centred, 1);
}

void ActivityLight::setActive (bool shouldBeActive)
{
    if (active == shouldBeActive)
        return;
    active = shouldBeActive;
    repaint();
}

void ActivityLight::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (12.0f, 12.0f);
    if (active)
    {
        g.setColour (YoVoxColours::gold.withAlpha (0.35f));
        g.fillEllipse (r.expanded (3.0f));
    }
    g.setColour (active ? YoVoxColours::gold : YoVoxColours::well);
    g.fillEllipse (r);
    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.drawEllipse (r, 0.8f);
}

//==============================================================================
void CorrelationMeter::setCorrelation (float value)
{
    const float v = juce::jlimit (-1.0f, 1.0f, value);
    if (std::abs (v - displayed) < 0.005f)
        return;
    displayed = v;
    repaint();
}

void CorrelationMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    auto titleArea = area.removeFromTop (18.0f);
    auto valueArea = area.removeFromBottom (20.0f);

    g.setColour (YoVoxColours::textDim);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText ("Mono safety (L/R correlation)", titleArea, juce::Justification::centred);

    auto bar = area.reduced (4.0f, 4.0f);
    YoVoxLookAndFeel::drawWell (g, bar, 3.0f);

    const auto xOf = [&bar] (float v) { return bar.getX() + bar.getWidth() * (v + 1.0f) * 0.5f; };
    const float zeroX = xOf (0.0f), valueX = xOf (displayed);

    g.setColour (displayed >= 0.0f ? YoVoxColours::gold : YoVoxColours::warn);
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (zeroX, valueX), bar.getY(),
                                                            juce::jmax (zeroX, valueX), bar.getBottom()));

    g.setColour (juce::Colours::white.withAlpha (0.35f));
    for (float tick : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
        g.drawVerticalLine (juce::roundToInt (xOf (tick)), bar.getY(), bar.getBottom());

    g.setColour (YoVoxColours::textDim);
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    g.drawText ("-1", juce::Rectangle<float> (bar.getX(), valueArea.getY(), 30.0f, valueArea.getHeight()), juce::Justification::centredLeft);
    g.drawText ("+1", juce::Rectangle<float> (bar.getRight() - 30.0f, valueArea.getY(), 30.0f, valueArea.getHeight()), juce::Justification::centredRight);

    g.setColour (YoVoxColours::text);
    g.setFont (juce::Font (juce::FontOptions (14.0f)));
    g.drawText ((displayed >= 0.0f ? "+" : "") + juce::String (displayed, 2), valueArea, juce::Justification::centred);
}

//==============================================================================
void SegmentMeter::setLevelDb (float db)
{
    if (db >= peakDb)
    {
        peakDb = db;
        peakHoldFrames = 45;
    }
    else if (peakHoldFrames > 0 && --peakHoldFrames == 0)
    {
        peakDb = db;
    }

    if (std::abs (db - levelDb) < 0.05f && peakHoldFrames != 0)
        return;
    levelDb = db;
    repaint();
}

void SegmentMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    auto readout = area.removeFromRight (58.0f);
    auto bar = area.withSizeKeepingCentre (area.getWidth() - 4.0f, juce::jmin (14.0f, area.getHeight()));
    YoVoxLookAndFeel::drawWell (g, bar, 3.0f);

    const int segments = juce::jmax (8, (int) (bar.getWidth() / 6.0f));
    const float segWidth = (bar.getWidth() - 4.0f) / (float) segments;
    const float level = juce::jlimit (0.0f, 1.0f, (levelDb - minDb) / (maxDb - minDb));
    const int lit = juce::roundToInt (level * (float) segments);
    const int peakSeg = juce::roundToInt (juce::jlimit (0.0f, 1.0f, (peakDb - minDb) / (maxDb - minDb)) * (float) segments) - 1;

    for (int i = 0; i < segments; ++i)
    {
        const float segDb = minDb + (maxDb - minDb) * ((float) i + 0.5f) / (float) segments;
        const auto colour = segDb > -1.0f ? YoVoxColours::warn.get()
                          : segDb > -6.0f ? juce::Colour (0xffe8a23a)
                                          : YoVoxColours::gold.get();
        auto seg = juce::Rectangle<float> (bar.getX() + 2.0f + segWidth * (float) i, bar.getY() + 3.0f,
                                           juce::jmax (1.0f, segWidth - 1.5f), bar.getHeight() - 6.0f);
        const bool on = i < lit || i == peakSeg;
        g.setColour (on ? colour : colour.withAlpha (0.10f));
        g.fillRect (seg);
    }

    g.setColour (YoVoxColours::text);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText (levelDb <= minDb ? juce::String ("-inf") : juce::String (levelDb, 1) + " dB", readout, juce::Justification::centredRight);
}

#include "MeterComponents.h"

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
    g.setColour (YoVoxColours::panel.darker (0.4f));
    g.fillRoundedRectangle (bar, 3.0f);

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
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    for (float db = 6.0f; db < maxDb; db += 6.0f)
    {
        const float y = bar.getY() + bar.getHeight() * (db / maxDb);
        g.drawLine (bar.getRight() + 2.0f, y, bar.getRight() + 6.0f, y, 1.0f);
    }

    g.setColour (juce::Colours::white);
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
    g.setColour (YoVoxColours::panel.darker (0.4f));
    g.fillRoundedRectangle (bar, 3.0f);

    auto proportion = [this] (float db) { return juce::jlimit (0.0f, 1.0f, (db - minDb) / (maxDb - minDb)); };

    const float level = proportion (levelDb);
    const bool over = levelDb > thresholdDb;
    g.setColour (over ? YoVoxColours::gold : juce::Colours::white.withAlpha (0.45f));
    g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * level), 3.0f);

    const float ty = bar.getBottom() - bar.getHeight() * proportion (thresholdDb);
    g.setColour (juce::Colours::white);
    g.drawLine (bar.getX() - 4.0f, ty, bar.getRight() + 4.0f, ty, 1.5f);

    g.setColour (juce::Colours::white);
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
    g.setColour (active ? YoVoxColours::gold : juce::Colours::white.withAlpha (0.15f));
    g.fillEllipse (r);
}

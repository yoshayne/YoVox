#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

// Small meters fed with values the audio thread published (CLAUDE.md
// ground rule 6: never simulated). The owner polls the engine on a timer
// and calls setValueDb(); the meter only draws.

// Gain-reduction style bar: fills downward from the top as reduction grows,
// with a short peak-hold line and a numeric readout.
class ReductionMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ReductionMeter (juce::String title, float maxDb = 24.0f);

    void setValueDb (float reductionDb);
    float getDisplayedDb() const noexcept { return displayedDb; }

    void paint (juce::Graphics&) override;

private:
    juce::String title;
    float maxDb;
    float displayedDb = 0.0f;
    float peakDb = 0.0f;
    int peakHoldFrames = 0;
};

// Level bar with a threshold marker, e.g. the de-esser's detector level.
class LevelMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LevelMeter (juce::String title, float minDb = -60.0f, float maxDb = 0.0f);

    void setLevelDb (float levelDb);
    void setThresholdDb (float thresholdDb);

    void paint (juce::Graphics&) override;

private:
    juce::String title;
    float minDb, maxDb;
    float levelDb = -100.0f;
    float thresholdDb = 0.0f;
};

// A dot that lights gold while a module is actively working.
class ActivityLight final : public juce::Component
{
public:
    void setActive (bool shouldBeActive);
    void paint (juce::Graphics&) override;

private:
    bool active = false;
};

// Left/right correlation (mono-safety) meter, -1 .. +1. +1 means both sides
// are the same (mono); near 0 means very wide; below 0 means the sides
// partly cancel when summed to mono. The bar is gold from 0 up, red below.
class CorrelationMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setCorrelation (float value);
    float getDisplayedValue() const noexcept { return displayed; }
    void paint (juce::Graphics&) override;

private:
    float displayed = 1.0f;
};

// Horizontal segmented level meter for the bottom bar (M12a): green-gold
// segments up to -6 dBFS, amber to -1, red above, with a peak readout.
class SegmentMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentMeter (float minDb = -60.0f, float maxDb = 0.0f) : minDb (minDb), maxDb (maxDb) {}

    void setLevelDb (float levelDb);
    float getLevelDb() const noexcept { return levelDb; }
    void paint (juce::Graphics&) override;

private:
    float minDb, maxDb;
    float levelDb = -100.0f;
    float peakDb = -100.0f;
    int peakHoldFrames = 0;
};

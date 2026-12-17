#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"
#include "SpectrumAnalyzer.h"

// The Tone EQ frequency graph (SPEC_UI.md 2.3, SPEC_DSP.md 6.4).
//
// The curve is ToneEQ::responseDb() of the current parameter values - the
// same design functions and the same values the audio uses - so the graph
// and the sound always agree. Nodes edit those same parameters, so a node
// drag in Studio and a Quick slider move are literally the same change.
//
// Interactive (Studio): draggable band nodes (drag = frequency + gain,
// mouse wheel = Q, double-click = gain back to 0 dB), draggable HP/LP
// nodes, frequency/dB axis labels, and the live spectrum analyzer.
// Mini (Quick): curve only, no labels or analyzer, mouse ignored.
class EqGraph final : public juce::Component,
                      private juce::Timer
{
public:
    EqGraph (YoVoxAudioProcessor& processor, bool interactive);
    ~EqGraph() override;

    // Band index 0..4, or -1 for none.
    std::function<void (int)> onBandSelected;
    void setSelectedBand (int band);
    int getSelectedBand() const noexcept { return selectedBand; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // Axis mapping, exposed for tests.
    static constexpr float minHz = 20.0f, maxHz = 20000.0f;
    float frequencyToX (float hz) const noexcept;
    float xToFrequency (float x) const noexcept;
    float gainToY (float db) const noexcept;
    float yToGain (float y) const noexcept;
    juce::Point<float> getBandNodePosition (int band) const;

    // M10: the live dynamic gain change (dB) the graph is showing for a
    // band, as published by the audio engine. 0 for a static band.
    float getShownDynamicGainDb (int band) const noexcept { return shownDynamicDb[(size_t) juce::jlimit (0, Params::numEqBands - 1, band)]; }
    bool isShowingLiveCurve() const noexcept { return ! liveCurvePath.isEmpty(); }

private:
    enum class DragTarget { none, band, highPass, lowPass };

    void timerCallback() override;
    void rebuildCurve();
    juce::Path buildCurve (const ToneEQ::Settings&) const;
    bool updateDynamicGains();
    void updateAnalyzerFeed();
    float displayRangeDb() const;
    bool analyzerWanted() const;
    juce::Rectangle<float> plotArea() const;

    void beginGesture (const juce::String& id);
    void setParameter (const juce::String& id, float plainValue);
    void endGesture (const juce::String& id);

    YoVoxAudioProcessor& processor;
    const bool interactive;

    ToneEQ::Settings settings;       // the user's own values (what a drag edits)
    ToneEQ::Settings shownSettings;  // M12b: what the engine uses (with the Clean/Hype offsets)
    float dragGainOffsetDb = 0.0f;   // shown minus user gain of the band being dragged
    juce::Path curvePath;
    juce::Path liveCurvePath;   // M10: the curve with every dynamic band's live gain
    std::array<float, Params::numEqBands> shownDynamicDb {};
    juce::Path analyzerPath;
    SpectrumAnalyzer analyzer;
    float rangeInUse = 18.0f;

    int selectedBand = -1;
    DragTarget dragTarget = DragTarget::none;
    int dragBand = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqGraph)
};

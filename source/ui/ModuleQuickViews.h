#pragma once

#include <array>
#include <memory>

#include "../PluginProcessor.h"
#include "ControlStyle.h"
#include "EqGraph.h"
#include "MeterComponents.h"

// Quick Mode views for Tone, Comp and De-Ess (SPEC_UI.md 2.1, 2.2).
// Every control is either a view of a Studio parameter (the Tone sliders
// are the gains of EQ bands 1, 2, 3 and 5) or one of the declared macro
// parameters (Compression = quickCompIntensity, Sibilance =
// quickDeEssIntensity). Meters show engine-published values only.

class ToneQuickView final : public juce::Component,
                            private juce::Timer
{
public:
    explicit ToneQuickView (YoVoxAudioProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

    // True if Studio changed this Quick slider's band away from its default
    // frequency, type or Q (shows the small "customized" dot).
    static bool isBandCustomized (const ToneEQ::Settings&, int band);

    juce::Slider& getSlider (int quickIndex) { return sliders[(size_t) quickIndex]; }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    std::array<juce::Slider, 4> sliders;
    std::array<juce::Label, 4> labels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, 4> attachments;
    std::array<bool, 4> customized {};
    EqGraph miniCurve;
};

class CompQuickView final : public juce::Component,
                            private juce::Timer
{
public:
    explicit CompQuickView (YoVoxAudioProcessor&);
    void resized() override;

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    juce::Slider intensityKnob;
    juce::Label intensityLabel;
    std::unique_ptr<ControlStyle::SliderAttachment> intensityAttachment;
    ReductionMeter grMeter { "Gain Reduction" };
};

class DeEssQuickView final : public juce::Component,
                             private juce::Timer
{
public:
    explicit DeEssQuickView (YoVoxAudioProcessor&);
    void resized() override;

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    juce::Slider intensityKnob;
    juce::Label intensityLabel;
    std::unique_ptr<ControlStyle::SliderAttachment> intensityAttachment;
    ReductionMeter reductionMeter { "Reduction", 12.0f };
    ActivityLight activity;
    juce::Label activityLabel;
};

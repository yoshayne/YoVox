#pragma once

#include <array>
#include <memory>

#include "../PluginProcessor.h"
#include "ControlStyle.h"
#include "EqGraph.h"
#include "MeterComponents.h"
#include "SpectrumAnalyzer.h"

// Studio Mode views for Tone, Comp, De-Ess, Saturate and Space (SPEC_UI.md 2.3). Every
// control is attached to the same APVTS parameter the engine reads; Studio
// always shows the user's own values, never macro-modified ones (CLAUDE.md
// ground rule 2).

//==============================================================================
// Tone: the large EQ graph, an HP/LP + analyzer toolbar, and the band panel
// (docked beside the graph so it never hides the axis labels).
class ToneStudioView final : public juce::Component,
                             private juce::Timer
{
public:
    explicit ToneStudioView (YoVoxAudioProcessor&);

    void selectBand (int band);
    int getSelectedBand() const noexcept { return selectedBand; }
    EqGraph& getGraph() noexcept { return graph; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void addBand();

    YoVoxAudioProcessor& processor;
    EqGraph graph;
    int selectedBand = -1;

    // Toolbar.
    juce::TextButton hpButton, lpButton, analyzerButton, addBandButton { "Add Band" };
    juce::Slider hpFreq, lpFreq;
    juce::ComboBox hpSlope, lpSlope, analyzerSource, displayRange;
    std::unique_ptr<ControlStyle::ButtonAttachment> hpOnAttachment, lpOnAttachment;
    std::unique_ptr<ControlStyle::SliderAttachment> hpFreqAttachment, lpFreqAttachment;
    std::unique_ptr<ControlStyle::ComboAttachment> hpSlopeAttachment, lpSlopeAttachment;

    // Band panel.
    juce::Label bandTitle;
    juce::TextButton bandOnButton;
    juce::ComboBox bandType;
    juce::Slider bandFreq, bandGain, bandQ;
    juce::Label bandFreqLabel, bandGainLabel, bandQLabel;
    std::unique_ptr<ControlStyle::ButtonAttachment> bandOnAttachment;
    std::unique_ptr<ControlStyle::ComboAttachment> bandTypeAttachment;
    std::unique_ptr<ControlStyle::SliderAttachment> bandFreqAttachment, bandGainAttachment, bandQAttachment;
    juce::Rectangle<int> bandPanelArea;
};

//==============================================================================
// Static transfer curve with the live operating point.
class CompCurve final : public juce::Component
{
public:
    void setCurve (float thresholdDb, float ratio, float kneeDb);
    void setOperatingPoint (float inputDb, float reductionDb);
    void paint (juce::Graphics&) override;

private:
    float threshold = -18.0f, ratio = 4.0f, knee = 6.0f;
    float inputDb = -100.0f, reductionDb = 0.0f;
};

class CompStudioView final : public juce::Component,
                             private juce::Timer
{
public:
    explicit CompStudioView (YoVoxAudioProcessor&);
    void resized() override;

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    CompCurve curve;
    ReductionMeter grMeter { "Gain Reduction" };
    juce::Label intensityNote;

    enum { threshold, ratio, attack, release, knee, makeup, mix, sidechain, numKnobs };
    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> knobLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numKnobs> knobAttachments;

    juce::TextButton autoReleaseButton;
    std::unique_ptr<ControlStyle::ButtonAttachment> autoReleaseAttachment;
};

//==============================================================================
// De-esser input spectrum with the active band highlighted.
class DeEssSpectrum final : public juce::Component,
                            private juce::Timer
{
public:
    explicit DeEssSpectrum (YoVoxAudioProcessor&);
    ~DeEssSpectrum() override;

    void paint (juce::Graphics&) override;
    void visibilityChanged() override;

private:
    void timerCallback() override;
    float frequencyToX (float hz) const noexcept;

    YoVoxAudioProcessor& processor;
    SpectrumAnalyzer analyzer;
    juce::Path spectrumPath;
    float bandHz = Params::dsFreqDefaultHz;
    float reductionDb = 0.0f;
};

class DeEssStudioView final : public juce::Component,
                              private juce::Timer
{
public:
    explicit DeEssStudioView (YoVoxAudioProcessor&);
    void resized() override;

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    DeEssSpectrum spectrum;
    LevelMeter detectorMeter { "Sibilance" };
    ReductionMeter reductionMeter { "Reduction", 12.0f };
    juce::Label intensityNote;

    juce::Slider freqKnob, threshKnob, rangeKnob;
    juce::Label freqLabel, threshLabel, rangeLabel, modeLabel;
    juce::ComboBox modeBox;
    std::unique_ptr<ControlStyle::SliderAttachment> freqAttachment, threshAttachment, rangeAttachment;
    std::unique_ptr<ControlStyle::ComboAttachment> modeAttachment;
};

//==============================================================================
// The saturation curve for the user's Type and Drive (drawn with the same
// shaping function and gain the engine uses), input level on the x axis.
class SatCurve final : public juce::Component
{
public:
    void setCurve (Params::SatType type, float drive);
    void paint (juce::Graphics&) override;

private:
    Params::SatType type = Params::SatType::Tape;
    float drive = Params::satDriveDefault;
};

class SaturateStudioView final : public juce::Component,
                                 private juce::Timer
{
public:
    explicit SaturateStudioView (YoVoxAudioProcessor&);
    void resized() override;

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    SatCurve curve;
    juce::Label statusNote, macroNote, typeLabel;
    juce::ComboBox typeBox;
    std::unique_ptr<ControlStyle::ComboAttachment> typeAttachment;

    enum { drive, tone, mix, numKnobs };
    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> knobLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numKnobs> knobAttachments;
};

//==============================================================================
// Separate Reverb and Delay panels, the shared Duck Release, and live
// ducking meters from the engine.
class SpaceStudioView final : public juce::Component,
                              private juce::Timer
{
public:
    explicit SpaceStudioView (YoVoxAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;

    enum { revSize, revDecay, revPreDelay, revDamp, revMix, revDuck, numReverbKnobs };
    std::array<juce::Slider, numReverbKnobs> reverbKnobs;
    std::array<juce::Label, numReverbKnobs> reverbLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numReverbKnobs> reverbAttachments;

    enum { dlyTime, dlyFeedback, dlyFilter, dlyMix, dlyDuck, numDelayKnobs };
    std::array<juce::Slider, numDelayKnobs> delayKnobs;
    std::array<juce::Label, numDelayKnobs> delayLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numDelayKnobs> delayAttachments;

    juce::ComboBox noteBox;
    std::unique_ptr<ControlStyle::ComboAttachment> noteAttachment;
    juce::TextButton syncButton, pingPongButton;
    std::unique_ptr<ControlStyle::ButtonAttachment> syncAttachment, pingPongAttachment;

    juce::Slider releaseKnob;
    juce::Label releaseLabel;
    std::unique_ptr<ControlStyle::SliderAttachment> releaseAttachment;

    ReductionMeter reverbDuckMeter { "Rev Duck", 24.0f }, delayDuckMeter { "Dly Duck", 24.0f };
    juce::Label timeNote, macroNote;
    juce::Rectangle<int> reverbPanel, delayPanel;
};

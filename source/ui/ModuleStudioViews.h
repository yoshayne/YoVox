#pragma once

#include <array>
#include <memory>

#include "../PluginProcessor.h"
#include "ControlStyle.h"
#include "EqGraph.h"
#include "MeterComponents.h"
#include "SpectrumAnalyzer.h"

// Studio Mode views for Cleanup, Tone, Comp, De-Ess, Saturate and Space (SPEC_UI.md 2.3). Every
// control is attached to the same APVTS parameter the engine reads; Studio
// always shows the user's own values, never macro-modified ones (CLAUDE.md
// ground rule 2).

//==============================================================================
// Cleanup (M8): Gate, Plosives and Breaths panels, each with live readouts
// from the engine.
class CleanupStudioView final : public juce::Component,
                                private juce::Timer
{
public:
    explicit CleanupStudioView (YoVoxAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

    juce::String getGateStateText() const { return gateState.getText(); }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;

    enum { gateThresh, gateRange, gateRelease, plosiveAmount, plosiveFreq, breathAmount, breathSensitivity, numKnobs };
    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> knobLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numKnobs> knobAttachments;

    LevelMeter gateLevel { "Level", -80.0f, 0.0f };
    ReductionMeter gateMeter { "Gate", 40.0f }, plosiveMeter { "Pops", 24.0f }, breathMeter { "Breath", 24.0f };
    juce::Label gateState, plosiveNote, breathNote;
    juce::Rectangle<int> gatePanel, plosivePanel, breathPanel;
};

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

    // M10 dynamic controls of the selected band (for tests).
    enum DynKnob { dynThresh, dynRange, dynAttack, dynRelease, numDynKnobs };
    juce::TextButton& getDynamicButton() noexcept { return bandDynButton; }
    juce::Slider& getDynKnob (DynKnob k) noexcept { return dynKnobs[(size_t) k]; }
    juce::String getDynamicNowText() const { return dynNowLabel.getText(); }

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

    // Dynamic (M10).
    juce::TextButton bandDynButton;
    std::array<juce::Slider, numDynKnobs> dynKnobs;
    std::array<juce::Label, numDynKnobs> dynLabels;
    juce::Label dynNowLabel;
    std::unique_ptr<ControlStyle::ButtonAttachment> bandDynAttachment;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numDynKnobs> dynAttachments;
    juce::Rectangle<int> dynColumnArea;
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

    enum { threshold, ratio, attack, release, knee, makeup, mix, sidechain, numKnobs };
    juce::Slider& getKnob (int index) { return knobs[(size_t) index]; }   // for tests

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    CompCurve curve;
    ReductionMeter grMeter { "Gain Reduction" };
    juce::Label intensityNote, effectiveNote;
    juce::TextButton useFullyButton { "Use these settings fully" };

    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> knobLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numKnobs> knobAttachments;

    juce::TextButton autoReleaseButton;
    std::unique_ptr<ControlStyle::ButtonAttachment> autoReleaseAttachment;
    juce::TextButton autoMakeupButton;   // after M12c
    std::unique_ptr<ControlStyle::ButtonAttachment> autoMakeupAttachment;

    juce::ComboBox styleBox;
    juce::Label styleLabel;
    std::unique_ptr<ControlStyle::ComboAttachment> styleAttachment;
    int shownStyle = -1;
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

// The de-esser is one knob in both modes (Shayne's decision, 2026-12-16;
// SPEC_UI.md 2.3): Studio shows the same Sibilance knob, large, with the
// live spectrum and the engine's detector and reduction meters. Frequency,
// threshold, range and mode stay parameters (presets and automation can set
// them) but have no controls here.
class DeEssStudioView final : public juce::Component,
                              private juce::Timer
{
public:
    explicit DeEssStudioView (YoVoxAudioProcessor&);
    void resized() override;

    juce::Slider& getSibilanceKnob() noexcept { return sibilanceKnob; }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    DeEssSpectrum spectrum;
    LevelMeter detectorMeter { "Sibilance" };
    ReductionMeter reductionMeter { "Reduction", 12.0f };
    juce::Label intensityNote;

    juce::Slider sibilanceKnob;
    juce::Label sibilanceLabel;
    std::unique_ptr<ControlStyle::SliderAttachment> sibilanceAttachment;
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

    juce::Slider& getExciteKnob() noexcept { return knobs[(size_t) excite]; }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    SatCurve curve;
    juce::Label statusNote, macroNote, typeLabel;
    juce::ComboBox typeBox;
    std::unique_ptr<ControlStyle::ComboAttachment> typeAttachment;

    enum { drive, tone, mix, excite, numKnobs };
    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> knobLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numKnobs> knobAttachments;
};

//==============================================================================
// Width (M9): Double, Detune, Delay and Width knobs, and a live left/right
// correlation (mono-safety) meter from the engine.
class WidthStudioView final : public juce::Component,
                              private juce::Timer
{
public:
    explicit WidthStudioView (YoVoxAudioProcessor&);
    void resized() override;

    enum { amount, detune, delay, spread, numKnobs };
    juce::Slider& getKnob (int index) { return knobs[(size_t) index]; }
    float getShownCorrelation() const noexcept { return correlationMeter.getDisplayedValue(); }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    std::array<juce::Slider, numKnobs> knobs;
    std::array<juce::Label, numKnobs> knobLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numKnobs> knobAttachments;
    CorrelationMeter correlationMeter;
    juce::Label note;
};

//==============================================================================
// FX (M11): the effect type, its description, and Amount, Speed, Tone and
// Mix. Speed is greyed out for the effects that don't move.
class FxStudioView final : public juce::Component,
                           private juce::Timer
{
public:
    explicit FxStudioView (YoVoxAudioProcessor&);
    void resized() override;

    enum { amount, speed, tone, mix, numKnobs };
    juce::Slider& getKnob (int index) { return knobs[(size_t) index]; }
    juce::ComboBox& getTypeBox() { return typeBox; }
    juce::String getSpeedText() const { return speedNote.getText(); }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    juce::ComboBox typeBox;
    juce::Label typeLabel, description, speedNote;
    std::unique_ptr<ControlStyle::ComboAttachment> typeAttachment;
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
    juce::ComboBox reverbTypeBox;   // M11
    std::unique_ptr<ControlStyle::ComboAttachment> reverbTypeAttachment;
    juce::TextButton syncButton, pingPongButton;
    std::unique_ptr<ControlStyle::ButtonAttachment> syncAttachment, pingPongAttachment;

    juce::Slider releaseKnob;
    juce::Label releaseLabel;
    std::unique_ptr<ControlStyle::SliderAttachment> releaseAttachment;

    ReductionMeter reverbDuckMeter { "Rev Duck", 24.0f }, delayDuckMeter { "Dly Duck", 24.0f };
    juce::Label timeNote, macroNote;
    juce::Rectangle<int> reverbPanel, delayPanel;
};

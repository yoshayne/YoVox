#pragma once

#include <array>
#include <memory>

#include "../PluginProcessor.h"
#include "ControlStyle.h"
#include "EqGraph.h"
#include "MeterComponents.h"

// Quick Mode views for Cleanup, Tone, Comp, De-Ess, Saturate and Space,
// plus the Easy Controls row (SPEC_UI.md 2.1, 2.2).
// Every control is either a view of a Studio parameter (the Tone sliders
// are the gains of EQ bands 1, 2, 3 and 5) or one of the declared macro
// parameters (Compression = quickCompIntensity, Sibilance =
// quickDeEssIntensity). Meters show engine-published values only.

//==============================================================================
// Cleanup (M8): Noise, Plosives and Breaths - how much of each to remove.
// Views of gateRange, plosiveAmount and breathAmount; every one at 0 = off.
// The light shows when Cleanup is turning something down (from the engine).
class CleanupQuickView final : public juce::Component,
                               private juce::Timer
{
public:
    explicit CleanupQuickView (YoVoxAudioProcessor&);
    void resized() override;

    // 0 = Noise, 1 = Plosives, 2 = Breaths (for tests).
    juce::Slider& getKnob (int index) { return knobs[(size_t) index]; }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    std::array<juce::Slider, 3> knobs;
    std::array<juce::Label, 3> labels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, 3> attachments;
    ActivityLight activity;
    juce::Label activityLabel;
};

//==============================================================================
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
    std::array<juce::Slider, Params::numQuickToneSliders> sliders;
    std::array<juce::Label, Params::numQuickToneSliders> labels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, Params::numQuickToneSliders> attachments;
    std::array<bool, Params::numQuickToneSliders> customized {};
    EqGraph miniCurve;
};

class CompQuickView final : public juce::Component,
                            private juce::Timer
{
public:
    explicit CompQuickView (YoVoxAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider& getIntensityKnob() { return intensityKnob; }   // for tests
    juce::ComboBox& getStyleBox() { return styleBox; }

    // "Studio: 4:1 at -18 dB -> 2.9:1 at -18 dB now" (from the engine).
    juce::String getLinkText() const { return linkNote.getText(); }

    // The note's text for given Studio values and the engine's effective ones.
    static juce::String makeLinkText (float studioRatio, float studioThresholdDb, float effectiveRatio, float effectiveThresholdDb);

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    juce::Slider intensityKnob;
    juce::Label intensityLabel;
    std::unique_ptr<ControlStyle::SliderAttachment> intensityAttachment;
    ReductionMeter grMeter { "Gain Reduction" };
    juce::Label linkNote;
    juce::ComboBox styleBox;
    juce::Label styleLabel, styleDescription;
    std::unique_ptr<ControlStyle::ComboAttachment> styleAttachment;
    float ringDb = 0.0f; // live gain reduction drawn as a ring around the knob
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

//==============================================================================
// Saturate: Drive and Excite knobs and the type selector (views of
// satDrive, satExcite and satType).
class SaturateQuickView final : public juce::Component
{
public:
    explicit SaturateQuickView (YoVoxAudioProcessor&);
    void resized() override;

    juce::Slider& getExciteKnob() noexcept { return exciteKnob; }

private:
    YoVoxAudioProcessor& processor;
    juce::Slider driveKnob, exciteKnob;
    juce::Label driveLabel, exciteLabel, typeLabel;
    juce::ComboBox typeBox;
    std::unique_ptr<ControlStyle::SliderAttachment> driveAttachment, exciteAttachment;
    std::unique_ptr<ControlStyle::ComboAttachment> typeAttachment;
};

//==============================================================================
// Width (M9): Double and Width knobs (views of dblAmount and stereoSpread).
class WidthQuickView final : public juce::Component
{
public:
    explicit WidthQuickView (YoVoxAudioProcessor&);
    void resized() override;

    // 0 = Double, 1 = Width (for tests).
    juce::Slider& getKnob (int index) { return knobs[(size_t) index]; }

private:
    YoVoxAudioProcessor& processor;
    std::array<juce::Slider, 2> knobs;
    std::array<juce::Label, 2> labels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, 2> attachments;
};

//==============================================================================
// FX (M11): the effect type (with a one-line description), Amount and Mix.
// Every control is a view of its own parameter.
class FxQuickView final : public juce::Component,
                          private juce::Timer
{
public:
    explicit FxQuickView (YoVoxAudioProcessor&);
    void resized() override;

    juce::ComboBox& getTypeBox() { return typeBox; }
    juce::Slider& getAmountKnob() { return amountKnob; }
    juce::Slider& getMixKnob() { return mixKnob; }
    juce::String getDescription() const { return description.getText(); }

private:
    void timerCallback() override;

    YoVoxAudioProcessor& processor;
    juce::ComboBox typeBox;
    juce::Label typeLabel, description;
    std::unique_ptr<ControlStyle::ComboAttachment> typeAttachment;
    juce::Slider amountKnob, mixKnob;
    juce::Label amountLabel, mixLabel;
    std::unique_ptr<ControlStyle::SliderAttachment> amountAttachment, mixAttachment;
};

//==============================================================================
// Space: a Reverb/Delay selector, then Mix, Decay (Feedback for the delay),
// Pre-Delay (Time for the delay) and Duck for the selected effect. The
// selector is presentation state; every knob is a view of that effect's
// own parameter.
class SpaceQuickView final : public juce::Component,
                             private juce::Timer,
                             private juce::ValueTree::Listener
{
public:
    explicit SpaceQuickView (YoVoxAudioProcessor&);
    ~SpaceQuickView() override;
    void resized() override;

    bool isShowingDelay() const noexcept { return showingDelay; }

private:
    void timerCallback() override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void refreshSide();

    YoVoxAudioProcessor& processor;
    bool showingDelay = false;
    juce::TextButton reverbButton { "Reverb" }, delayButton { "Delay" };

    enum { mix, decay, time, duck, numKnobs };
    std::array<juce::Slider, numKnobs> reverbKnobs, delayKnobs;
    std::array<juce::Label, numKnobs> reverbLabels, delayLabels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, numKnobs> reverbAttachments, delayAttachments;
    juce::ComboBox noteBox;   // replaces the delay Time knob while Sync is on
    std::unique_ptr<ControlStyle::ComboAttachment> noteAttachment;
    juce::ComboBox reverbTypeBox;   // M11, shown on the Reverb side
    std::unique_ptr<ControlStyle::ComboAttachment> reverbTypeAttachment;

    ReductionMeter duckMeter { "Duck", 24.0f };
};

//==============================================================================
// The three Easy macros (SPEC_UI.md 2.2): Clean<->Hype, Natural<->Hard-Tune,
// Dry<->Wet Space. Each tooltip spells out what the macro moves
// (SPEC_DSP.md Section 3).
class EasyControls final : public juce::Component
{
public:
    explicit EasyControls (YoVoxAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

    // 0 = Clean/Hype, 1 = Natural/Hard-Tune, 2 = Dry/Wet Space (for tests).
    juce::Slider& getKnob (int index) { return knobs[(size_t) index]; }

private:
    YoVoxAudioProcessor& processor;
    std::array<juce::Slider, 3> knobs;
    std::array<juce::Label, 3> labels;
    std::array<std::unique_ptr<ControlStyle::SliderAttachment>, 3> attachments;
};

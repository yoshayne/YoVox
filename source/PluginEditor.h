#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "ui/ChainStrip.h"
#include "ui/LivePitchDisplay.h"
#include "ui/KeyboardWidget.h"
#include "ui/PitchControls.h"
#include "ui/PitchNoteView.h"
#include "ui/ModuleQuickViews.h"
#include "ui/ModuleStudioViews.h"
#include "ui/MeterComponents.h"
#include "ui/ModulePresetBar.h"

// The Quick/Studio shell (SPEC_UI.md Sections 2 and 4). Every module has a
// real view in both modes since M7. Quick mode adds the Easy Controls row.
// The top bar shows the real reported latency; the right column has the IN
// and OUT meters; the bottom bar has Input Trim, Mix, Output Gain, Bypass
// and the safety Limiter. Per CLAUDE.md ground rule 5, nothing here may
// change what processBlock does - this editor only reads and writes
// existing parameters and presentation properties.
class YoVoxAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                         private juce::ValueTree::Listener,
                                         private juce::Timer
{
public:
    explicit YoVoxAudioProcessorEditor (YoVoxAudioProcessor&);
    ~YoVoxAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void refreshFromMode();
    void updateModuleMainArea (Params::ModuleSlot slot);
    void timerCallback() override;
    void updateStripSummaries();
    void updateLatencyLabel();

    // juce::ValueTree::Listener - watches apvts.state for uiMode changes made
    // via state reload/automation/host, not just via modeButton's own click.
    void valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged,
                                    const juce::Identifier& property) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override {}
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override {}
    void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override {}
    void valueTreeParentChanged (juce::ValueTree&) override {}

    YoVoxAudioProcessor& processorRef;

    juce::TooltipWindow tooltipWindow { this, 600 };

    juce::Label titleLabel;
    juce::Label latencyLabel;
    juce::TextButton modeButton;

    // Inert full-preset selector skeleton (SPEC_UI.md Section 4's top bar).
    // Not wired yet: the factory preset library arrives in M12. The
    // per-module menus (M11d) are modulePresetBar below.
    juce::ComboBox presetBox;
    juce::TextButton presetPrevButton { "<" };
    juce::TextButton presetNextButton { ">" };

    ChainStrip chainStrip;

    // Shown only if a module ever has no view (kept for future modules).
    juce::Label moduleMainAreaLabel;
    LivePitchDisplay livePitchDisplay;
    PitchControls pitchControls;
    PitchNoteView pitchNoteView;     // Studio: scrolling note view
    KeyboardWidget keyboardWidget;   // Quick: scale-aware keyboard

    CleanupQuickView cleanupQuickView;
    ToneQuickView toneQuickView;
    CompQuickView compQuickView;
    DeEssQuickView deEssQuickView;
    SaturateQuickView saturateQuickView;
    WidthQuickView widthQuickView;
    FxQuickView fxQuickView;
    SpaceQuickView spaceQuickView;
    CleanupStudioView cleanupStudioView;
    ToneStudioView toneStudioView;
    CompStudioView compStudioView;
    DeEssStudioView deEssStudioView;
    SaturateStudioView saturateStudioView;
    WidthStudioView widthStudioView;
    FxStudioView fxStudioView;
    SpaceStudioView spaceStudioView;
    juce::Rectangle<int> moduleMainArea;

    // Per-module preset menu (M11d) at the top of the Tone, Comp, De-Ess,
    // Saturate, FX and Space panels; hidden for the other modules.
    ModulePresetBar modulePresetBar;

    EasyControls easyControls;       // Quick mode only

    LevelMeter inMeter { "IN", -60.0f, 0.0f }, outMeter { "OUT", -60.0f, 0.0f };

    juce::Slider inTrimSlider;
    juce::Label  inTrimLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inTrimAttachment;

    juce::Slider outGainSlider;
    juce::Label  outGainLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outGainAttachment;

    // Global Mix (SPEC_UI.md's bottom bar): processed vs latency-aligned dry.
    juce::Slider mixSlider;
    juce::Label  mixLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixAttachment;

    juce::ToggleButton bypassButton { "Bypass" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    juce::TextButton limiterButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterAttachment;
    juce::Label limiterReadout;

    int lastShownLatency = -1;
    int summaryCountdown = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YoVoxAudioProcessorEditor)
};

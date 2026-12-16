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

// The Quick/Studio shell (SPEC_UI.md Section 2). The mode toggle and chain
// strip are real and wired to APVTS/presentation state. Pitch, Tone, Comp
// and De-Ess have real views in both modes; Saturate and Space show
// "coming in M7" placeholders until their milestone lands. Per CLAUDE.md
// ground rule 5, nothing here may change what processBlock does - this
// editor only reads and writes existing parameters and the uiMode property.
class YoVoxAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                         private juce::ValueTree::Listener
{
public:
    explicit YoVoxAudioProcessorEditor (YoVoxAudioProcessor&);
    ~YoVoxAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void refreshFromMode();
    void updateModuleMainArea (Params::ModuleSlot slot);

    // juce::ValueTree::Listener - watches apvts.state for uiMode changes made
    // via state reload/automation/host, not just via modeButton's own click.
    void valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged,
                                    const juce::Identifier& property) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override {}
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override {}
    void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override {}
    void valueTreeParentChanged (juce::ValueTree&) override {}

    YoVoxAudioProcessor& processorRef;

    juce::Label titleLabel;
    juce::TextButton modeButton;

    // Inert preset-selector skeleton (SPEC_UI.md Section 4's top bar). Not
    // wired to anything yet - presets arrive in M11.
    juce::ComboBox presetBox;
    juce::TextButton presetPrevButton { "<" };
    juce::TextButton presetNextButton { ">" };

    ChainStrip chainStrip;

    // Placeholder main area for whichever module tab is selected, or the real
    // Pitch view (live readout + controls) when the Pitch tab is selected.
    juce::Label moduleMainAreaLabel;
    LivePitchDisplay livePitchDisplay;
    PitchControls pitchControls;
    PitchNoteView pitchNoteView;     // Studio: scrolling note view
    KeyboardWidget keyboardWidget;   // Quick: scale-aware keyboard
    // M6: Tone / Comp / De-Ess views, one per mode.
    ToneQuickView toneQuickView;
    CompQuickView compQuickView;
    DeEssQuickView deEssQuickView;
    ToneStudioView toneStudioView;
    CompStudioView compStudioView;
    DeEssStudioView deEssStudioView;
    juce::Rectangle<int> moduleMainArea;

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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YoVoxAudioProcessorEditor)
};

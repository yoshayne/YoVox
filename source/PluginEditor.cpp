#include "PluginEditor.h"

namespace
{
    constexpr int defaultWidth  = 640;
    constexpr int defaultHeight = 420;
}

YoVoxAudioProcessorEditor::YoVoxAudioProcessorEditor (YoVoxAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p), chainStrip (p.apvts), livePitchDisplay (p)
{
    titleLabel.setText ("YoVox", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    titleLabel.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    addAndMakeVisible (titleLabel);

    modeButton.onClick = [this]
    {
        processorRef.setStudioMode (! processorRef.isStudioMode());
        refreshFromMode();
    };
    addAndMakeVisible (modeButton);

    // Inert for now - SPEC_UI.md's real preset list and recall logic land in M8.
    presetBox.setTextWhenNoChoicesAvailable ("(presets in M8)");
    presetBox.setEnabled (false);
    presetPrevButton.setEnabled (false);
    presetNextButton.setEnabled (false);
    addAndMakeVisible (presetBox);
    addAndMakeVisible (presetPrevButton);
    addAndMakeVisible (presetNextButton);

    addAndMakeVisible (chainStrip);
    chainStrip.onModuleSelected = [this] (Params::ModuleSlot slot) { updateModuleMainArea (slot); };

    moduleMainAreaLabel.setJustificationType (juce::Justification::centred);
    moduleMainAreaLabel.setFont (juce::Font (juce::FontOptions (15.0f)));
    moduleMainAreaLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    addAndMakeVisible (moduleMainAreaLabel);
    addAndMakeVisible (livePitchDisplay);
    updateModuleMainArea (chainStrip.getSelectedModule());

    auto setUpSlider = [this] (juce::Slider& slider, juce::Label& label, const juce::String& text)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        addAndMakeVisible (slider);

        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.attachToComponent (&slider, false);
        addAndMakeVisible (label);
    };

    setUpSlider (inTrimSlider, inTrimLabel, "Input Trim");
    setUpSlider (outGainSlider, outGainLabel, "Output Gain");

    inTrimAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.apvts, Params::inTrim, inTrimSlider);
    outGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.apvts, Params::outGain, outGainSlider);

    addAndMakeVisible (bypassButton);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processorRef.apvts, Params::bypass, bypassButton);

    processorRef.apvts.state.addListener (this);
    refreshFromMode();

    setResizable (true, true);
    setResizeLimits (480, 320, 1200, 800);
    setSize (defaultWidth, defaultHeight);
}

YoVoxAudioProcessorEditor::~YoVoxAudioProcessorEditor()
{
    processorRef.apvts.state.removeListener (this);
}

void YoVoxAudioProcessorEditor::valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged,
                                                            const juce::Identifier& property)
{
    if (treeWhosePropertyHasChanged == processorRef.apvts.state && property == Params::uiModeProperty)
        refreshFromMode();
}

void YoVoxAudioProcessorEditor::refreshFromMode()
{
    const bool studio = processorRef.isStudioMode();
    modeButton.setButtonText (studio ? "Studio" : "Quick");
    updateModuleMainArea (chainStrip.getSelectedModule());
}

void YoVoxAudioProcessorEditor::updateModuleMainArea (Params::ModuleSlot slot)
{
    // Pitch's Studio view is real as of M3/M4 (live detection, quantiser
    // target, and correction readouts); everything else, and Pitch in Quick
    // mode (Quick-mode sliders are UI-polish work, scoped to M8), is still a
    // placeholder.
    const bool showLivePitchDisplay = slot == Params::ModuleSlot::Pitch && processorRef.isStudioMode();

    livePitchDisplay.setVisible (showLivePitchDisplay);
    moduleMainAreaLabel.setVisible (! showLivePitchDisplay);

    if (! showLivePitchDisplay)
    {
        const auto index = static_cast<size_t> (slot);
        moduleMainAreaLabel.setText (
            Params::moduleDisplayNames[index] + " - view coming in " + Params::moduleComingInMilestone[index],
            juce::dontSendNotification);
    }
}

void YoVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Flat placeholder background. SPEC_UI.md's "quiet luxury" look (near-black
    // charcoal/graphite, champagne-gold accents) lands with the real LookAndFeel
    // in a later UI milestone.
    g.fillAll (juce::Colour (0xff1a1a1d));

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRect (moduleMainAreaLabel.getBounds(), 1);
}

void YoVoxAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto topBar = area.removeFromTop (32);
    titleLabel.setBounds (topBar.removeFromLeft (200));
    modeButton.setBounds (topBar.removeFromRight (90));
    topBar.removeFromRight (8);
    presetNextButton.setBounds (topBar.removeFromRight (28));
    presetBox.setBounds (topBar.removeFromRight (160));
    presetPrevButton.setBounds (topBar.removeFromRight (28));

    area.removeFromTop (12);
    chainStrip.setBounds (area.removeFromTop (56));

    area.removeFromTop (12);
    const auto moduleMainArea = area.removeFromTop (120);
    moduleMainAreaLabel.setBounds (moduleMainArea);
    livePitchDisplay.setBounds (moduleMainArea);

    area.removeFromTop (12);
    area.removeFromTop (24); // room for the slider labels attached above the sliders

    auto knobArea = area.removeFromTop (100);
    const auto knobWidth = knobArea.getWidth() / 2;

    inTrimSlider.setBounds (knobArea.removeFromLeft (knobWidth).reduced (20, 0));
    outGainSlider.setBounds (knobArea.reduced (20, 0));

    bypassButton.setBounds (area.removeFromTop (28).withSizeKeepingCentre (120, 24));
}

#include "PluginEditor.h"

namespace
{
    constexpr int defaultWidth  = 960;
    constexpr int defaultHeight = 760;
}

YoVoxAudioProcessorEditor::YoVoxAudioProcessorEditor (YoVoxAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p), chainStrip (p.apvts), livePitchDisplay (p),
      pitchControls (p.apvts), pitchNoteView (p), keyboardWidget (p),
      toneQuickView (p), compQuickView (p), deEssQuickView (p),
      toneStudioView (p), compStudioView (p), deEssStudioView (p)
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

    // Inert for now - SPEC_UI.md's real preset list and recall logic land in M11.
    presetBox.setTextWhenNoChoicesAvailable ("(presets in M11)");
    presetBox.setEnabled (false);
    presetPrevButton.setEnabled (false);
    presetNextButton.setEnabled (false);
    addAndMakeVisible (presetBox);
    addAndMakeVisible (presetPrevButton);
    addAndMakeVisible (presetNextButton);

    chainStrip.setComponentID ("chainStrip");
    addAndMakeVisible (chainStrip);
    chainStrip.onModuleSelected = [this] (Params::ModuleSlot slot) { updateModuleMainArea (slot); };

    moduleMainAreaLabel.setJustificationType (juce::Justification::centred);
    moduleMainAreaLabel.setFont (juce::Font (juce::FontOptions (15.0f)));
    moduleMainAreaLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    addAndMakeVisible (moduleMainAreaLabel);
    addAndMakeVisible (livePitchDisplay);
    addAndMakeVisible (pitchControls);
    addChildComponent (pitchNoteView);
    addChildComponent (keyboardWidget);

    for (auto* view : std::initializer_list<juce::Component*> { &toneQuickView, &compQuickView, &deEssQuickView,
                                                                 &toneStudioView, &compStudioView, &deEssStudioView })
        addChildComponent (view);

    toneQuickView.setComponentID ("toneQuickView");
    toneStudioView.setComponentID ("toneStudioView");
    compQuickView.setComponentID ("compQuickView");
    compStudioView.setComponentID ("compStudioView");
    deEssQuickView.setComponentID ("deEssQuickView");
    deEssStudioView.setComponentID ("deEssStudioView");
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
    setUpSlider (mixSlider, mixLabel, "Mix");
    mixSlider.setTextValueSuffix (" %");

    inTrimAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.apvts, Params::inTrim, inTrimSlider);
    outGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.apvts, Params::outGain, outGainSlider);
    mixAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.apvts, Params::mix, mixSlider);

    addAndMakeVisible (bypassButton);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processorRef.apvts, Params::bypass, bypassButton);

    processorRef.apvts.state.addListener (this);
    refreshFromMode();

    setResizable (true, true);
    setResizeLimits (760, 700, 1600, 1200);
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
    // Pitch, Tone, Comp and De-Ess have real views in both modes; Saturate
    // and Space are still placeholders until M7.
    const bool studio = processorRef.isStudioMode();
    const bool isPitch = slot == Params::ModuleSlot::Pitch;
    const bool isTone  = slot == Params::ModuleSlot::Tone;
    const bool isComp  = slot == Params::ModuleSlot::Comp;
    const bool isDeEss = slot == Params::ModuleSlot::DeEss;

    livePitchDisplay.setVisible (isPitch);
    pitchControls.setVisible (isPitch);
    pitchControls.setStudioMode (studio);
    pitchNoteView.setVisible (isPitch && studio);
    keyboardWidget.setVisible (isPitch && ! studio);

    toneQuickView.setVisible (isTone && ! studio);
    toneStudioView.setVisible (isTone && studio);
    compQuickView.setVisible (isComp && ! studio);
    compStudioView.setVisible (isComp && studio);
    deEssQuickView.setVisible (isDeEss && ! studio);
    deEssStudioView.setVisible (isDeEss && studio);

    const bool placeholder = ! (isPitch || isTone || isComp || isDeEss);
    moduleMainAreaLabel.setVisible (placeholder);

    if (placeholder)
    {
        const auto index = static_cast<size_t> (slot);
        moduleMainAreaLabel.setText (
            Params::moduleDisplayNames[index] + " - view coming in " + Params::moduleComingInMilestone[index],
            juce::dontSendNotification);
    }

    resized();
}

void YoVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Flat placeholder background. SPEC_UI.md's "quiet luxury" look (near-black
    // charcoal/graphite, champagne-gold accents) lands with the real LookAndFeel
    // in a later UI milestone.
    g.fillAll (juce::Colour (0xff1a1a1d));

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRect (moduleMainArea, 1);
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

    // Bottom section first, so the module area gets whatever height is left.
    bypassButton.setBounds (area.removeFromBottom (28).withSizeKeepingCentre (120, 24));

    auto knobArea = area.removeFromBottom (100);
    area.removeFromBottom (24); // room for the slider labels attached above the sliders
    area.removeFromBottom (12);

    const auto knobWidth = knobArea.getWidth() / 3;
    inTrimSlider.setBounds (knobArea.removeFromLeft (knobWidth).reduced (20, 0));
    mixSlider.setBounds (knobArea.removeFromLeft (knobWidth).reduced (20, 0));
    outGainSlider.setBounds (knobArea.reduced (20, 0));

    area.removeFromTop (12);
    moduleMainArea = area;
    moduleMainAreaLabel.setBounds (moduleMainArea);

    for (auto* view : std::initializer_list<juce::Component*> { &toneQuickView, &compQuickView, &deEssQuickView,
                                                                 &toneStudioView, &compStudioView, &deEssStudioView })
        view->setBounds (moduleMainArea.reduced (10));

    auto pitchArea = moduleMainArea.reduced (8);

    if (processorRef.isStudioMode())
    {
        // Studio: the note view fills the area, readouts in a strip under
        // it, detailed controls in a side panel (SPEC_UI.md 7).
        auto sidePanel = pitchArea.removeFromRight (290);
        pitchArea.removeFromRight (12);
        pitchControls.setBounds (sidePanel);

        livePitchDisplay.setBounds (pitchArea.removeFromBottom (64));
        pitchArea.removeFromBottom (8);
        pitchNoteView.setBounds (pitchArea);
    }
    else
    {
        // Quick: readout on the left; keyboard above the simple controls.
        livePitchDisplay.setBounds (pitchArea.removeFromLeft (200));
        pitchArea.removeFromLeft (16);
        keyboardWidget.setBounds (pitchArea.removeFromTop (64).withWidth (juce::jmin (pitchArea.getWidth(), 420)));
        pitchArea.removeFromTop (10);
        pitchControls.setBounds (pitchArea);
    }
}

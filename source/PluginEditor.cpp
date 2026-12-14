#include "PluginEditor.h"

namespace
{
    constexpr int defaultWidth  = 420;
    constexpr int defaultHeight = 220;
}

YoVoxAudioProcessorEditor::YoVoxAudioProcessorEditor (YoVoxAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    titleLabel.setText ("YoVox - M1 pass-through", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    addAndMakeVisible (titleLabel);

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

    setResizable (true, true);
    setResizeLimits (320, 180, 900, 500);
    setSize (defaultWidth, defaultHeight);
}

YoVoxAudioProcessorEditor::~YoVoxAudioProcessorEditor() = default;

void YoVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Flat placeholder background. SPEC_UI.md's "quiet luxury" look (near-black
    // charcoal/graphite, champagne-gold accents) lands with the real LookAndFeel
    // in a later UI milestone.
    g.fillAll (juce::Colour (0xff1a1a1d));
}

void YoVoxAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    titleLabel.setBounds (area.removeFromTop (32));
    area.removeFromTop (24); // room for the slider labels attached above the sliders

    auto knobArea = area.removeFromTop (140);
    const auto knobWidth = knobArea.getWidth() / 2;

    inTrimSlider.setBounds (knobArea.removeFromLeft (knobWidth).reduced (20, 0));
    outGainSlider.setBounds (knobArea.reduced (20, 0));

    bypassButton.setBounds (area.removeFromTop (28).withSizeKeepingCentre (120, 24));
}

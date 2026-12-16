#include "ModuleQuickViews.h"

//==============================================================================
ToneQuickView::ToneQuickView (YoVoxAudioProcessor& p) : processor (p), miniCurve (p, false)
{
    for (size_t i = 0; i < sliders.size(); ++i)
    {
        ControlStyle::verticalSlider (*this, sliders[i], labels[i], Params::quickToneNames[(int) i]);
        sliders[i].setTextValueSuffix (" dB");
        sliders[i].setDoubleClickReturnValue (true, 0.0);
        attachments[i] = std::make_unique<ControlStyle::SliderAttachment> (
            processor.apvts, Params::eqBandParamId (Params::quickToneBands[i], "Gain"), sliders[i]);
    }

    sliders[0].setTooltip ("Body and warmth (EQ band 1).");
    sliders[1].setTooltip ("Boxiness / fullness (EQ band 2).");
    sliders[2].setTooltip ("Presence and clarity (EQ band 3).");
    sliders[3].setTooltip ("Air and sparkle (EQ band 5).");

    addAndMakeVisible (miniCurve);
    startTimerHz (10);
}

bool ToneQuickView::isBandCustomized (const ToneEQ::Settings& s, int band)
{
    const auto& d = Params::eqBandDefaults[(size_t) band];
    const auto& b = s.bands[(size_t) band];
    return b.type != d.type || std::abs (b.freqHz - d.freqHz) > 0.5f || std::abs (b.q - d.q) > 0.005f || ! b.on;
}

void ToneQuickView::timerCallback()
{
    const auto s = processor.readToneSettings();
    bool changed = false;

    for (size_t i = 0; i < customized.size(); ++i)
    {
        const bool c = isBandCustomized (s, Params::quickToneBands[i]);
        changed = changed || c != customized[i];
        customized[i] = c;
    }

    if (changed)
        repaint();
}

void ToneQuickView::paint (juce::Graphics& g)
{
    for (size_t i = 0; i < sliders.size(); ++i)
    {
        if (! customized[i])
            continue;

        const auto& l = labels[i];
        g.setColour (YoVoxColours::gold);
        g.fillEllipse ((float) l.getRight() - 10.0f, (float) l.getY() + 5.0f, 6.0f, 6.0f);
    }
}

void ToneQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    auto curveArea = area.removeFromRight (juce::jmin (320, area.getWidth() / 2));
    miniCurve.setBounds (curveArea.withSizeKeepingCentre (curveArea.getWidth(), juce::jmin (curveArea.getHeight(), 160)));

    area.removeFromTop (22);
    const int width = juce::jmin (90, area.getWidth() / 4);
    auto row = area.withWidth (width * 4);

    for (auto& s : sliders)
        s.setBounds (row.removeFromLeft (width).reduced (6, 0));
}

//==============================================================================
CompQuickView::CompQuickView (YoVoxAudioProcessor& p) : processor (p)
{
    ControlStyle::knob (*this, intensityKnob, intensityLabel, "Compression", 90);
    intensityKnob.setTextValueSuffix (" %");
    intensityKnob.setTooltip ("0% = no compression. 100% = the full Studio settings (ratio and makeup scale with this knob).");
    intensityAttachment = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::quickCompIntensity, intensityKnob);
    addAndMakeVisible (grMeter);
    startTimerHz (30);
}

void CompQuickView::timerCallback()
{
    grMeter.setValueDb (processor.getCompGainReductionDb());
}

void CompQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    grMeter.setBounds (area.removeFromRight (70));
    area.removeFromTop (22);
    const int size = juce::jmin (area.getWidth(), area.getHeight(), 220);
    intensityKnob.setBounds (area.withSizeKeepingCentre (size, size));
}

//==============================================================================
DeEssQuickView::DeEssQuickView (YoVoxAudioProcessor& p) : processor (p)
{
    ControlStyle::knob (*this, intensityKnob, intensityLabel, "Sibilance", 90);
    intensityKnob.setTextValueSuffix (" %");
    intensityKnob.setTooltip ("How much the harsh 's' and 'sh' sounds are tamed. 0% = off.");
    intensityAttachment = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::quickDeEssIntensity, intensityKnob);
    addAndMakeVisible (reductionMeter);
    addAndMakeVisible (activity);

    activityLabel.setText ("Active", juce::dontSendNotification);
    activityLabel.setFont (juce::Font (juce::FontOptions (14.0f)));
    activityLabel.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    addAndMakeVisible (activityLabel);
    startTimerHz (30);
}

void DeEssQuickView::timerCallback()
{
    const float reduction = processor.getDeEssReductionDb();
    reductionMeter.setValueDb (reduction);
    activity.setActive (reduction > 0.5f);
}

void DeEssQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    auto side = area.removeFromRight (90);
    auto lightRow = side.removeFromTop (24);
    activity.setBounds (lightRow.removeFromLeft (24));
    activityLabel.setBounds (lightRow);
    reductionMeter.setBounds (side.withSizeKeepingCentre (70, side.getHeight()));

    area.removeFromTop (22);
    const int size = juce::jmin (area.getWidth(), area.getHeight(), 220);
    intensityKnob.setBounds (area.withSizeKeepingCentre (size, size));
}

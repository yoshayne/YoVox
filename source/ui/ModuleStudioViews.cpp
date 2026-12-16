#include "ModuleStudioViews.h"

#include "../dsp/Compressor.h"

namespace
{
    float paramValue (YoVoxAudioProcessor& p, const juce::String& id)
    {
        return p.apvts.getRawParameterValue (id)->load();
    }

    void setParam (YoVoxAudioProcessor& p, const juce::String& id, float plainValue)
    {
        if (auto* param = p.apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
            param->endChangeGesture();
        }
    }

    void styleBarSlider (juce::Component& owner, juce::Slider& s)
    {
        s.setSliderStyle (juce::Slider::LinearBar);
        s.setColour (juce::Slider::trackColourId, YoVoxColours::gold.withAlpha (0.35f));
        s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
        owner.addAndMakeVisible (s);
    }
}

//==============================================================================
ToneStudioView::ToneStudioView (YoVoxAudioProcessor& p) : processor (p), graph (p, true)
{
    auto& apvts = processor.apvts;
    addAndMakeVisible (graph);
    graph.onBandSelected = [this] (int band) { selectBand (band); };

    ControlStyle::toggle (*this, hpButton, "HP");
    ControlStyle::toggle (*this, lpButton, "LP");
    styleBarSlider (*this, hpFreq);
    styleBarSlider (*this, lpFreq);
    ControlStyle::combo (*this, hpSlope, Params::eqSlopeChoices);
    ControlStyle::combo (*this, lpSlope, Params::eqSlopeChoices);
    hpOnAttachment    = std::make_unique<ControlStyle::ButtonAttachment> (apvts, Params::eqHpOn, hpButton);
    lpOnAttachment    = std::make_unique<ControlStyle::ButtonAttachment> (apvts, Params::eqLpOn, lpButton);
    hpFreqAttachment  = std::make_unique<ControlStyle::SliderAttachment> (apvts, Params::eqHpFreq, hpFreq);
    lpFreqAttachment  = std::make_unique<ControlStyle::SliderAttachment> (apvts, Params::eqLpFreq, lpFreq);
    hpSlopeAttachment = std::make_unique<ControlStyle::ComboAttachment> (apvts, Params::eqHpSlope, hpSlope);
    lpSlopeAttachment = std::make_unique<ControlStyle::ComboAttachment> (apvts, Params::eqLpSlope, lpSlope);
    hpFreq.setTooltip ("High-pass frequency: removes rumble below it.");
    lpFreq.setTooltip ("Low-pass frequency: softens everything above it.");

    // Analyzer and display range are saved UI state (apvts.state
    // properties), not audio parameters (SPEC_DSP.md 1.3).
    ControlStyle::toggle (*this, analyzerButton, "Analyzer");
    analyzerButton.setToggleState ((bool) apvts.state.getProperty (Params::eqAnalyzerOnProperty, true), juce::dontSendNotification);
    analyzerButton.onClick = [this] { processor.apvts.state.setProperty (Params::eqAnalyzerOnProperty, analyzerButton.getToggleState(), nullptr); };

    analyzerSource.addItem ("Pre", 1);
    analyzerSource.addItem ("Post", 2);
    analyzerSource.setSelectedId ((int) apvts.state.getProperty (Params::eqAnalyzerSourceProperty, 1) + 1, juce::dontSendNotification);
    analyzerSource.onChange = [this] { processor.apvts.state.setProperty (Params::eqAnalyzerSourceProperty, analyzerSource.getSelectedId() - 1, nullptr); };
    analyzerSource.setTooltip ("Analyzer shows the vocal before (Pre) or after (Post) the EQ.");
    addAndMakeVisible (analyzerSource);

    displayRange.addItem ("12 dB", 12);
    displayRange.addItem ("18 dB", 18);
    displayRange.addItem ("24 dB", 24);
    displayRange.setSelectedId ((int) apvts.state.getProperty (Params::eqDisplayRangeProperty, 18), juce::dontSendNotification);
    displayRange.onChange = [this] { processor.apvts.state.setProperty (Params::eqDisplayRangeProperty, displayRange.getSelectedId(), nullptr); };
    displayRange.setTooltip ("Graph scale only - does not change the sound.");
    addAndMakeVisible (displayRange);

    addBandButton.onClick = [this] { addBand(); };
    addBandButton.setTooltip ("Switch on the next unused band (up to five).");
    addAndMakeVisible (addBandButton);

    // Band panel.
    bandTitle.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    bandTitle.setColour (juce::Label::textColourId, YoVoxColours::gold);
    addAndMakeVisible (bandTitle);
    ControlStyle::toggle (*this, bandOnButton, "On");
    ControlStyle::combo (*this, bandType, Params::eqBandTypeChoices);
    ControlStyle::knob (*this, bandFreq, bandFreqLabel, "Freq");
    ControlStyle::knob (*this, bandGain, bandGainLabel, "Gain");
    ControlStyle::knob (*this, bandQ, bandQLabel, "Q");
    bandGain.setDoubleClickReturnValue (true, 0.0);

    selectBand (0);
    startTimerHz (10);
}

void ToneStudioView::selectBand (int band)
{
    band = juce::jlimit (0, Params::numEqBands - 1, band);

    if (band == selectedBand)
        return;

    selectedBand = band;
    graph.setSelectedBand (band);

    // Re-point the panel's controls at the selected band's parameters.
    bandOnAttachment.reset();
    bandTypeAttachment.reset();
    bandFreqAttachment.reset();
    bandGainAttachment.reset();
    bandQAttachment.reset();

    auto& apvts = processor.apvts;
    bandOnAttachment   = std::make_unique<ControlStyle::ButtonAttachment> (apvts, Params::eqBandParamId (band, "On"), bandOnButton);
    bandTypeAttachment = std::make_unique<ControlStyle::ComboAttachment> (apvts, Params::eqBandParamId (band, "Type"), bandType);
    bandFreqAttachment = std::make_unique<ControlStyle::SliderAttachment> (apvts, Params::eqBandParamId (band, "Freq"), bandFreq);
    bandGainAttachment = std::make_unique<ControlStyle::SliderAttachment> (apvts, Params::eqBandParamId (band, "Gain"), bandGain);
    bandQAttachment    = std::make_unique<ControlStyle::SliderAttachment> (apvts, Params::eqBandParamId (band, "Q"), bandQ);

    bandTitle.setText ("Band " + juce::String (band + 1), juce::dontSendNotification);
    timerCallback();
}

void ToneStudioView::addBand()
{
    for (int b = 0; b < Params::numEqBands; ++b)
    {
        const auto onId = Params::eqBandParamId (b, "On");
        if (paramValue (processor, onId) < 0.5f)
        {
            setParam (processor, Params::eqBandParamId (b, "Gain"), 0.0f);
            setParam (processor, onId, 1.0f);
            selectBand (b);
            return;
        }
    }
}

void ToneStudioView::timerCallback()
{
    bool anyOff = false;
    for (int b = 0; b < Params::numEqBands; ++b)
        anyOff = anyOff || paramValue (processor, Params::eqBandParamId (b, "On")) < 0.5f;
    addBandButton.setEnabled (anyOff);

    // Q acts as the shelf's steepness for shelf bands (SPEC_DSP.md 1.3).
    const auto type = static_cast<Params::EqBandType> ((int) std::round (paramValue (processor, Params::eqBandParamId (selectedBand, "Type"))));
    bandQLabel.setText (type == Params::EqBandType::Bell ? "Q" : "Slope", juce::dontSendNotification);

    hpFreq.setEnabled (hpButton.getToggleState());
    hpSlope.setEnabled (hpButton.getToggleState());
    lpFreq.setEnabled (lpButton.getToggleState());
    lpSlope.setEnabled (lpButton.getToggleState());
    analyzerSource.setEnabled (analyzerButton.getToggleState());
}

void ToneStudioView::paint (juce::Graphics& g)
{
    g.setColour (YoVoxColours::panel);
    g.fillRoundedRectangle (bandPanelArea.toFloat(), 6.0f);
    g.setColour (YoVoxColours::panelEdge);
    g.drawRoundedRectangle (bandPanelArea.toFloat(), 6.0f, 1.0f);
}

void ToneStudioView::resized()
{
    auto area = getLocalBounds();

    auto toolbar = area.removeFromTop (28);
    auto place = [&toolbar] (juce::Component& c, int width)
    {
        c.setBounds (toolbar.removeFromLeft (width).reduced (2, 0));
    };
    place (hpButton, 40); place (hpFreq, 86); place (hpSlope, 98);
    toolbar.removeFromLeft (10);
    place (lpButton, 40); place (lpFreq, 86); place (lpSlope, 98);
    displayRange.setBounds (toolbar.removeFromRight (78).reduced (2, 0));
    analyzerSource.setBounds (toolbar.removeFromRight (70).reduced (2, 0));
    analyzerButton.setBounds (toolbar.removeFromRight (82).reduced (2, 0));
    addBandButton.setBounds (toolbar.removeFromRight (86).reduced (2, 0));

    area.removeFromTop (8);
    bandPanelArea = area.removeFromRight (180);
    area.removeFromRight (8);
    graph.setBounds (area);

    auto panel = bandPanelArea.reduced (10);
    auto header = panel.removeFromTop (26);
    bandOnButton.setBounds (header.removeFromRight (44));
    bandTitle.setBounds (header);
    panel.removeFromTop (6);
    bandType.setBounds (panel.removeFromTop (26));
    panel.removeFromTop (6);

    const int knobHeight = juce::jmin (100, (panel.getHeight() - 3 * 26) / 3);
    for (auto* knob : { &bandFreq, &bandGain, &bandQ })
    {
        panel.removeFromTop (26);
        knob->setBounds (panel.removeFromTop (knobHeight));
    }
}

//==============================================================================
void CompCurve::setCurve (float t, float r, float k)
{
    if (juce::exactlyEqual (t, threshold) && juce::exactlyEqual (r, ratio) && juce::exactlyEqual (k, knee))
        return;
    threshold = t; ratio = r; knee = k;
    repaint();
}

void CompCurve::setOperatingPoint (float in, float reduction)
{
    if (std::abs (in - inputDb) < 0.1f && std::abs (reduction - reductionDb) < 0.05f)
        return;
    inputDb = in; reductionDb = reduction;
    repaint();
}

void CompCurve::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    const float side = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (side, side);

    constexpr float lo = -60.0f;
    auto toX = [&] (float db) { return juce::jmap (juce::jlimit (lo, 0.0f, db), lo, 0.0f, r.getX(), r.getRight()); };
    auto toY = [&] (float db) { return juce::jmap (juce::jlimit (lo, 0.0f, db), lo, 0.0f, r.getBottom(), r.getY()); };

    g.setColour (YoVoxColours::panel.darker (0.3f));
    g.fillRoundedRectangle (r, 6.0f);

    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    for (float db = -48.0f; db < 0.0f; db += 12.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine ((int) toX (db), r.getY(), r.getBottom());
        g.drawHorizontalLine ((int) toY (db), r.getX(), r.getRight());
        g.setColour (YoVoxColours::textDim);
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (toX (db) - 14.0f, r.getBottom() - 14.0f, 28.0f, 12.0f), juce::Justification::centred);
    }

    // 1:1 reference and the user's curve (Studio values; Quick Intensity
    // scales the ratio in the engine, see the note under the knobs).
    g.setColour (juce::Colours::white.withAlpha (0.2f));
    g.drawLine (toX (lo), toY (lo), toX (0.0f), toY (0.0f), 1.0f);

    juce::Path p;
    for (float x = lo; x <= 0.0f; x += 0.5f)
    {
        const float y = Compressor::gainComputerDb (x, threshold, ratio, knee);
        if (x <= lo) p.startNewSubPath (toX (x), toY (y));
        else         p.lineTo (toX (x), toY (y));
    }
    g.setColour (YoVoxColours::gold);
    g.strokePath (p, juce::PathStrokeType (2.0f));

    // Live operating point, from the engine.
    if (inputDb > lo)
    {
        const juce::Point<float> c { toX (inputDb), toY (inputDb - reductionDb) };
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (c));
    }
}

CompStudioView::CompStudioView (YoVoxAudioProcessor& p) : processor (p)
{
    struct KnobSpec { const juce::String* id; const char* name; };
    const std::array<KnobSpec, numKnobs> specs {{
        { &Params::compThresh, "Threshold" }, { &Params::compRatio, "Ratio" },
        { &Params::compAttack, "Attack" },    { &Params::compRelease, "Release" },
        { &Params::compKnee, "Knee" },        { &Params::compMakeup, "Makeup" },
        { &Params::compMix, "Mix" },          { &Params::scHPF, "SC HPF" } }};

    for (size_t i = 0; i < specs.size(); ++i)
    {
        ControlStyle::knob (*this, knobs[i], knobLabels[i], specs[i].name);
        knobAttachments[i] = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, *specs[i].id, knobs[i]);
    }

    knobs[sidechain].setTooltip ("Sidechain high-pass: low end below this doesn't trigger compression.");
    knobs[mix].setTooltip ("Parallel compression: blend of compressed and uncompressed signal.");

    ControlStyle::toggle (*this, autoReleaseButton, "Auto Release");
    autoReleaseButton.setTooltip ("Recovers fast after short peaks and slowly during sustained compression (less pumping).");
    autoReleaseAttachment = std::make_unique<ControlStyle::ButtonAttachment> (processor.apvts, Params::compAutoRelease, autoReleaseButton);

    intensityNote.setFont (juce::Font (juce::FontOptions (13.0f)));
    intensityNote.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    addAndMakeVisible (intensityNote);

    addAndMakeVisible (curve);
    addAndMakeVisible (grMeter);
    startTimerHz (30);
}

void CompStudioView::timerCallback()
{
    curve.setCurve (paramValue (processor, Params::compThresh), paramValue (processor, Params::compRatio),
                    paramValue (processor, Params::compKnee));
    const float gr = processor.getCompGainReductionDb();
    curve.setOperatingPoint (processor.getCompInputLevelDb(), gr);
    grMeter.setValueDb (gr);
    knobs[release].setEnabled (! autoReleaseButton.getToggleState());

    const int intensity = juce::roundToInt (paramValue (processor, Params::quickCompIntensity));
    intensityNote.setText ("Quick Compression is " + juce::String (intensity)
                               + "%: the engine scales Ratio and Makeup by it (100% = exactly these settings).",
                           juce::dontSendNotification);
}

void CompStudioView::resized()
{
    auto area = getLocalBounds();
    grMeter.setBounds (area.removeFromRight (70));
    area.removeFromRight (8);
    curve.setBounds (area.removeFromLeft (juce::jmin (area.getHeight(), area.getWidth() / 3)));
    area.removeFromLeft (12);

    intensityNote.setBounds (area.removeFromBottom (22));
    autoReleaseButton.setBounds (area.removeFromBottom (28).withSizeKeepingCentre (130, 26));
    area.removeFromBottom (6);

    const int rowHeight = area.getHeight() / 2;
    ControlStyle::layoutRow (area.removeFromTop (rowHeight), { &knobs[threshold], &knobs[ratio], &knobs[attack], &knobs[release] });
    ControlStyle::layoutRow (area, { &knobs[knee], &knobs[makeup], &knobs[mix], &knobs[sidechain] });
}

//==============================================================================
DeEssSpectrum::DeEssSpectrum (YoVoxAudioProcessor& p) : processor (p)
{
    startTimerHz (30);
}

DeEssSpectrum::~DeEssSpectrum()
{
    processor.getDeEssAnalyzerFifo().setEnabled (false);
}

void DeEssSpectrum::visibilityChanged()
{
    processor.getDeEssAnalyzerFifo().setEnabled (isShowing());
    if (! isShowing())
        analyzer.clear();
}

float DeEssSpectrum::frequencyToX (float hz) const noexcept
{
    const auto r = getLocalBounds().toFloat();
    return r.getX() + r.getWidth() * std::log (juce::jlimit (1000.0f, 20000.0f, hz) / 1000.0f) / std::log (20.0f);
}

void DeEssSpectrum::timerCallback()
{
    bool changed = false;
    const float hz = paramValue (processor, Params::dsFreq);
    const float red = processor.getDeEssReductionDb();

    if (! juce::exactlyEqual (hz, bandHz) || std::abs (red - reductionDb) > 0.05f)
    {
        bandHz = hz;
        reductionDb = red;
        changed = true;
    }

    processor.getDeEssAnalyzerFifo().setEnabled (isShowing());

    if (isShowing() && analyzer.update (processor.getDeEssAnalyzerFifo()))
    {
        const auto r = getLocalBounds().toFloat();
        const double sr = processor.getCurrentSampleRate();
        spectrumPath.clear();
        spectrumPath.startNewSubPath (r.getX(), r.getBottom());

        for (float x = r.getX(); x <= r.getRight(); x += 2.0f)
        {
            const float f = 1000.0f * std::pow (20.0f, (x - r.getX()) / juce::jmax (1.0f, r.getWidth()));
            const float db = analyzer.getLevelDb (f, sr);
            spectrumPath.lineTo (x, juce::jmap (juce::jlimit (-90.0f, 0.0f, db), -90.0f, 0.0f, r.getBottom(), r.getY()));
        }

        spectrumPath.lineTo (r.getRight(), r.getBottom());
        spectrumPath.closeSubPath();
        changed = true;
    }

    if (changed)
        repaint();
}

void DeEssSpectrum::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (YoVoxColours::panel.darker (0.3f));
    g.fillRoundedRectangle (r, 6.0f);

    // Active band: the split band's -3 dB width (dsFreq / Q).
    const float halfWidth = bandHz / DeEsser::splitBandQ * 0.5f;
    const float x1 = frequencyToX (bandHz - halfWidth), x2 = frequencyToX (bandHz + halfWidth);
    const float glow = juce::jlimit (0.12f, 0.45f, 0.12f + reductionDb / 24.0f);
    g.setColour (YoVoxColours::gold.withAlpha (glow));
    g.fillRect (juce::Rectangle<float> (x1, r.getY(), x2 - x1, r.getHeight()));
    g.setColour (YoVoxColours::gold);
    g.drawVerticalLine ((int) frequencyToX (bandHz), r.getY(), r.getBottom());

    if (! spectrumPath.isEmpty())
    {
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.fillPath (spectrumPath);
    }

    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.setColour (YoVoxColours::textDim);
    for (float hz : { 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = frequencyToX (hz);
        g.drawText (juce::String ((int) (hz / 1000.0f)) + "k", juce::Rectangle<float> (x - 15.0f, r.getBottom() - 16.0f, 30.0f, 14.0f), juce::Justification::centred);
    }
}

DeEssStudioView::DeEssStudioView (YoVoxAudioProcessor& p) : processor (p), spectrum (p)
{
    addAndMakeVisible (spectrum);
    addAndMakeVisible (detectorMeter);
    addAndMakeVisible (reductionMeter);

    ControlStyle::knob (*this, freqKnob, freqLabel, "Frequency");
    ControlStyle::knob (*this, threshKnob, threshLabel, "Threshold");
    ControlStyle::knob (*this, rangeKnob, rangeLabel, "Range");
    ControlStyle::combo (*this, modeBox, Params::deEssModeChoices);
    ControlStyle::label (*this, modeLabel, modeBox, "Mode");
    modeBox.setTooltip ("Split: turns down only the sibilant band. Wideband: turns the whole voice down during sibilance.");

    freqAttachment   = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::dsFreq, freqKnob);
    threshAttachment = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::dsThresh, threshKnob);
    rangeAttachment  = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::dsRange, rangeKnob);
    modeAttachment   = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::dsMode, modeBox);

    intensityNote.setFont (juce::Font (juce::FontOptions (13.0f)));
    intensityNote.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    addAndMakeVisible (intensityNote);
    startTimerHz (30);
}

void DeEssStudioView::timerCallback()
{
    detectorMeter.setLevelDb (processor.getDeEssDetectorLevelDb());
    detectorMeter.setThresholdDb (paramValue (processor, Params::dsThresh));
    reductionMeter.setValueDb (processor.getDeEssReductionDb());

    const int intensity = juce::roundToInt (paramValue (processor, Params::quickDeEssIntensity));
    intensityNote.setText ("Quick Sibilance is " + juce::String (intensity)
                               + "%: the engine scales Range by it (100% = exactly this Range).",
                           juce::dontSendNotification);
}

void DeEssStudioView::resized()
{
    auto area = getLocalBounds();
    reductionMeter.setBounds (area.removeFromRight (70));
    detectorMeter.setBounds (area.removeFromRight (70));
    area.removeFromRight (8);

    intensityNote.setBounds (area.removeFromBottom (22));
    auto controls = area.removeFromBottom (juce::jmin (130, area.getHeight() / 2));
    area.removeFromBottom (8);
    spectrum.setBounds (area);

    controls.removeFromTop (20);
    const int width = juce::jmin (120, controls.getWidth() / 4);
    auto row = controls.withSizeKeepingCentre (width * 4, controls.getHeight());
    for (auto* k : { &freqKnob, &threshKnob, &rangeKnob })
        k->setBounds (row.removeFromLeft (width).reduced (4, 0));
    modeBox.setBounds (row.removeFromLeft (width).reduced (6, 0).withSizeKeepingCentre (width - 12, 26));
}

#include "ModuleStudioViews.h"

#include "../dsp/Compressor.h"
#include "YoVoxLookAndFeel.h"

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
        owner.addAndMakeVisible (s);
    }
}

//==============================================================================
CleanupStudioView::CleanupStudioView (YoVoxAudioProcessor& p) : processor (p)
{
    struct KnobSpec { const juce::String* id; const char* name; const char* tip; };
    const std::array<KnobSpec, numKnobs> specs {{
        { &Params::gateThresh, "Threshold", "The gate opens when the voice is louder than this. On a noisy recording the gate raises it above the room noise by itself (the meter shows the level in use)." },
        { &Params::gateRange, "Range", "How far the noise is turned down while the gate is closed. 0 = gate off." },
        { &Params::gateRelease, "Release", "How slowly the gate closes after a word ends (longer = word ends ring out naturally)." },
        { &Params::plosiveAmount, "Amount", "How much of a 'p'/'b' thump is removed. 100% = down to the voice's normal low end. 0 = off." },
        { &Params::plosiveFreq, "Up To", "The top of the thump band. Only sound below this is ever turned down." },
        { &Params::breathAmount, "Reduce By", "How far breaths are turned down. 0 = off." },
        { &Params::breathSensitivity, "Sensitivity", "Higher = louder breaths count too. Too high and soft word endings may dip." } }};

    for (size_t i = 0; i < specs.size(); ++i)
    {
        ControlStyle::knob (*this, knobs[i], knobLabels[i], specs[i].name);
        knobs[i].setTooltip (specs[i].tip);
        knobAttachments[i] = ControlStyle::attach (processor.apvts, *specs[i].id, knobs[i]);
    }

    knobs[gateRange].setDoubleClickReturnValue (true, 0.0);
    knobs[plosiveAmount].setDoubleClickReturnValue (true, 0.0);
    knobs[breathAmount].setDoubleClickReturnValue (true, 0.0);

    for (auto* c : std::initializer_list<juce::Component*> { &gateLevel, &gateMeter, &plosiveMeter, &breathMeter })
        addAndMakeVisible (c);
    gateLevel.setTooltip ("The voice's level going into Cleanup, with the gate threshold marked (live from the engine).");
    gateMeter.setTooltip ("How far the gate is turning the sound down right now.");
    plosiveMeter.setTooltip ("How far the low end is being cut for a plosive right now.");
    breathMeter.setTooltip ("How far a breath is being turned down right now.");

    for (auto* l : { &gateState, &plosiveNote, &breathNote })
    {
        l->setFont (juce::Font (juce::FontOptions (13.0f)));
        YoVoxTheme::setRole (*l, YoVoxTheme::Role::dim);
        l->setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (*l);
    }

    plosiveNote.setText ("Cuts only when a thump happens", juce::dontSendNotification);
    startTimerHz (30);
}

void CleanupStudioView::timerCallback()
{
    gateLevel.setLevelDb (processor.getCleanupLevelDb());
    // The threshold the engine is really using (raised above room noise).
    gateLevel.setThresholdDb (processor.getGateThresholdInUseDb());
    gateMeter.setValueDb (processor.getGateReductionDb());
    plosiveMeter.setValueDb (processor.getPlosiveReductionDb());
    breathMeter.setValueDb (processor.getBreathReductionDb());

    const bool gateOff = paramValue (processor, Params::gateRange) < 0.05f;
    gateState.setText (gateOff ? "Gate off (Range 0)" : (processor.isGateOpen() ? "Gate open" : "Gate closed"),
                       juce::dontSendNotification);

    breathNote.setText ("Breaths: unvoiced and below " + juce::String (juce::roundToInt (processor.getBreathLimitDb())) + " dBFS now",
                        juce::dontSendNotification);
}

void CleanupStudioView::paint (juce::Graphics& g)
{
    g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));

    for (auto [panel, title] : { std::pair { gatePanel, "Noise Gate" }, std::pair { plosivePanel, "Plosives" },
                                 std::pair { breathPanel, "Breaths" } })
    {
        g.setColour (YoVoxColours::panel);
        g.fillRoundedRectangle (panel.toFloat(), 6.0f);
        g.setColour (YoVoxColours::panelEdge);
        g.drawRoundedRectangle (panel.toFloat().reduced (0.5f), 6.0f, 1.0f);
        g.setColour (YoVoxColours::goldText);
        g.drawText (title, panel.reduced (10, 6).removeFromTop (18), juce::Justification::centredLeft);
    }
}

void CleanupStudioView::resized()
{
    auto area = getLocalBounds();
    const int gap = 10;
    const int third = (area.getWidth() - 2 * gap) / 3;
    const int gateWidth = third + third / 3; // the gate has three knobs and two meters
    const int otherWidth = (area.getWidth() - 2 * gap - gateWidth) / 2;

    gatePanel = area.removeFromLeft (gateWidth);
    area.removeFromLeft (gap);
    plosivePanel = area.removeFromLeft (otherWidth);
    area.removeFromLeft (gap);
    breathPanel = area;

    auto layoutPanel = [] (juce::Rectangle<int> panel, std::initializer_list<juce::Component*> meters, juce::Label& note,
                           std::initializer_list<juce::Component*> knobsInPanel)
    {
        auto inner = panel.reduced (10);
        inner.removeFromTop (24); // title
        note.setBounds (inner.removeFromBottom (20));
        inner.removeFromBottom (4);

        for (auto* m : meters)
        {
            m->setBounds (inner.removeFromRight (56));
            inner.removeFromRight (4);
        }

        auto knobArea = inner.withSizeKeepingCentre (inner.getWidth(), juce::jmin (inner.getHeight(), 150));
        ControlStyle::layoutRow (knobArea, knobsInPanel, 100);
    };

    layoutPanel (gatePanel, { &gateMeter, &gateLevel }, gateState, { &knobs[gateThresh], &knobs[gateRange], &knobs[gateRelease] });
    layoutPanel (plosivePanel, { &plosiveMeter }, plosiveNote, { &knobs[plosiveAmount], &knobs[plosiveFreq] });
    layoutPanel (breathPanel, { &breathMeter }, breathNote, { &knobs[breathAmount], &knobs[breathSensitivity] });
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
    hpFreqAttachment  = ControlStyle::attach (apvts, Params::eqHpFreq, hpFreq);
    lpFreqAttachment  = ControlStyle::attach (apvts, Params::eqLpFreq, lpFreq);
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
    YoVoxTheme::setRole (bandTitle, YoVoxTheme::Role::accent);
    addAndMakeVisible (bandTitle);
    ControlStyle::toggle (*this, bandOnButton, "On");
    ControlStyle::combo (*this, bandType, Params::eqBandTypeChoices);
    ControlStyle::knob (*this, bandFreq, bandFreqLabel, "Freq");
    ControlStyle::knob (*this, bandGain, bandGainLabel, "Gain");
    ControlStyle::knob (*this, bandQ, bandQLabel, "Q");
    bandGain.setDoubleClickReturnValue (true, 0.0);

    // Dynamic (M10): the band's gain moves with the level around its own
    // frequency. Below Threshold it is the set gain; above it the gain moves
    // by up to Range (negative cuts, positive boosts).
    ControlStyle::toggle (*this, bandDynButton, "Dynamic");
    bandDynButton.setTooltip ("Make this band react to the voice: it only cuts (or boosts) when the level near its frequency goes above the threshold.");
    const char* dynNames[] = { "Threshold", "Range", "Attack", "Release" };
    for (int k = 0; k < numDynKnobs; ++k)
        ControlStyle::knob (*this, dynKnobs[(size_t) k], dynLabels[(size_t) k], dynNames[k]);
    dynKnobs[dynThresh].setTooltip ("The band only moves when the level near its frequency is above this.");
    dynKnobs[dynRange].setTooltip ("The most the band moves: negative = cut, positive = boost.");
    dynKnobs[dynAttack].setTooltip ("How fast the band reacts.");
    dynKnobs[dynRelease].setTooltip ("How fast the band returns to its set gain.");
    dynKnobs[dynRange].setDoubleClickReturnValue (true, Params::eqDynRangeDefaultDb);
    dynNowLabel.setJustificationType (juce::Justification::centred);
    dynNowLabel.setFont (juce::Font (juce::FontOptions (13.0f)));
    YoVoxTheme::setRole (dynNowLabel, YoVoxTheme::Role::accent);
    addAndMakeVisible (dynNowLabel);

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
    bandDynAttachment.reset();
    for (auto& a : dynAttachments)
        a.reset();

    auto& apvts = processor.apvts;
    bandOnAttachment   = std::make_unique<ControlStyle::ButtonAttachment> (apvts, Params::eqBandParamId (band, "On"), bandOnButton);
    bandTypeAttachment = std::make_unique<ControlStyle::ComboAttachment> (apvts, Params::eqBandParamId (band, "Type"), bandType);
    bandFreqAttachment = ControlStyle::attach (apvts, Params::eqBandParamId (band, "Freq"), bandFreq);
    bandGainAttachment = ControlStyle::attach (apvts, Params::eqBandParamId (band, "Gain"), bandGain);
    bandQAttachment    = ControlStyle::attach (apvts, Params::eqBandParamId (band, "Q"), bandQ);
    bandDynAttachment  = std::make_unique<ControlStyle::ButtonAttachment> (apvts, Params::eqBandParamId (band, "Dyn"), bandDynButton);
    const char* dynSuffixes[] = { "DynThresh", "DynRange", "DynAttack", "DynRelease" };
    for (int k = 0; k < numDynKnobs; ++k)
        dynAttachments[(size_t) k] = ControlStyle::attach (apvts, Params::eqBandParamId (band, dynSuffixes[k]), dynKnobs[(size_t) k]);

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

    // Dynamic: the knobs only matter while Dynamic is on; the "Now" line is
    // the engine's live change for this band.
    const bool dynOn = bandDynButton.getToggleState();
    for (auto& k : dynKnobs)
        k.setEnabled (dynOn);
    if (dynOn)
    {
        const float now = processor.getEqDynamicGainDb (selectedBand);
        const float shown = std::abs (now) < 0.05f ? 0.0f : now;
        dynNowLabel.setText ("Now " + juce::String (shown > 0.0f ? "+" : "") + juce::String (shown, 1) + " dB", juce::dontSendNotification);
    }
    else
    {
        dynNowLabel.setText ("Static band", juce::dontSendNotification);
    }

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

    // A thin divider between the band controls and the dynamic controls.
    g.setColour (YoVoxColours::panelEdge);
    g.drawVerticalLine (dynColumnArea.getX() - 6, (float) dynColumnArea.getY(), (float) dynColumnArea.getBottom());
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
    bandPanelArea = area.removeFromRight (340);
    area.removeFromRight (8);
    graph.setBounds (area);

    auto panel = bandPanelArea.reduced (10);

    // Right column: Dynamic switch, then Threshold/Range and Attack/Release.
    dynColumnArea = panel.removeFromRight (172);
    panel.removeFromRight (12);
    {
        auto col = dynColumnArea;
        bandDynButton.setBounds (col.removeFromTop (26));
        col.removeFromTop (6);
        dynNowLabel.setBounds (col.removeFromBottom (22));
        const int rowHeight = col.getHeight() / 2;
        for (int row = 0; row < 2; ++row)
        {
            auto r = col.removeFromTop (rowHeight);
            r.removeFromTop (22);  // knob labels sit above the knobs
            const int w = r.getWidth() / 2;
            dynKnobs[(size_t) (row * 2)].setBounds (r.removeFromLeft (w));
            dynKnobs[(size_t) (row * 2 + 1)].setBounds (r);
        }
    }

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

    YoVoxLookAndFeel::drawScreen (g, r, 6.0f);

    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    for (float db = -48.0f; db < 0.0f; db += 12.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine ((int) toX (db), r.getY(), r.getBottom());
        g.drawHorizontalLine ((int) toY (db), r.getX(), r.getRight());
        g.setColour (YoVoxColours::screenTextDim);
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
        knobAttachments[i] = ControlStyle::attach (processor.apvts, *specs[i].id, knobs[i]);
    }

    knobs[sidechain].setTooltip ("Sidechain high-pass: low end below this doesn't trigger compression.");
    knobs[mix].setTooltip ("Parallel compression: blend of compressed and uncompressed signal.");

    ControlStyle::toggle (*this, autoReleaseButton, "Auto Release");
    autoReleaseButton.setTooltip ("Recovers fast after short peaks and slowly during sustained compression (less pumping).");
    autoReleaseAttachment = std::make_unique<ControlStyle::ButtonAttachment> (processor.apvts, Params::compAutoRelease, autoReleaseButton);

    ControlStyle::toggle (*this, autoMakeupButton, "Auto Makeup");
    autoMakeupButton.setComponentID ("compAutoMakeupButton");
    autoMakeupButton.setTooltip ("Adds back the level the compression takes off a loud note, so more compression always sounds "
                                 "fuller and louder, never quieter. Worked out from the settings (it never pumps) and added "
                                 "at the output, so Saturate and the rest get their usual level. Makeup adds on top.");
    autoMakeupAttachment = std::make_unique<ControlStyle::ButtonAttachment> (processor.apvts, Params::compAutoMakeup, autoMakeupButton);

    ControlStyle::combo (*this, styleBox, Params::compStyleChoices);
    ControlStyle::label (*this, styleLabel, styleBox, "Style");
    styleLabel.attachToComponent (&styleBox, true); // label on the left: the row has no room above
    styleBox.setComponentID ("compStyleBox");
    styleAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::compStyle, styleBox);

    for (auto* l : { &intensityNote, &effectiveNote })
    {
        l->setFont (juce::Font (juce::FontOptions (13.0f)));
        YoVoxTheme::setRole (*l, YoVoxTheme::Role::dim);
        addAndMakeVisible (*l);
    }
    YoVoxTheme::setRole (effectiveNote, YoVoxTheme::Role::accent);
    effectiveNote.setTooltip ("What the engine is using right now, after Quick Compression and the Clean/Hype control. "
                              "The knobs always show your own settings.");

    useFullyButton.setTooltip ("Sets Quick Compression to 100%, so the engine uses exactly these settings.");
    useFullyButton.onClick = [this] { setParam (processor, Params::quickCompIntensity, 100.0f); };
    addAndMakeVisible (useFullyButton);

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
    const int style = juce::jlimit (0, Params::numCompStyles - 1, juce::roundToInt (paramValue (processor, Params::compStyle)));
    const bool styleForcesAutoRelease = Compressor::profileFor ((Params::CompStyle) style).forceAutoRelease;
    knobs[release].setEnabled (! autoReleaseButton.getToggleState() && ! styleForcesAutoRelease);

    if (style != shownStyle)
    {
        shownStyle = style;
        styleBox.setTooltip (Params::compStyleDescriptions[style]
                             + "\nA style works on top of your settings below; it never changes them.");
    }

    const int intensity = juce::roundToInt (paramValue (processor, Params::quickCompIntensity));
    const float autoMakeup = processor.getCompAutoMakeupDb();
    intensityNote.setText ("Compression " + juce::String (intensity)
                               + "% scales Ratio and Makeup (100% = exactly these settings)"
                               + (autoMakeupButton.getToggleState() ? juce::String::fromUTF8 ("  \xc2\xb7  Auto Makeup +")
                                                                         + juce::String (autoMakeup, 1) + " dB" : juce::String()),
                           juce::dontSendNotification);
    effectiveNote.setText ("Effective now: " + juce::String (processor.getCompEffectiveRatio(), 1) + ":1 at "
                               + juce::String (juce::roundToInt (processor.getCompEffectiveThresholdDb())) + " dB",
                           juce::dontSendNotification);
    useFullyButton.setEnabled (intensity != 100);
}

void CompStudioView::resized()
{
    auto area = getLocalBounds();
    grMeter.setBounds (area.removeFromRight (70));
    area.removeFromRight (8);
    auto curveColumn = area.removeFromLeft (juce::jmin (area.getHeight(), area.getWidth() / 3));
    auto styleRow = curveColumn.removeFromTop (34).reduced (0, 3);
    styleRow.removeFromLeft (48); // the "Style" label sits here
    styleBox.setBounds (styleRow.removeFromLeft (juce::jmin (170, styleRow.getWidth())));
    curve.setBounds (curveColumn);
    area.removeFromLeft (12);

    intensityNote.setBounds (area.removeFromBottom (22));
    auto buttonRow = area.removeFromBottom (28);
    autoReleaseButton.setBounds (buttonRow.removeFromLeft (130).reduced (0, 1));
    buttonRow.removeFromLeft (8);
    autoMakeupButton.setBounds (buttonRow.removeFromLeft (130).reduced (0, 1));
    buttonRow.removeFromLeft (10);
    useFullyButton.setBounds (buttonRow.removeFromRight (200).reduced (0, 1));
    effectiveNote.setBounds (buttonRow);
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
    YoVoxLookAndFeel::drawScreen (g, r, 6.0f);

    // Active region: everything above the split shelf's corner is turned down.
    const float x1 = frequencyToX (bandHz * DeEsser::splitShelfRatio), x2 = r.getRight();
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
    g.setColour (YoVoxColours::screenTextDim);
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

    ControlStyle::knob (*this, sibilanceKnob, sibilanceLabel, "Sibilance", 90);
    sibilanceKnob.setTextValueSuffix (" %");
    sibilanceKnob.setTooltip ("How much the harsh 's' and 'sh' sounds are tamed. 0% = off. The same knob as in Quick.");
    sibilanceAttachment = ControlStyle::attach (processor.apvts, Params::quickDeEssIntensity, sibilanceKnob);

    intensityNote.setFont (juce::Font (juce::FontOptions (13.0f)));
    YoVoxTheme::setRole (intensityNote, YoVoxTheme::Role::dim);
    intensityNote.setJustificationType (juce::Justification::centred);
    intensityNote.setText ("One knob in both modes. The gold band shows where it is listening; the meters show it working.",
                           juce::dontSendNotification);
    addAndMakeVisible (intensityNote);
    startTimerHz (30);
}

void DeEssStudioView::timerCallback()
{
    detectorMeter.setLevelDb (processor.getDeEssDetectorLevelDb());
    detectorMeter.setThresholdDb (paramValue (processor, Params::dsThresh));
    reductionMeter.setValueDb (processor.getDeEssReductionDb());
}

void DeEssStudioView::resized()
{
    auto area = getLocalBounds();
    reductionMeter.setBounds (area.removeFromRight (70));
    detectorMeter.setBounds (area.removeFromRight (70));
    area.removeFromRight (8);

    intensityNote.setBounds (area.removeFromBottom (22));
    auto knobArea = area.removeFromLeft (juce::jmin (260, area.getWidth() / 3));
    area.removeFromLeft (12);
    spectrum.setBounds (area);

    knobArea.removeFromTop (22);
    const int size = juce::jmin (knobArea.getWidth(), knobArea.getHeight(), 220);
    sibilanceKnob.setBounds (knobArea.withSizeKeepingCentre (size, size + 20));
}

//==============================================================================
void SatCurve::setCurve (Params::SatType newType, float newDrive)
{
    if (newType == type && std::abs (newDrive - drive) < 0.01f)
        return;
    type = newType;
    drive = newDrive;
    repaint();
}

void SatCurve::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    YoVoxLookAndFeel::drawScreen (g, r, 6.0f);

    auto plot = r.reduced (14.0f);
    const float range = 1.5f;
    auto toPoint = [&plot, range] (float x, float y)
    {
        return juce::Point<float> (plot.getX() + (x + range) / (2.0f * range) * plot.getWidth(),
                                   plot.getBottom() - (y + range) / (2.0f * range) * plot.getHeight());
    };

    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawLine ({ toPoint (-range, 0.0f), toPoint (range, 0.0f) });
    g.drawLine ({ toPoint (0.0f, -range), toPoint (0.0f, range) });
    g.drawLine ({ toPoint (-range, -range), toPoint (range, range) }, 1.0f); // clean (no saturation)

    // The engine's curve: shape(g x) with the same auto gain and fade-in.
    const float gain = std::pow (10.0f, drive * 0.01f * Params::satDriveMaxDb * 0.05f);
    const float ref = 0.25f;
    const float comp = 2.0f * ref / (Saturator::shape (type, gain * ref) - Saturator::shape (type, -gain * ref));
    const float weight = juce::jlimit (0.0f, 1.0f, drive / Params::satDriveFadeInPts);

    juce::Path p;
    for (int i = 0; i <= 200; ++i)
    {
        const float x = -range + 2.0f * range * (float) i / 200.0f;
        const float y = juce::jlimit (-range, range, x + weight * (Saturator::shape (type, x * gain) * comp - x));
        const auto pt = toPoint (x, y);
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }

    g.setColour (YoVoxColours::gold);
    g.strokePath (p, juce::PathStrokeType (2.0f));

    g.setColour (YoVoxColours::screenTextDim);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("in", plot.removeFromBottom (14.0f), juce::Justification::centredRight);
}

SaturateStudioView::SaturateStudioView (YoVoxAudioProcessor& p) : processor (p)
{
    addAndMakeVisible (curve);

    ControlStyle::combo (*this, typeBox, Params::satTypeChoices);
    ControlStyle::label (*this, typeLabel, typeBox, "Type");
    typeBox.setTooltip (Params::satTypeDescriptions.joinIntoString ("\n"));
    typeAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::satType, typeBox);

    struct Spec { const juce::String* id; const char* name; const char* tip; };
    const std::array<Spec, numKnobs> specs {{
        { &Params::satDrive, "Drive", "How hard the voice drives the curve (up to +24 dB). The level stays about the same." },
        { &Params::satTone, "Tone", "50 = neutral. Lower = darker, higher = brighter (a 3 kHz shelf on the saturated signal, up to 6 dB)." },
        { &Params::satMix, "Mix", "Blend of the saturated and the clean voice (parallel saturation)." },
        { &Params::satExcite, "Excite", "A clean presence enhancer: a smooth lift of the High Mid and Presence areas "
                                        "(EQ bands 3 and 4, 2 to 7 kHz; up to about +6 dB), with no added harmonics. Each area "
                                        "eases off when it gets louder than usual. Independent of Type, Tone and Mix; works "
                                        "with Drive at 0. 0 = off." } }};

    for (size_t i = 0; i < specs.size(); ++i)
    {
        ControlStyle::knob (*this, knobs[i], knobLabels[i], specs[i].name);
        knobs[i].setTooltip (specs[i].tip);
        knobAttachments[i] = ControlStyle::attach (processor.apvts, *specs[i].id, knobs[i]);
    }

    knobs[(size_t) tone].setDoubleClickReturnValue (true, Params::satToneDefault);
    YoVoxTheme::setGlow (knobs[0], YoVoxTheme::Glow::heat);   // Drive
    YoVoxTheme::setGlow (knobs[1], YoVoxTheme::Glow::tone);   // Tone
    YoVoxTheme::setGlow (knobs[3], YoVoxTheme::Glow::air);    // Excite

    for (auto* l : { &statusNote, &macroNote })
    {
        l->setFont (juce::Font (juce::FontOptions (13.0f)));
        YoVoxTheme::setRole (*l, YoVoxTheme::Role::dim);
        addAndMakeVisible (*l);
    }

    startTimerHz (10);
}

void SaturateStudioView::timerCallback()
{
    const auto type = static_cast<Params::SatType> (juce::jlimit (0, Params::numSatTypes - 1, juce::roundToInt (paramValue (processor, Params::satType))));
    curve.setCurve (type, paramValue (processor, Params::satDrive));

    const int samples = processor.getSaturatorLatencySamples();
    const double ms = 1000.0 * samples / juce::jmax (1.0, processor.getCurrentSampleRate());
    statusNote.setText ("4x oversampling with linear-phase filters (no aliasing). Its " + juce::String (samples) + " samples ("
                            + juce::String (ms, 2) + " ms) are part of the fixed latency, on or off.",
                        juce::dontSendNotification);

    const auto offsets = MacroEngine::computeOffsets (paramValue (processor, Params::macroCleanHype), 50.0f, 50.0f, 100.0f, 100.0f);
    const bool atNeutral = std::abs (offsets.satDrivePts) < 0.05f;
    macroNote.setText (atNeutral
                           ? juce::String ("Easy Clean / Hype is at 50%: the engine uses exactly this Drive value.")
                           : "Easy Clean / Hype adds " + juce::String (offsets.satDrivePts, 1) + " to Drive in the engine (0 at 50%).",
                       juce::dontSendNotification);
}

void SaturateStudioView::resized()
{
    auto area = getLocalBounds();
    macroNote.setBounds (area.removeFromBottom (20));
    statusNote.setBounds (area.removeFromBottom (20));
    area.removeFromBottom (6);

    curve.setBounds (area.removeFromLeft (juce::jmin (area.getHeight(), area.getWidth() / 3)));
    area.removeFromLeft (16);

    auto row = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), 160));
    row.removeFromTop (20);
    const int width = juce::jmin (130, row.getWidth() / (numKnobs + 1));
    auto cells = row.withSizeKeepingCentre (width * (numKnobs + 1), row.getHeight());
    typeBox.setBounds (cells.removeFromLeft (width).reduced (6, 0).withSizeKeepingCentre (width - 12, 28));
    for (auto& k : knobs)
        k.setBounds (cells.removeFromLeft (width).reduced (4, 0));
}

//==============================================================================
WidthStudioView::WidthStudioView (YoVoxAudioProcessor& p) : processor (p)
{
    struct Spec { const juce::String* id; const char* name; double resetTo; const char* tip; };
    const std::array<Spec, numKnobs> specs {{
        { &Params::dblAmount, "Double", Params::dblAmountDefault,
          "How loud the two doubled copies are (100% = each as loud as the lead). 0 = off, bit-exact." },
        { &Params::dblDetune, "Detune", Params::dblDetuneDefaultCents,
          "Micro-pitch: one copy is this many cents higher, the other this many lower. "
          "A few cents keeps the copies from sounding like an echo." },
        { &Params::dblDelay, "Delay", Params::dblDelayDefaultMs,
          "How far behind the lead the first copy sits on average (the second sits 1.37x further)." },
        { &Params::stereoSpread, "Width", Params::stereoSpreadDefault,
          "0 = copies in the centre, 100 = hard left and right. The lead stays centred; the mono sum never changes." } }};

    for (size_t i = 0; i < specs.size(); ++i)
    {
        ControlStyle::knob (*this, knobs[i], knobLabels[i], specs[i].name);
        knobs[i].setDoubleClickReturnValue (true, specs[i].resetTo);
        knobs[i].setTooltip (specs[i].tip);
        knobAttachments[i] = ControlStyle::attach (processor.apvts, *specs[i].id, knobs[i]);
    }

    correlationMeter.setTooltip ("Measured on the Width output. +1 = mono. Around +0.3 to +0.8 = wide and mono-safe. "
                                 "Below 0, parts would cancel when the mix is played in mono.");
    addAndMakeVisible (correlationMeter);

    note.setFont (juce::Font (juce::FontOptions (13.0f)));
    YoVoxTheme::setRole (note, YoVoxTheme::Role::dim);
    note.setJustificationType (juce::Justification::centred);
    note.setText ("Width only moves the copies between the centre and the sides, so the mono sum stays the same "
                  "at every Width setting. On a mono track the copies stay in the centre.",
                  juce::dontSendNotification);
    addAndMakeVisible (note);

    startTimerHz (30);
}

void WidthStudioView::timerCallback()
{
    correlationMeter.setCorrelation (processor.getWidthCorrelation());
}

void WidthStudioView::resized()
{
    auto area = getLocalBounds().reduced (8);
    note.setBounds (area.removeFromBottom (20));
    area.removeFromBottom (8);
    correlationMeter.setBounds (area.removeFromBottom (64).withSizeKeepingCentre (juce::jmin (area.getWidth(), 520), 64));
    area.removeFromBottom (12);

    auto row = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 640), juce::jmin (area.getHeight(), 180));
    row.removeFromTop (20);
    const int width = row.getWidth() / numKnobs;
    for (auto& k : knobs)
        k.setBounds (row.removeFromLeft (width).reduced (6, 0));
}

//==============================================================================
FxStudioView::FxStudioView (YoVoxAudioProcessor& p) : processor (p)
{
    ControlStyle::combo (*this, typeBox, Params::fxTypeChoices);
    ControlStyle::label (*this, typeLabel, typeBox, "Effect");
    typeBox.setComponentID ("fxTypeBox");
    typeAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::fxType, typeBox);

    for (auto* l : { &description, &speedNote })
    {
        l->setFont (juce::Font (juce::FontOptions (13.0f)));
        YoVoxTheme::setRole (*l, YoVoxTheme::Role::dim);
        l->setJustificationType (juce::Justification::centred);
        addAndMakeVisible (*l);
    }

    struct Spec { const juce::String* id; const char* name; double resetTo; const char* tip; };
    const std::array<Spec, numKnobs> specs {{
        { &Params::fxAmount, "Amount", Params::fxAmountDefault, "How strong the effect is: its depth, drive or detune." },
        { &Params::fxSpeed, "Speed", Params::fxSpeedDefault, "50 = the effect's natural speed; lower is slower, higher is faster." },
        { &Params::fxTone, "Tone", Params::fxToneDefault, "50 = neutral. Lower = darker, higher = brighter (a 2.5 kHz shelf on the effect, up to 8 dB)." },
        { &Params::fxMix, "Mix", 0.0, "Blend of the effect with the voice. 0 = off (bit-exact), 100 = effect only." } }};

    for (size_t i = 0; i < specs.size(); ++i)
    {
        ControlStyle::knob (*this, knobs[i], knobLabels[i], specs[i].name);
        knobs[i].setDoubleClickReturnValue (true, specs[i].resetTo);
        knobs[i].setTooltip (specs[i].tip);
        knobAttachments[i] = ControlStyle::attach (processor.apvts, *specs[i].id, knobs[i]);
    }

    startTimerHz (10);
}

void FxStudioView::timerCallback()
{
    const auto type = (Params::FxType) juce::jlimit (0, Params::numFxTypes - 1, juce::roundToInt (paramValue (processor, Params::fxType)));
    description.setText (Params::fxTypeDescriptions[(int) type], juce::dontSendNotification);
    typeBox.setTooltip (Params::fxTypeDescriptions[(int) type]);

    const bool moves = FxModule::usesSpeed (type);
    knobs[speed].setEnabled (moves);
    speedNote.setText (moves ? "Speed: " + juce::String (FxModule::rateHz (type, paramValue (processor, Params::fxSpeed)), 2) + " Hz"
                             : Params::fxTypeChoices[(int) type] + " doesn't move, so Speed has no effect.",
                       juce::dontSendNotification);
}

void FxStudioView::resized()
{
    auto area = getLocalBounds().reduced (8);

    auto top = area.removeFromTop (60);
    top.removeFromTop (22);
    typeBox.setBounds (top.removeFromTop (28).withSizeKeepingCentre (juce::jmin (220, top.getWidth()), 28));
    description.setBounds (area.removeFromTop (24));
    area.removeFromTop (8);

    auto row = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 640), juce::jmin (area.getHeight(), 180));
    row.removeFromTop (20);
    const int width = row.getWidth() / numKnobs;
    for (auto& k : knobs)
        k.setBounds (row.removeFromLeft (width).reduced (6, 0));

    // The speed readout sits just under the knob row.
    const int noteY = juce::jmin (area.getBottom() - 20, area.getCentreY() + juce::jmin (area.getHeight(), 180) / 2 + 6);
    speedNote.setBounds (area.getX(), noteY, area.getWidth(), 20);
}

//==============================================================================
SpaceStudioView::SpaceStudioView (YoVoxAudioProcessor& p) : processor (p)
{
    ControlStyle::combo (*this, reverbTypeBox, Params::revTypeChoices);
    reverbTypeBox.setComponentID ("reverbTypeBox");
    reverbTypeBox.setTooltip (Params::revTypeDescriptions.joinIntoString ("\n"));
    reverbTypeAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::revType, reverbTypeBox);

    struct Spec { const juce::String* id; const char* name; const char* tip; };

    const std::array<Spec, numReverbKnobs> reverbSpecs {{
        { &Params::revSize, "Size", "Room size (scales every reverb line)." },
        { &Params::revDecay, "Decay", "Time for the tail to fall 60 dB (seconds)." },
        { &Params::revPreDelay, "Pre-Delay", "Gap before the reverb starts, keeps words clear." },
        { &Params::revDamp, "Damping", "How quickly the highs die away in the tail (higher = darker)." },
        { &Params::revMix, "Mix", "Up to 50% the dry voice stays at full level; 100% = reverb only." },
        { &Params::revDuck, "Duck", "How far the reverb drops while you sing (100% = silent)." } }};

    const std::array<Spec, numDelayKnobs> delaySpecs {{
        { &Params::dlyTime, "Time", "Time between echoes (ms) when Sync is off." },
        { &Params::dlyFeedback, "Feedback", "How many repeats (max 95%, so it never runs away)." },
        { &Params::dlyFilter, "Filter", "Low-pass on the echoes: lower = darker repeats." },
        { &Params::dlyMix, "Mix", "Up to 50% the dry voice stays at full level; 100% = echoes only." },
        { &Params::dlyDuck, "Duck", "How far the echoes drop while you sing (100% = silent)." } }};

    for (size_t i = 0; i < reverbSpecs.size(); ++i)
    {
        ControlStyle::knob (*this, reverbKnobs[i], reverbLabels[i], reverbSpecs[i].name, 72);
        reverbKnobs[i].setTooltip (reverbSpecs[i].tip);
        reverbAttachments[i] = ControlStyle::attach (processor.apvts, *reverbSpecs[i].id, reverbKnobs[i]);
    }

    for (size_t i = 0; i < delaySpecs.size(); ++i)
    {
        ControlStyle::knob (*this, delayKnobs[i], delayLabels[i], delaySpecs[i].name, 72);
        delayKnobs[i].setTooltip (delaySpecs[i].tip);
        delayAttachments[i] = ControlStyle::attach (processor.apvts, *delaySpecs[i].id, delayKnobs[i]);
    }

    ControlStyle::combo (*this, noteBox, Params::dlyNoteChoices);
    noteBox.setTooltip ("Echo time as a note value at the host tempo (T = triplet, D = dotted).");
    noteAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::dlyNote, noteBox);

    ControlStyle::toggle (*this, syncButton, "Sync");
    syncButton.setTooltip ("Lock the echo time to the song tempo.");
    syncAttachment = std::make_unique<ControlStyle::ButtonAttachment> (processor.apvts, Params::dlySync, syncButton);
    ControlStyle::toggle (*this, pingPongButton, "Ping-Pong");
    pingPongButton.setTooltip ("Echoes bounce between left and right (stereo tracks).");
    pingPongAttachment = std::make_unique<ControlStyle::ButtonAttachment> (processor.apvts, Params::dlyPingPong, pingPongButton);

    ControlStyle::knob (*this, releaseKnob, releaseLabel, "Duck Release", 72);
    releaseKnob.setTooltip ("How fast both effects come back after you stop singing.");
    releaseAttachment = ControlStyle::attach (processor.apvts, Params::duckRelease, releaseKnob);

    addAndMakeVisible (reverbDuckMeter);
    addAndMakeVisible (delayDuckMeter);

    for (auto* l : { &timeNote, &macroNote })
    {
        l->setFont (juce::Font (juce::FontOptions (13.0f)));
        YoVoxTheme::setRole (*l, YoVoxTheme::Role::dim);
        addAndMakeVisible (*l);
    }

    startTimerHz (30);
}

void SpaceStudioView::timerCallback()
{
    reverbDuckMeter.setValueDb (-processor.getReverbDuckDb());
    delayDuckMeter.setValueDb (-processor.getDelayDuckDb());

    const bool synced = syncButton.getToggleState();
    delayKnobs[(size_t) dlyTime].setVisible (! synced);
    noteBox.setVisible (synced);

    const float ms = processor.resolveDelayTimeMs();
    timeNote.setText (synced ? "Echo every " + juce::String (juce::roundToInt (ms)) + " ms (" + noteBox.getText() + " at "
                                   + juce::String (processor.getHostBpm(), 1) + " BPM)"
                             : "Echo every " + juce::String (juce::roundToInt (ms)) + " ms",
                      juce::dontSendNotification);

    const int macro = juce::roundToInt (paramValue (processor, Params::macroDryWetSpace));
    macroNote.setText (macro == 50 ? juce::String ("Easy Dry / Wet Space is at 50%: the engine uses exactly these Mix and Decay values.")
                                   : "Easy Dry / Wet Space is " + juce::String (macro)
                                         + "%: the engine " + (macro < 50 ? "scales both Mixes down" : "adds to both Mixes and lengthens Decay")
                                         + " (your values here are unchanged).",
                       juce::dontSendNotification);
}

void SpaceStudioView::paint (juce::Graphics& g)
{
    for (auto [panel, title] : { std::pair { reverbPanel, "REVERB" }, std::pair { delayPanel, "DELAY" } })
    {
        g.setColour (YoVoxColours::panel);
        g.fillRoundedRectangle (panel.toFloat(), 6.0f);
        g.setColour (YoVoxColours::gold);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText (title, panel.reduced (10, 6).removeFromTop (16), juce::Justification::topLeft);
    }
}

void SpaceStudioView::resized()
{
    auto area = getLocalBounds();
    auto meters = area.removeFromRight (140);
    delayDuckMeter.setBounds (meters.removeFromRight (70));
    reverbDuckMeter.setBounds (meters);
    area.removeFromRight (8);

    macroNote.setBounds (area.removeFromBottom (20));
    timeNote.setBounds (area.removeFromBottom (20));
    auto bottom = area.removeFromBottom (juce::jmin (100, area.getHeight() / 4));
    releaseKnob.setBounds (bottom.withTrimmedTop (20).withSizeKeepingCentre (110, bottom.getHeight() - 20));
    area.removeFromBottom (6);

    reverbPanel = area.removeFromLeft (area.getWidth() / 2 - 4);
    area.removeFromLeft (8);
    delayPanel = area;

    // The type menu sits on the panel's title row, right of "REVERB".
    reverbTypeBox.setBounds (reverbPanel.reduced (8, 5).removeFromTop (24).removeFromRight (juce::jmin (150, reverbPanel.getWidth() / 2)));
    auto rev = reverbPanel.reduced (6).withTrimmedTop (26);
    const int rowH = rev.getHeight() / 2;
    ControlStyle::layoutRow (rev.removeFromTop (rowH), { &reverbKnobs[revSize], &reverbKnobs[revDecay], &reverbKnobs[revPreDelay] });
    ControlStyle::layoutRow (rev, { &reverbKnobs[revDamp], &reverbKnobs[revMix], &reverbKnobs[revDuck] });

    auto dly = delayPanel.reduced (6).withTrimmedTop (18);
    auto toggles = dly.removeFromTop (28);
    syncButton.setBounds (toggles.removeFromLeft (toggles.getWidth() / 2).withSizeKeepingCentre (90, 26));
    pingPongButton.setBounds (toggles.withSizeKeepingCentre (100, 26));
    const int dRowH = dly.getHeight() / 2;
    ControlStyle::layoutRow (dly.removeFromTop (dRowH), { &delayKnobs[dlyTime], &delayKnobs[dlyFeedback], &delayKnobs[dlyFilter] });
    ControlStyle::layoutRow (dly, { &delayKnobs[dlyMix], &delayKnobs[dlyDuck] });
    noteBox.setBounds (delayKnobs[(size_t) dlyTime].getBounds().withSizeKeepingCentre (delayKnobs[(size_t) dlyTime].getWidth(), 28));
}

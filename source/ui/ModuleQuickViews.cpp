#include "ModuleQuickViews.h"

//==============================================================================
CleanupQuickView::CleanupQuickView (YoVoxAudioProcessor& p) : processor (p)
{
    struct Spec { const juce::String* id; const char* name; const char* suffix; const char* tip; };
    const std::array<Spec, 3> specs {{
        { &Params::gateRange, "Noise", " dB",
          "How far room noise is turned down between phrases (a gentle noise gate). 0 = off. "
          "Set where it opens with Threshold in Studio." },
        { &Params::plosiveAmount, "Plosives", " %",
          "Removes the low thump of 'p' and 'b' sounds, only when one happens. Normal low end is untouched. 0 = off." },
        { &Params::breathAmount, "Breaths", " dB",
          "How far breaths between phrases are turned down. 's' and 'sh' sounds are left alone. 0 = off." } }};

    for (size_t i = 0; i < specs.size(); ++i)
    {
        ControlStyle::knob (*this, knobs[i], labels[i], specs[i].name, 90);
        knobs[i].setTextValueSuffix (specs[i].suffix);
        knobs[i].setDoubleClickReturnValue (true, 0.0);
        knobs[i].setTooltip (specs[i].tip);
        attachments[i] = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, *specs[i].id, knobs[i]);
    }

    addAndMakeVisible (activity);
    activityLabel.setText ("Working", juce::dontSendNotification);
    activityLabel.setFont (juce::Font (juce::FontOptions (14.0f)));
    activityLabel.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    addAndMakeVisible (activityLabel);
    startTimerHz (30);
}

void CleanupQuickView::timerCallback()
{
    const bool working = processor.getGateReductionDb() > 0.5f || processor.getPlosiveReductionDb() > 0.5f
                      || processor.getBreathReductionDb() > 0.5f;
    activity.setActive (working);
}

void CleanupQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    auto lightRow = area.removeFromTop (24).withSizeKeepingCentre (110, 24);
    activity.setBounds (lightRow.removeFromLeft (24));
    activityLabel.setBounds (lightRow);
    area.removeFromTop (8);

    auto knobArea = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), 200));
    ControlStyle::layoutRow (knobArea, { &knobs[0], &knobs[1], &knobs[2] }, 180);
}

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
    sliders[2].setTooltip ("Clarity and forwardness (EQ band 3).");
    sliders[3].setTooltip ("Presence and bite (EQ band 4).");
    sliders[4].setTooltip ("Air and sparkle (EQ band 5).");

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
    const int count = (int) sliders.size();
    const int width = juce::jmin (90, area.getWidth() / count);
    auto row = area.withWidth (width * count);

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

    linkNote.setFont (juce::Font (juce::FontOptions (14.0f)));
    linkNote.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    linkNote.setJustificationType (juce::Justification::centred);
    linkNote.setTooltip ("This knob scales your Studio compressor settings; it never changes them. "
                         "Left: your Studio values. Right: what the engine is using right now.");
    addAndMakeVisible (linkNote);

    ControlStyle::combo (*this, styleBox, Params::compStyleChoices);
    ControlStyle::label (*this, styleLabel, styleBox, "Style");
    styleBox.setComponentID ("compStyleBox");
    styleBox.setTooltip ("How the compressor reacts and the colour it adds. Clean = transparent.");
    styleAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::compStyle, styleBox);

    styleDescription.setFont (juce::Font (juce::FontOptions (13.0f)));
    styleDescription.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    styleDescription.setJustificationType (juce::Justification::centredTop);
    styleDescription.setMinimumHorizontalScale (1.0f);
    styleDescription.setComponentID ("compStyleDescription");
    addAndMakeVisible (styleDescription);
    startTimerHz (30);
}

juce::String CompQuickView::makeLinkText (float studioRatio, float studioThresholdDb, float effectiveRatio, float effectiveThresholdDb)
{
    auto describe = [] (float ratio, float threshold)
    {
        return juce::String (ratio, 1) + ":1 at " + juce::String (juce::roundToInt (threshold)) + " dB";
    };

    return "Studio: " + describe (studioRatio, studioThresholdDb) + "  ->  "
           + describe (effectiveRatio, effectiveThresholdDb) + " now";
}

void CompQuickView::timerCallback()
{
    const float gr = processor.getCompGainReductionDb();
    grMeter.setValueDb (gr);

    if (std::abs (gr - ringDb) > 0.05f)
    {
        ringDb = gr;
        repaint (intensityKnob.getBounds().expanded (12));
    }

    linkNote.setText (makeLinkText (processor.apvts.getRawParameterValue (Params::compRatio)->load(),
                                    processor.apvts.getRawParameterValue (Params::compThresh)->load(),
                                    processor.getCompEffectiveRatio(), processor.getCompEffectiveThresholdDb()),
                      juce::dontSendNotification);

    const int style = juce::jlimit (0, Params::numCompStyles - 1, juce::roundToInt (processor.apvts.getRawParameterValue (Params::compStyle)->load()));
    styleDescription.setText (Params::compStyleDescriptions[style], juce::dontSendNotification);
}

void CompQuickView::paint (juce::Graphics& g)
{
    // A thin ring outside the knob shows the live gain reduction (full ring
    // = 24 dB), so you can see the knob working on the voice.
    const auto bounds = intensityKnob.getBounds().toFloat();
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight() - 20.0f); // the text box sits below the dial
    if (size <= 0.0f)
        return;

    const auto centre = juce::Point<float> (bounds.getCentreX(), bounds.getY() + size * 0.5f);
    const float radius = size * 0.5f + 6.0f;
    const float start = juce::MathConstants<float>::pi * 1.2f;
    const float end = juce::MathConstants<float>::pi * 2.8f;

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, end, true);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.strokePath (track, juce::PathStrokeType (3.0f));

    const float fraction = juce::jlimit (0.0f, 1.0f, ringDb / 24.0f);
    if (fraction > 0.0f)
    {
        juce::Path live;
        live.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, start + (end - start) * fraction, true);
        g.setColour (juce::Colour (0xffe07a5f));
        g.strokePath (live, juce::PathStrokeType (3.0f));
    }
}

void CompQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    grMeter.setBounds (area.removeFromRight (70));
    linkNote.setBounds (area.removeFromBottom (22));
    auto side = area.removeFromLeft (juce::jmin (210, area.getWidth() / 3));
    side.removeFromTop (22); // room for the "Style" label
    styleBox.setBounds (side.removeFromTop (28).reduced (6, 0));
    side.removeFromTop (8);
    styleDescription.setBounds (side.removeFromTop (juce::jmin (side.getHeight(), 90)).reduced (6, 0));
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

//==============================================================================
SaturateQuickView::SaturateQuickView (YoVoxAudioProcessor& p) : processor (p)
{
    ControlStyle::knob (*this, driveKnob, driveLabel, "Drive", 90);
    driveKnob.setTextValueSuffix (" %");
    driveKnob.setTooltip ("How hard the voice drives the saturation. The first 10% fades it in from clean; "
                          "the level stays about the same as you turn it up.");
    driveAttachment = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::satDrive, driveKnob);

    ControlStyle::knob (*this, exciteKnob, exciteLabel, "Excite", 90);
    exciteKnob.setTextValueSuffix (" %");
    exciteKnob.setTooltip ("Adds new harmonics to the top of the voice (above 3 kHz) for sparkle and presence. "
                           "Works with any Type, or on its own with Drive at 0. 0 = off.");
    exciteAttachment = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::satExcite, exciteKnob);

    ControlStyle::combo (*this, typeBox, Params::satTypeChoices);
    ControlStyle::label (*this, typeLabel, typeBox, "Type");
    typeBox.setTooltip (Params::satTypeDescriptions.joinIntoString ("\n"));
    typeAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::satType, typeBox);
}

void SaturateQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    auto side = area.removeFromRight (juce::jmin (200, area.getWidth() / 3));
    typeBox.setBounds (side.withSizeKeepingCentre (side.getWidth() - 20, 28));

    area.removeFromTop (22);
    const int size = juce::jmin (area.getWidth() / 2 - 10, area.getHeight(), 200);
    auto left = area.removeFromLeft (area.getWidth() / 2);
    driveKnob.setBounds (left.withSizeKeepingCentre (size, size));
    exciteKnob.setBounds (area.withSizeKeepingCentre (size, size));
}

//==============================================================================
WidthQuickView::WidthQuickView (YoVoxAudioProcessor& p) : processor (p)
{
    struct Spec { const juce::String* id; const char* name; double resetTo; const char* tip; };
    const std::array<Spec, 2> specs {{
        { &Params::dblAmount, "Double", 0.0,
          "How loud the doubled copies are (a second and third take, a little later and detuned). 0 = off." },
        { &Params::stereoSpread, "Width", 100.0,
          "Where the copies sit: 0 = in the centre with the lead, 100 = hard left and right. "
          "The lead stays in the centre, and the mono sum never changes." } }};

    for (size_t i = 0; i < specs.size(); ++i)
    {
        ControlStyle::knob (*this, knobs[i], labels[i], specs[i].name, 90);
        knobs[i].setTextValueSuffix (" %");
        knobs[i].setDoubleClickReturnValue (true, specs[i].resetTo);
        knobs[i].setTooltip (specs[i].tip);
        attachments[i] = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, *specs[i].id, knobs[i]);
    }
}

void WidthQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    area.removeFromTop (22);
    auto knobArea = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 520), juce::jmin (area.getHeight(), 220));
    ControlStyle::layoutRow (knobArea, { &knobs[0], &knobs[1] }, 200);
}

//==============================================================================
SpaceQuickView::SpaceQuickView (YoVoxAudioProcessor& p) : processor (p)
{
    for (auto* b : { &reverbButton, &delayButton })
    {
        ControlStyle::toggle (*this, *b, b->getButtonText());
        b->setRadioGroupId (0x5ace);
        b->setClickingTogglesState (false);
    }

    reverbButton.onClick = [this] { processor.apvts.state.setProperty (Params::spaceQuickSideProperty, 0, nullptr); };
    delayButton.onClick  = [this] { processor.apvts.state.setProperty (Params::spaceQuickSideProperty, 1, nullptr); };

    struct Spec { const juce::String* id; const char* name; const char* tip; };
    const std::array<Spec, numKnobs> reverbSpecs {{
        { &Params::revMix, "Mix", "How much reverb. Up to 50% the dry voice stays at full level." },
        { &Params::revDecay, "Decay", "How long the reverb tail lasts (seconds)." },
        { &Params::revPreDelay, "Pre-Delay", "A short gap before the reverb starts, so the words stay clear." },
        { &Params::revDuck, "Duck", "Turns the reverb down while you sing; it comes back between phrases." } }};
    const std::array<Spec, numKnobs> delaySpecs {{
        { &Params::dlyMix, "Mix", "How much delay. Up to 50% the dry voice stays at full level." },
        { &Params::dlyFeedback, "Feedback", "How many repeats (higher = more echoes)." },
        { &Params::dlyTime, "Time", "Time between echoes. With Sync on (Studio), pick a note value instead." },
        { &Params::dlyDuck, "Duck", "Turns the echoes down while you sing; they come back between phrases." } }};

    for (size_t i = 0; i < (size_t) numKnobs; ++i)
    {
        ControlStyle::knob (*this, reverbKnobs[i], reverbLabels[i], reverbSpecs[i].name);
        reverbKnobs[i].setTooltip (reverbSpecs[i].tip);
        reverbAttachments[i] = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, *reverbSpecs[i].id, reverbKnobs[i]);

        ControlStyle::knob (*this, delayKnobs[i], delayLabels[i], delaySpecs[i].name);
        delayKnobs[i].setTooltip (delaySpecs[i].tip);
        delayAttachments[i] = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, *delaySpecs[i].id, delayKnobs[i]);
    }

    ControlStyle::combo (*this, noteBox, Params::dlyNoteChoices);
    noteBox.setTooltip ("Echo time as a note value at the song tempo (Sync is on).");
    noteAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::dlyNote, noteBox);

    addAndMakeVisible (duckMeter);
    duckMeter.setTooltip ("How far the effect is turned down right now by ducking (live from the engine).");

    processor.apvts.state.addListener (this);
    ControlStyle::combo (*this, reverbTypeBox, Params::revTypeChoices);
    reverbTypeBox.setComponentID ("reverbTypeBox");
    reverbTypeBox.setTooltip (Params::revTypeDescriptions.joinIntoString ("\n"));
    reverbTypeAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::revType, reverbTypeBox);

    refreshSide();
    startTimerHz (30);
}

SpaceQuickView::~SpaceQuickView()
{
    processor.apvts.state.removeListener (this);
}

void SpaceQuickView::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree == processor.apvts.state && property == Params::spaceQuickSideProperty)
        refreshSide();
}

void SpaceQuickView::refreshSide()
{
    showingDelay = (int) processor.apvts.state.getProperty (Params::spaceQuickSideProperty, 0) == 1;
    reverbButton.setToggleState (! showingDelay, juce::dontSendNotification);
    delayButton.setToggleState (showingDelay, juce::dontSendNotification);
    timerCallback();
    resized();
}

void SpaceQuickView::timerCallback()
{
    const bool synced = processor.apvts.getRawParameterValue (Params::dlySync)->load() > 0.5f;

    for (size_t i = 0; i < (size_t) numKnobs; ++i)
    {
        reverbKnobs[i].setVisible (! showingDelay);
        reverbLabels[i].setVisible (! showingDelay);
        const bool hideForSync = (int) i == time && synced;
        delayKnobs[i].setVisible (showingDelay && ! hideForSync);
        delayLabels[i].setVisible (showingDelay);
    }

    noteBox.setVisible (showingDelay && synced);
    reverbTypeBox.setVisible (! showingDelay);
    duckMeter.setValueDb (-(showingDelay ? processor.getDelayDuckDb() : processor.getReverbDuckDb()));
}

void SpaceQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    duckMeter.setBounds (area.removeFromRight (70));
    area.removeFromRight (8);

    auto buttons = area.removeFromTop (30);
    auto pair = buttons.withSizeKeepingCentre (juce::jmin (240, buttons.getWidth()), 28);
    reverbButton.setBounds (pair.removeFromLeft (pair.getWidth() / 2).reduced (2, 0));
    delayButton.setBounds (pair.reduced (2, 0));
    area.removeFromTop (8);
    reverbTypeBox.setBounds (area.removeFromTop (28).withSizeKeepingCentre (juce::jmin (200, area.getWidth()), 28));
    area.removeFromTop (8);

    auto knobArea = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), 170));
    ControlStyle::layoutRow (knobArea, { &reverbKnobs[mix], &reverbKnobs[decay], &reverbKnobs[time], &reverbKnobs[duck] }, 130);
    ControlStyle::layoutRow (knobArea, { &delayKnobs[mix], &delayKnobs[decay], &delayKnobs[time], &delayKnobs[duck] }, 130);

    // The note selector sits where the Time knob is.
    noteBox.setBounds (delayKnobs[time].getBounds().withSizeKeepingCentre (delayKnobs[time].getWidth(), 28));
}

//==============================================================================
FxQuickView::FxQuickView (YoVoxAudioProcessor& p) : processor (p)
{
    ControlStyle::combo (*this, typeBox, Params::fxTypeChoices);
    ControlStyle::label (*this, typeLabel, typeBox, "Effect");
    typeBox.setComponentID ("fxTypeBox");
    typeBox.setTooltip (Params::fxTypeDescriptions.joinIntoString ("\n"));
    typeAttachment = std::make_unique<ControlStyle::ComboAttachment> (processor.apvts, Params::fxType, typeBox);

    description.setFont (juce::Font (juce::FontOptions (13.0f)));
    description.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    description.setJustificationType (juce::Justification::centredTop);
    addAndMakeVisible (description);

    ControlStyle::knob (*this, amountKnob, amountLabel, "Amount", 90);
    amountKnob.setTextValueSuffix (" %");
    amountKnob.setDoubleClickReturnValue (true, Params::fxAmountDefault);
    amountKnob.setTooltip ("How strong the effect is: its depth, drive or detune.");
    amountAttachment = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::fxAmount, amountKnob);

    ControlStyle::knob (*this, mixKnob, mixLabel, "Mix", 90);
    mixKnob.setTextValueSuffix (" %");
    mixKnob.setTooltip ("Blend of the effect with the voice. 0 = off (bit-exact), 100 = effect only.");
    mixAttachment = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, Params::fxMix, mixKnob);

    startTimerHz (10);
}

void FxQuickView::timerCallback()
{
    const int type = juce::jlimit (0, Params::numFxTypes - 1, juce::roundToInt (processor.apvts.getRawParameterValue (Params::fxType)->load()));
    description.setText (Params::fxTypeDescriptions[type], juce::dontSendNotification);
}

void FxQuickView::resized()
{
    auto area = getLocalBounds().reduced (8);
    auto side = area.removeFromLeft (juce::jmin (230, area.getWidth() / 3));
    side.removeFromTop (22);
    typeBox.setBounds (side.removeFromTop (28).reduced (6, 0));
    side.removeFromTop (8);
    description.setBounds (side.removeFromTop (juce::jmin (side.getHeight(), 90)).reduced (6, 0));

    area.removeFromTop (22);
    const int size = juce::jmin (area.getWidth() / 2 - 10, area.getHeight(), 200);
    auto left = area.removeFromLeft (area.getWidth() / 2);
    amountKnob.setBounds (left.withSizeKeepingCentre (size, size));
    mixKnob.setBounds (area.withSizeKeepingCentre (size, size));
}

//==============================================================================
EasyControls::EasyControls (YoVoxAudioProcessor& p) : processor (p)
{
    struct Spec { const juce::String* id; const char* name; const char* tip; };
    const std::array<Spec, 3> specs {{
        { &Params::macroCleanHype, "Clean / Hype",
          "50% = exactly your settings. Toward Hype: more compression (threshold down to -6 dB, ratio up to +1.5), "
          "more presence (+2 dB) and air (+3 dB), more drive (+20), and the de-esser works harder (threshold -3 dB). "
          "Toward Clean: the opposite, more gently." },
        { &Params::macroNaturalHardTune, "Natural / Hard-Tune",
          "50% = exactly your settings. Toward Hard-Tune: faster retune (down to 0 ms), more correction (+15), "
          "less Flex-Tune (-20) and less Humanize (-15) for the robotic sound. Toward Natural: slower and looser." },
        { &Params::macroDryWetSpace, "Dry / Wet Space",
          "50% = exactly your settings. Toward Dry: reverb and delay fade out (0% = none). Toward Wet: more reverb "
          "(+25) and delay (+15) and a 25% longer reverb tail." } }};

    for (size_t i = 0; i < specs.size(); ++i)
    {
        ControlStyle::knob (*this, knobs[i], labels[i], specs[i].name);
        knobs[i].setTextValueSuffix (" %");
        knobs[i].setDoubleClickReturnValue (true, Params::macroNeutral);
        knobs[i].setTooltip (specs[i].tip);
        attachments[i] = std::make_unique<ControlStyle::SliderAttachment> (processor.apvts, *specs[i].id, knobs[i]);
    }
}

void EasyControls::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (YoVoxColours::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (YoVoxColours::panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

    g.setColour (YoVoxColours::gold);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText ("EASY CONTROLS", getLocalBounds().removeFromLeft (130).reduced (12, 0), juce::Justification::centredLeft);
}

void EasyControls::resized()
{
    auto area = getLocalBounds().reduced (6);
    area.removeFromLeft (130);
    ControlStyle::layoutRow (area, { &knobs[0], &knobs[1], &knobs[2] }, 170);
}

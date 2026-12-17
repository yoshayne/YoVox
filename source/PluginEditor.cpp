#include "PluginEditor.h"
#include "ui/ControlStyle.h"

namespace
{
    constexpr int defaultWidth  = 1040;
    constexpr int defaultHeight = 820;
}

YoVoxAudioProcessorEditor::YoVoxAudioProcessorEditor (YoVoxAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p), chainStrip (p.apvts), livePitchDisplay (p),
      pitchControls (p.apvts), pitchNoteView (p), keyboardWidget (p),
      cleanupQuickView (p), toneQuickView (p), compQuickView (p), deEssQuickView (p), saturateQuickView (p), widthQuickView (p), fxQuickView (p), spaceQuickView (p),
      cleanupStudioView (p), toneStudioView (p), compStudioView (p), deEssStudioView (p), saturateStudioView (p), widthStudioView (p), fxStudioView (p), spaceStudioView (p),
      modulePresetBar (p.apvts), easyControls (p)
{
    titleLabel.setText ("YoVox", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    titleLabel.setFont (juce::Font (juce::FontOptions (18.0f, juce::Font::bold)));
    addAndMakeVisible (titleLabel);

    latencyLabel.setJustificationType (juce::Justification::centredLeft);
    latencyLabel.setFont (juce::Font (juce::FontOptions (14.0f)));
    latencyLabel.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    latencyLabel.setTooltip ("The fixed delay YoVox reports to your DAW (pitch engine + oversampling + limiter "
                             "lookahead). Your DAW compensates for it automatically. Only Latency Mode changes it.");
    latencyLabel.setComponentID ("latencyLabel");
    addAndMakeVisible (latencyLabel);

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
    addChildComponent (moduleMainAreaLabel);
    addAndMakeVisible (livePitchDisplay);
    addAndMakeVisible (pitchControls);
    addChildComponent (pitchNoteView);
    addChildComponent (keyboardWidget);

    const std::initializer_list<std::pair<juce::Component*, const char*>> views {
        { &cleanupQuickView, "cleanupQuickView" },   { &cleanupStudioView, "cleanupStudioView" },
        { &toneQuickView, "toneQuickView" },         { &toneStudioView, "toneStudioView" },
        { &compQuickView, "compQuickView" },         { &compStudioView, "compStudioView" },
        { &deEssQuickView, "deEssQuickView" },       { &deEssStudioView, "deEssStudioView" },
        { &saturateQuickView, "saturateQuickView" }, { &saturateStudioView, "saturateStudioView" },
        { &widthQuickView, "widthQuickView" },       { &widthStudioView, "widthStudioView" },
        { &fxQuickView, "fxQuickView" },             { &fxStudioView, "fxStudioView" },
        { &spaceQuickView, "spaceQuickView" },       { &spaceStudioView, "spaceStudioView" } };

    for (auto [view, id] : views)
    {
        addChildComponent (view);
        view->setComponentID (id);
    }

    addChildComponent (modulePresetBar);

    easyControls.setComponentID ("easyControls");
    addChildComponent (easyControls);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    inMeter.setTooltip ("Input level (peak), live from the engine.");
    outMeter.setTooltip ("Output level (peak) after the safety limiter, live from the engine.");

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
    bypassButton.setTooltip ("Hear the input untouched (still delayed by the reported latency, so timing never jumps).");
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processorRef.apvts, Params::bypass, bypassButton);

    ControlStyle::toggle (*this, limiterButton, "Limiter");
    limiterButton.setComponentID ("limiterButton");
    limiterButton.setTooltip ("Safety limiter on the output: peaks never go above "
                              + juce::String (Params::limiterCeilingDb, 1) + " dBFS. Quiet material is untouched.");
    limiterAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processorRef.apvts, Params::limiterOn, limiterButton);

    limiterReadout.setFont (juce::Font (juce::FontOptions (13.0f)));
    limiterReadout.setColour (juce::Label::textColourId, YoVoxColours::textDim);
    addAndMakeVisible (limiterReadout);

    processorRef.apvts.state.addListener (this);
    refreshFromMode();

    setResizable (true, true);
    setResizeLimits (860, 760, 1700, 1300);
    setSize (defaultWidth, defaultHeight);
    updateLatencyLabel(); // filled straight away, not on the first timer tick
    startTimerHz (30);
}

YoVoxAudioProcessorEditor::~YoVoxAudioProcessorEditor()
{
    processorRef.apvts.state.removeListener (this);
}

void YoVoxAudioProcessorEditor::updateLatencyLabel()
{
    const int latency = processorRef.getLatencySamples();
    if (latency != lastShownLatency)
    {
        lastShownLatency = latency;
        const double ms = 1000.0 * latency / juce::jmax (1.0, processorRef.getCurrentSampleRate());
        latencyLabel.setText ("Latency " + juce::String (ms, 1) + " ms", juce::dontSendNotification);
    }
}

void YoVoxAudioProcessorEditor::timerCallback()
{
    inMeter.setLevelDb (processorRef.getInputPeakDb());
    outMeter.setLevelDb (processorRef.getOutputPeakDb());

    updateLatencyLabel();

    const float gr = processorRef.getLimiterReductionDb();
    limiterReadout.setText (gr > 0.05f ? "-" + juce::String (gr, 1) + " dB" : juce::String(), juce::dontSendNotification);

    if (chainStrip.isShowingSummaries() && --summaryCountdown <= 0)
    {
        summaryCountdown = 6; // about 5 times a second
        updateStripSummaries();
    }
}

void YoVoxAudioProcessorEditor::updateStripSummaries()
{
    // One short line per Studio tab (SPEC_UI.md 2.3). Parameter values are
    // the user's own; GR and de-ess reduction are live from the engine.
    auto value = [this] (const juce::String& id) { return processorRef.apvts.getRawParameterValue (id)->load(); };
    auto percent = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    auto db = [] (float v) { return juce::String (juce::roundToInt (v)) + " dB"; };
    using Slot = Params::ModuleSlot;

    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        const auto slot = static_cast<Slot> (i);
        if (value (Params::moduleOnParamId (slot)) < 0.5f)
        {
            chainStrip.setSummary (slot, "Off");
            continue;
        }

        juce::StringArray parts;
        switch (slot)
        {
            case Slot::Cleanup:
            {
                // One control set: full words and units. Two or three: names
                // and numbers only, so the line fits the tab.
                const float gate = value (Params::gateRange);
                const float pops = value (Params::plosiveAmount);
                const float breath = value (Params::breathAmount);
                const int active = (gate > 0.05f ? 1 : 0) + (pops > 0.05f ? 1 : 0) + (breath > 0.05f ? 1 : 0);
                const bool compact = active > 1;
                auto num = [] (float v) { return juce::String (juce::roundToInt (v)); };
                if (gate > 0.05f)   parts.add ("Gate " + (compact ? num (gate) : db (gate)));
                if (pops > 0.05f)   parts.add ("Pops " + (compact ? num (pops) : percent (pops)));
                if (breath > 0.05f) parts.add ((compact ? "Br " : "Breath ") + (compact ? num (breath) : db (breath)));
                if (parts.isEmpty()) parts.add ("Nothing set");
                break;
            }

            case Slot::Pitch:
            {
                static const juce::StringArray shortScales { "Chrom", "Maj", "Min", "Dor", "Pent Maj", "Pent Min", "Blues", "Custom",
                                                             "Harm Maj", "Harm Min" };
                const int scaleIndex = juce::jlimit (0, shortScales.size() - 1, (int) std::round (value (Params::scale)));
                const bool keyless = scaleIndex == (int) Params::Scale::Chromatic || scaleIndex == (int) Params::Scale::Custom;
                const int keyIndex = juce::jlimit (0, 11, (int) std::round (value (Params::key)));
                parts.add (keyless ? shortScales[scaleIndex]
                                   : Params::noteName (keyIndex, Params::prefersFlats (processorRef.apvts.state)) + " " + shortScales[scaleIndex]);
                parts.add (juce::String (juce::roundToInt (value (Params::retuneSpeed))) + " ms");
                break;
            }

            case Slot::Tone:
            {
                if (value (Params::eqHpOn) > 0.5f)
                    parts.add ("HP " + juce::String (juce::roundToInt (value (Params::eqHpFreq))) + " Hz");
                int moved = 0;
                for (int b = 0; b < Params::numEqBands; ++b)
                    if (value (Params::eqBandParamId (b, "On")) > 0.5f && std::abs (value (Params::eqBandParamId (b, "Gain"))) > 0.05f)
                        ++moved;
                if (moved > 0) parts.add (juce::String (moved) + (moved == 1 ? " band" : " bands"));
                int dynamicBands = 0;
                for (int b = 0; b < Params::numEqBands; ++b)
                    if (value (Params::eqBandParamId (b, "On")) > 0.5f && value (Params::eqBandParamId (b, "Dyn")) > 0.5f)
                        ++dynamicBands;
                if (dynamicBands > 0) parts.add ("Dyn " + juce::String (dynamicBands));
                if (parts.isEmpty()) parts.add ("Flat");
                break;
            }

            case Slot::Comp:
            {
                const int style = juce::jlimit (0, Params::numCompStyles - 1, (int) std::round (value (Params::compStyle)));
                const bool styled = style != (int) Params::CompStyle::Clean;
                if (styled)
                    parts.add (Params::compStyleChoices[style].removeCharacters (" "));
                parts.add (percent (value (Params::quickCompIntensity)));
                parts.add ((styled ? "-" : "GR -") + juce::String (juce::roundToInt (processorRef.getCompGainReductionDb())) + " dB");
                break;
            }

            case Slot::DeEss:
                parts.add (percent (value (Params::quickDeEssIntensity)));
                if (processorRef.getDeEssReductionDb() > 0.5f)
                    parts.add ("-" + juce::String (juce::roundToInt (processorRef.getDeEssReductionDb())) + " dB");
                break;

            case Slot::Saturate:
                parts.add (Params::satTypeChoices[juce::jlimit (0, Params::numSatTypes - 1, (int) std::round (value (Params::satType)))]
                           + " " + juce::String (juce::roundToInt (value (Params::satDrive))));
                if (value (Params::satExcite) > 0.05f)
                    parts.add ("Ex " + juce::String (juce::roundToInt (value (Params::satExcite))));
                break;

            case Slot::Fx:
                if (value (Params::fxMix) > 0.05f)
                {
                    const int type = juce::jlimit (0, Params::numFxTypes - 1, (int) std::round (value (Params::fxType)));
                    parts.add (Params::fxTypeChoices[type]);
                    parts.add (percent (value (Params::fxMix)));
                }
                else
                {
                    parts.add ("No effect");
                }
                break;

            case Slot::Width:
                if (value (Params::dblAmount) > 0.05f)
                {
                    parts.add ("Dbl " + percent (value (Params::dblAmount)));
                    parts.add ("W " + juce::String (juce::roundToInt (value (Params::stereoSpread))));
                }
                else
                {
                    parts.add ("No double");
                }
                break;

            case Slot::Space:
            {
                const int type = juce::jlimit (0, Params::numReverbTypes - 1, (int) std::round (value (Params::revType)));
                parts.add (type == (int) Params::ReverbType::Room ? "Rev " + juce::String (juce::roundToInt (value (Params::revMix)))
                                                                  : Params::revTypeChoices[type] + " " + juce::String (juce::roundToInt (value (Params::revMix))));
                parts.add ("Dly " + juce::String (juce::roundToInt (value (Params::dlyMix))));
                break;
            }

            case Slot::count:
                break;
        }

        chainStrip.setSummary (slot, parts.joinIntoString (juce::String::fromUTF8 (" \xc2\xb7 ")));
    }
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
    easyControls.setVisible (! studio);
    chainStrip.setShowSummaries (studio);
    if (studio)
        updateStripSummaries();
    updateModuleMainArea (chainStrip.getSelectedModule());
}

void YoVoxAudioProcessorEditor::updateModuleMainArea (Params::ModuleSlot slot)
{
    const bool studio = processorRef.isStudioMode();
    const bool isPitch = slot == Params::ModuleSlot::Pitch;
    auto is = [slot] (Params::ModuleSlot s) { return slot == s; };

    livePitchDisplay.setVisible (isPitch);
    pitchControls.setVisible (isPitch);
    pitchControls.setStudioMode (studio);
    pitchNoteView.setVisible (isPitch && studio);
    keyboardWidget.setVisible (isPitch && ! studio);

    cleanupQuickView.setVisible (is (Params::ModuleSlot::Cleanup) && ! studio);
    cleanupStudioView.setVisible (is (Params::ModuleSlot::Cleanup) && studio);
    toneQuickView.setVisible (is (Params::ModuleSlot::Tone) && ! studio);
    toneStudioView.setVisible (is (Params::ModuleSlot::Tone) && studio);
    compQuickView.setVisible (is (Params::ModuleSlot::Comp) && ! studio);
    compStudioView.setVisible (is (Params::ModuleSlot::Comp) && studio);
    deEssQuickView.setVisible (is (Params::ModuleSlot::DeEss) && ! studio);
    deEssStudioView.setVisible (is (Params::ModuleSlot::DeEss) && studio);
    saturateQuickView.setVisible (is (Params::ModuleSlot::Saturate) && ! studio);
    saturateStudioView.setVisible (is (Params::ModuleSlot::Saturate) && studio);
    widthQuickView.setVisible (is (Params::ModuleSlot::Width) && ! studio);
    widthStudioView.setVisible (is (Params::ModuleSlot::Width) && studio);
    fxQuickView.setVisible (is (Params::ModuleSlot::Fx) && ! studio);
    fxStudioView.setVisible (is (Params::ModuleSlot::Fx) && studio);
    spaceQuickView.setVisible (is (Params::ModuleSlot::Space) && ! studio);
    spaceStudioView.setVisible (is (Params::ModuleSlot::Space) && studio);

    moduleMainAreaLabel.setVisible (false); // every module has a view since M7

    const auto presetGroup = ModulePresets::groupForSlot (slot);
    modulePresetBar.setGroup (presetGroup);
    modulePresetBar.setVisible (presetGroup.has_value());

    resized();
}

void YoVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Flat placeholder background. SPEC_UI.md's "quiet luxury" look (near-black
    // charcoal/graphite, champagne-gold accents) lands with the real LookAndFeel
    // in the M11 polish pass.
    g.fillAll (juce::Colour (0xff1a1a1d));

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRect (moduleMainArea, 1);
}

void YoVoxAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto topBar = area.removeFromTop (32);
    titleLabel.setBounds (topBar.removeFromLeft (90));
    latencyLabel.setBounds (topBar.removeFromLeft (170));
    modeButton.setBounds (topBar.removeFromRight (90));
    topBar.removeFromRight (8);
    presetNextButton.setBounds (topBar.removeFromRight (28));
    presetBox.setBounds (topBar.removeFromRight (160));
    presetPrevButton.setBounds (topBar.removeFromRight (28));

    area.removeFromTop (12);
    chainStrip.setBounds (area.removeFromTop (processorRef.isStudioMode() ? 72 : 56)); // Studio tabs have a summary line

    // Bottom section first, so the module area gets whatever height is left.
    auto buttonRow = area.removeFromBottom (28);
    auto buttons = buttonRow.withSizeKeepingCentre (360, 26);
    bypassButton.setBounds (buttons.removeFromLeft (110));
    buttons.removeFromLeft (10);
    limiterButton.setBounds (buttons.removeFromLeft (100));
    buttons.removeFromLeft (8);
    limiterReadout.setBounds (buttons);

    auto knobArea = area.removeFromBottom (100);
    area.removeFromBottom (24); // room for the slider labels attached above the sliders
    area.removeFromBottom (8);

    const auto knobWidth = knobArea.getWidth() / 3;
    inTrimSlider.setBounds (knobArea.removeFromLeft (knobWidth).reduced (20, 0));
    mixSlider.setBounds (knobArea.removeFromLeft (knobWidth).reduced (20, 0));
    outGainSlider.setBounds (knobArea.reduced (20, 0));

    if (! processorRef.isStudioMode())
    {
        easyControls.setBounds (area.removeFromBottom (110));
        area.removeFromBottom (8);
    }

    // Right meter column (SPEC_UI.md Section 4).
    auto meterColumn = area.removeFromRight (100);
    area.removeFromRight (10);
    inMeter.setBounds (meterColumn.removeFromLeft (50).reduced (2, 0));
    outMeter.setBounds (meterColumn.reduced (2, 0));

    area.removeFromTop (12);
    moduleMainArea = area;
    moduleMainAreaLabel.setBounds (moduleMainArea);

    // Modules with a preset menu give its row the top of their panel.
    auto viewArea = moduleMainArea.reduced (10);
    if (ModulePresets::groupForSlot (chainStrip.getSelectedModule()).has_value())
    {
        modulePresetBar.setBounds (viewArea.removeFromTop (26));
        viewArea.removeFromTop (6);
    }

    for (auto* view : std::initializer_list<juce::Component*> { &cleanupQuickView, &toneQuickView, &compQuickView, &deEssQuickView,
                                                                 &saturateQuickView, &widthQuickView, &fxQuickView, &spaceQuickView, &cleanupStudioView,
                                                                 &toneStudioView, &compStudioView, &deEssStudioView,
                                                                 &saturateStudioView, &widthStudioView, &fxStudioView, &spaceStudioView })
        view->setBounds (viewArea);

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

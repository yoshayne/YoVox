#include "PluginEditor.h"
#include "ui/ControlStyle.h"

#include <map>

namespace
{
    using Slot = Params::ModuleSlot;

    // Design-canvas regions (1480 x 840, see PluginEditor.h).
    const juce::Rectangle<int> topBarArea    { 0, 0, 1480, 72 };
    const juce::Rectangle<int> bottomBarArea { 0, 776, 1480, 64 };
    const juce::Rectangle<int> railArea      { 8, 84, 80, 680 };
    const juce::Rectangle<int> mainArea      { 100, 84, 1368, 680 };     // Studio and Settings
    const juce::Rectangle<int> macrosArea    { 100, 664, 1368, 100 };    // Quick: Easy Macros
    const juce::Rectangle<int> chainArea     { 100, 84, 1368, 72 };      // Studio: chain strip
    const juce::Rectangle<int> studioPanel   { 100, 168, 1368, 596 };    // Studio: module panel

    // Quick pitch panel contents.
    const juce::Rectangle<int> orbArea       { 634, 118, 300, 300 };
    const juce::Rectangle<int> keyboardArea  { 526, 438, 516, 46 };
    const juce::Rectangle<int> keyboardScreen { 514, 430, 540, 62 };

    constexpr int headerHeight = 32;

    juce::String moduleTitle (Slot slot)
    {
        return Params::moduleDisplayNames[(size_t) slot];
    }
}

const std::vector<YoVoxAudioProcessorEditor::Panel>& YoVoxAudioProcessorEditor::quickPanels()
{
    using G = ModulePresets::Group;
    static const std::vector<Panel> panels {
        { { 100, 84, 390, 150 },   { { "Cleanup", Slot::Cleanup, 0 } }, std::nullopt },
        { { 100, 246, 390, 200 },  { { "Tone", Slot::Tone, 0 } }, G::Tone },
        { { 100, 458, 390, 194 },  { { "Compressor", Slot::Comp, 224 }, { "De-Ess", Slot::DeEss, 0 } }, G::Dynamics },
        { { 502, 84, 564, 568 },   { { "Pitch", Slot::Pitch, 0 } }, std::nullopt },
        { { 1078, 84, 390, 168 },  { { "Saturate", Slot::Saturate, 224 }, { "Width", Slot::Width, 0 } }, G::Saturate },
        { { 1078, 264, 390, 150 }, { { "FX", Slot::Fx, 0 } }, G::Fx },
        { { 1078, 426, 390, 226 }, { { "Space", Slot::Space, 0 } }, G::Space },
    };
    return panels;
}

juce::Rectangle<int> YoVoxAudioProcessorEditor::sectionBounds (const Panel& panel, size_t index)
{
    auto area = panel.bounds;
    for (size_t i = 0; i < panel.sections.size(); ++i)
    {
        const int w = panel.sections[i].width;
        auto part = (w > 0 && i + 1 < panel.sections.size()) ? area.removeFromLeft (w) : area;
        if (i == index)
            return part;
    }
    return area;
}

juce::Rectangle<int> YoVoxAudioProcessorEditor::sectionBody (const Panel& panel, size_t index)
{
    auto r = sectionBounds (panel, index);
    r.removeFromTop (headerHeight + 2);
    return r.reduced (12, 0).withTrimmedBottom (10);
}

//==============================================================================
YoVoxAudioProcessorEditor::YoVoxAudioProcessorEditor (YoVoxAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p), chainStrip (p.apvts), livePitchDisplay (p),
      pitchControls (p.apvts), pitchNoteView (p), keyboardWidget (p), pitchOrb (p),
      cleanupQuickView (p), toneQuickView (p), compQuickView (p), deEssQuickView (p), saturateQuickView (p), widthQuickView (p), fxQuickView (p), spaceQuickView (p),
      cleanupStudioView (p), toneStudioView (p), compStudioView (p), deEssStudioView (p), saturateStudioView (p), widthStudioView (p), fxStudioView (p), spaceStudioView (p),
      modulePresetBar (p.apvts), easyControls (p),
      settingsView (p.apvts, [this] (double s) { setWindowScale (s); }, [this] { return getWindowScale(); }),
      chainView (p), presetBrowser (p.getPresetManager()),
      presetDropDown (p.getPresetManager(), [this] { showPage (Page::presets); })
{
    setLookAndFeel (&lookAndFeel);

    // --- Top bar
    latencyLabel.setJustificationType (juce::Justification::centredRight);
    latencyLabel.setFont (juce::Font (juce::FontOptions (14.0f)));
    YoVoxTheme::setRole (latencyLabel, YoVoxTheme::Role::dim);
    latencyLabel.setTooltip ("The fixed delay YoVox reports to your DAW (pitch engine + oversampling + limiter "
                             "lookahead). Your DAW compensates for it automatically. Only Latency Mode changes it.");
    latencyLabel.setComponentID ("latencyLabel");
    addAndMakeVisible (latencyLabel);

    quickModeButton.setComponentID ("quickModeButton");
    studioModeButton.setComponentID ("studioModeButton");
    quickModeButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    studioModeButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    quickModeButton.setTooltip ("Quick Mode: every module at once, a few musical controls each.");
    studioModeButton.setTooltip ("Studio Mode: one module at a time with every detail. Same sound, same settings.");
    quickModeButton.onClick  = [this] { processorRef.setStudioMode (false); refreshFromMode(); };
    studioModeButton.onClick = [this] { processorRef.setStudioMode (true); refreshFromMode(); };
    addAndMakeVisible (quickModeButton);
    addAndMakeVisible (studioModeButton);

    auto& presets = processorRef.getPresetManager();
    presetNameButton.setTooltip ("The current preset (* = changed since it was loaded). Click for the preset list.");
    presetNameButton.onClick = [this] { togglePresetDropDown(); };
    presetPrevButton.setTooltip ("Previous preset");
    presetNextButton.setTooltip ("Next preset");
    presetPrevButton.onClick = [this, &presets] { presets.step (-1); };
    presetNextButton.onClick = [this, &presets] { presets.step (1); };
    presetPrevButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    presetNextButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    presetSaveButton.setComponentID ("presetSaveTopButton");
    presetSaveButton.setTooltip ("Save the current settings as your own preset.");
    presetSaveButton.onClick = [this] { showPage (Page::presets); presetBrowser.focusSave(); };

    slotAButton.setComponentID ("slotAButton");
    slotBButton.setComponentID ("slotBButton");
    slotCopyButton.setComponentID ("slotCopyButton");
    slotAButton.setTooltip ("A/B compare: settings A.");
    slotBButton.setTooltip ("A/B compare: settings B. The first switch copies A, then each side keeps its own settings.");
    slotCopyButton.setTooltip ("Copy the side you're on to the other side.");
    slotAButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    slotBButton.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    slotCopyButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    slotAButton.onClick = [this, &presets] { presets.selectSlot (0); };
    slotBButton.onClick = [this, &presets] { presets.selectSlot (1); };
    slotCopyButton.onClick = [this, &presets] { presets.copyActiveToOther(); };

    undoButton.setComponentID ("undoButton");
    redoButton.setComponentID ("redoButton");
    undoButton.setTooltip ("Undo the last change (knobs, presets, A/B).");
    redoButton.setTooltip ("Redo");
    undoButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    redoButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    undoButton.onClick = [this, &presets] { presets.undo(); };
    redoButton.onClick = [this, &presets] { presets.redo(); };

    for (juce::Component* c : std::initializer_list<juce::Component*> { &presetNameButton, &presetPrevButton, &presetNextButton, &presetSaveButton,
                                                                         &slotAButton, &slotBButton, &slotCopyButton, &undoButton, &redoButton })
        addAndMakeVisible (c);

    // --- Rail
    vocalPageButton.setComponentID ("vocalPageButton");
    chainPageButton.setComponentID ("chainPageButton");
    presetsPageButton.setComponentID ("presetsPageButton");
    settingsPageButton.setComponentID ("settingsPageButton");
    vocalPageButton.setTooltip ("The vocal chain: Quick or Studio mode.");
    chainPageButton.setTooltip ("The whole signal chain at a glance.");
    presetsPageButton.setTooltip ("Browse, load and save presets.");
    settingsPageButton.setTooltip ("Look, latency mode, note names and window size.");
    for (auto* b : { &vocalPageButton, &chainPageButton, &presetsPageButton, &settingsPageButton })
    {
        b->setRadioGroupId (0x7a11);
        addAndMakeVisible (*b);
    }
    vocalPageButton.onClick    = [this] { showPage (Page::vocal); };
    chainPageButton.onClick    = [this] { showPage (Page::chain); };
    presetsPageButton.onClick  = [this] { showPage (Page::presets); };
    settingsPageButton.onClick = [this] { showPage (Page::settings); };

    // --- Modules
    chainStrip.setComponentID ("chainStrip");
    addChildComponent (chainStrip);
    chainStrip.onModuleSelected = [this] (Params::ModuleSlot slot) { updateModuleMainArea (slot); };

    livePitchDisplay.setComponentID ("livePitchDisplay");
    pitchNoteView.setComponentID ("pitchNoteView");
    keyboardWidget.setComponentID ("keyboardWidget");
    pitchControls.setComponentID ("pitchControls");
    pitchControls.setInterceptsMouseClicks (false, true); // its empty middle sits under the orb
    addChildComponent (livePitchDisplay);
    addChildComponent (pitchControls);
    addChildComponent (pitchNoteView);
    addChildComponent (keyboardWidget);
    addChildComponent (pitchOrb);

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

    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        auto& b = panelPower[(size_t) i];
        b.setComponentID ("panelPower" + juce::String (i));
        b.setTooltip ("Turn " + Params::moduleDisplayNames[(size_t) i] + " on or off.");
        panelPowerAttachments[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            processorRef.apvts, Params::moduleOnParamIds[(size_t) i], b);
        addChildComponent (b);
    }

    for (int g = 0; g < ModulePresets::numGroups; ++g)
    {
        presetButtons[(size_t) g] = std::make_unique<ModulePresetButton> (processorRef.apvts, (ModulePresets::Group) g);
        addChildComponent (*presetButtons[(size_t) g]);
    }

    addChildComponent (modulePresetBar);

    easyControls.setComponentID ("easyControls");
    addChildComponent (easyControls);
    addChildComponent (settingsView);
    addChildComponent (chainView);
    addChildComponent (presetBrowser);
    chainView.onOpenModule = [this] (Params::ModuleSlot slot)
    {
        processorRef.setStudioMode (true);
        chainStrip.setSelectedModule (slot);
        showPage (Page::vocal);
    };

    // --- Bottom bar
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    inMeter.setComponentID ("inputMeter");
    outMeter.setComponentID ("outputMeter");
    inMeter.setTooltip ("Input level (peak), live from the engine.");
    outMeter.setTooltip ("Output level (peak) after the safety limiter, live from the engine.");

    auto setUpKnob = [this] (juce::Slider& slider)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 20);
        YoVoxTheme::setGlow (slider, YoVoxTheme::Glow::bipolar);
        addAndMakeVisible (slider);
    };

    setUpKnob (inTrimSlider);
    setUpKnob (outGainSlider);
    inTrimSlider.setTooltip ("Input Trim: level into the chain.");
    outGainSlider.setTooltip ("Output Gain: level after the chain, before the safety limiter.");
    inTrimSlider.setDoubleClickReturnValue (true, 0.0);
    outGainSlider.setDoubleClickReturnValue (true, 0.0);

    mixSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    mixSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
    mixSlider.setTextValueSuffix (" %");
    mixSlider.setTooltip ("Mix: the processed voice blended with the dry input (time-aligned, so no comb filtering).");
    addAndMakeVisible (mixSlider);

    inTrimAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.apvts, Params::inTrim, inTrimSlider);
    outGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.apvts, Params::outGain, outGainSlider);
    mixAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.apvts, Params::mix, mixSlider);

    addAndMakeVisible (bypassButton);
    bypassButton.setComponentID ("bypassButton");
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
    YoVoxTheme::setRole (limiterReadout, YoVoxTheme::Role::accent);
    addAndMakeVisible (limiterReadout);

    ControlStyle::toggle (*this, autoLevelButton, "Auto Level");
    autoLevelButton.setComponentID ("autoLevelButton");
    autoLevelButton.setTooltip ("Brings a quietly recorded vocal up to a good level (up to +"
                                + juce::String (juce::roundToInt (Params::autoLevelMaxBoostDb))
                                + " dB), so every preset works as it should. It never turns a vocal down, only moves "
                                  "while you sing and holds still between phrases, so the room noise isn't pulled up.");
    autoLevelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processorRef.apvts, Params::inputAutoLevel, autoLevelButton);
    autoLevelReadout.setFont (juce::Font (juce::FontOptions (13.0f)));
    autoLevelReadout.setComponentID ("autoLevelReadout");
    YoVoxTheme::setRole (autoLevelReadout, YoVoxTheme::Role::accent);
    addAndMakeVisible (autoLevelReadout);

    // Last, so it sits on top of everything.
    addChildComponent (presetDropDown);

    // Everything above sits on the design canvas.
    for (auto* child : getChildren())
        if (child != &tooltipWindow)
            designChildren.push_back (child);

    // The children were built before they were added here: let every one of
    // them pick up the YoVox look (slider text boxes copy their colours then).
    sendLookAndFeelChange();

    processorRef.apvts.state.addListener (this);
    YoVoxTheme::addListener (this);
    presets.addChangeListener (this);
    presets.startTracking();
    vocalPageButton.setToggleState (true, juce::dontSendNotification);
    refreshFromMode();
    updatePresetBar();

    // Fixed-aspect resizing, 75% .. 150% of the design size.
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (designWidth * 0.75), juce::roundToInt (designHeight * 0.75),
                     juce::roundToInt (designWidth * 1.5), juce::roundToInt (designHeight * 1.5));
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio ((double) designWidth / (double) designHeight);

    double scale = YoVoxTheme::getSavedWindowScale();
    if (scale <= 0.0)
    {
        // First run on this computer: the largest of 75/90/100% that fits.
        scale = 1.0;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto user = display->userArea;
            for (double s : { 1.0, 0.9, 0.75 })
            {
                scale = s;
                if (designWidth * s <= user.getWidth() - 40 && designHeight * s <= user.getHeight() - 120)
                    break;
            }
        }
    }

    setSize (juce::roundToInt (designWidth * scale), juce::roundToInt (designHeight * scale));
    updateLatencyLabel(); // filled straight away, not on the first timer tick
    macroFollower = std::make_unique<MacroFollower> (processorRef, *this);
    macroFollower->update();
    startTimerHz (30);
}

YoVoxAudioProcessorEditor::~YoVoxAudioProcessorEditor()
{
    stopTimer();
    macroFollower.reset();
    processorRef.getPresetManager().stopTracking();
    processorRef.getPresetManager().removeChangeListener (this);
    YoVoxTheme::removeListener (this);
    processorRef.apvts.state.removeListener (this);
    setLookAndFeel (nullptr);
}

double YoVoxAudioProcessorEditor::getWindowScale() const
{
    return (double) getWidth() / (double) designWidth;
}

void YoVoxAudioProcessorEditor::setWindowScale (double scale)
{
    scale = juce::jlimit (0.75, 1.5, scale);
    YoVoxTheme::saveWindowScale (scale);
    setSize (juce::roundToInt (designWidth * scale), juce::roundToInt (designHeight * scale));
}

void YoVoxAudioProcessorEditor::showPage (Page newPage)
{
    page = newPage;
    vocalPageButton.setToggleState (page == Page::vocal, juce::dontSendNotification);
    chainPageButton.setToggleState (page == Page::chain, juce::dontSendNotification);
    presetsPageButton.setToggleState (page == Page::presets, juce::dontSendNotification);
    settingsPageButton.setToggleState (page == Page::settings, juce::dontSendNotification);
    presetDropDown.close();
    refreshFromMode();
    if (page == Page::chain)
        updateStripSummaries();
}

void YoVoxAudioProcessorEditor::togglePresetDropDown()
{
    if (presetDropDown.isOpen())
    {
        presetDropDown.close();
    }
    else
    {
        presetDropDown.setBounds (0, 0, designWidth, designHeight);
        presetDropDown.open (presetNameButton.getBounds());
    }
    updatePresetBar();
}

void YoVoxAudioProcessorEditor::updatePresetBar()
{
    auto& presets = processorRef.getPresetManager();
    const auto key = presets.getCurrentKey();
    const int index = presets.indexOfKey (key);
    juce::String info;
    if (index >= 0)
    {
        const auto& e = presets.getEntries()[(size_t) index];
        info = (e.factory ? e.genre : juce::String (PresetManager::userGroupName))
             + (e.part.isNotEmpty() ? juce::String::fromUTF8 (" \xc2\xb7 ") + e.part : juce::String());
    }
    presetNameButton.setPreset (presets.getCurrentName(), info, presets.isModified());
    presetNameButton.setToggleState (presetDropDown.isOpen(), juce::dontSendNotification);

    const int slot = presets.getActiveSlot();
    slotAButton.setToggleState (slot == 0, juce::dontSendNotification);
    slotBButton.setToggleState (slot == 1, juce::dontSendNotification);
    slotCopyButton.setButtonText (slot == 0 ? "A>B" : "B>A");
    undoButton.setEnabled (presets.canUndo());
    redoButton.setEnabled (presets.canRedo());
}

void YoVoxAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &processorRef.getPresetManager())
    {
        updatePresetBar();
        return;
    }

    lookAndFeel.applyPalette();
    sendLookAndFeelChange();
    rebuildBackground();
    repaint();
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
    const float lift = processorRef.getAutoLevelGainDb();
    autoLevelReadout.setText (lift > 0.05f ? "+" + juce::String (lift, 1) + " dB" : juce::String(), juce::dontSendNotification);

    if (--presetBarCountdown <= 0)
    {
        presetBarCountdown = 6;   // about 5 times a second
        updatePresetBar();
    }

    if ((chainStrip.isShowingSummaries() || chainView.isVisible()) && --summaryCountdown <= 0)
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
            chainView.setSummary (slot, "Off");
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

        const auto text = parts.joinIntoString (juce::String::fromUTF8 (" \xc2\xb7 "));
        chainStrip.setSummary (slot, text);
        chainView.setSummary (slot, text);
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
    quickModeButton.setToggleState (! studio, juce::dontSendNotification);
    studioModeButton.setToggleState (studio, juce::dontSendNotification);
    chainStrip.setShowSummaries (studio);
    if (studio)
        updateStripSummaries();
    updateModuleMainArea (chainStrip.getSelectedModule());
}

void YoVoxAudioProcessorEditor::updateModuleMainArea (Params::ModuleSlot slot)
{
    const bool studio = processorRef.isStudioMode();
    const bool vocal = page == Page::vocal;
    const bool quickPage = vocal && ! studio;
    const bool studioPage = vocal && studio;
    auto is = [slot] (Params::ModuleSlot s) { return slot == s; };

    // Quick: every module at once.
    for (auto* view : std::initializer_list<juce::Component*> { &cleanupQuickView, &toneQuickView, &compQuickView, &deEssQuickView,
                                                                 &saturateQuickView, &widthQuickView, &fxQuickView, &spaceQuickView,
                                                                 &pitchOrb, &keyboardWidget, &easyControls })
        view->setVisible (quickPage);
    for (auto& b : panelPower)
        b.setVisible (quickPage);
    for (auto& b : presetButtons)
        b->setVisible (quickPage);

    // Studio: the chain strip and one module.
    chainStrip.setVisible (studioPage);
    const bool isPitch = is (Params::ModuleSlot::Pitch);
    livePitchDisplay.setVisible (studioPage && isPitch);
    pitchNoteView.setVisible (studioPage && isPitch);
    pitchControls.setVisible (quickPage || (studioPage && isPitch));
    pitchControls.setStudioMode (studio);

    cleanupStudioView.setVisible (studioPage && is (Params::ModuleSlot::Cleanup));
    toneStudioView.setVisible (studioPage && is (Params::ModuleSlot::Tone));
    compStudioView.setVisible (studioPage && is (Params::ModuleSlot::Comp));
    deEssStudioView.setVisible (studioPage && is (Params::ModuleSlot::DeEss));
    saturateStudioView.setVisible (studioPage && is (Params::ModuleSlot::Saturate));
    widthStudioView.setVisible (studioPage && is (Params::ModuleSlot::Width));
    fxStudioView.setVisible (studioPage && is (Params::ModuleSlot::Fx));
    spaceStudioView.setVisible (studioPage && is (Params::ModuleSlot::Space));

    const auto presetGroup = ModulePresets::groupForSlot (slot);
    modulePresetBar.setGroup (presetGroup);
    modulePresetBar.setVisible (studioPage && presetGroup.has_value());

    settingsView.setVisible (page == Page::settings);
    chainView.setVisible (page == Page::chain);
    presetBrowser.setVisible (page == Page::presets);

    resized();
}

//==============================================================================
void YoVoxAudioProcessorEditor::paint (juce::Graphics& g)
{
    if (backgroundCache.isNull() || backgroundCache.getWidth() < getWidth())
        rebuildBackground();

    g.drawImage (backgroundCache, getLocalBounds().toFloat());
}

void YoVoxAudioProcessorEditor::rebuildBackground()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    // Draw at the screen's pixel density so the metal stays sharp.
    float pixelScale = 1.0f;
    if (auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
        pixelScale = (float) juce::jlimit (1.0, 3.0, display->scale);

    backgroundCache = juce::Image (juce::Image::RGB, juce::roundToInt ((float) getWidth() * pixelScale),
                                   juce::roundToInt ((float) getHeight() * pixelScale), true);
    juce::Graphics g (backgroundCache);
    g.addTransform (designTransform.scaled (pixelScale));
    drawBackground (g);
}

void YoVoxAudioProcessorEditor::drawBackground (juce::Graphics& g)
{
    const auto& p = YoVoxTheme::palette();
    const bool studio = processorRef.isStudioMode();

    YoVoxLookAndFeel::drawChassis (g, juce::Rectangle<float> (-200.0f, -200.0f, designWidth + 400.0f, designHeight + 400.0f));
    YoVoxLookAndFeel::drawBar (g, topBarArea.toFloat(), true);
    YoVoxLookAndFeel::drawBar (g, bottomBarArea.toFloat(), false);

    // Logo: "Yo" in the text colour, "Vox" in gold.
    {
        const juce::Font logoFont (juce::FontOptions (32.0f, juce::Font::bold));
        g.setFont (logoFont);
        const juce::String yo ("Yo"), vox ("Vox");
        const float yoWidth = juce::GlyphArrangement::getStringWidth (logoFont, yo);
        const juce::Rectangle<float> logo (28.0f, 14.0f, 200.0f, 44.0f);
        g.setColour (p.text);
        g.drawText (yo, logo, juce::Justification::centredLeft);
        g.setColour (p.accentText);
        g.drawText (vox, logo.withTrimmedLeft (yoWidth), juce::Justification::centredLeft);
        g.setColour (p.textFaint);
        g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)).withExtraKerningFactor (0.2f));
        g.drawText ("VOCAL SUITE", juce::Rectangle<float> (30.0f, 50.0f, 200.0f, 14.0f), juce::Justification::centredLeft);
    }

    // Rail plate.
    YoVoxLookAndFeel::drawPanel (g, railArea.toFloat(), false);

    if (page == Page::settings)
    {
        YoVoxLookAndFeel::drawPanel (g, mainArea.toFloat());
    }
    else if (page == Page::chain || page == Page::presets)
    {
        YoVoxLookAndFeel::drawPanel (g, mainArea.toFloat());
        YoVoxLookAndFeel::drawPanelTitle (g, juce::Rectangle<float> ((float) mainArea.getX() + 24.0f, (float) mainArea.getY() + 6.0f, 400.0f, 26.0f),
                                          page == Page::chain ? "Signal Chain" : "Presets");
    }
    else if (! studio)
    {
        for (const auto& panel : quickPanels())
        {
            YoVoxLookAndFeel::drawPanel (g, panel.bounds.toFloat());
            for (size_t i = 0; i < panel.sections.size(); ++i)
            {
                const auto section = sectionBounds (panel, i);
                YoVoxLookAndFeel::drawPanelTitle (g, juce::Rectangle<float> ((float) section.getX() + 44.0f, (float) section.getY() + 4.0f,
                                                                             (float) section.getWidth() - 90.0f, 26.0f),
                                                  panel.sections[i].title);
                if (i > 0)
                {
                    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.15f : 0.5f));
                    g.drawVerticalLine (section.getX(), (float) section.getY() + 12.0f, (float) section.getBottom() - 12.0f);
                    g.setColour (juce::Colours::white.withAlpha (p.light ? 0.5f : 0.04f));
                    g.drawVerticalLine (section.getX() + 1, (float) section.getY() + 12.0f, (float) section.getBottom() - 12.0f);
                }
            }
        }

        YoVoxLookAndFeel::drawScreen (g, keyboardScreen.toFloat(), 8.0f);

        YoVoxLookAndFeel::drawPanel (g, macrosArea.toFloat());
        YoVoxLookAndFeel::drawPanelTitle (g, juce::Rectangle<float> ((float) macrosArea.getX() + 24.0f, (float) macrosArea.getY() + 4.0f, 300.0f, 22.0f),
                                          "Easy Macros");
    }
    else
    {
        YoVoxLookAndFeel::drawPanel (g, studioPanel.toFloat());
        YoVoxLookAndFeel::drawPanelTitle (g, juce::Rectangle<float> ((float) studioPanel.getX() + 24.0f, (float) studioPanel.getY() + 6.0f, 400.0f, 26.0f),
                                          moduleTitle (chainStrip.getSelectedModule()));
    }

    // Bottom-bar captions.
    g.setColour (p.textFaint);
    g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)).withExtraKerningFactor (0.15f));
    g.drawText ("INPUT", juce::Rectangle<float> (24.0f, 781.0f, 120.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("LEVEL", juce::Rectangle<float> (176.0f, 781.0f, 100.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("INPUT TRIM", juce::Rectangle<float> (402.0f, 781.0f, 100.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("MIX", juce::Rectangle<float> (482.0f, 781.0f, 100.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("OUTPUT GAIN", juce::Rectangle<float> (782.0f, 781.0f, 100.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("SAFETY", juce::Rectangle<float> (900.0f, 781.0f, 100.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("OUTPUT", juce::Rectangle<float> (1206.0f, 781.0f, 120.0f, 14.0f), juce::Justification::centredLeft);
}

//==============================================================================
void YoVoxAudioProcessorEditor::resized()
{
    // Scale the design canvas into the window, keeping its shape (centred
    // if the host gives a different aspect ratio).
    const float scale = juce::jmin ((float) getWidth() / (float) designWidth, (float) getHeight() / (float) designHeight);
    const float offsetX = ((float) getWidth() - designWidth * scale) * 0.5f;
    const float offsetY = ((float) getHeight() - designHeight * scale) * 0.5f;
    designTransform = juce::AffineTransform::scale (scale).translated (offsetX, offsetY);

    for (auto* child : designChildren)
        child->setTransform (designTransform);

    layoutDesign();
    rebuildBackground();
    repaint();
}

void YoVoxAudioProcessorEditor::layoutDesign()
{
    // Top bar.
    quickModeButton.setBounds (250, 18, 130, 36);
    studioModeButton.setBounds (380, 18, 130, 36);
    presetPrevButton.setBounds (536, 18, 34, 36);
    presetNameButton.setBounds (570, 18, 330, 36);
    presetNextButton.setBounds (900, 18, 34, 36);
    presetSaveButton.setBounds (946, 18, 64, 36);
    slotAButton.setBounds (1022, 18, 38, 36);
    slotBButton.setBounds (1060, 18, 38, 36);
    slotCopyButton.setBounds (1098, 18, 48, 36);
    undoButton.setBounds (1158, 18, 58, 36);
    redoButton.setBounds (1216, 18, 58, 36);
    latencyLabel.setBounds (1284, 18, 172, 36);

    // Rail.
    int railY = railArea.getY() + 12;
    for (auto* b : { &vocalPageButton, &chainPageButton, &presetsPageButton, &settingsPageButton })
    {
        b->setBounds (railArea.getX() + 6, railY, railArea.getWidth() - 12, 64);
        railY += 72;
    }

    settingsView.setBounds (mainArea.reduced (8));
    chainView.setBounds (mainArea.reduced (8));
    presetBrowser.setBounds (mainArea.reduced (8));
    if (presetDropDown.isVisible())
        presetDropDown.setBounds (0, 0, designWidth, designHeight);

    layoutQuick();
    layoutStudio();
    layoutBottomBar();
}

void YoVoxAudioProcessorEditor::layoutQuick()
{
    std::map<Slot, juce::Component*> views {
        { Slot::Cleanup, &cleanupQuickView }, { Slot::Tone, &toneQuickView }, { Slot::Comp, &compQuickView },
        { Slot::DeEss, &deEssQuickView }, { Slot::Saturate, &saturateQuickView }, { Slot::Width, &widthQuickView },
        { Slot::Fx, &fxQuickView }, { Slot::Space, &spaceQuickView } };

    for (const auto& panel : quickPanels())
    {
        for (size_t i = 0; i < panel.sections.size(); ++i)
        {
            const auto& section = panel.sections[i];
            const auto bounds = sectionBounds (panel, i);
            panelPower[(size_t) section.slot].setBounds (bounds.getX() + 12, bounds.getY() + 6, 24, 24);

            if (auto it = views.find (section.slot); it != views.end())
                it->second->setBounds (sectionBody (panel, i));
        }

        if (panel.presets.has_value())
            presetButtons[(size_t) *panel.presets]->setBounds (panel.bounds.getRight() - 12 - 36, panel.bounds.getY() + 6, 36, 24);
    }

    // Pitch panel: the orb in the middle, two knobs either side, the
    // keyboard and the key picker under it.
    pitchOrb.setBounds (orbArea);
    keyboardWidget.setBounds (keyboardArea);
    easyControls.setBounds (macrosArea.withTrimmedTop (26).reduced (24, 4));
}

void YoVoxAudioProcessorEditor::layoutStudio()
{
    chainStrip.setBounds (chainArea);

    auto body = studioPanel.reduced (14, 0);
    auto header = body.removeFromTop (38);
    modulePresetBar.setBounds (header.removeFromRight (440).withSizeKeepingCentre (440, 26));
    body.removeFromBottom (12);
    studioModuleArea = body;

    for (auto* view : std::initializer_list<juce::Component*> { &cleanupStudioView, &toneStudioView, &compStudioView, &deEssStudioView,
                                                                 &saturateStudioView, &widthStudioView, &fxStudioView, &spaceStudioView })
        view->setBounds (body);

    if (processorRef.isStudioMode())
    {
        // Studio pitch: the note view fills the area, readouts in a strip
        // under it, detailed controls in a side panel (SPEC_UI.md 7).
        auto pitchArea = body;
        auto sidePanel = pitchArea.removeFromRight (300);
        pitchArea.removeFromRight (12);
        pitchControls.setBounds (sidePanel);

        livePitchDisplay.setBounds (pitchArea.removeFromBottom (68));
        pitchArea.removeFromBottom (8);
        pitchNoteView.setBounds (pitchArea);
    }
    else
    {
        const auto& pitchPanel = quickPanels()[3];
        const auto pitchBody = sectionBody (pitchPanel, 0);
        pitchControls.setBounds (pitchBody);
        const auto origin = pitchBody.getPosition();
        const int columnWidth = orbArea.getX() - 8 - pitchBody.getX();
        pitchControls.setQuickAreas ({ 0, orbArea.getY() - origin.y, columnWidth, orbArea.getHeight() },
                                     { orbArea.getRight() + 8 - origin.x, orbArea.getY() - origin.y, columnWidth, orbArea.getHeight() },
                                     { 0, keyboardScreen.getBottom() + 10 - origin.y, pitchBody.getWidth(),
                                       pitchBody.getBottom() - (keyboardScreen.getBottom() + 10) });
    }
}

void YoVoxAudioProcessorEditor::layoutBottomBar()
{
    inMeter.setBounds (24, 798, 140, 28);
    autoLevelButton.setBounds (176, 796, 104, 30);
    autoLevelReadout.setBounds (282, 796, 62, 30);
    inTrimSlider.setBounds (346, 780, 124, 56);
    mixSlider.setBounds (482, 796, 244, 32);
    outGainSlider.setBounds (726, 780, 132, 56);
    limiterButton.setBounds (900, 796, 100, 30);
    limiterReadout.setBounds (1006, 796, 70, 30);
    bypassButton.setBounds (1086, 796, 110, 30);
    outMeter.setBounds (1206, 798, 250, 28);
}

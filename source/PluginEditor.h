#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "ui/ChainStrip.h"
#include "ui/ChainView.h"
#include "ui/PresetBrowser.h"
#include "ui/EditorWidgets.h"
#include "ui/LivePitchDisplay.h"
#include "ui/MacroFollower.h"
#include "ui/KeyboardWidget.h"
#include "ui/PitchControls.h"
#include "ui/PitchNoteView.h"
#include "ui/PitchOrb.h"
#include "ui/ModuleQuickViews.h"
#include "ui/ModuleStudioViews.h"
#include "ui/MeterComponents.h"
#include "ui/ModulePresetBar.h"
#include "ui/YoVoxLookAndFeel.h"

// The YoVox window (M12a, SPEC_UI.md 1, 2 and 4).
//
// Everything is laid out on a fixed 1480 x 840 design canvas and scaled to
// the window, so the layout looks the same at every window size (75% to
// 150%, fixed aspect ratio). Top bar: logo, Quick/Studio switch, the full
// preset selector (filled in M12c) and the latency readout. Left rail: the
// Vocal and Settings pages. Quick shows every module at once in panels
// around the pitch orb, plus the Easy Macros row; Studio shows the chain
// strip and one module's detailed view. Bottom bar: input meter, Input Trim,
// Mix, Output Gain, Limiter, Bypass and the output meter.
//
// Per CLAUDE.md ground rule 5, nothing here may change what processBlock
// does - this editor only reads and writes existing parameters and
// presentation properties. The look (Silver/Black) and the window size are
// per-computer preferences outside the plugin state.
class YoVoxAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                         private juce::ValueTree::Listener,
                                         private juce::ChangeListener,
                                         private juce::Timer
{
public:
    explicit YoVoxAudioProcessorEditor (YoVoxAudioProcessor&);
    ~YoVoxAudioProcessorEditor() override;

    static constexpr int designWidth = 1480;
    static constexpr int designHeight = 840;

    enum class Page { vocal = 0, chain, presets, settings };
    void showPage (Page);
    Page getPage() const noexcept { return page; }

    // The window size as a fraction of the design size.
    double getWindowScale() const;
    void setWindowScale (double scale);

    SettingsView& getSettingsView() { return settingsView; }
    ChainView& getChainView() { return chainView; }
    PresetBrowserView& getPresetBrowser() { return presetBrowser; }
    PresetDropDown& getPresetDropDown() { return presetDropDown; }
    PresetNameButton& getPresetNameButton() { return presetNameButton; }
    void togglePresetDropDown();
    void updatePresetBar();
    MacroFollower& getMacroFollower() { return *macroFollower; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Section
    {
        const char* title;
        Params::ModuleSlot slot;
        int width;       // 0 = the rest of the panel
    };

    struct Panel
    {
        juce::Rectangle<int> bounds;
        std::vector<Section> sections;
        std::optional<ModulePresets::Group> presets;
    };

    static const std::vector<Panel>& quickPanels();
    static juce::Rectangle<int> sectionBounds (const Panel&, size_t sectionIndex);
    static juce::Rectangle<int> sectionBody (const Panel&, size_t sectionIndex);

    void refreshFromMode();
    void updateModuleMainArea (Params::ModuleSlot slot);
    void layoutDesign();
    void layoutQuick();
    void layoutStudio();
    void layoutBottomBar();
    void rebuildBackground();
    void drawBackground (juce::Graphics&);
    void timerCallback() override;
    void updateStripSummaries();
    void updateLatencyLabel();
    void changeListenerCallback (juce::ChangeBroadcaster*) override;   // the look changed

    // juce::ValueTree::Listener - watches apvts.state for uiMode changes made
    // via state reload/automation/host, not just via the mode buttons.
    void valueTreePropertyChanged (juce::ValueTree& treeWhosePropertyHasChanged,
                                    const juce::Identifier& property) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override {}
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override {}
    void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override {}
    void valueTreeParentChanged (juce::ValueTree&) override {}

    YoVoxAudioProcessor& processorRef;
    YoVoxLookAndFeel lookAndFeel;     // first in, last out: every child uses it

    juce::TooltipWindow tooltipWindow { this, 600 };

    Page page = Page::vocal;

    // Top bar.
    juce::Label latencyLabel;
    juce::TextButton quickModeButton { "Quick Mode" }, studioModeButton { "Studio Mode" };

    // M12c: the whole-plugin preset (name + drop-down, previous/next),
    // Save, A/B compare and Undo/Redo. The per-module menus (M11d) are the
    // panel buttons and the Studio modulePresetBar below.
    PresetNameButton presetNameButton;
    juce::TextButton presetPrevButton { "<" };
    juce::TextButton presetNextButton { ">" };
    juce::TextButton presetSaveButton { "Save" };
    juce::TextButton slotAButton { "A" }, slotBButton { "B" }, slotCopyButton { "A>B" };
    juce::TextButton undoButton { "Undo" }, redoButton { "Redo" };

    // Left rail.
    RailButton vocalPageButton { "Vocal", RailButton::Icon::vocal };
    RailButton chainPageButton { "Chain", RailButton::Icon::chain };
    RailButton presetsPageButton { "Presets", RailButton::Icon::presets };
    RailButton settingsPageButton { "Settings", RailButton::Icon::settings };

    ChainStrip chainStrip;           // Studio: module tabs with summaries

    LivePitchDisplay livePitchDisplay;   // Studio pitch readouts
    PitchControls pitchControls;
    PitchNoteView pitchNoteView;     // Studio: scrolling note view
    KeyboardWidget keyboardWidget;   // Quick: scale-aware keyboard
    PitchOrb pitchOrb;               // Quick: the centre orb

    CleanupQuickView cleanupQuickView;
    ToneQuickView toneQuickView;
    CompQuickView compQuickView;
    DeEssQuickView deEssQuickView;
    SaturateQuickView saturateQuickView;
    WidthQuickView widthQuickView;
    FxQuickView fxQuickView;
    SpaceQuickView spaceQuickView;
    CleanupStudioView cleanupStudioView;
    ToneStudioView toneStudioView;
    CompStudioView compStudioView;
    DeEssStudioView deEssStudioView;
    SaturateStudioView saturateStudioView;
    WidthStudioView widthStudioView;
    FxStudioView fxStudioView;
    SpaceStudioView spaceStudioView;

    // Quick panel headers: a power button per module and a preset button
    // per preset group.
    std::array<juce::ToggleButton, Params::numModuleSlots> panelPower;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, Params::numModuleSlots> panelPowerAttachments;
    std::array<std::unique_ptr<ModulePresetButton>, ModulePresets::numGroups> presetButtons;

    // Studio: the per-module preset menu (M11d) in the module panel's header.
    ModulePresetBar modulePresetBar;

    EasyControls easyControls;       // Quick mode only
    SettingsView settingsView;
    ChainView chainView;             // M12b: the Chain page
    PresetBrowserView presetBrowser; // M12c: the Presets page

    // Bottom bar.
    SegmentMeter inMeter, outMeter;

    juce::Slider inTrimSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inTrimAttachment;

    juce::Slider outGainSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outGainAttachment;

    // Global Mix: processed vs latency-aligned dry.
    juce::Slider mixSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixAttachment;

    juce::ToggleButton bypassButton { "Bypass" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    juce::TextButton limiterButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterAttachment;
    juce::Label limiterReadout;

    // Auto Level (after M12c): on/off and the gain it adds right now.
    juce::TextButton autoLevelButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoLevelAttachment;
    juce::Label autoLevelReadout;

    // M12c: the preset list that opens under the preset name (on top of
    // everything; covers the canvas while open so a click outside closes it).
    PresetDropDown presetDropDown;

    // Every child laid out on the design canvas (they all get the same
    // scale transform; the tooltip window and the resize corner do not).
    std::vector<juce::Component*> designChildren;
    juce::AffineTransform designTransform;
    juce::Image backgroundCache;
    juce::Rectangle<int> studioModuleArea;

    // M12b: knobs follow the macros (display only).
    std::unique_ptr<MacroFollower> macroFollower;

    int lastShownLatency = -1;
    int summaryCountdown = 0;
    int presetBarCountdown = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YoVoxAudioProcessorEditor)
};

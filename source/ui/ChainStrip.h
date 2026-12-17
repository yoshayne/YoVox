#pragma once

#include <array>
#include <functional>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../Parameters.h"

// The chain strip (SPEC_UI.md Section 4): one component shared by Quick and
// Studio mode (SPEC_UI.md Section 2.3). One tab per module in CLAUDE.md
// Section 1's signal order. Clicking a tab selects that module; the power
// icon on the tab toggles its bypass (SPEC_UI.md Section 4). In Studio each
// tab also shows a one-line live summary of its module (SPEC_UI.md 2.3:
// Studio has this one strip and no bottom row of module cards).
//
// Per CLAUDE.md ground rule 5, selecting/bypassing here must never be able
// to change what audio does *unless* a later milestone's module actually
// reads its xOn parameter in processBlock - for M2 these bypass toggles only
// drive the chain-strip's own visual state and the saved APVTS parameter.
class ChainStrip final : public juce::Component
{
public:
    explicit ChainStrip (juce::AudioProcessorValueTreeState& apvts);

    // Called whenever the user clicks a (non-power-icon) part of a tab.
    std::function<void (Params::ModuleSlot)> onModuleSelected;

    void setSelectedModule (Params::ModuleSlot slot);
    Params::ModuleSlot getSelectedModule() const { return selected; }

    // Studio: show the second line on every tab, with the given texts.
    void setShowSummaries (bool shouldShow);
    bool isShowingSummaries() const noexcept { return showSummaries; }
    void setSummary (Params::ModuleSlot slot, const juce::String& text);
    juce::String getSummary (Params::ModuleSlot slot) const;

    void resized() override;
    void paint (juce::Graphics&) override;

    // M12b: the tabs are grouped (Clean, Tune, Shape, Color, Space), with a
    // caption over each group. The signal order never changes.
    struct Group { const char* name; Params::ModuleSlot first; int count; };
    static const std::array<Group, 5>& groups();
    static int groupIndexFor (Params::ModuleSlot);
    static constexpr int captionHeight = 15;

private:
    class Tab final : public juce::Component
    {
    public:
        Tab (Params::ModuleSlot slotIn, juce::AudioProcessorValueTreeState& apvts, ChainStrip& ownerIn);

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseUp (const juce::MouseEvent&) override;
        void setSelected (bool shouldBeSelected);
        void lookAndFeelChanged() override;

        Params::ModuleSlot slot;
        juce::Label summary;

    private:
        ChainStrip& owner;
        bool isSelected = false;
        juce::ToggleButton powerButton { "" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttachment;
        juce::TextButton selectButton;
    };

    Params::ModuleSlot selected = Params::ModuleSlot::Pitch;
    bool showSummaries = false;
    std::array<std::unique_ptr<Tab>, Params::numModuleSlots> tabs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChainStrip)
};

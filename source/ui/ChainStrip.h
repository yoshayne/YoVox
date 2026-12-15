#pragma once

#include <array>
#include <functional>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../Parameters.h"

// The chain strip (SPEC_UI.md Section 4): one component shared by Quick and
// Studio mode (SPEC_UI.md Section 2.3). Six tabs, one per module in
// CLAUDE.md Section 1's signal order. Clicking a tab selects that module;
// the power icon on the tab toggles its bypass (SPEC_UI.md Section 4).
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

    void resized() override;

private:
    class Tab final : public juce::Component
    {
    public:
        Tab (Params::ModuleSlot slotIn, juce::AudioProcessorValueTreeState& apvts, ChainStrip& ownerIn);

        void paint (juce::Graphics&) override;
        void resized() override;
        void setSelected (bool shouldBeSelected);

        Params::ModuleSlot slot;

    private:
        ChainStrip& owner;
        bool isSelected = false;
        juce::ToggleButton powerButton { "" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttachment;
        juce::TextButton selectButton;
    };

    Params::ModuleSlot selected = Params::ModuleSlot::Pitch;
    std::array<std::unique_ptr<Tab>, Params::numModuleSlots> tabs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChainStrip)
};

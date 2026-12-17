#pragma once

#include <array>
#include <functional>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"

// The Chain page (M12b, left rail): the whole signal chain at a glance, in
// its fixed v1 order - Input, the nine modules, Output - grouped like the
// Studio tabs (Clean, Tune, Shape, Color, Space). Each module card has its
// power button, its one-line summary and, where the engine publishes one,
// a live activity bar (gate, compression, de-essing, effect ducking).
// Clicking a card opens that module in Studio mode. Display and the
// modules' own On switches only: nothing here changes how audio is
// processed (CLAUDE.md ground rule 5).
class ChainView final : public juce::Component,
                        private juce::Timer
{
public:
    explicit ChainView (YoVoxAudioProcessor&);
    ~ChainView() override;

    // Called with the module whose card was clicked.
    std::function<void (Params::ModuleSlot)> onOpenModule;
    void openModule (Params::ModuleSlot slot) { if (onOpenModule) onOpenModule (slot); }

    void setSummary (Params::ModuleSlot, const juce::String&);
    juce::String getSummary (Params::ModuleSlot slot) const { return summaries[(size_t) slot]; }
    juce::Rectangle<int> getCardBounds (Params::ModuleSlot slot) const { return cards[(size_t) slot]; }

    // The live reduction a card's activity bar shows, in dB (0 when idle).
    float getActivityDb (Params::ModuleSlot slot) const { return activityDb[(size_t) slot]; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    bool isOn (Params::ModuleSlot) const;

    YoVoxAudioProcessor& processor;
    std::array<juce::ToggleButton, Params::numModuleSlots> power;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, Params::numModuleSlots> powerAttachments;
    std::array<juce::String, Params::numModuleSlots> summaries;
    std::array<juce::Rectangle<int>, Params::numModuleSlots> cards;
    std::array<float, Params::numModuleSlots> activityDb {};
    juce::Rectangle<int> inputCard, outputCard;
    float inputPeakDb = -100.0f, outputPeakDb = -100.0f, limiterDb = 0.0f;
    int hovered = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChainView)
};

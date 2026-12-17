#pragma once

#include <array>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"

// Studio Pitch's main view (SPEC_UI.md 3 and 7, Shayne's direction of
// 2026-12-15; M12b piano-roll styling): a watch-only scrolling note view. A piano keyboard runs down
// the left edge with one horizontal lane per note; lanes allowed by the
// active key/scale/mask are highlighted. The last few seconds scroll past
// right-to-left as a subdued Original (sung) pitch line, a bright Corrected
// pitch line, and Target note bars. Unvoiced stretches show no pitch.
//
// Fed only by the engine's published pitch frames (lock-free FIFO, drained
// on a timer); never simulated, never blocks audio (CLAUDE.md ground rule 6).
// Not editable - note editing is v1.1 (CLAUDE.md 5). Original layout.
class PitchNoteView final : public juce::Component,
                             private juce::Timer
{
public:
    explicit PitchNoteView (YoVoxAudioProcessor& processor);
    ~PitchNoteView() override;

    void paint (juce::Graphics&) override;

    // Drains the engine's frames into the history (the timer calls this;
    // public so the offline snapshot test can drive it without a message loop).
    void pollEngine();

private:
    void timerCallback() override { pollEngine(); repaint(); }
    void updateAllowedNotes();

    YoVoxAudioProcessor& processorRef;

    // 6 seconds of frames at one frame per ~5 ms.
    static constexpr int historyFrames = 1200;
    std::vector<PitchCorrector::PitchFrame> history;
    int historyWrite = 0;
    std::array<PitchCorrector::PitchFrame, 512> incoming {};

    std::array<bool, 12> allowed {};
    float viewCentreMidi = 60.0f; // eases towards where the singing is
    bool hasCentre = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchNoteView)
};

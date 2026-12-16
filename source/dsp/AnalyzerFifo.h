#pragma once

#include <array>
#include <atomic>

#include <juce_core/juce_core.h>

// One-way, lock-free sample queue from the audio thread to the UI
// (SPEC_DSP.md 6.4 and Section 7). The audio thread pushes mono samples;
// the editor's timer pops them and runs the FFT on the message thread.
// If the UI falls behind (or is closed), new samples are simply dropped -
// the audio thread never waits.
class AnalyzerFifo
{
public:
    static constexpr int capacity = 16384;

    // Audio thread only.
    void push (const float* samples, int numSamples) noexcept
    {
        if (! enabled.load (std::memory_order_relaxed))
            return;

        const auto scope = fifo.write (juce::jmin (numSamples, fifo.getFreeSpace()));

        if (scope.blockSize1 > 0)
            std::copy (samples, samples + scope.blockSize1, buffer.begin() + scope.startIndex1);

        if (scope.blockSize2 > 0)
            std::copy (samples + scope.blockSize1, samples + scope.blockSize1 + scope.blockSize2,
                       buffer.begin() + scope.startIndex2);
    }

    // Message thread only. Returns how many samples were copied.
    int pop (float* destination, int maxSamples) noexcept
    {
        const auto scope = fifo.read (juce::jmin (maxSamples, fifo.getNumReady()));

        if (scope.blockSize1 > 0)
            std::copy (buffer.begin() + scope.startIndex1, buffer.begin() + scope.startIndex1 + scope.blockSize1, destination);

        if (scope.blockSize2 > 0)
            std::copy (buffer.begin() + scope.startIndex2, buffer.begin() + scope.startIndex2 + scope.blockSize2,
                       destination + scope.blockSize1);

        return scope.blockSize1 + scope.blockSize2;
    }

    // The editor switches the feed on while an analyzer is on screen, so a
    // closed editor costs the audio thread nothing.
    void setEnabled (bool shouldBeEnabled) noexcept { enabled.store (shouldBeEnabled, std::memory_order_relaxed); }
    bool isEnabled() const noexcept { return enabled.load (std::memory_order_relaxed); }

private:
    juce::AbstractFifo fifo { capacity };
    std::array<float, capacity> buffer {};
    std::atomic<bool> enabled { false };
};

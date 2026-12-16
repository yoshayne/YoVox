#pragma once

#include <array>
#include <vector>

#include <juce_core/juce_core.h>

// A whole-sample delay for up to two channels, sized once in prepare()
// (no allocation afterwards, SPEC_DSP.md Section 7). It is how a stage that
// adds latency stays delay-matched: when the stage is off (or a dry copy
// has to line up with it), the audio goes through this delay instead, so
// the timing never changes (CLAUDE.md ground rule 3). A delay is a plain
// copy of the input, so the delayed audio is bit-exact.
class FixedDelay
{
public:
    void prepare (int maxDelaySamples)
    {
        capacity = juce::jmax (1, maxDelaySamples + 1);

        for (auto& b : buffers)
            b.assign ((size_t) capacity, 0.0f);

        writePos = 0;
    }

    void reset()
    {
        for (auto& b : buffers)
            std::fill (b.begin(), b.end(), 0.0f);

        writePos = 0;
    }

    int getMaxDelay() const noexcept { return capacity - 1; }

    // Delays each channel by delaySamples (0..getMaxDelay()), reading from
    // input and writing to output (they may be the same buffer).
    void process (const float* const* input, float* const* output, int numChannels, int numSamples, int delaySamples) noexcept
    {
        delaySamples = juce::jlimit (0, capacity - 1, delaySamples);
        numChannels = juce::jmin (numChannels, 2);

        for (int i = 0; i < numSamples; ++i)
        {
            const int readPos = (writePos - delaySamples + capacity) % capacity;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto& b = buffers[(size_t) ch];
                b[(size_t) writePos] = input[ch][i];
                output[ch][i] = b[(size_t) readPos];
            }

            writePos = (writePos + 1) % capacity;
        }
    }

private:
    std::array<std::vector<float>, 2> buffers;
    int capacity = 1;
    int writePos = 0;
};

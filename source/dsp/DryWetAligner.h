#pragma once

#include <vector>

#include <juce_core/juce_core.h>

// A small, fixed-capacity, multi-channel delay line (SPEC_DSP.md's
// "latency-aligned dry input"): write one sample per channel per audio
// sample, read it back out delayed by any number of samples up to the
// capacity given to prepare(). No allocation after prepare() (SPEC_DSP.md
// Section 7). Used both for the global Mix control's dry tap and, inside
// PitchCorrector, for its own voiced/unvoiced pass-through tap - both delay
// the same signal by the same fixed amount, so they stay aligned by
// construction without sharing a single instance.
class DryWetAligner
{
public:
    void prepare (int numChannelsToUse, int maxDelaySamples)
    {
        capacity = juce::jmax (1, maxDelaySamples + 1);
        buffers.assign (static_cast<size_t> (numChannelsToUse), std::vector<float> (static_cast<size_t> (capacity), 0.0f));
        writePos = 0;
    }

    void writeSample (int channel, float sample)
    {
        buffers[static_cast<size_t> (channel)][static_cast<size_t> (writePos)] = sample;
    }

    // delaySamples == 0 returns the sample just written this step via writeSample().
    float readDelayed (int channel, int delaySamples) const
    {
        const int idx = ((writePos - delaySamples) % capacity + capacity) % capacity;
        return buffers[static_cast<size_t> (channel)][static_cast<size_t> (idx)];
    }

    // Call once per sample, after writeSample() has been called for every channel.
    void advance()
    {
        writePos = (writePos + 1) % capacity;
    }

    int getCapacity() const noexcept { return capacity; }

private:
    std::vector<std::vector<float>> buffers;
    int writePos = 0;
    int capacity = 1;
};

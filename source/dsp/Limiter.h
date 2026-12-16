#pragma once

#include <array>
#include <atomic>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "../Parameters.h"
#include "FixedDelay.h"

// Output safety limiter (SPEC_DSP.md 6.9): a brickwall peak limiter with a
// 1 ms lookahead, so the output never goes above the ceiling
// (Params::limiterCeilingDb).
//
// For each sample, the gain needed to keep it under the ceiling is worked
// out. The audio is delayed by the lookahead L. The needed gain goes
// through a minimum over the last L + 1 samples, then a release (rises back
// over 50 ms, falls at once), then an L-sample moving average. Each value
// in that average is at most the gain the delayed sample needs, so the
// smooth gain is always low enough when the peak comes out, with no hard
// edges (no distortion clicks). A final clamp to the ceiling catches
// rounding.
//
// The lookahead is part of the constant latency: with the limiter off, the
// audio still goes through the same delay (bit-exact copy), and with
// nothing over the ceiling the gain is exactly 1.0, so quiet material is
// untouched. Turning it on or off fades over 20 ms.
class Limiter
{
public:
    void prepare (double sampleRate);
    void reset();
    void setEnabled (bool shouldBeOn) noexcept { wantOn = shouldBeOn; }

    int getLatencySamples() const noexcept { return lookahead; }

    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // UI data (lock-free): gain reduction in dB (>= 0) for the last block.
    float getGainReductionDb() const noexcept { return publishedReductionDb.load (std::memory_order_relaxed); }

private:
    double sampleRate = 48000.0;
    int lookahead = 48;
    float ceiling = 1.0f;
    double releaseCoeff = 0.0;
    bool wantOn = true;

    FixedDelay audioDelay;

    // Sliding minimum over the last window samples (monotonic queue).
    std::vector<float> minValues;
    std::vector<int> minIndices;
    int minHead = 0, minTail = 0, minCapacity = 1;
    int sampleIndex = 0;
    int window = 49;

    // Moving average over the last lookahead samples.
    std::vector<float> averageRing;
    int averagePos = 0;
    double averageSum = 0.0;
    int belowOneCount = 0; // how many values in the average are below 1.0

    // Double precision: in float, the last step of the release back to 1.0
    // rounds to nothing and the gain stalls just below unity.
    double released = 1.0;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount;

    std::atomic<float> publishedReductionDb { 0.0f };
};

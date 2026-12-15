#pragma once

#include <array>
#include <atomic>
#include <vector>

#include <juce_core/juce_core.h>

#include "AnalysisFilter.h"

// Monophonic fundamental-frequency detector (SPEC_DSP.md Section 6.1): the
// YIN method (de Cheveigné & Kawahara, 2002). M3 scope - detection and
// voicing only, no correction. Runs entirely on the audio thread; publishes
// its results through atomics so the message thread can read them for
// display without locks (SPEC_DSP.md Section 7's real-time rules).
//
// All buffers are sized once in prepare() and never resized afterwards, so
// processBlock() never allocates, regardless of the host's block size.
class PitchDetector
{
public:
    PitchDetector() = default;

    struct Snapshot
    {
        float f0Hz = 0.0f;
        float confidence = 0.0f;
        bool voiced = false;
        juce::int64 analysisSamplePosition = 0;
    };

    void prepare (double sampleRate, int expectedBlockSize);

    // Reads a mono sum of channelData (SPEC_DSP.md 6.1) sample by sample and
    // runs one YIN analysis every hop's worth of new samples. voiceRangeMinHz/
    // MaxHz bound the search range (SPEC_DSP.md 6.1's voiceRange) and are
    // read by the caller from a parameter once per block - this function
    // takes them as plain arguments rather than reading a parameter itself,
    // so it stays independent of APVTS and easy to unit test.
    void processBlock (const float* const* channelData, int numChannels, int numSamples,
                        float voiceRangeMinHz, float voiceRangeMaxHz);

    Snapshot getSnapshot() const noexcept;

private:
    void runAnalysis (float voiceRangeMinHz, float voiceRangeMaxHz);

    double sampleRate = 48000.0;
    int frameSize = 2048;   // window length fed to YIN; scales with sample rate
    int hopSize = 256;      // samples between analyses; scales with sample rate
    int maxTau = 1023;      // frameSize / 2 - 1

    // Absolute threshold YIN uses to accept the first dip as the period
    // (SPEC_DSP.md 6.1's "about 0.10-0.15").
    static constexpr float absoluteThreshold = 0.12f;

    // Voicing hysteresis thresholds on confidence (1 - CMND at the chosen
    // lag). Higher bar to *become* voiced than to *stay* voiced, so a
    // borderline signal doesn't flicker (SPEC_DSP.md 6.1).
    static constexpr float voicedOnConfidence  = 0.85f;
    static constexpr float voicedOffConfidence = 0.70f;

    // Low-passed copy of the input is what YIN analyses (see AnalysisFilter).
    AnalysisFilter analysisFilter;

    // Circular input buffer, read out into frameBuffer for analysis.
    std::vector<float> ringBuffer;
    int writePos = 0;
    int samplesSinceLastHop = 0;
    juce::int64 totalSamplesSeen = 0;

    // Scratch space for one analysis pass, preallocated in prepare().
    std::vector<float> frameBuffer;
    std::vector<float> cmnd; // cumulative mean normalised difference, index 0..maxTau

    bool wasVoiced = false;

    // Short history of recent voiced f0 estimates, for the median filter and
    // octave-jump rejection (SPEC_DSP.md 6.1).
    static constexpr int historySize = 5;
    std::array<float, historySize> f0History {};
    int historyCount = 0;
    int historyWritePos = 0;

    std::atomic<float> publishedF0Hz { 0.0f };
    std::atomic<float> publishedConfidence { 0.0f };
    std::atomic<bool> publishedVoiced { false };
    std::atomic<juce::int64> publishedAnalysisSamplePosition { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchDetector)
};

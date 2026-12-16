#pragma once

#include <array>
#include <atomic>

#include <juce_audio_basics/juce_audio_basics.h>

#include "ToneEQ.h"

// Vocal compressor (SPEC_DSP.md 6.5). Feed-forward, log-domain design
// following Giannoulis, Massberg & Reiss, "Digital Dynamic Range Compressor
// Design - A Tutorial and Analysis" (JAES, 2012):
//
//   sidechain high-pass -> level detector (peak/RMS blend, stereo-linked)
//   -> soft-knee gain computer (dB) -> attack/release smoothing of the
//   gain reduction -> makeup -> parallel mix.
//
// Auto release is dual-stage: while the reduction is deeper than its own
// long-term average (a transient), it recovers with a fast time constant;
// at or below the average (steady compression) it recovers slowly, which
// avoids pumping on sustained notes.
//
// No lookahead in v1 M6 (decision in docs/DSP_NOTES.md), so it adds no
// latency. Turning the module off fades it out over 20 ms and then skips it
// entirely, so off is bit-exact. With ratio 1:1 and no makeup (Quick
// Intensity 0%) the gain is exactly 1.0.
class Compressor
{
public:
    struct Settings
    {
        bool on = true;
        float thresholdDb = Params::compThreshDefaultDb;
        float ratio = Params::compRatioDefault;          // effective ratio, after Quick Intensity
        float attackMs = Params::compAttackDefaultMs;
        float releaseMs = Params::compReleaseDefaultMs;
        bool autoRelease = false;
        float kneeDb = Params::compKneeDefaultDb;
        float makeupDb = Params::compMakeupDefaultDb;    // effective makeup, after Quick Intensity
        float mix = 1.0f;                                // 0..1
        float sidechainHpHz = 80.0f;
    };

    // Static curve (dB in -> dB out), shared with the Studio graph.
    static float gainComputerDb (float inputDb, float thresholdDb, float ratio, float kneeDb) noexcept;

    // Peak/RMS blend used by the detector: 0 = RMS only, 1 = peak only.
    static constexpr float peakWeight = 0.5f;

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // UI data, written by the audio thread once per block (lock-free).
    float getGainReductionDb() const noexcept { return publishedReductionDb.load (std::memory_order_relaxed); }
    float getInputLevelDb() const noexcept { return publishedInputDb.load (std::memory_order_relaxed); }

private:
    static constexpr int maxChannels = 2;

    void updateSidechainFilter() noexcept;

    double sampleRate = 48000.0;
    Settings target;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> thresholdDb, ratio, kneeDb, makeupDb, mix, amount;

    ToneEQ::Coefficients sidechainCoefficients;
    float sidechainHpHzInUse = -1.0f;
    std::array<double, maxChannels * 2> sidechainState {};

    float peakEnvelope = 0.0f;
    float meanSquare = 0.0f;
    float smoothedReductionDb = 0.0f;   // >= 0
    float averageReductionDb = 0.0f;    // long-term average, for auto release

    float peakReleaseCoeff = 0.0f, rmsCoeff = 0.0f, averageCoeff = 0.0f;
    float fastAutoReleaseCoeff = 0.0f, slowAutoReleaseCoeff = 0.0f;

    bool active = false;

    std::atomic<float> publishedReductionDb { 0.0f };
    std::atomic<float> publishedInputDb { -100.0f };
};

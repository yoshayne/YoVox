#pragma once

#include <array>
#include <atomic>

#include <juce_audio_basics/juce_audio_basics.h>

#include "ToneEQ.h"

// De-esser (SPEC_DSP.md 6.6).
//
// Detector: a 4th-order band-pass (two cascaded RBJ band-pass sections)
// centred on dsFreq, stereo-linked. Above dsThresh the reduction rises at a
// fixed 4:1 with a 6 dB soft knee, and is capped at the effective range
// (dsRange x Quick Intensity, never more than 12 dB) so it can't lisp.
//
// Split mode only turns down the sibilant band: out = x - (1 - g) * bp(x),
// where bp is a 2nd-order RBJ band-pass with 0 dB peak gain. Because
// 1 - bp(x) is exactly the matching notch, this behaves like a dynamic bell
// cut whose depth is g at dsFreq and which never boosts anything.
// Wideband mode turns the whole signal down: out = x * g.
//
// Zero reduction leaves the samples untouched (Quick Intensity 0% and
// module off are bit-exact).
class DeEsser
{
public:
    struct Settings
    {
        bool on = true;
        float thresholdDb = Params::dsThreshDefaultDb;
        float frequencyHz = Params::dsFreqDefaultHz;
        float rangeDb = Params::dsRangeDefaultDb; // effective range, after Quick Intensity
        Params::DeEssMode mode = Params::DeEssMode::Split;
    };

    static constexpr float ratio = 4.0f;
    static constexpr float kneeDb = 6.0f;
    static constexpr float detectorQ = 1.0f;
    static constexpr float splitBandQ = 1.4f;

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // UI data, written by the audio thread once per block (lock-free).
    float getReductionDb() const noexcept { return publishedReductionDb.load (std::memory_order_relaxed); }
    float getDetectorLevelDb() const noexcept { return publishedDetectorDb.load (std::memory_order_relaxed); }

    // Band-pass with 0 dB peak gain (RBJ "constant 0 dB peak gain" form).
    static ToneEQ::Coefficients designBandPass (double sampleRate, double frequencyHz, double q);

private:
    static constexpr int maxChannels = 2;
    static constexpr int coefficientInterval = 32;

    struct State { double z1 = 0.0, z2 = 0.0; };

    static inline double run (const ToneEQ::Coefficients& c, State& s, double x) noexcept
    {
        const double y = c.b0 * x + s.z1;
        s.z1 = c.b1 * x - c.a1 * y + s.z2;
        s.z2 = c.b2 * x - c.a2 * y;
        return y;
    }

    void updateCoefficients() noexcept;

    double sampleRate = 48000.0;
    Settings target;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> frequency;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> thresholdDb, rangeDb, splitAmount, amount;

    ToneEQ::Coefficients detectorCoefficients, splitCoefficients;
    float coefficientFrequencyHz = 0.0f;
    std::array<std::array<State, 2>, maxChannels> detectorState {};
    std::array<State, maxChannels> splitState {};

    float envelope = 0.0f;
    float smoothedReductionDb = 0.0f;
    float envelopeReleaseCoeff = 0.0f, attackCoeff = 0.0f, releaseCoeff = 0.0f;
    bool active = false;

    std::atomic<float> publishedReductionDb { 0.0f };
    std::atomic<float> publishedDetectorDb { -100.0f };
};

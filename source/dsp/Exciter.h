#pragma once

#include <array>
#include <memory>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "../Parameters.h"
#include "ToneEQ.h"

// Exciter (part of the Saturate stage; Shayne's decision 2026-12-16: its own
// Excite knob, not a saturation type). It adds new harmonics to the top of
// the voice, and only new harmonics:
//
//   1. A high-pass at Params::satExciterHz picks out the top band of the
//      voice as it was BEFORE the saturator.
//   2. At 4x the sample rate (the same oversampling as the saturator, so the
//      same whole-sample latency), the band goes through an even curve,
//      b * tanh(g * b). An even curve makes only even harmonics (2nd, 4th,
//      ...) and a DC offset: it contains none of the original band, so
//      adding it never cancels or thins out the voice.
//   3. A second high-pass removes the DC and anything low the curve made.
//   4. The result is added onto the Saturate output.
//
// Excite sets both how hard the band is driven and how much is added. At 0
// (or with Saturate off) nothing is added at all, so the output is exactly
// what the saturator made (bit-exact). The amount glides over 30 ms.
class Exciter
{
public:
    struct Settings
    {
        bool on = true;
        float amount = Params::satExciteDefault; // 0..100
    };

    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }

    // Equal to the saturator's latency (same oversampling filters).
    int getLatencySamples() const noexcept { return latencySamples; }

    // input: the signal going INTO the saturator (undelayed).
    // output: the saturator's output (delayed by the same latency); the
    // new harmonics are added to it in place.
    void process (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept;

    bool isActive() const noexcept { return active; }

private:
    static constexpr int maxChannels = 2;

    void processPart (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept;

    struct Biquad
    {
        ToneEQ::Coefficients c;
        std::array<std::array<double, 2>, maxChannels> z {};

        float run (int ch, float input) noexcept
        {
            auto& s = z[(size_t) ch];
            const double x = input;
            const double y = c.b0 * x + s[0];
            s[0] = c.b1 * x - c.a1 * y + s[1];
            s[1] = c.b2 * x - c.a2 * y;
            return (float) y;
        }

        void clear() noexcept { z = {}; }
    };

    double sampleRate = 48000.0;
    int maxBlock = 256;
    Settings target;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    int latencySamples = 0;

    juce::AudioBuffer<float> bandBuffer;
    std::vector<float> driveGain, addLevel;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount;

    Biquad bandIn, bandOut;
    bool active = false;
    int warmUpSamples = 0;
};

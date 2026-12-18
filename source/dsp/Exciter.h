#pragma once

#include <array>
#include <memory>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "../Parameters.h"
#include "ToneEQ.h"

// Exciter (part of the Saturate stage; Shayne's decision 2026-12-16: its own
// Excite knob, not a saturation type). Rebuilt after M12c (Shayne,
// 2026-12-18): the first version used a fixed even curve, so it only woke up
// on loud peaks and did almost nothing on a real vocal at moderate settings.
// The new one adds sparkle in the same proportion on quiet and loud words,
// and only new overtones:
//
//   1. The focus band: a high-pass at Params::satExciterHz and a low-pass at
//      Params::satExciterTopHz pick out the presence/air part of the voice,
//      as it was BEFORE the saturator.
//   2. At 4x the sample rate (the same oversampling as the saturator, so the
//      same whole-sample latency) a level follower tracks the band's peak
//      level e: instant attack, Params::satExciteReleaseMs release, then
//      smoothed twice over 0.4 ms so it has no sharp corners (they would
//      make aliasing). The band x is divided by 1.25 e: u = x / (1.25 e)
//      stays near -0.8..+0.8 whatever the singing level (it is clamped at
//      +-1.5 only for a rare sudden onset).
//   3. Chebyshev polynomials of u make exact overtones of a tone in the
//      band, and none of the tone itself:
//          T2(u) = 2u^2 - 1        -> the 2nd overtone (an octave up: air)
//          T3(u) = 4u^3 - 3u       -> the 3rd overtone (presence, edge)
//      In the self-cancelling form used here the constants 1 and 3 become
//      the running mean m of u^2 (smoothed twice over 1.5 ms): 2(u^2 - m)
//      and u(4u^2 - 6m). For a tone of any amplitude r these give exactly
//      -r^2 cos(2t) and -r^3 sin(3t), so the band itself never leaks back
//      in even where the level estimate is a little off.
//      Multiplying back by e gives overtones that follow the band's level,
//      so their share stays the same on quiet and loud words. A floor knee,
//      e^2 / (e^2 + floor^2) with the floor at Params::satExciteFloorDb,
//      leaves very quiet hiss alone (singing well above it is unaffected).
//   4. A second high-pass at satExciterHz removes anything low; the result
//      is added onto the Saturate output.
//
// Excite sets the amount of the 2nd overtone and, from satExcite3rdFromPts
// up, fades in the 3rd. At 0 (or with Saturate off) nothing is added at all,
// so the output is exactly what the saturator made (bit-exact). The amount
// glides over 30 ms.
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
    // new overtones are added to it in place.
    void process (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept;

    bool isActive() const noexcept { return active; }

    // The overtone weights the engine uses at a given Excite (0..100).
    static float secondWeightFor (float amount) noexcept;
    static float thirdWeightFor (float amount) noexcept;

private:
    static constexpr int maxChannels = 2;

    // The band is divided by headroom * level, so u stays clear of the clamp
    // where the level follower runs a little low; the overtone weights are
    // scaled back up by headroom^2 and ^3 so the amounts are as if divided by
    // the level alone.
    static constexpr float headroom = 1.25f, headroom2 = headroom * headroom, headroom3 = headroom2 * headroom;

    void processPart (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept;
    void clearState() noexcept;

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

    // Per-channel follower state, at the 4x rate.
    struct Followers
    {
        float peak = 0.0f, level1 = 0.0f, level2 = 0.0f;   // band level
        float ms1 = 0.0f, ms2 = 0.0f;                      // running mean of u^2
    };

    double sampleRate = 48000.0;
    int maxBlock = 256;
    Settings target;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    int latencySamples = 0;

    juce::AudioBuffer<float> bandBuffer;
    std::vector<float> secondWeight, thirdWeight;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount;

    Biquad bandHighPass, bandLowPass, outHighPass;
    std::array<Followers, maxChannels> followers {};
    float releaseCoeff = 0.0f, levelCoeff = 0.0f, msCoeff = 0.0f;
    float floorLevel = 0.0f;

    bool active = false;
    int warmUpSamples = 0;
    int tailSamples = 0;   // how long to keep running after the amount reaches 0
};

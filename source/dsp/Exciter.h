#pragma once

#include <array>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "../Parameters.h"
#include "ToneEQ.h"

// Exciter (part of the Saturate stage; Shayne's decision 2026-12-16: its own
// Excite knob, not a saturation type).
//
// History: the first version (an even curve on the top band) only woke up on
// loud peaks; the second (exact 2nd/3rd overtones, 2026-12-18) sounded
// distorted. Shayne asked on 2026-12-19 for it to "enhance what bands 3 and 4
// do on the EQ" instead, so it is now a clean presence enhancer: it adds NO
// new harmonics at all.
//
//   1. Two band-passes (Params::satExciteQ wide) pick out the areas of EQ
//      band 3, High Mid (Params::satExciteLowHz), and band 4, Presence
//      (Params::satExciteHighHz), from the voice as it was BEFORE the
//      saturator, so the saturator's own overtones are never boosted.
//   2. Each area has its own level follower: a short one (5 ms attack, 80 ms
//      release) and a long-term average (rises over 0.4 s, falls over 4 s).
//      When the area gets louder than its average (a harsh, pushed word) its
//      boost eases off by (short / long)^-Params::satExciteEaseRatio, never
//      below Params::satExciteMinEase of the setting. It never turns up, so
//      quiet gaps and hiss get no more than a plain EQ boost would give.
//      The followers see the voice the saturator's delay early, so the boost
//      eases off just before a loud word, not after it.
//   3. Each area, delayed by the saturator's latency so it lines up with the
//      saturator output, is added back on, Params::satExciteBoostAt100 of
//      it at Excite 100. A band-pass added in parallel is exactly a peaking
//      bell, so the result can only add, never dip: a smooth plateau of about
//      +6 dB from 2 to 7 kHz at Excite 100 (about +3 dB at 50), +0.3 dB at
//      400 Hz, nothing below.
//
// Only gain and fixed filters, so there is no distortion and nothing to
// alias. At 0 (or with Saturate off) nothing is added at all, so the output
// is exactly what the saturator made (bit-exact). The amount glides over
// 30 ms.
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

    // Equal to the saturator's latency (its oversampling filters' delay).
    int getLatencySamples() const noexcept { return latencySamples; }

    // input: the signal going INTO the saturator (undelayed).
    // output: the saturator's output (delayed by the same latency); the
    // boost is added to it in place.
    void process (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept;

    bool isActive() const noexcept { return active; }

    // The added level the engine uses at a given Excite (0..100), before easing.
    static float boostFor (float amount) noexcept;

private:
    static constexpr int maxChannels = 2;
    static constexpr int numAreas = 2;

    void clearState() noexcept;

    struct Biquad
    {
        ToneEQ::Coefficients c;
        std::array<double, 2> z {};

        float run (float input) noexcept
        {
            const double x = input;
            const double y = c.b0 * x + z[0];
            z[0] = c.b1 * x - c.a1 * y + z[1];
            z[1] = c.b2 * x - c.a2 * y;
            return (float) y;
        }

        void clear() noexcept { z = {}; }
    };

    // One area (band 3's or band 4's) on one channel.
    struct Area
    {
        Biquad bandPass;
        float shortLevel = 0.0f, longLevel = 0.0f;   // mean squares
        std::vector<float> delay;                    // the band, delayed by the latency
        int writeIndex = 0;

        void clear() noexcept
        {
            bandPass.clear();
            shortLevel = longLevel = 0.0f;
            std::fill (delay.begin(), delay.end(), 0.0f);
            writeIndex = 0;
        }
    };

    static ToneEQ::Coefficients designBandPass (double sampleRate, double frequencyHz, double q);

    double sampleRate = 48000.0;
    Settings target;
    int latencySamples = 0;

    std::array<std::array<Area, numAreas>, maxChannels> areas;
    float shortAttack = 0.0f, shortRelease = 0.0f, longRise = 0.0f, longFall = 0.0f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount;

    bool active = false;
    int warmUpSamples = 0;
};

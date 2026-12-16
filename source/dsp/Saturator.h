#pragma once

#include <array>
#include <atomic>
#include <memory>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "../Parameters.h"
#include "FixedDelay.h"
#include "ToneEQ.h"

// Saturation (SPEC_DSP.md 6.7). The shaper runs at 4x the sample rate
// (juce::dsp::Oversampling, linear-phase half-band FIR filters, integer
// latency), so the new harmonics it makes don't fold back as aliasing.
//
//   Tape:      a smooth tanh curve, with a low-shelf pre-emphasis before it
//              and the matching de-emphasis after it (the lows saturate a
//              little harder), plus a gentle top-end roll-off.
//   Tube:      an asymmetric tanh curve (adds even harmonics), followed by
//              a DC blocker.
//   Soft Clip: a smooth polynomial curve that flattens out completely at
//              full level.
//
// Every curve is scaled to a slope of 1 for small signals, and an automatic
// gain keeps a -12 dBFS signal at about the same level at any drive, so the
// Drive knob changes colour rather than loudness. Tone is a high shelf on
// the saturated signal (50 = flat). Mix blends with the dry input, delayed
// by the oversampling latency so they line up exactly.
//
// The oversampling latency is always present: when the module is off, or
// Drive is 0, the audio goes through a plain delay of the same length, so
// bypassing never shifts timing (CLAUDE.md ground rule 3) and "off" is
// bit-exact (the input, delayed). On/off and type changes fade over 20 ms.
class Saturator
{
public:
    struct Settings
    {
        bool on = true;
        float drive = Params::satDriveDefault;   // 0..100, after the Clean/Hype macro
        Params::SatType type = Params::SatType::Tape;
        float tone = Params::satToneDefault;     // 0..100
        float mix = 1.0f;                        // 0..1
    };

    // The shaping curves, scaled to a small-signal slope of 1.
    static float shape (Params::SatType type, float x) noexcept;

    // maxBlockSize: the largest block process() will be given.
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }

    // The fixed latency this stage always adds (whole samples).
    int getLatencySamples() const noexcept { return latencySamples; }

    void process (float* const* channels, int numChannels, int numSamples) noexcept;

private:
    static constexpr int maxChannels = 2;
    static constexpr float referenceLevel = 0.25f; // -12 dBFS: kept at the same level at any drive
    static constexpr float tubeBias = 0.25f;
    static constexpr double tapeEmphasisHz = 250.0;
    static constexpr double tapeEmphasisDb = 6.0;
    static constexpr double tapeRollOffHz = 9000.0;
    static constexpr double tapeRollOffDb = -1.5;

    void processActive (float* const* channels, int numChannels, int numSamples) noexcept;
    void startType (Params::SatType type) noexcept;
    void updateToneFilter (float gainDb) noexcept;

    double sampleRate = 48000.0;
    int maxBlock = 256;
    Settings target;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    int latencySamples = 0;

    FixedDelay dryDelay;
    juce::AudioBuffer<float> dryBuffer, wetBuffer;
    std::vector<float> driveGain, outputGain, effectWeight;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> drive, mix, toneDb, amount;

    Params::SatType activeType = Params::SatType::Tape;
    bool active = false;
    bool switchingType = false;
    int warmUpSamples = 0;   // after a restart: wait until the oversampler's filters are full

    // Base-rate filters on the wet path.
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

    Biquad preEmphasis, deEmphasis, rollOff, toneShelf;
    float toneDbInUse = 0.0f;
    std::array<float, maxChannels> dcIn {}, dcOut {};
    float dcCoeff = 0.999f;
};

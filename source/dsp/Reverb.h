#pragma once

#include <array>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "../Parameters.h"
#include "ToneEQ.h"

// Vocal reverb (SPEC_DSP.md 6.8): an 8-line feedback delay network.
//
//   input (mono) -> pre-delay -> 4 series allpass diffusers
//   -> 8 delay lines, mixed through a normalised 8x8 Hadamard matrix
//      (orthogonal, so the mixing itself neither adds nor loses energy)
//   -> per line: a one-pole low-pass (Damping) and a gain set from the line
//      length so the tail falls 60 dB in the Decay time (Jot's method)
//   -> two different sign patterns of the 8 lines give left and right.
//
// Each line's read point drifts slowly (a few tenths of a millisecond,
// each line at its own rate), which keeps the tail from ringing metallic.
// Size scales all line lengths; Size, Decay and Pre-Delay changes glide, so
// moving them never clicks.
//
// Stability: every line gain is below 1 (Decay is at most 10 s), the
// damping filter never boosts and the matrix is orthogonal, so the loop
// gain is below 1 at every frequency and the tail always dies away, even at
// maximum Decay.
//
// Types (M11, SPEC_DSP.md 6.8.1): each type reshapes the same network: line
// lengths, decay, damping, diffusion and drift, plus an optional low and
// high cut on the output. Room is the original M7 reverb, bit-identical.
// Changing type fades the reverb out (30 ms), clears it, switches and fades
// back in, so it never clicks.
//
// Output is the reverb signal only (100% wet); the Space module mixes it.
class FdnReverb
{
public:
    struct Settings
    {
        float size = Params::revSizeDefault;           // 0..100
        float decaySeconds = Params::revDecayDefaultS; // after the Dry/Wet macro, clamped to the range
        float preDelayMs = Params::revPreDelayDefaultMs;
        float damp = Params::revDampDefault;           // 0..100
        Params::ReverbType type = Params::ReverbType::Room;
    };

    struct TypeProfile
    {
        float sizeMul = 1.0f;     // on top of the Size knob's scale
        float decayMul = 1.0f;    // on top of the Decay time
        float dampAdd = 0.0f;     // added to Damping (0..100)
        float diffusion = 0.6f;   // input allpass gain
        float modulationMs = 0.3f;
        float lowCutHz = 0.0f, highCutHz = 0.0f;   // 0 = none
        float brightDb = 0.0f;                      // output high shelf at 4 kHz (0 = none)
    };
    static TypeProfile profileFor (Params::ReverbType type) noexcept;

    static constexpr int numLines = 8;

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }

    // input: mono, numSamples long. Writes the wet stereo signal.
    void process (const float* input, float* outLeft, float* outRight, int numSamples) noexcept;

private:
    static float sizeScale (float size) noexcept { return 0.4f + 1.2f * juce::jlimit (0.0f, 100.0f, size) * 0.01f; }
    void updateLoopFilters() noexcept;
    void startType (Params::ReverbType type) noexcept;

    double sampleRate = 48000.0;
    Settings target;

    // Fractional-delay ring buffer with linear interpolation.
    struct Line
    {
        std::vector<float> buffer;
        int writePos = 0;

        void write (float x) noexcept
        {
            buffer[(size_t) writePos] = x;
            if (++writePos >= (int) buffer.size())
                writePos = 0;
        }

        // delay in samples, >= 1 (1 = the sample written last step).
        float read (float delay) const noexcept
        {
            const int size = (int) buffer.size();
            const int whole = (int) delay;
            const float frac = delay - (float) whole;
            int i0 = writePos - whole;
            if (i0 < 0) i0 += size;
            int i1 = i0 - 1;
            if (i1 < 0) i1 += size;
            return buffer[(size_t) i0] + frac * (buffer[(size_t) i1] - buffer[(size_t) i0]);
        }

        void clear() noexcept { std::fill (buffer.begin(), buffer.end(), 0.0f); writePos = 0; }
    };

    struct Allpass
    {
        std::vector<float> buffer;
        int pos = 0;

        float process (float x, float g) noexcept
        {
            const float delayed = buffer[(size_t) pos];
            const float v = x + g * delayed;
            buffer[(size_t) pos] = v;
            if (++pos >= (int) buffer.size())
                pos = 0;
            return delayed - g * v;
        }

        void clear() noexcept { std::fill (buffer.begin(), buffer.end(), 0.0f); pos = 0; }
    };

    Line preDelay;
    std::array<Allpass, 4> diffusers;
    std::array<Line, numLines> lines;
    std::array<float, numLines> baseLengths {};   // samples at size scale 1
    std::array<float, numLines> lineGain {};
    std::array<float, numLines> damping {};       // one-pole low-pass state
    std::array<float, numLines> lfoSin {}, lfoCos {}, lfoRotSin {}, lfoRotCos {};
    float modDepthSamples = 0.0f;
    float dampCoeff = 0.0f;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> scale, preDelaySamples;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> decay;
    float dampInUse = -1.0f;
    int filterCounter = 0;

    // Types (M11).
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
    };
    Params::ReverbType activeType = Params::ReverbType::Room;
    TypeProfile profile;
    bool switchingType = false;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> typeFade;
    std::array<Biquad, 2> lowCut, highCut, bright;   // left, right
    float maxModulationSamples = 0.0f;
};

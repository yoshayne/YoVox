#include "Reverb.h"

#include <cmath>

namespace
{
    // Line lengths at Size 50 (scale 1.0), in ms: spread out and with no
    // simple ratios between them, so the echoes don't line up.
    constexpr std::array<float, FdnReverb::numLines> lineLengthsMs { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 73.1f };
    constexpr std::array<float, FdnReverb::numLines> lfoRatesHz { 0.11f, 0.17f, 0.23f, 0.29f, 0.37f, 0.41f, 0.53f, 0.61f };
    constexpr std::array<float, 4> diffuserMs { 4.77f, 3.59f, 12.73f, 9.31f };
    constexpr float diffuserGain = 0.6f;
    constexpr float modulationMs = 0.3f;
    constexpr float maxScale = 1.6f;
    constexpr float inputGain = 0.5f;
    constexpr float outputGain = 0.3f;
    constexpr int updateInterval = 16;

    // Output taps: two different sign patterns, so left and right differ.
    constexpr std::array<float, FdnReverb::numLines> leftTaps  {  1.0f, -1.0f,  1.0f, -1.0f,  1.0f, -1.0f,  1.0f, -1.0f };
    constexpr std::array<float, FdnReverb::numLines> rightTaps {  1.0f,  1.0f, -1.0f, -1.0f,  1.0f,  1.0f, -1.0f, -1.0f };

    // In-place normalised 8-point Hadamard transform (orthogonal).
    inline void hadamard8 (std::array<float, FdnReverb::numLines>& v) noexcept
    {
        for (int span = 1; span < FdnReverb::numLines; span *= 2)
            for (int i = 0; i < FdnReverb::numLines; i += 2 * span)
                for (int j = i; j < i + span; ++j)
                {
                    const float a = v[(size_t) j], b = v[(size_t) (j + span)];
                    v[(size_t) j] = a + b;
                    v[(size_t) (j + span)] = a - b;
                }

        constexpr float norm = 0.35355339059327373f; // 1 / sqrt (8)
        for (auto& x : v)
            x *= norm;
    }
}

void FdnReverb::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    const float samplesPerMs = (float) (sampleRate * 0.001);

    modDepthSamples = modulationMs * samplesPerMs;

    for (int i = 0; i < numLines; ++i)
    {
        baseLengths[(size_t) i] = lineLengthsMs[(size_t) i] * samplesPerMs;
        const auto size = (size_t) std::ceil (baseLengths[(size_t) i] * maxScale + 2.0f * modDepthSamples + 4.0f);
        lines[(size_t) i].buffer.assign (size, 0.0f);

        const float w = juce::MathConstants<float>::twoPi * lfoRatesHz[(size_t) i] / (float) sampleRate;
        lfoRotSin[(size_t) i] = std::sin (w);
        lfoRotCos[(size_t) i] = std::cos (w);
    }

    for (size_t i = 0; i < diffusers.size(); ++i)
        diffusers[i].buffer.assign ((size_t) juce::jmax (1, juce::roundToInt (diffuserMs[i] * samplesPerMs)), 0.0f);

    preDelay.buffer.assign ((size_t) std::ceil (Params::revPreDelayMaxMs * samplesPerMs + 4.0f), 0.0f);

    scale.reset (sampleRate, 0.3);
    preDelaySamples.reset (sampleRate, 0.2);
    decay.reset (sampleRate, 0.2);

    reset();
}

void FdnReverb::reset()
{
    for (auto& l : lines)
        l.clear();
    for (auto& d : diffusers)
        d.clear();
    preDelay.clear();

    damping = {};

    for (int i = 0; i < numLines; ++i)
    {
        // Spread the starting phases so the lines don't drift together.
        const float phase = juce::MathConstants<float>::twoPi * (float) i / (float) numLines;
        lfoSin[(size_t) i] = std::sin (phase);
        lfoCos[(size_t) i] = std::cos (phase);
    }

    scale.setCurrentAndTargetValue (sizeScale (target.size));
    preDelaySamples.setCurrentAndTargetValue (juce::jlimit (0.0f, Params::revPreDelayMaxMs, target.preDelayMs) * (float) (sampleRate * 0.001));
    decay.setCurrentAndTargetValue (juce::jlimit (Params::revDecayMinS, Params::revDecayMaxS, target.decaySeconds));
    dampInUse = -1.0f;
    filterCounter = 0;
    updateLoopFilters();
}

void FdnReverb::updateLoopFilters() noexcept
{
    const float sc = scale.getCurrentValue();
    const float t60 = decay.getCurrentValue();

    // Jot: a line of L samples needs gain 10^(-3 L / (T60 * fs)) for the
    // whole loop to fall 60 dB in T60 seconds.
    for (int i = 0; i < numLines; ++i)
        lineGain[(size_t) i] = std::pow (10.0f, -3.0f * baseLengths[(size_t) i] * sc / (t60 * (float) sampleRate));

    const float damp = juce::jlimit (0.0f, 100.0f, target.damp);
    if (! juce::exactlyEqual (damp, dampInUse))
    {
        dampInUse = damp;
        // Damping 0 = bright (20 kHz), 100 = dark (1.5 kHz), evenly per octave.
        const double cutoff = juce::jmin (20000.0 * std::pow (1500.0 / 20000.0, damp * 0.01), sampleRate * 0.45);
        dampCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * cutoff / sampleRate);
    }
}

void FdnReverb::process (const float* input, float* outLeft, float* outRight, int numSamples) noexcept
{
    scale.setTargetValue (sizeScale (target.size));
    preDelaySamples.setTargetValue (juce::jlimit (0.0f, Params::revPreDelayMaxMs, target.preDelayMs) * (float) (sampleRate * 0.001));
    decay.setTargetValue (juce::jlimit (Params::revDecayMinS, Params::revDecayMaxS, target.decaySeconds));

    std::array<float, numLines> v {};

    for (int n = 0; n < numSamples; ++n)
    {
        const float sc = scale.getNextValue();
        const float pd = preDelaySamples.getNextValue();
        decay.getNextValue();

        if (++filterCounter >= updateInterval)
        {
            filterCounter = 0;
            updateLoopFilters();

            // Keep the LFO phasors at unit length (rotation rounding drifts).
            for (int i = 0; i < numLines; ++i)
            {
                const float k = 1.5f - 0.5f * (lfoSin[(size_t) i] * lfoSin[(size_t) i] + lfoCos[(size_t) i] * lfoCos[(size_t) i]);
                lfoSin[(size_t) i] *= k;
                lfoCos[(size_t) i] *= k;
            }
        }

        preDelay.write (input[n]);
        float x = preDelay.read (juce::jmax (1.0f, pd));

        for (auto& d : diffusers)
            x = d.process (x, diffuserGain);

        float left = 0.0f, right = 0.0f;

        for (int i = 0; i < numLines; ++i)
        {
            const auto idx = (size_t) i;
            const float delay = baseLengths[idx] * sc + modDepthSamples * (1.0f + lfoSin[idx]);
            const float out = lines[idx].read (delay);

            left += leftTaps[idx] * out;
            right += rightTaps[idx] * out;

            damping[idx] = out + dampCoeff * (damping[idx] - out);
            v[idx] = damping[idx] * lineGain[idx];

            const float s = lfoSin[idx], c = lfoCos[idx];
            lfoSin[idx] = s * lfoRotCos[idx] + c * lfoRotSin[idx];
            lfoCos[idx] = c * lfoRotCos[idx] - s * lfoRotSin[idx];
        }

        hadamard8 (v);

        for (int i = 0; i < numLines; ++i)
            lines[(size_t) i].write (v[(size_t) i] + inputGain * leftTaps[(size_t) i] * x);

        outLeft[n] = outputGain * left;
        outRight[n] = outputGain * right;
    }
}

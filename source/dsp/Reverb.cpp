#include "Reverb.h"

#include <cmath>

namespace
{
    // Line lengths at Size 50 (scale 1.0), in ms: spread out and with no
    // simple ratios between them, so the echoes don't line up.
    constexpr std::array<float, FdnReverb::numLines> lineLengthsMs { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 73.1f };
    constexpr std::array<float, FdnReverb::numLines> lfoRatesHz { 0.11f, 0.17f, 0.23f, 0.29f, 0.37f, 0.41f, 0.53f, 0.61f };
    constexpr std::array<float, 4> diffuserMs { 4.77f, 3.59f, 12.73f, 9.31f };
    constexpr float maxScale = 1.6f;
    constexpr float maxSizeMul = 2.2f;          // the largest type (Massive)
    constexpr float maxModulationMs = 0.8f;
    constexpr float maxDecaySeconds = 30.0f;    // after a type's decay multiplier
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

FdnReverb::TypeProfile FdnReverb::profileFor (Params::ReverbType type) noexcept
{
    using T = Params::ReverbType;
    TypeProfile p;

    switch (type)
    {
        case T::Room:      break; // the original M7 reverb
        case T::LargeRoom: p.sizeMul = 1.35f; p.decayMul = 1.3f; p.diffusion = 0.65f; p.modulationMs = 0.35f; break;
        case T::Hall:      p.sizeMul = 1.8f;  p.decayMul = 1.8f; p.dampAdd = 5.0f;  p.diffusion = 0.7f; p.modulationMs = 0.5f; p.lowCutHz = 80.0f; break;
        case T::DarkHall:  p.sizeMul = 1.8f;  p.decayMul = 2.0f; p.dampAdd = 35.0f; p.diffusion = 0.7f; p.modulationMs = 0.5f; p.lowCutHz = 80.0f; p.highCutHz = 4500.0f; break;
        case T::Plate:     p.sizeMul = 0.7f;  p.decayMul = 1.4f; p.dampAdd = -45.0f; p.diffusion = 0.75f; p.modulationMs = 0.15f; p.lowCutHz = 180.0f; p.brightDb = 5.0f; break;
        case T::Digital:   p.sizeMul = 1.1f;  p.decayMul = 1.2f; p.dampAdd = -50.0f; p.diffusion = 0.5f; p.modulationMs = 0.0f; p.brightDb = 3.0f; break;
        case T::Ambience:  p.sizeMul = 0.45f; p.decayMul = 0.35f; p.dampAdd = 10.0f; p.diffusion = 0.7f; p.modulationMs = 0.2f; break;
        case T::Massive:   p.sizeMul = 2.2f;  p.decayMul = 2.5f; p.dampAdd = -5.0f; p.diffusion = 0.75f; p.modulationMs = 0.8f; p.lowCutHz = 60.0f; break;
    }

    return p;
}

void FdnReverb::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    const float samplesPerMs = (float) (sampleRate * 0.001);

    maxModulationSamples = maxModulationMs * samplesPerMs;

    for (int i = 0; i < numLines; ++i)
    {
        baseLengths[(size_t) i] = lineLengthsMs[(size_t) i] * samplesPerMs;
        const auto size = (size_t) std::ceil (baseLengths[(size_t) i] * maxScale * maxSizeMul + 2.0f * maxModulationSamples + 4.0f);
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
    typeFade.reset (sampleRate, 0.03);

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
    startType (target.type);
    switchingType = false;
    typeFade.setCurrentAndTargetValue (1.0f);

    for (int i = 0; i < numLines; ++i)
    {
        // Spread the starting phases so the lines don't drift together.
        const float phase = juce::MathConstants<float>::twoPi * (float) i / (float) numLines;
        lfoSin[(size_t) i] = std::sin (phase);
        lfoCos[(size_t) i] = std::cos (phase);
    }

    scale.setCurrentAndTargetValue (sizeScale (target.size) * profile.sizeMul);
    preDelaySamples.setCurrentAndTargetValue (juce::jlimit (0.0f, Params::revPreDelayMaxMs, target.preDelayMs) * (float) (sampleRate * 0.001));
    decay.setCurrentAndTargetValue (juce::jlimit (Params::revDecayMinS, Params::revDecayMaxS, target.decaySeconds));
    dampInUse = -1.0f;
    filterCounter = 0;
    updateLoopFilters();
}

void FdnReverb::startType (Params::ReverbType type) noexcept
{
    activeType = type;
    profile = profileFor (type);
    modDepthSamples = profile.modulationMs * (float) (sampleRate * 0.001);
    dampInUse = -1.0f;

    for (auto& f : lowCut)
    {
        f.c = profile.lowCutHz > 0.0f ? ToneEQ::designHighPass (sampleRate, profile.lowCutHz, ToneEQ::butterworth2Q) : ToneEQ::Coefficients {};
        f.z = {};
    }
    for (auto& f : bright)
    {
        f.c = profile.brightDb != 0.0f ? ToneEQ::designHighShelf (sampleRate, 4000.0, profile.brightDb, ToneEQ::butterworth2Q) : ToneEQ::Coefficients {};
        f.z = {};
    }
    for (auto& f : highCut)
    {
        f.c = profile.highCutHz > 0.0f ? ToneEQ::designLowPass (sampleRate, profile.highCutHz, ToneEQ::butterworth2Q) : ToneEQ::Coefficients {};
        f.z = {};
    }
}

void FdnReverb::updateLoopFilters() noexcept
{
    const float sc = scale.getCurrentValue();
    const float t60 = juce::jmin (maxDecaySeconds, decay.getCurrentValue() * profile.decayMul);

    // Jot: a line of L samples needs gain 10^(-3 L / (T60 * fs)) for the
    // whole loop to fall 60 dB in T60 seconds.
    for (int i = 0; i < numLines; ++i)
        lineGain[(size_t) i] = std::pow (10.0f, -3.0f * baseLengths[(size_t) i] * sc / (t60 * (float) sampleRate));

    const float damp = juce::jlimit (0.0f, 100.0f, target.damp + profile.dampAdd);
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
    // A type change fades out, clears the network, switches and fades in.
    if (target.type != activeType && ! switchingType)
    {
        switchingType = true;
        typeFade.setTargetValue (0.0f);
    }

    if (switchingType && ! typeFade.isSmoothing())
    {
        for (auto& l : lines)
            l.clear();
        for (auto& d : diffusers)
            d.clear();
        damping = {};
        startType (target.type);
        scale.setCurrentAndTargetValue (sizeScale (target.size) * profile.sizeMul);
        updateLoopFilters();
        switchingType = false;
        typeFade.setTargetValue (1.0f);
    }

    const bool cutLow = profile.lowCutHz > 0.0f, cutHigh = profile.highCutHz > 0.0f, brighten = profile.brightDb != 0.0f;
    const float diffusion = profile.diffusion;

    scale.setTargetValue (sizeScale (target.size) * profile.sizeMul);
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
            x = d.process (x, diffusion);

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

        float l = outputGain * left, r = outputGain * right;

        if (cutLow)  { l = lowCut[0].run (l);  r = lowCut[1].run (r); }
        if (cutHigh) { l = highCut[0].run (l); r = highCut[1].run (r); }
        if (brighten) { l = bright[0].run (l); r = bright[1].run (r); }

        if (typeFade.isSmoothing() || typeFade.getCurrentValue() < 1.0f)
        {
            const float f = typeFade.getNextValue();
            l *= f;
            r *= f;
        }

        outLeft[n] = l;
        outRight[n] = r;
    }
}

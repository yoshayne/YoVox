#include "Exciter.h"

#include <cmath>

float Exciter::secondWeightFor (float a) noexcept
{
    return Params::satExcite2ndAt100 * std::pow (juce::jlimit (0.0f, 100.0f, a) * 0.01f, Params::satExcite2ndCurve);
}

float Exciter::thirdWeightFor (float a) noexcept
{
    const float f = juce::jlimit (0.0f, 1.0f, (a - Params::satExcite3rdFromPts) / (100.0f - Params::satExcite3rdFromPts));
    return Params::satExcite3rdAt100 * f * f * (3.0f - 2.0f * f); // a smooth fade-in
}

void Exciter::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);

    // Exactly the saturator's oversampling set-up, so the latency matches.
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        (size_t) maxChannels, (size_t) Params::satOversamplingOrder,
        juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
        true,   // maximum filter quality
        true);  // whole-sample latency
    oversampler->initProcessing ((size_t) maxBlock);
    latencySamples = juce::roundToInt (oversampler->getLatencyInSamples());

    bandBuffer.setSize (maxChannels, maxBlock);
    secondWeight.assign ((size_t) maxBlock, 0.0f);
    thirdWeight.assign ((size_t) maxBlock, 0.0f);
    amount.reset (sampleRate, 0.03);

    // The low-pass corner is kept below the Nyquist frequency at low rates.
    const double topHz = juce::jmin ((double) Params::satExciterTopHz, 0.45 * sampleRate);
    bandHighPass.c = ToneEQ::designHighPass (sampleRate, Params::satExciterHz, ToneEQ::butterworth2Q);
    bandLowPass.c  = ToneEQ::designLowPass (sampleRate, topHz, ToneEQ::butterworth2Q);
    outHighPass.c  = ToneEQ::designHighPass (sampleRate, Params::satExciterHz, ToneEQ::butterworth2Q);

    const double oversampledRate = sampleRate * (double) (1 << Params::satOversamplingOrder);
    auto coeffFor = [oversampledRate] (double seconds) { return (float) std::exp (-1.0 / (seconds * oversampledRate)); };
    releaseCoeff = coeffFor (0.001 * Params::satExciteReleaseMs);
    levelCoeff   = coeffFor (0.0004);   // two stages of 0.4 ms
    msCoeff      = coeffFor (0.0015);   // two stages of 1.5 ms
    floorLevel   = juce::Decibels::decibelsToGain (Params::satExciteFloorDb);

    reset();
}

void Exciter::clearState() noexcept
{
    if (oversampler != nullptr)
        oversampler->reset();

    bandHighPass.clear();
    bandLowPass.clear();
    outHighPass.clear();
    followers = {};
}

void Exciter::reset()
{
    clearState();
    active = target.on && target.amount > 0.0f;
    amount.setCurrentAndTargetValue (active ? target.amount : 0.0f);
    warmUpSamples = 0;
}

void Exciter::process (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int count = juce::jmin (maxBlock, numSamples - start);
        const float* in[maxChannels] = { input[0] + start, numChannels > 1 ? input[1] + start : nullptr };
        float* out[maxChannels] = { output[0] + start, numChannels > 1 ? output[1] + start : nullptr };
        processPart (in, out, numChannels, count);
    }
}

void Exciter::processPart (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept
{
    const bool wanted = target.on && target.amount > 0.0f;

    if (! active && wanted)
    {
        // Start from clean filters, and add nothing until the oversampler's
        // filters have filled with real signal and the band filters and
        // level followers have settled (5 ms more): fading in over the
        // band's own start-up would excite it into a faint tick.
        active = true;
        clearState();
        amount.setCurrentAndTargetValue (0.0f);
        warmUpSamples = latencySamples + juce::roundToInt (0.005 * sampleRate);
    }

    if (! active)
        return; // nothing added: the output stays exactly as it was

    amount.setTargetValue (wanted ? juce::jlimit (0.0f, 100.0f, target.amount) : 0.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        float a = 0.0f;
        if (warmUpSamples > 0)
            --warmUpSamples;
        else
            a = amount.getNextValue();

        secondWeight[(size_t) i] = secondWeightFor (a);
        thirdWeight[(size_t) i]  = thirdWeightFor (a);
    }

    // 1. The focus band of the voice, before saturation.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* b = bandBuffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            b[i] = bandLowPass.run (ch, bandHighPass.run (ch, input[ch][i]));
    }

    // 2 and 3. Follow the band's level and make the overtones, at 4x.
    juce::dsp::AudioBlock<float> block (bandBuffer.getArrayOfWritePointers(), (size_t) numChannels, (size_t) numSamples);
    auto up = oversampler->processSamplesUp (block);
    const int factor = 1 << Params::satOversamplingOrder;

    for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
    {
        auto* data = up.getChannelPointer (ch);
        auto f = followers[ch];

        for (int j = 0; j < (int) up.getNumSamples(); ++j)
        {
            const float x = data[j];

            // Level: peak with instant attack, then smoothed twice so it has
            // no sharp corners (they would make aliasing).
            f.peak   = juce::jmax (std::abs (x), f.peak * releaseCoeff);
            f.level1 = f.peak   + levelCoeff * (f.level1 - f.peak);
            f.level2 = f.level1 + levelCoeff * (f.level2 - f.level1);
            const float e = f.level2;

            if (e <= 1.0e-12f)
            {
                f = {};                 // silence: no denormals
                data[j] = 0.0f;
                continue;
            }

            // u peaks near 1 / headroom, so it stays clear of the clamp on
            // steady sound (the clamp is only for a sudden onset).
            const float u = juce::jlimit (-1.5f, 1.5f, x / (headroom * e));
            const float u2 = u * u;
            f.ms1 = u2    + msCoeff * (f.ms1 - u2);
            f.ms2 = f.ms1 + msCoeff * (f.ms2 - f.ms1);
            const float ms = f.ms2;

            // Self-cancelling Chebyshev forms: with ms the mean of u^2, a
            // tone of any amplitude r gives exactly -r^2 cos(2t) and
            // -r^3 sin(3t): no DC and no copy of the tone itself.
            const float t2 = 2.0f * (u2 - ms);
            const float t3 = u * (4.0f * u2 - 6.0f * ms);
            const float follow = e * e * e / (e * e + floorLevel * floorLevel); // e, eased off below the floor
            const size_t base = (size_t) (j / factor);
            data[j] = follow * (secondWeight[base] * headroom2 * t2 + thirdWeight[base] * headroom3 * t3);
        }

        followers[ch] = f;
    }

    oversampler->processSamplesDown (block);

    // 4. Remove the slow part and anything low, then add onto the Saturate output.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto* h = bandBuffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            output[ch][i] += outHighPass.run (ch, h[i]);
    }

    // Once the amount has glided to 0, keep running until the oversampling
    // and output filters have played out what is still inside them, so the
    // last overtones fade instead of being cut off.
    if (! wanted && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f && warmUpSamples == 0)
    {
        tailSamples -= numSamples;
        if (tailSamples <= 0)
            active = false;
    }
    else
    {
        tailSamples = 2 * latencySamples + 256;
    }
}

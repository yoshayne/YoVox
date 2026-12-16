#include "Exciter.h"

#include <cmath>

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
    driveGain.assign ((size_t) maxBlock, 1.0f);
    addLevel.assign ((size_t) maxBlock, 0.0f);
    amount.reset (sampleRate, 0.03);

    bandIn.c  = ToneEQ::designHighPass (sampleRate, Params::satExciterHz, ToneEQ::butterworth2Q);
    bandOut.c = ToneEQ::designHighPass (sampleRate, Params::satExciterHz, ToneEQ::butterworth2Q);

    reset();
}

void Exciter::reset()
{
    if (oversampler != nullptr)
        oversampler->reset();

    bandIn.clear();
    bandOut.clear();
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
        // filters have filled with real signal.
        active = true;
        oversampler->reset();
        bandIn.clear();
        bandOut.clear();
        amount.setCurrentAndTargetValue (0.0f);
        warmUpSamples = latencySamples;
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

        const float driveDb = Params::satExciteDriveAt0Db
                              + (Params::satExciteDriveAt100Db - Params::satExciteDriveAt0Db) * a * 0.01f;
        driveGain[(size_t) i] = std::pow (10.0f, driveDb * 0.05f);
        addLevel[(size_t) i] = Params::satExciteLevelAt100 * a * 0.01f;
    }

    // 1. The top band of the voice, before saturation.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* b = bandBuffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            b[i] = bandIn.run (ch, input[ch][i]);
    }

    // 2. The even curve at 4x the sample rate.
    juce::dsp::AudioBlock<float> block (bandBuffer.getArrayOfWritePointers(), (size_t) numChannels, (size_t) numSamples);
    auto up = oversampler->processSamplesUp (block);
    const int factor = 1 << Params::satOversamplingOrder;

    for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
    {
        auto* data = up.getChannelPointer (ch);
        for (int j = 0; j < (int) up.getNumSamples(); ++j)
        {
            const float x = data[j];
            data[j] = x * std::tanh (driveGain[(size_t) (j / factor)] * x);
        }
    }

    oversampler->processSamplesDown (block);

    // 3 and 4. Clean up below the band, then add onto the Saturate output.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto* h = bandBuffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            output[ch][i] += addLevel[(size_t) i] * bandOut.run (ch, h[i]);
    }

    if (! wanted && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f && warmUpSamples == 0)
        active = false;
}

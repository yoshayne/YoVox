#include "Space.h"

#include <cmath>

namespace
{
    float timeCoefficient (double sampleRate, double seconds) noexcept
    {
        return (float) std::exp (-1.0 / (juce::jmax (1.0e-5, seconds) * sampleRate));
    }

    float gainToDb (float g) noexcept
    {
        return g > 1.0e-5f ? 20.0f * std::log10 (g) : -100.0f;
    }
}

void Space::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);

    reverb.prepare (sampleRate);
    delay.prepare (sampleRate);

    monoBuffer.setSize (1, maxBlock);
    reverbBuffer.setSize (2, maxBlock);
    delayBuffer.setSize (2, maxBlock);

    amount.reset (sampleRate, 0.02);
    reverbMix.reset (sampleRate, 0.03);
    delayMix.reset (sampleRate, 0.03);

    attackCoeff = timeCoefficient (sampleRate, Params::duckAttackMs * 0.001);
    gainSmoothCoeff = timeCoefficient (sampleRate, 0.010);

    reset();
}

void Space::reset()
{
    reverb.setSettings (target.reverb);
    delay.setSettings (target.delay);
    reverb.reset();
    delay.reset();

    envelope = 0.0f;
    presence = 0.0f;
    reverbDuckGain = delayDuckGain = 1.0f;

    active = target.on;
    amount.setCurrentAndTargetValue (active ? 1.0f : 0.0f);
    reverbMix.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, target.reverbMix));
    delayMix.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, target.delayMix));
    reverbRunning = target.reverbMix > 0.0f;
    delayRunning = target.delayMix > 0.0f;

    publishedReverbDuckDb.store (0.0f, std::memory_order_relaxed);
    publishedDelayDuckDb.store (0.0f, std::memory_order_relaxed);
    publishedPresence.store (0.0f, std::memory_order_relaxed);
}

void Space::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int count = juce::jmin (maxBlock, numSamples - start);
        float* part[maxChannels] = { channels[0] + start, numChannels > 1 ? channels[1] + start : nullptr };
        processChunk (part, numChannels, count);
    }
}

void Space::processChunk (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (! active && target.on)
    {
        // Start clean: no stale tail from before the stage was switched off.
        active = true;
        reverb.setSettings (target.reverb);
        delay.setSettings (target.delay);
        reverb.reset();
        delay.reset();
        envelope = presence = 0.0f;
        reverbDuckGain = delayDuckGain = 1.0f;
        amount.setCurrentAndTargetValue (0.0f);
        reverbMix.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, target.reverbMix));
        delayMix.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, target.delayMix));
        reverbRunning = target.reverbMix > 0.0f;
        delayRunning = target.delayMix > 0.0f;
    }

    if (! active)
    {
        publishedReverbDuckDb.store (0.0f, std::memory_order_relaxed);
        publishedDelayDuckDb.store (0.0f, std::memory_order_relaxed);
        publishedPresence.store (0.0f, std::memory_order_relaxed);
        return;
    }

    amount.setTargetValue (target.on ? 1.0f : 0.0f);
    reverbMix.setTargetValue (juce::jlimit (0.0f, 1.0f, target.reverbMix));
    delayMix.setTargetValue (juce::jlimit (0.0f, 1.0f, target.delayMix));
    reverb.setSettings (target.reverb);
    delay.setSettings (target.delay);

    // An effect turned up from 0 starts from a clean state; one that has
    // faded to 0 stops being computed.
    if (target.reverbMix > 0.0f && ! reverbRunning)
    {
        reverbRunning = true;
        reverb.reset();
    }
    else if (reverbRunning && target.reverbMix <= 0.0f && ! reverbMix.isSmoothing() && reverbMix.getCurrentValue() <= 0.0f)
    {
        reverbRunning = false;
    }

    if (target.delayMix > 0.0f && ! delayRunning)
    {
        delayRunning = true;
        delay.reset();
    }
    else if (delayRunning && target.delayMix <= 0.0f && ! delayMix.isSmoothing() && delayMix.getCurrentValue() <= 0.0f)
    {
        delayRunning = false;
    }

    auto* mono = monoBuffer.getWritePointer (0);
    for (int i = 0; i < numSamples; ++i)
        mono[i] = numChannels > 1 ? 0.5f * (channels[0][i] + channels[1][i]) : channels[0][i];

    auto* revL = reverbBuffer.getWritePointer (0);
    auto* revR = reverbBuffer.getWritePointer (1);
    if (reverbRunning)
        reverb.process (mono, revL, revR, numSamples);

    float* dly[maxChannels] = { delayBuffer.getWritePointer (0), delayBuffer.getWritePointer (1) };
    if (delayRunning)
        delay.process (channels, dly, numChannels, numSamples);

    const float releaseCoeff = timeCoefficient (sampleRate, juce::jlimit (Params::duckReleaseMinMs, Params::duckReleaseMaxMs,
                                                                          target.duckReleaseMs) * 0.001);
    const float reverbDuck = juce::jlimit (0.0f, 1.0f, target.reverbDuck);
    const float delayDuck = juce::jlimit (0.0f, 1.0f, target.delayDuck);

    float minReverbGain = 1.0f, minDelayGain = 1.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        // Ducking detector: the vocal's level, with a fast attack and the
        // user's release, turned into a 0..1 "vocal present" amount.
        float level = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            level = juce::jmax (level, std::abs (channels[ch][i]));

        const float coeff = level > envelope ? attackCoeff : releaseCoeff;
        envelope = level + coeff * (envelope - level);
        presence = presenceForLevelDb (gainToDb (envelope));

        const float wantedReverbGain = 1.0f - reverbDuck * presence;
        const float wantedDelayGain = 1.0f - delayDuck * presence;
        reverbDuckGain = wantedReverbGain + gainSmoothCoeff * (reverbDuckGain - wantedReverbGain);
        delayDuckGain = wantedDelayGain + gainSmoothCoeff * (delayDuckGain - wantedDelayGain);
        minReverbGain = juce::jmin (minReverbGain, reverbDuckGain);
        minDelayGain = juce::jmin (minDelayGain, delayDuckGain);

        const float a = amount.getNextValue();
        const float mr = reverbMix.getNextValue();
        const float md = delayMix.getNextValue();

        const float dryGain = juce::jmin (dryGainForMix (mr), dryGainForMix (md));
        const float reverbGain = reverbRunning ? wetGainForMix (mr) * reverbDuckGain : 0.0f;
        const float delayGain = delayRunning ? wetGainForMix (md) * delayDuckGain : 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = channels[ch][i];
            const float rev = numChannels > 1 ? (ch == 0 ? revL[i] : revR[i]) : 0.5f * (revL[i] + revR[i]);
            float y = dryGain * x;

            if (reverbRunning)
                y += reverbGain * rev;
            if (delayRunning)
                y += delayGain * dly[ch][i];

            channels[ch][i] = x + a * (y - x);
        }
    }

    publishedReverbDuckDb.store (gainToDb (minReverbGain), std::memory_order_relaxed);
    publishedDelayDuckDb.store (gainToDb (minDelayGain), std::memory_order_relaxed);
    publishedPresence.store (presence, std::memory_order_relaxed);

    if (! target.on && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f)
        active = false;
}

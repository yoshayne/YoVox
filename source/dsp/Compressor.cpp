#include "Compressor.h"

#include <cmath>

namespace
{
    float timeCoefficient (double sampleRate, double seconds) noexcept
    {
        return (float) std::exp (-1.0 / (juce::jmax (1.0e-5, seconds) * sampleRate));
    }

    constexpr float silenceDb = -100.0f;
}

float Compressor::gainComputerDb (float x, float threshold, float r, float knee) noexcept
{
    if (r <= 1.0f)
        return x;

    const float over = x - threshold;
    const float slope = 1.0f / r - 1.0f;

    if (knee > 0.0f && 2.0f * std::abs (over) <= knee)
    {
        const float k = over + knee * 0.5f;
        return x + slope * k * k / (2.0f * knee);
    }

    if (over <= 0.0f)
        return x;

    return threshold + over / r;
}

void Compressor::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    for (auto* s : { &thresholdDb, &ratio, &kneeDb, &makeupDb, &mix })
        s->reset (sampleRate, 0.03);

    amount.reset (sampleRate, 0.02);

    peakReleaseCoeff = timeCoefficient (sampleRate, 0.020);
    rmsCoeff = timeCoefficient (sampleRate, 0.015);
    averageCoeff = timeCoefficient (sampleRate, 1.0);
    fastAutoReleaseCoeff = timeCoefficient (sampleRate, 0.050);
    slowAutoReleaseCoeff = timeCoefficient (sampleRate, 0.600);

    reset();
}

void Compressor::reset()
{
    thresholdDb.setCurrentAndTargetValue (target.thresholdDb);
    ratio.setCurrentAndTargetValue (target.ratio);
    kneeDb.setCurrentAndTargetValue (target.kneeDb);
    makeupDb.setCurrentAndTargetValue (target.makeupDb);
    mix.setCurrentAndTargetValue (target.mix);
    amount.setCurrentAndTargetValue (target.on ? 1.0f : 0.0f);
    active = target.on;

    sidechainState = {};
    sidechainHpHzInUse = -1.0f;
    updateSidechainFilter();

    peakEnvelope = 0.0f;
    meanSquare = 0.0f;
    smoothedReductionDb = 0.0f;
    averageReductionDb = 0.0f;
    publishedReductionDb.store (0.0f, std::memory_order_relaxed);
    publishedInputDb.store (silenceDb, std::memory_order_relaxed);
}

void Compressor::updateSidechainFilter() noexcept
{
    if (juce::exactlyEqual (target.sidechainHpHz, sidechainHpHzInUse))
        return;

    sidechainHpHzInUse = target.sidechainHpHz;
    sidechainCoefficients = ToneEQ::designHighPass (sampleRate, sidechainHpHzInUse, ToneEQ::butterworth2Q);
}

void Compressor::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    if (! active && target.on)
    {
        // Starting from silence-state: clean detector, fade in.
        active = true;
        sidechainState = {};
        peakEnvelope = meanSquare = smoothedReductionDb = averageReductionDb = 0.0f;
        amount.setCurrentAndTargetValue (0.0f);
        thresholdDb.setCurrentAndTargetValue (target.thresholdDb);
        ratio.setCurrentAndTargetValue (target.ratio);
        kneeDb.setCurrentAndTargetValue (target.kneeDb);
        makeupDb.setCurrentAndTargetValue (target.makeupDb);
        mix.setCurrentAndTargetValue (target.mix);
    }

    if (! active)
    {
        publishedReductionDb.store (0.0f, std::memory_order_relaxed);
        publishedInputDb.store (silenceDb, std::memory_order_relaxed);
        return;
    }

    amount.setTargetValue (target.on ? 1.0f : 0.0f);
    thresholdDb.setTargetValue (target.thresholdDb);
    ratio.setTargetValue (juce::jmax (1.0f, target.ratio));
    kneeDb.setTargetValue (juce::jmax (0.0f, target.kneeDb));
    makeupDb.setTargetValue (target.makeupDb);
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, target.mix));
    updateSidechainFilter();

    const float attackCoeff = timeCoefficient (sampleRate, target.attackMs * 0.001);
    const float releaseCoeff = timeCoefficient (sampleRate, target.releaseMs * 0.001);
    const auto& c = sidechainCoefficients;

    float blockMaxReduction = 0.0f;
    float blockMaxInputDb = silenceDb;

    for (int i = 0; i < numSamples; ++i)
    {
        // Sidechain: high-passed, stereo-linked (loudest channel wins).
        float linkedPeak = 0.0f;
        float linkedSquare = 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            double& z1 = sidechainState[(size_t) (ch * 2)];
            double& z2 = sidechainState[(size_t) (ch * 2 + 1)];
            const double x = channels[ch][i];
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;

            const float magnitude = (float) std::abs (y);
            linkedPeak = juce::jmax (linkedPeak, magnitude);
            linkedSquare = juce::jmax (linkedSquare, magnitude * magnitude);
        }

        peakEnvelope = juce::jmax (linkedPeak, peakEnvelope * peakReleaseCoeff);
        meanSquare = rmsCoeff * meanSquare + (1.0f - rmsCoeff) * linkedSquare;

        const float level = peakWeight * peakEnvelope + (1.0f - peakWeight) * std::sqrt (meanSquare);
        const float levelDb = level > 1.0e-5f ? 20.0f * std::log10 (level) : silenceDb;
        blockMaxInputDb = juce::jmax (blockMaxInputDb, levelDb);

        const float currentRatio = ratio.getNextValue();
        const float currentThreshold = thresholdDb.getNextValue();
        const float currentKnee = kneeDb.getNextValue();
        const float currentMakeup = makeupDb.getNextValue();
        const float currentMix = mix.getNextValue();
        const float currentAmount = amount.getNextValue();

        const float wantedReduction = currentRatio > 1.0f
            ? juce::jmax (0.0f, levelDb - gainComputerDb (levelDb, currentThreshold, currentRatio, currentKnee))
            : 0.0f;

        // Attack/release smoothing of the reduction (branching, log domain).
        if (wantedReduction > smoothedReductionDb)
        {
            smoothedReductionDb = attackCoeff * smoothedReductionDb + (1.0f - attackCoeff) * wantedReduction;
        }
        else
        {
            float coeff = releaseCoeff;

            if (target.autoRelease)
                coeff = smoothedReductionDb > averageReductionDb ? fastAutoReleaseCoeff : slowAutoReleaseCoeff;

            smoothedReductionDb = coeff * smoothedReductionDb + (1.0f - coeff) * wantedReduction;
        }

        if (juce::exactlyEqual (wantedReduction, 0.0f) && smoothedReductionDb < 1.0e-6f)
            smoothedReductionDb = 0.0f; // settle exactly (Intensity 0% = gain exactly 1)

        averageReductionDb = averageCoeff * averageReductionDb + (1.0f - averageCoeff) * smoothedReductionDb;

        blockMaxReduction = juce::jmax (blockMaxReduction, smoothedReductionDb * currentAmount);

        const float gainDb = currentMakeup - smoothedReductionDb;

        if (juce::exactlyEqual (gainDb, 0.0f))
            continue; // exactly unity: leave the samples untouched

        const float compressedGain = std::pow (10.0f, gainDb * 0.05f);
        const float gain = 1.0f + currentAmount * currentMix * (compressedGain - 1.0f);

        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] *= gain;
    }

    publishedReductionDb.store (blockMaxReduction, std::memory_order_relaxed);
    publishedInputDb.store (blockMaxInputDb, std::memory_order_relaxed);

    if (! target.on && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f)
        active = false;
}

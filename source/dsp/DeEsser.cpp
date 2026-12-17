#include "DeEsser.h"

#include <cmath>


namespace
{
    constexpr float silenceDb = DynamicBand::silenceDb;
}

ToneEQ::Coefficients DeEsser::designBandPass (double sampleRate, double frequencyHz, double q)
{
    const auto d = DynamicBand::designBandPass (sampleRate, frequencyHz, q);
    ToneEQ::Coefficients c;
    c.b0 = d.b0; c.b1 = d.b1; c.b2 = d.b2; c.a1 = d.a1; c.a2 = d.a2;
    return c;
}

void DeEsser::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    frequency.reset (sampleRate, 0.03);
    thresholdDb.reset (sampleRate, 0.03);
    rangeDb.reset (sampleRate, 0.03);
    splitAmount.reset (sampleRate, 0.02);
    amount.reset (sampleRate, 0.02);

    detector.prepare (sampleRate);
    attackCoeff = DynamicBand::timeCoefficient (sampleRate, 0.001);
    releaseCoeff = DynamicBand::timeCoefficient (sampleRate, 0.050);
    reset();
}

void DeEsser::reset()
{
    frequency.setCurrentAndTargetValue (target.frequencyHz);
    thresholdDb.setCurrentAndTargetValue (target.thresholdDb);
    rangeDb.setCurrentAndTargetValue (target.rangeDb);
    splitAmount.setCurrentAndTargetValue (target.mode == Params::DeEssMode::Split ? 1.0f : 0.0f);
    amount.setCurrentAndTargetValue (target.on ? 1.0f : 0.0f);
    active = target.on;

    detector.reset();
    splitState = {};
    updateCoefficients();

    publishedReductionDb.store (0.0f, std::memory_order_relaxed);
    publishedDetectorDb.store (silenceDb, std::memory_order_relaxed);
}

void DeEsser::updateCoefficients() noexcept
{
    coefficientFrequencyHz = frequency.getCurrentValue();
    const double f = coefficientFrequencyHz;
    detector.setDetectorBand (f, detectorQ);
    splitCoefficients = designBandPass (sampleRate, f, splitBandQ);
}

void DeEsser::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    if (! active && target.on)
    {
        active = true;
        detector.reset();
        splitState = {};
        amount.setCurrentAndTargetValue (0.0f);
        frequency.setCurrentAndTargetValue (target.frequencyHz);
        thresholdDb.setCurrentAndTargetValue (target.thresholdDb);
        rangeDb.setCurrentAndTargetValue (target.rangeDb);
        splitAmount.setCurrentAndTargetValue (target.mode == Params::DeEssMode::Split ? 1.0f : 0.0f);
        updateCoefficients();
    }

    if (! active)
    {
        publishedReductionDb.store (0.0f, std::memory_order_relaxed);
        publishedDetectorDb.store (silenceDb, std::memory_order_relaxed);
        return;
    }

    amount.setTargetValue (target.on ? 1.0f : 0.0f);
    frequency.setTargetValue (juce::jlimit (Params::dsFreqMinHz, Params::dsFreqMaxHz, target.frequencyHz));
    thresholdDb.setTargetValue (target.thresholdDb);
    rangeDb.setTargetValue (juce::jlimit (0.0f, Params::dsRangeMaxDb, target.rangeDb));
    splitAmount.setTargetValue (target.mode == Params::DeEssMode::Split ? 1.0f : 0.0f);

    float blockMaxReduction = 0.0f;
    float blockMaxDetectorDb = silenceDb;

    for (int i = 0; i < numSamples; ++i)
    {
        if (i % coefficientInterval == 0 && ! juce::exactlyEqual (frequency.getCurrentValue(), coefficientFrequencyHz))
            updateCoefficients();

        frequency.getNextValue();

        // Detector: 4th-order band-pass, stereo-linked peak envelope.
        const float levelDb = detector.detect (channels, numChannels, i);
        blockMaxDetectorDb = juce::jmax (blockMaxDetectorDb, levelDb);

        double splitBand[maxChannels] { 0.0, 0.0 };
        for (int ch = 0; ch < numChannels; ++ch)
            splitBand[ch] = run (splitCoefficients, splitState[(size_t) ch], channels[ch][i]);

        const float currentThreshold = thresholdDb.getNextValue();
        const float currentRange = rangeDb.getNextValue();
        const float currentSplit = splitAmount.getNextValue();
        const float currentAmount = amount.getNextValue();

        const float wanted = currentRange > 0.0f
                               ? DynamicBand::changeDb (levelDb, currentThreshold, currentRange, ratio, kneeDb)
                               : 0.0f;
        const float smoothedReductionDb = detector.smooth (wanted, attackCoeff, releaseCoeff);

        const float reduction = smoothedReductionDb * currentAmount;
        blockMaxReduction = juce::jmax (blockMaxReduction, reduction);

        if (juce::exactlyEqual (reduction, 0.0f))
            continue; // nothing to do: samples untouched

        const float g = std::pow (10.0f, -reduction * 0.05f);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = channels[ch][i];
            const float wide = x * g;
            const float split = x - (1.0f - g) * (float) splitBand[ch];
            channels[ch][i] = wide + currentSplit * (split - wide);
        }
    }

    publishedReductionDb.store (blockMaxReduction, std::memory_order_relaxed);
    publishedDetectorDb.store (blockMaxDetectorDb, std::memory_order_relaxed);

    if (! target.on && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f)
        active = false;
}

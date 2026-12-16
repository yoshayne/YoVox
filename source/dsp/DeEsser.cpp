#include "DeEsser.h"

#include <cmath>

#include "Compressor.h"

namespace
{
    float timeCoefficient (double sampleRate, double seconds) noexcept
    {
        return (float) std::exp (-1.0 / (seconds * sampleRate));
    }

    constexpr float silenceDb = -100.0f;
}

ToneEQ::Coefficients DeEsser::designBandPass (double sampleRate, double frequencyHz, double q)
{
    const double f = juce::jlimit (10.0, sampleRate * 0.45, frequencyHz);
    const double w0 = juce::MathConstants<double>::twoPi * f / sampleRate;
    const double alpha = std::sin (w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;

    ToneEQ::Coefficients c;
    c.b0 = alpha / a0;
    c.b1 = 0.0;
    c.b2 = -alpha / a0;
    c.a1 = -2.0 * std::cos (w0) / a0;
    c.a2 = (1.0 - alpha) / a0;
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

    envelopeReleaseCoeff = timeCoefficient (sampleRate, 0.010);
    attackCoeff = timeCoefficient (sampleRate, 0.001);
    releaseCoeff = timeCoefficient (sampleRate, 0.050);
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

    detectorState = {};
    splitState = {};
    envelope = 0.0f;
    smoothedReductionDb = 0.0f;
    updateCoefficients();

    publishedReductionDb.store (0.0f, std::memory_order_relaxed);
    publishedDetectorDb.store (silenceDb, std::memory_order_relaxed);
}

void DeEsser::updateCoefficients() noexcept
{
    coefficientFrequencyHz = frequency.getCurrentValue();
    const double f = coefficientFrequencyHz;
    detectorCoefficients = designBandPass (sampleRate, f, detectorQ);
    splitCoefficients = designBandPass (sampleRate, f, splitBandQ);
}

void DeEsser::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    if (! active && target.on)
    {
        active = true;
        detectorState = {};
        splitState = {};
        envelope = smoothedReductionDb = 0.0f;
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
        float linked = 0.0f;
        double splitBand[maxChannels] { 0.0, 0.0 };

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const double x = channels[ch][i];
            auto& st = detectorState[(size_t) ch];
            const double band = run (detectorCoefficients, st[1], run (detectorCoefficients, st[0], x));
            linked = juce::jmax (linked, (float) std::abs (band));
            splitBand[ch] = run (splitCoefficients, splitState[(size_t) ch], x);
        }

        envelope = juce::jmax (linked, envelope * envelopeReleaseCoeff);
        const float levelDb = envelope > 1.0e-5f ? 20.0f * std::log10 (envelope) : silenceDb;
        blockMaxDetectorDb = juce::jmax (blockMaxDetectorDb, levelDb);

        const float currentThreshold = thresholdDb.getNextValue();
        const float currentRange = rangeDb.getNextValue();
        const float currentSplit = splitAmount.getNextValue();
        const float currentAmount = amount.getNextValue();

        float wanted = 0.0f;

        if (currentRange > 0.0f)
        {
            const float over = levelDb - Compressor::gainComputerDb (levelDb, currentThreshold, ratio, kneeDb);
            wanted = juce::jlimit (0.0f, currentRange, over);
        }

        const float coeff = wanted > smoothedReductionDb ? attackCoeff : releaseCoeff;
        smoothedReductionDb = coeff * smoothedReductionDb + (1.0f - coeff) * wanted;

        if (juce::exactlyEqual (wanted, 0.0f) && smoothedReductionDb < 1.0e-6f)
            smoothedReductionDb = 0.0f;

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

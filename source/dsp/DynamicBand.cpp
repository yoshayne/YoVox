#include "DynamicBand.h"

#include "Compressor.h"

DynamicBand::Coefficients DynamicBand::designBandPass (double sampleRate, double frequencyHz, double q)
{
    const double f = juce::jlimit (10.0, sampleRate * 0.45, frequencyHz);
    const double w0 = juce::MathConstants<double>::twoPi * f / sampleRate;
    const double alpha = std::sin (w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;

    Coefficients c;
    c.b0 = alpha / a0;
    c.b1 = 0.0;
    c.b2 = -alpha / a0;
    c.a1 = -2.0 * std::cos (w0) / a0;
    c.a2 = (1.0 - alpha) / a0;
    return c;
}

float DynamicBand::changeDb (float levelDb, float thresholdDb, float maxChangeDb, float ratio, float kneeDb) noexcept
{
    if (maxChangeDb <= 0.0f)
        return 0.0f;

    const float over = levelDb - Compressor::gainComputerDb (levelDb, thresholdDb, ratio, kneeDb);
    return juce::jlimit (0.0f, maxChangeDb, over);
}

void DynamicBand::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    envelopeReleaseCoeff = timeCoefficient (sampleRate, envelopeReleaseSeconds);
    reset();
}

void DynamicBand::reset() noexcept
{
    state = {};
    envelope = 0.0f;
    smoothedDb = 0.0f;
}

void DynamicBand::setDetectorBand (double frequencyHz, double q)
{
    detectorFrequencyHz = frequencyHz;
    detectorQ = q;
    coefficients = designBandPass (sampleRate, frequencyHz, q);
}

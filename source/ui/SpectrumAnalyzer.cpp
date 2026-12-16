#include "SpectrumAnalyzer.h"

#include <cmath>

SpectrumAnalyzer::SpectrumAnalyzer()
    : history ((size_t) fftSize, 0.0f),
      scratch ((size_t) AnalyzerFifo::capacity, 0.0f),
      fftData ((size_t) fftSize * 2, 0.0f),
      smoothedDb ((size_t) fftSize / 2 + 1, -100.0f)
{
}

void SpectrumAnalyzer::clear()
{
    std::fill (history.begin(), history.end(), 0.0f);
    std::fill (smoothedDb.begin(), smoothedDb.end(), -100.0f);
    newSamples = 0;
}

bool SpectrumAnalyzer::update (AnalyzerFifo& fifo)
{
    const int got = fifo.pop (scratch.data(), (int) scratch.size());

    for (int i = 0; i < got; ++i)
    {
        history[(size_t) writePosition] = scratch[(size_t) i];
        writePosition = (writePosition + 1) % fftSize;
    }

    newSamples += got;

    // Refresh at most once per quarter window (75% overlap).
    if (newSamples < fftSize / 4)
        return false;

    newSamples = 0;

    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = history[(size_t) ((writePosition + i) % fftSize)];

    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    // A Hann window halves a sine's peak: scale so a full-scale sine reads 0 dB.
    const float scale = 4.0f / (float) fftSize;

    for (size_t bin = 0; bin < smoothedDb.size(); ++bin)
    {
        const float magnitude = fftData[bin] * scale;
        const float db = magnitude > 1.0e-5f ? 20.0f * std::log10 (magnitude) : -100.0f;
        auto& s = smoothedDb[bin];
        s = db > s ? 0.5f * s + 0.5f * db      // rise quickly
                   : 0.85f * s + 0.15f * db;   // fall gently
    }

    return true;
}

float SpectrumAnalyzer::getLevelDb (float frequencyHz, double sampleRate) const noexcept
{
    const float binPosition = frequencyHz * (float) fftSize / (float) sampleRate;
    const int lower = juce::jlimit (0, (int) smoothedDb.size() - 2, (int) binPosition);
    const float t = juce::jlimit (0.0f, 1.0f, binPosition - (float) lower);
    return smoothedDb[(size_t) lower] + t * (smoothedDb[(size_t) lower + 1] - smoothedDb[(size_t) lower]);
}

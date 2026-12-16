#pragma once

#include <array>
#include <vector>

#include <juce_dsp/juce_dsp.h>

#include "../dsp/AnalyzerFifo.h"

// Message-thread spectrum analyzer (SPEC_DSP.md 6.4). It drains samples the
// audio thread pushed into an AnalyzerFifo, runs a windowed FFT, and keeps a
// smoothed magnitude spectrum in dB for the EQ graph and the de-esser view
// to draw. Nothing here ever runs on the audio thread.
class SpectrumAnalyzer
{
public:
    static constexpr int fftOrder = 12;               // 4096 points
    static constexpr int fftSize = 1 << fftOrder;

    SpectrumAnalyzer();

    // Pull new samples and, if a full window is available, update the
    // spectrum. Call from a UI timer. Returns true if the spectrum changed.
    bool update (AnalyzerFifo& fifo);

    // Smoothed level in dB (about -100..0, sine at 0 dBFS reads ~0 dB) at
    // the given frequency, interpolated between bins.
    float getLevelDb (float frequencyHz, double sampleRate) const noexcept;

    void clear();

private:
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };

    std::vector<float> history;            // last fftSize samples (ring)
    int writePosition = 0;
    int newSamples = 0;
    std::vector<float> scratch;            // pop buffer
    std::vector<float> fftData;            // 2 * fftSize
    std::vector<float> smoothedDb;         // fftSize / 2 + 1
};

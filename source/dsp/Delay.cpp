#include "Delay.h"

#include <cmath>

void VocalDelay::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    capacity = (int) std::ceil (Params::dlySyncedMaxMs * 0.001 * sampleRate) + 4;

    for (auto& l : lines)
        l.assign ((size_t) capacity, 0.0f);

    delaySamples.reset (sampleRate, 0.15);
    feedback.reset (sampleRate, 0.03);

    const double hp = Params::dlyFeedbackHighPassHz;
    highPassCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * hp / sampleRate);

    reset();
}

void VocalDelay::reset()
{
    for (auto& l : lines)
        std::fill (l.begin(), l.end(), 0.0f);

    writePos = 0;
    lowPassState = {};
    highPassIn = {};
    highPassOut = {};

    delaySamples.setCurrentAndTargetValue (juce::jlimit (1.0f, (float) (capacity - 3),
                                                         target.timeMs * 0.001f * (float) sampleRate));
    feedback.setCurrentAndTargetValue (juce::jlimit (0.0f, Params::dlyFeedbackMax * 0.01f, target.feedback));
    filterHzInUse = -1.0f;
    updateFilter();
}

void VocalDelay::updateFilter() noexcept
{
    const float hz = juce::jlimit (Params::dlyFilterMinHz, Params::dlyFilterMaxHz, target.filterHz);

    if (juce::exactlyEqual (hz, filterHzInUse))
        return;

    filterHzInUse = hz;
    const double cutoff = juce::jmin ((double) hz, sampleRate * 0.45);
    lowPassCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * cutoff / sampleRate);
}

void VocalDelay::process (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);
    const bool pingPong = target.pingPong && numChannels == 2;

    delaySamples.setTargetValue (juce::jlimit (1.0f, (float) (capacity - 3), target.timeMs * 0.001f * (float) sampleRate));
    feedback.setTargetValue (juce::jlimit (0.0f, Params::dlyFeedbackMax * 0.01f, target.feedback));
    updateFilter();

    for (int i = 0; i < numSamples; ++i)
    {
        const float d = delaySamples.getNextValue();
        const float fb = feedback.getNextValue();

        const int whole = (int) d;
        const float frac = d - (float) whole;
        int i0 = writePos - whole;
        if (i0 < 0) i0 += capacity;
        int i1 = i0 - 1;
        if (i1 < 0) i1 += capacity;

        std::array<float, maxChannels> echo {};

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto& line = lines[(size_t) ch];
            float y = line[(size_t) i0] + frac * (line[(size_t) i1] - line[(size_t) i0]);

            // Low-pass (Filter), then the fixed low cut.
            auto& lp = lowPassState[(size_t) ch];
            lp = y + lowPassCoeff * (lp - y);
            const float hpOut = highPassCoeff * (highPassOut[(size_t) ch] + lp - highPassIn[(size_t) ch]);
            highPassIn[(size_t) ch] = lp;
            highPassOut[(size_t) ch] = hpOut;

            echo[(size_t) ch] = hpOut;
        }

        if (pingPong)
        {
            const float mono = 0.5f * (input[0][i] + input[1][i]);
            lines[0][(size_t) writePos] = mono + fb * echo[1];
            lines[1][(size_t) writePos] = fb * echo[0];
        }
        else
        {
            for (int ch = 0; ch < numChannels; ++ch)
                lines[(size_t) ch][(size_t) writePos] = input[ch][i] + fb * echo[(size_t) ch];
        }

        for (int ch = 0; ch < numChannels; ++ch)
            output[ch][i] = echo[(size_t) ch];

        if (++writePos >= capacity)
            writePos = 0;
    }
}

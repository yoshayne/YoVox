#include "AutoLevel.h"

namespace
{
    constexpr double detectorHighPassHz = 100.0;
    constexpr double meanSquareSeconds = 0.05;       // short-term level
    constexpr double floorWindowSeconds = 0.5;       // 8 windows: the last 4 s
    constexpr float voicePeakDecayDbPerSecond = 3.0f;
    constexpr float presentMinDb = -50.0f;           // quieter than this is never "singing"
    constexpr float presentBelowPeakDb = 15.0f;      // within this of the recent voice peaks
    constexpr float presentAboveNoiseDb = 10.0f;     // and this far above the room noise
    constexpr double singingSeconds = 10.0;          // singing-level average (time while present)
    constexpr double learnStartSeconds = 1.0;        // singing heard before the gain moves
    constexpr double fastLearnSeconds = 1.0;         // then quick for this long...
    constexpr float fastDbPerSecond = 12.0f;
    constexpr float slowDbPerSecond = 1.5f;          // ...then gentle
    constexpr float offDbPerSecond = 900.0f;         // switching off: back to 0 dB in about 20 ms

    float timeCoefficient (double sampleRate, double seconds) noexcept
    {
        return (float) std::exp (-1.0 / (seconds * sampleRate));
    }
}

void AutoLevel::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    highPass = ToneEQ::designHighPass (sampleRate, detectorHighPassHz, ToneEQ::butterworth2Q);
    meanSquareCoeff = timeCoefficient (sampleRate, meanSquareSeconds);

    const double controlSeconds = controlInterval / sampleRate;
    floorWindowSteps = juce::jmax (1, (int) std::round (floorWindowSeconds / controlSeconds));
    voicePeakDecayPerControl = (float) (voicePeakDecayDbPerSecond * controlSeconds);
    singingCoeff = (float) std::exp (-controlSeconds / singingSeconds);
    learnStartSteps = juce::jmax (1, (int) std::round (learnStartSeconds / controlSeconds));
    fastLearnSteps = juce::jmax (learnStartSteps, (int) std::round ((learnStartSeconds + fastLearnSeconds) / controlSeconds));
    fastStepDb = (float) (fastDbPerSecond * controlSeconds);
    slowStepDb = (float) (slowDbPerSecond * controlSeconds);
    offStepDb = (float) (offDbPerSecond * controlSeconds);

    reset();
}

void AutoLevel::reset()
{
    highPassState = {};
    meanSquare = 0.0f;
    controlCounter = 0;
    floorWindows.fill (0.0f);
    floorWindowsFilled = floorWindowPos = floorWindowCount = 0;
    floorWindowSumDb = 0.0f;
    noiseFloorDb = voicePeakDb = silenceDb;
    singingPower = 0.0;
    presentSteps = 0;
    gainDb = 0.0f;
    rampStartGain = rampEndGain = 1.0f;
    rampPos = controlInterval;
    publishedGainDb.store (0.0f, std::memory_order_relaxed);
    publishedVoiceDb.store (silenceDb, std::memory_order_relaxed);
}

void AutoLevel::updateControl() noexcept
{
    const float shortDb = meanSquare > 1.0e-10f ? 10.0f * std::log10 (meanSquare) : silenceDb;

    // Room noise, as in the gate: the quietest window average of the last 4 s.
    floorWindowSumDb = floorWindowCount == 0 ? shortDb : floorWindowSumDb + shortDb;
    if (++floorWindowCount >= floorWindowSteps)
    {
        floorWindows[(size_t) floorWindowPos] = floorWindowSumDb / (float) floorWindowCount;
        floorWindowPos = (floorWindowPos + 1) % (int) floorWindows.size();
        floorWindowsFilled = juce::jmin (floorWindowsFilled + 1, (int) floorWindows.size());
        floorWindowCount = 0;
        noiseFloorDb = 0.0f;
        for (int w = 0; w < floorWindowsFilled; ++w)
            noiseFloorDb = juce::jmin (noiseFloorDb, floorWindows[(size_t) w]);
    }
    voicePeakDb = juce::jmax (shortDb, voicePeakDb - voicePeakDecayPerControl);

    if (! on)
    {
        // Back to 0 dB quickly, then forget what was learned.
        gainDb = juce::jmax (0.0f, gainDb - offStepDb);
        if (juce::exactlyEqual (gainDb, 0.0f))
        {
            singingPower = 0.0;
            presentSteps = 0;
        }
    }
    else
    {
        const bool present = shortDb > presentMinDb
                          && shortDb > voicePeakDb - presentBelowPeakDb
                          && (floorWindowsFilled == 0 || shortDb > noiseFloorDb + presentAboveNoiseDb);

        if (present)
        {
            // The plain average of everything sung so far for the first 10 s
            // (a steady estimate from the start), then a 10 s moving average.
            ++presentSteps;
            const double weight = juce::jmax (1.0 - (double) singingCoeff, 1.0 / (double) presentSteps);
            singingPower += weight * ((double) meanSquare - singingPower);

            if (presentSteps >= learnStartSteps)
            {
                const float singingDb = (float) (10.0 * std::log10 (juce::jmax (1.0e-10, singingPower)));
                const float wanted = juce::jlimit (0.0f, Params::autoLevelMaxBoostDb, Params::autoLevelTargetDb - singingDb);
                const float step = presentSteps < fastLearnSteps ? fastStepDb : slowStepDb;
                gainDb = std::abs (wanted - gainDb) <= step ? wanted : gainDb + (wanted > gainDb ? step : -step);
                publishedVoiceDb.store (singingDb, std::memory_order_relaxed);
            }
        }
        // Not present (a gap, a breath, room noise): the gain holds still.
    }

    rampStartGain = rampEndGain;
    rampEndGain = juce::exactlyEqual (gainDb, 0.0f) ? 1.0f : juce::Decibels::decibelsToGain (gainDb);
    rampPos = 0;
}

void AutoLevel::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    // Off and settled at 0 dB: untouched (bit-exact), and nothing to follow.
    if (! on && juce::exactlyEqual (gainDb, 0.0f) && rampPos >= controlInterval && juce::exactlyEqual (rampEndGain, 1.0f))
    {
        publishedGainDb.store (0.0f, std::memory_order_relaxed);
        return;
    }

    const auto& c = highPass;

    for (int i = 0; i < numSamples; ++i)
    {
        // Detector: high-passed, stereo-linked (loudest channel).
        float linkedSquare = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            double& z1 = highPassState[(size_t) (ch * 2)];
            double& z2 = highPassState[(size_t) (ch * 2 + 1)];
            const double x = channels[ch][i];
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;
            linkedSquare = juce::jmax (linkedSquare, (float) (y * y));
        }
        meanSquare = meanSquareCoeff * meanSquare + (1.0f - meanSquareCoeff) * linkedSquare;
        if (meanSquare < 1.0e-20f)
            meanSquare = 0.0f;

        // Gain: glides linearly between control points (no zipper noise).
        float gain = rampEndGain;
        if (rampPos < controlInterval)
        {
            ++rampPos;
            gain = rampStartGain + (rampEndGain - rampStartGain) * (float) rampPos / (float) controlInterval;
        }

        if (! juce::exactlyEqual (gain, 1.0f))
            for (int ch = 0; ch < numChannels; ++ch)
                channels[ch][i] *= gain;

        if (++controlCounter >= controlInterval)
        {
            controlCounter = 0;
            updateControl();
        }
    }

    publishedGainDb.store (gainDb, std::memory_order_relaxed);
}

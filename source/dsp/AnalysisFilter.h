#pragma once

#include <cmath>

#include <juce_core/juce_core.h>

// Low-pass filter for the copy of the voice that pitch analysis looks at
// (never the audio you hear). Breath and air noise sit mostly above about
// 1.5 kHz, while the fundamental and the first few harmonics that define the
// pitch sit below it; removing the noise keeps breathy singing clearly
// "voiced" for both the YIN detector and the per-cycle tracker.
//
// 4th-order Butterworth as two cascaded biquads (RBJ Audio EQ Cookbook
// low-pass, Q = 0.5412 and 1.3066). Real-time safe: no allocation; the
// coefficients are recomputed only when the cutoff changes.
class AnalysisFilter
{
public:
    // Cutoff for a voice-range ceiling: high enough to keep the top note's
    // fundamental with room to spare, low enough to drop most breath noise.
    static double cutoffForVoiceMaxHz (double voiceMaxHz, double sampleRate)
    {
        return juce::jlimit (200.0, 0.45 * sampleRate, juce::jmax (1000.0, 1.5 * voiceMaxHz));
    }

    void prepare (double newSampleRate, double cutoffHz)
    {
        sampleRate = newSampleRate;
        currentCutoffHz = 0.0;
        setCutoff (cutoffHz);
        reset();
    }

    void setCutoff (double cutoffHz)
    {
        if (std::abs (cutoffHz - currentCutoffHz) < 0.5)
            return;

        currentCutoffHz = cutoffHz;
        stages[0].design (sampleRate, cutoffHz, 0.54119610);
        stages[1].design (sampleRate, cutoffHz, 1.30656296);
    }

    void reset() noexcept
    {
        for (auto& stage : stages)
            stage.z1 = stage.z2 = 0.0;
    }

    float process (float input) noexcept
    {
        double x = (double) input;
        for (auto& stage : stages)
            x = stage.process (x);
        return (float) x;
    }

private:
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void design (double fs, double fc, double q)
        {
            const double w0 = juce::MathConstants<double>::twoPi * fc / fs;
            const double cosW0 = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * q);
            const double a0 = 1.0 + alpha;

            b0 = (1.0 - cosW0) * 0.5 / a0;
            b1 = (1.0 - cosW0) / a0;
            b2 = b0;
            a1 = -2.0 * cosW0 / a0;
            a2 = (1.0 - alpha) / a0;
        }

        // Transposed direct form II.
        double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    double sampleRate = 48000.0;
    double currentCutoffHz = 0.0;
    Biquad stages[2];
};

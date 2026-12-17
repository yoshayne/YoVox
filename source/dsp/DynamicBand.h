#pragma once

#include <array>
#include <cmath>

#include <juce_core/juce_core.h>

// The shared engine for frequency-dependent dynamics: the de-esser (M6d,
// SPEC_DSP.md 6.6) and the dynamic EQ bands (M10, SPEC_DSP.md 6.12).
//
//   detect()  - a 4th-order band-pass (two cascaded RBJ band-pass sections
//               with 0 dB peak gain) around the band's frequency, a
//               stereo-linked peak envelope with a 10 ms release, in dB.
//   changeDb() - how far the level is over the threshold curve (a ratio with
//               a soft knee, the compressor's gain computer), capped at the
//               range: 0 below the threshold, never more than the range.
//   smooth()  - attack/release smoothing of that change.
//
// Textbook methods only: Robert Bristow-Johnson's Audio EQ Cookbook
// band-pass and a standard feed-forward peak detector.
class DynamicBand
{
public:
    static constexpr int maxChannels = 2;
    static constexpr float silenceDb = -100.0f;
    static constexpr double envelopeReleaseSeconds = 0.010;

    struct Coefficients
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; // normalised (a0 = 1)
    };

    // RBJ band-pass, constant 0 dB peak gain.
    static Coefficients designBandPass (double sampleRate, double frequencyHz, double q);

    static float timeCoefficient (double sampleRate, double seconds) noexcept
    {
        return (float) std::exp (-1.0 / (seconds * sampleRate));
    }

    // The change in dB (always >= 0) for a detector level: 0 below the
    // threshold curve, rising at the given ratio with a soft knee above it,
    // and never more than maxChangeDb.
    static float changeDb (float levelDb, float thresholdDb, float maxChangeDb, float ratio, float kneeDb) noexcept;

    void prepare (double sampleRate);
    void reset() noexcept;
    void setDetectorBand (double frequencyHz, double q);
    double getDetectorFrequency() const noexcept { return detectorFrequencyHz; }
    double getDetectorQ() const noexcept { return detectorQ; }

    // The detector level at sample i, in dB (stereo-linked).
    inline float detect (const float* const* channels, int numChannels, int i) noexcept
    {
        float linked = 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const double x = channels[ch][i];
            auto& st = state[(size_t) ch];
            const double band = run (st[1], run (st[0], x));
            linked = juce::jmax (linked, (float) std::abs (band));
        }

        envelope = juce::jmax (linked, envelope * envelopeReleaseCoeff);
        return envelope > 1.0e-5f ? 20.0f * std::log10 (envelope) : silenceDb;
    }

    // Attack/release smoothing of the wanted change (dB, >= 0). Settles to
    // exactly 0 once nothing is wanted, so callers can skip work.
    inline float smooth (float wantedDb, float attackCoeff, float releaseCoeff) noexcept
    {
        const float coeff = wantedDb > smoothedDb ? attackCoeff : releaseCoeff;
        smoothedDb = coeff * smoothedDb + (1.0f - coeff) * wantedDb;

        if (juce::exactlyEqual (wantedDb, 0.0f) && smoothedDb < 1.0e-6f)
            smoothedDb = 0.0f;

        return smoothedDb;
    }

    float getSmoothedDb() const noexcept { return smoothedDb; }

private:
    struct State { double z1 = 0.0, z2 = 0.0; };

    inline double run (State& s, double x) const noexcept
    {
        const double y = coefficients.b0 * x + s.z1;   // transposed direct form II
        s.z1 = coefficients.b1 * x - coefficients.a1 * y + s.z2;
        s.z2 = coefficients.b2 * x - coefficients.a2 * y;
        return y;
    }

    double sampleRate = 48000.0;
    double detectorFrequencyHz = 0.0, detectorQ = 1.0;
    Coefficients coefficients;
    std::array<std::array<State, 2>, maxChannels> state {};
    float envelope = 0.0f;
    float smoothedDb = 0.0f;
    float envelopeReleaseCoeff = 0.0f;
};

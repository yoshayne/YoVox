#pragma once

#include <array>
#include <cmath>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include "../Parameters.h"

// Tone EQ (SPEC_DSP.md 1.3, 6.4; CLAUDE.md ground rule 4): high-pass,
// low-pass and five bands (Bell / Low Shelf / High Shelf), all RBJ Audio EQ
// Cookbook biquads (Robert Bristow-Johnson's published formulas). 24 dB/oct
// high/low-pass is two cascaded Butterworth sections.
//
// Clicks and zipper noise: frequency, gain and Q glide over 30 ms, and the
// coefficients follow every 16 samples. A band switching off glides its gain
// to 0 dB; a type or slope change fades that filter out, switches, and fades
// it back in. HP/LP on/off fades the filter in or out.
//
// A band at 0 dB, or a filter fully faded out, is skipped entirely, so the
// default EQ (every band at 0 dB, HP/LP off) passes audio through
// bit-exactly (the bypass null test in CLAUDE.md Section 6).
//
// The Studio graph draws its curve from responseDb(), which uses the same
// design functions and the same parameter values as the audio
// (SPEC_DSP.md 6.4).
class ToneEQ
{
public:
    struct Coefficients
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; // normalised (a0 = 1)

        // Magnitude of this section's response at frequencyHz, in dB.
        double magnitudeDb (double frequencyHz, double sampleRate) const;
    };

    // RBJ Audio EQ Cookbook designs.
    static Coefficients designBell (double sampleRate, double frequencyHz, double gainDb, double q);
    static Coefficients designLowShelf (double sampleRate, double frequencyHz, double gainDb, double q);
    static Coefficients designHighShelf (double sampleRate, double frequencyHz, double gainDb, double q);
    static Coefficients designHighPass (double sampleRate, double frequencyHz, double q);
    static Coefficients designLowPass (double sampleRate, double frequencyHz, double q);
    static Coefficients designBand (Params::EqBandType type, double sampleRate, double frequencyHz, double gainDb, double q);

    // Butterworth section Qs: one section for 12 dB/oct, two for 24 dB/oct.
    static constexpr double butterworth2Q = 0.70710678118654752;
    static constexpr std::array<double, 2> butterworth4Q { 0.54119610014619698, 1.3065629648763766 };

    struct Settings
    {
        bool toneOn = true;
        bool hpOn = false;
        float hpFreqHz = Params::eqHpDefaultHz;
        Params::EqSlope hpSlope = Params::EqSlope::Db12;
        bool lpOn = false;
        float lpFreqHz = Params::eqLpDefaultHz;
        Params::EqSlope lpSlope = Params::EqSlope::Db12;

        struct Band
        {
            bool on = true;
            Params::EqBandType type = Params::EqBandType::Bell;
            float freqHz = 1000.0f;
            float gainDb = 0.0f;
            float q = 1.0f;
        };
        std::array<Band, Params::numEqBands> bands {};
    };

    // The total response the settings describe, in dB, at frequencyHz. Uses
    // the same designs as the audio, so the Studio graph and the sound agree.
    static double responseDb (const Settings& settings, double frequencyHz, double sampleRate);

    void prepare (double sampleRate, int numChannels);
    void reset();

    // Set the targets; the audio glides to them.
    void setSettings (const Settings& newSettings) noexcept { target = newSettings; }

    void process (float* const* channels, int numChannels, int numSamples) noexcept;

private:
    static constexpr int maxChannels = 2;
    static constexpr int coefficientInterval = 16;
    static constexpr double glideSeconds = 0.03;

    struct SectionState { double z1 = 0.0, z2 = 0.0; };

    static inline float runSection (const Coefficients& c, SectionState& s, float input) noexcept
    {
        const double x = (double) input;
        const double y = c.b0 * x + s.z1;   // transposed direct form II
        s.z1 = c.b1 * x - c.a1 * y + s.z2;
        s.z2 = c.b2 * x - c.a2 * y;
        return (float) y;
    }

    struct BandRuntime
    {
        Params::EqBandType type = Params::EqBandType::Bell;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> freq;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gain;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> q;
        Coefficients coefficients;
        std::array<SectionState, maxChannels> state {};
        bool active = false;
    };

    struct PassRuntime // high- or low-pass
    {
        Params::EqSlope slope = Params::EqSlope::Db12;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> freq;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount; // 0 = bypassed, 1 = fully in
        std::array<Coefficients, 2> coefficients {};
        std::array<std::array<SectionState, 2>, maxChannels> state {};
        bool active = false;
    };

    void updateTargets() noexcept;
    void updateCoefficients() noexcept;
    void processPass (PassRuntime& pass, float* const* channels, int numChannels, int start, int count) noexcept;

    double sampleRate = 48000.0;
    Settings target;
    std::array<BandRuntime, Params::numEqBands> bands {};
    PassRuntime highPass, lowPass;
    bool isHighPass[2] { true, false };
};

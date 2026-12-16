#pragma once

#include <array>
#include <atomic>

#include <juce_audio_basics/juce_audio_basics.h>

#include "../Parameters.h"

// Vocal Cleanup (M8; SPEC_DSP.md 1.8, 6.10): the first module in the chain.
// Three independent helpers, all zero latency:
//
// 1. Noise gate. A peak level detector with hysteresis (opens at the
//    threshold, closes 6 dB below it), a 40 ms hold, a 1 ms opening ramp
//    and a smooth release. It turns the signal down by Range, never to
//    silence, so word ends and room tone stay natural.
//
// 2. Plosive reduction. The "thump" band is everything below plosiveFreq
//    (2nd-order low-pass). A plosive is when that band jumps far above its
//    own recent average AND far above the rest of the voice (above twice
//    plosiveFreq) at the same time. Only then is the low end turned down,
//    by a dynamic low shelf (RBJ, midpoint at 0.75 x plosiveFreq) whose cut
//    follows the size of the jump. Steady low end - a deep voice, proximity
//    warmth - is never touched, because it doesn't jump. While there is no
//    plosive the shelf is out of the signal path entirely (bit-exact).
//
// 3. Breath control. A breath is unvoiced (little energy below 1.2 kHz,
//    where sung notes live), not a sibilant (most "s" energy is above
//    5 kHz) and much quieter than the recent singing level (Sensitivity
//    sets how much quieter). "sh" is unvoiced too, but it is part of a word
//    and so close to the singing level: the level test keeps it untouched.
//    The pitch detector's voicing is not used: Cleanup runs before the
//    pitch stage and its own test gives the same answer for every host
//    buffer size.
//
// Detection is stereo-linked (one decision for both channels). All gains
// glide, so nothing clicks. With every amount at 0, or the module off once
// its gains have glided back to unity, the samples are left untouched
// (bit-exact).
class VocalCleanup
{
public:
    struct Settings
    {
        bool on = true;
        float gateThresholdDb = Params::gateThreshDefaultDb;
        float gateRangeDb = Params::gateRangeDefaultDb;
        float gateReleaseMs = Params::gateReleaseDefaultMs;
        float plosiveAmount = 0.0f;       // 0..1
        float plosiveFreqHz = Params::plosiveFreqDefaultHz;
        float breathReductionDb = Params::breathAmountDefaultDb;
        float breathSensitivity = 0.5f;   // 0..1
    };

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // UI data, published by the audio thread once per block (lock-free).
    float getInputLevelDb() const noexcept       { return publishedLevelDb.load (std::memory_order_relaxed); }
    float getGateReductionDb() const noexcept    { return publishedGateDb.load (std::memory_order_relaxed); }
    bool  isGateOpen() const noexcept            { return publishedGateOpen.load (std::memory_order_relaxed); }
    float getPlosiveReductionDb() const noexcept { return publishedPlosiveDb.load (std::memory_order_relaxed); }
    float getBreathReductionDb() const noexcept  { return publishedBreathDb.load (std::memory_order_relaxed); }

    // The breath test's level limit right now (dBFS): quieter unvoiced
    // sounds count as breaths. For the Studio meter's marker.
    float getBreathLimitDb() const noexcept      { return publishedBreathLimitDb.load (std::memory_order_relaxed); }

private:
    static constexpr int maxChannels = 2;
    static constexpr int controlInterval = 8; // decisions every 8 samples; gains glide per sample

    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    };

    struct BiquadState
    {
        double z1 = 0.0, z2 = 0.0;

        inline double run (const Biquad& c, double x) noexcept
        {
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;
            return y;
        }
    };

    static Biquad designLowPass (double sampleRate, double hz);
    static Biquad designHighPass (double sampleRate, double hz);
    static Biquad designLowShelf (double sampleRate, double hz, double gainDb);

    void updateControl() noexcept;

    double sampleRate = 48000.0;
    Settings target;
    bool running = false; // false = fully off and back at unity (skip everything)

    // Filters.
    Biquad plosiveLowPass, plosiveRestHighPass, voicedLowPass, sibilantHighPass;
    float plosiveFilterHz = 0.0f;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> plosiveFreq;
    std::array<BiquadState, maxChannels> shelfState {};
    BiquadState detectPlosiveState, detectRestState, detectSibilantState;
    std::array<BiquadState, 2> detectVoicedState {}; // 4th-order low-pass (two sections)

    // Envelopes (power, except the gate's peak follower).
    float gateEnvelope = 0.0f;
    float lowFast = 0.0f, lowSlow = 0.0f, restFast = 0.0f;
    bool plosiveDetected = false;
    int plosiveControlSteps = 0, plosiveMaxSteps = 1;
    float totalPower = 0.0f, voicedPower = 0.0f, sibilantPower = 0.0f;
    float fastAttack = 0.0f, fastRelease = 0.0f, slowCoeff = 0.0f;   // plosive band envelopes
    float envAttack = 0.0f, envRelease = 0.0f;                        // breath-test envelopes
    float gateEnvRelease = 0.0f;

    // Gate state.
    bool gateOpen = true;
    int holdRemaining = 0, holdSamples = 0;
    float gateOpenLin = 0.0f, gateCloseLin = 0.0f;

    // Breath state.
    float vocalReferenceDb = -20.0f;
    float referenceDecayPerControl = 0.0f;
    float breathLimitDb = -42.0f;

    // Gains in dB (0 = unity, negative = turned down) and their targets.
    float gateDb = 0.0f, plosiveDb = 0.0f, breathDb = 0.0f;
    float plosiveTargetDb = 0.0f, breathTargetDb = 0.0f;
    float plosiveAttack = 0.0f, plosiveRelease = 0.0f;
    float breathGainAttack = 0.0f, breathGainRelease = 0.0f;
    float gateOpenStepDb = 0.0f, gateCloseStepDb = 0.0f, gateTargetDb = 0.0f;

    int controlCounter = 0;

    std::atomic<float> publishedLevelDb { -100.0f }, publishedGateDb { 0.0f };
    std::atomic<bool>  publishedGateOpen { true };
    std::atomic<float> publishedPlosiveDb { 0.0f }, publishedBreathDb { 0.0f };
    std::atomic<float> publishedBreathLimitDb { -42.0f };
};

#pragma once

#include <array>
#include <atomic>

#include <juce_audio_basics/juce_audio_basics.h>

#include "ToneEQ.h"

// Vocal compressor (SPEC_DSP.md 6.5). Feed-forward, log-domain design
// following Giannoulis, Massberg & Reiss, "Digital Dynamic Range Compressor
// Design - A Tutorial and Analysis" (JAES, 2012):
//
//   sidechain high-pass -> level detector (peak/RMS blend, stereo-linked)
//   -> soft-knee gain computer (dB) -> attack/release smoothing of the
//   gain reduction -> makeup -> parallel mix.
//
// Auto release is dual-stage: while the reduction is deeper than its own
// long-term average (a transient), it recovers with a fast time constant;
// at or below the average (steady compression) it recovers slowly, which
// avoids pumping on sustained notes.
//
// Styles (M11, SPEC_DSP.md 6.5.1): a style reshapes how the compressor
// reacts and the colour it adds, always on top of the user's Studio values:
//   - attack/release scaling, a peak/RMS detector blend and a wider knee;
//   - opto-like "memory": release slows the longer and deeper it works;
//   - a second, fast peak path blended in (the "+ FET" styles): a smooth
//     leveller and a fast catcher share the gain reduction;
//   - transient control (Smooth): peaks well above the average level get
//     extra, very fast reduction;
//   - colour: gentle odd (FET-like) and even (tube-like) harmonics from low
//     order polynomials, growing with the gain reduction.
// Clean is the original compressor, bit-identical.
//
// No lookahead in v1 M6 (decision in docs/DSP_NOTES.md), so it adds no
// latency. Turning the module off fades it out over 20 ms and then skips it
// entirely, so off is bit-exact. With ratio 1:1 and no makeup (Quick
// Intensity 0%) the gain is exactly 1.0.
class Compressor
{
public:
    struct Settings
    {
        bool on = true;
        float thresholdDb = Params::compThreshDefaultDb;
        float ratio = Params::compRatioDefault;          // effective ratio, after Quick Intensity
        float attackMs = Params::compAttackDefaultMs;
        float releaseMs = Params::compReleaseDefaultMs;
        bool autoRelease = false;
        float kneeDb = Params::compKneeDefaultDb;
        float makeupDb = Params::compMakeupDefaultDb;    // effective makeup, after Quick Intensity
        float mix = 1.0f;                                // 0..1
        float sidechainHpHz = 80.0f;
        Params::CompStyle style = Params::CompStyle::Clean;
    };

    // What a style does (all neutral for Clean).
    struct StyleProfile
    {
        float attackScale = 1.0f, minAttackMs = 0.0f;
        float releaseScale = 1.0f;
        float programRelease = 0.0f;      // release x (1 + this) once 6 dB of reduction has built up
        float peakWeight = Compressor::peakWeight;
        float kneeScale = 1.0f, kneeAddDb = 0.0f;
        float ratioCap = 0.0f;            // 0 = no cap
        float sidechainMinHz = 0.0f;
        bool forceAutoRelease = false;
        float fastShare = 0.0f;           // share of the reduction from the fast peak path
        float fastAttackMs = 0.3f, fastReleaseMs = 60.0f;
        float transient = 0.0f;           // extra reduction on sharp peaks (Smooth)
        float oddColour = 0.0f, evenColour = 0.0f; // harmonic level (3rd / 2nd) at full drive
        // Voicing: the style's own gentle tone (dB), on the compressed signal:
        // low shelf at 200 Hz, a broad bell at 3 kHz and a high shelf at 10 kHz.
        float lowDb = 0.0f, presenceDb = 0.0f, airDb = 0.0f;
    };

    static constexpr double voicingLowHz = 200.0, voicingPresenceHz = 3000.0, voicingPresenceQ = 0.8, voicingAirHz = 10000.0;
    static StyleProfile profileFor (Params::CompStyle style) noexcept;

    // Static curve (dB in -> dB out), shared with the Studio graph.
    static float gainComputerDb (float inputDb, float thresholdDb, float ratio, float kneeDb) noexcept;

    // Peak/RMS blend used by the detector: 0 = RMS only, 1 = peak only.
    static constexpr float peakWeight = 0.5f;

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // UI data, written by the audio thread once per block (lock-free).
    float getGainReductionDb() const noexcept { return publishedReductionDb.load (std::memory_order_relaxed); }
    float getInputLevelDb() const noexcept { return publishedInputDb.load (std::memory_order_relaxed); }

    // Auto Makeup (after M12c): the reduction the curve gives at
    // Params::compAutoMakeupReferenceDb (a loud sung note once Auto Level has
    // brought the take to level), for these settings and this style (its
    // ratio cap and knee included), scaled by the Comp Mix. dB, >= 0. The
    // processor adds it at the Output stage, not here, so the modules after
    // the compressor (Saturate above all) get the level they were tuned on.
    static float autoMakeupDbFor (const Settings& settings) noexcept;

private:
    static constexpr int maxChannels = 2;

    void updateSidechainFilter (float hz) noexcept;

    double sampleRate = 48000.0;
    Settings target;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> thresholdDb, ratio, kneeDb, makeupDb, mix, amount;

    ToneEQ::Coefficients sidechainCoefficients;
    float sidechainHpHzInUse = -1.0f;
    std::array<double, maxChannels * 2> sidechainState {};

    float peakEnvelope = 0.0f;
    float meanSquare = 0.0f;
    float smoothedReductionDb = 0.0f;   // >= 0
    float averageReductionDb = 0.0f;    // long-term average, for auto release

    float peakReleaseCoeff = 0.0f, rmsCoeff = 0.0f, averageCoeff = 0.0f;
    float fastAutoReleaseCoeff = 0.0f, slowAutoReleaseCoeff = 0.0f;

    // Styles (M11).
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> fastShare, transientAmount, oddColour, evenColour;
    float fastReductionDb = 0.0f;
    float transientReductionDb = 0.0f;
    float transientAttackCoeff = 0.0f, transientReleaseCoeff = 0.0f, dcCoeff = 0.0f;
    float colourEnvelope = 0.0f, colourReleaseCoeff = 0.0f;
    std::array<float, maxChannels> evenDc {};

    // Voicing filters (styles only). Gains glide per block, so changing
    // style never jumps the tone; at 0 dB they are skipped.
    void updateVoicing (const StyleProfile& profile, int numSamples) noexcept;
    std::array<float, 3> voicingDb {};
    std::array<ToneEQ::Coefficients, 3> voicingCoefficients {};
    std::array<std::array<double, 2>, 3 * maxChannels> voicingState {};
    bool voicingActive = false;
    static constexpr int memoryInterval = 32;
    int memoryCounter = 0;
    float memoryReleaseCoeff = 0.0f;

    bool active = false;

    std::atomic<float> publishedReductionDb { 0.0f };
    std::atomic<float> publishedInputDb { -100.0f };
};

#pragma once

#include <atomic>

#include <juce_audio_basics/juce_audio_basics.h>

#include "../Parameters.h"
#include "Delay.h"
#include "Reverb.h"

// The SPACE stage (SPEC_DSP.md 1.7, 6.8): reverb and delay in parallel on
// the vocal, each with its own Mix and ducking amount.
//
// Mix law, per effect: the dry vocal stays at full level up to 50% and
// then fades out, while the effect rises to full level at 50% and stays
// there (100% = effect only). With both effects up, the dry level follows
// whichever Mix is higher.
//
// Ducking (added to M7, 2026-12-16): an envelope follower on the vocal
// (this stage's input) measures how "present" the vocal is. While the
// vocal is present, each effect is turned down by its Duck amount
// (100% = silent); when the vocal stops, the effects come back over the
// Duck Release time. The follower attacks in 8 ms and the gain change is
// smoothed, so ducking never clicks or pumps abruptly.
//
// No latency. With the stage off it is skipped (bit-exact); turning it on
// or off fades over 20 ms. An effect whose Mix is at 0 is not computed at
// all (and starts clean when it is turned up again).
class Space
{
public:
    struct Settings
    {
        bool on = true;
        FdnReverb::Settings reverb;
        VocalDelay::Settings delay;
        float reverbMix = Params::revMixDefault * 0.01f;   // 0..1, after the Dry/Wet macro
        float delayMix = Params::dlyMixDefault * 0.01f;    // 0..1, after the Dry/Wet macro
        float reverbDuck = Params::revDuckDefault * 0.01f; // 0..1
        float delayDuck = Params::dlyDuckDefault * 0.01f;  // 0..1
        float duckReleaseMs = Params::duckReleaseDefaultMs;
    };

    // How present the vocal is (0..1) for a detector level in dBFS.
    static float presenceForLevelDb (float levelDb) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (levelDb - (Params::duckFullDb - Params::duckKneeDb)) / Params::duckKneeDb);
    }

    // The mix law above: { dry gain, effect gain } for one effect's Mix.
    static float dryGainForMix (float m) noexcept { return juce::jmin (1.0f, 2.0f * (1.0f - m)); }
    static float wetGainForMix (float m) noexcept { return juce::jmin (1.0f, 2.0f * m); }

    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // UI data (lock-free): how far each effect is currently turned down by
    // ducking, in dB (0 = not ducked), and the detector's presence 0..1.
    float getReverbDuckDb() const noexcept { return publishedReverbDuckDb.load (std::memory_order_relaxed); }
    float getDelayDuckDb() const noexcept { return publishedDelayDuckDb.load (std::memory_order_relaxed); }
    float getPresence() const noexcept { return publishedPresence.load (std::memory_order_relaxed); }

private:
    static constexpr int maxChannels = 2;

    void processChunk (float* const* channels, int numChannels, int numSamples) noexcept;

    double sampleRate = 48000.0;
    int maxBlock = 256;
    Settings target;

    FdnReverb reverb;
    VocalDelay delay;
    juce::AudioBuffer<float> monoBuffer, reverbBuffer, delayBuffer;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount, reverbMix, delayMix;
    bool active = false;
    bool reverbRunning = false, delayRunning = false;

    float envelope = 0.0f;
    float presence = 0.0f;
    float attackCoeff = 0.0f;
    float gainSmoothCoeff = 0.0f;
    float reverbDuckGain = 1.0f, delayDuckGain = 1.0f;

    std::atomic<float> publishedReverbDuckDb { 0.0f }, publishedDelayDuckDb { 0.0f }, publishedPresence { 0.0f };
};

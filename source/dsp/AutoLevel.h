#pragma once

#include <array>
#include <atomic>

#include <juce_audio_basics/juce_audio_basics.h>

#include "ToneEQ.h"
#include "../Parameters.h"

// Auto Level (added after M12c; SPEC_DSP.md 6.0): right after Input Trim,
// before Cleanup. Brings a quietly recorded vocal up to the level the presets
// were tuned on, so the gate, compressor and de-esser all work as designed
// whatever the recording level.
//
//   - It only ever adds gain (0 to Params::autoLevelMaxBoostDb): a vocal that
//     is already at a good level, or hotter, passes untouched.
//   - Its singing-level estimate only listens while the voice is present:
//     louder than -50 dBFS, within 15 dB of the recent voice peaks, and at
//     least 10 dB above the room noise (the quietest of the last 4 s, as in
//     the gate). In the gaps the gain holds still, so the noise between
//     phrases is never pulled up further than the voice itself.
//   - The singing level is a power average over about 10 s of singing, so
//     it follows the take, not each phrase (for the first 10 s, the plain
//     average of everything sung so far). It waits for 1 s of singing, learns
//     quickly for the next second (12 dB/s), then rides gently (1.5 dB/s),
//     so it never pumps on a phrase.
//   - The detector is high-passed at 100 Hz (rumble and pops don't count)
//     and runs on a fixed 32-sample control grid, so any host buffer size
//     gives the same result.
//
// Off (and while the gain is exactly 0 dB) the samples are untouched: off is
// bit-exact. No latency.
class AutoLevel
{
public:
    void prepare (double sampleRate);
    void reset();
    void setOn (bool shouldBeOn) noexcept { on = shouldBeOn; }
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // UI data, written by the audio thread (lock-free).
    float getGainDb() const noexcept { return publishedGainDb.load (std::memory_order_relaxed); }
    float getVoiceLevelDb() const noexcept { return publishedVoiceDb.load (std::memory_order_relaxed); }

    static constexpr int controlInterval = 32;

private:
    static constexpr int maxChannels = 2;
    static constexpr float silenceDb = -100.0f;

    void updateControl() noexcept;

    double sampleRate = 48000.0;
    bool on = true;

    ToneEQ::Coefficients highPass;
    std::array<double, maxChannels * 2> highPassState {};
    float meanSquare = 0.0f, meanSquareCoeff = 0.0f;
    int controlCounter = 0;

    // Room noise: the quietest of the last 8 windows of 0.5 s.
    std::array<float, 8> floorWindows {};
    int floorWindowsFilled = 0, floorWindowPos = 0, floorWindowCount = 0, floorWindowSteps = 1;
    float floorWindowSumDb = 0.0f, noiseFloorDb = silenceDb;
    float voicePeakDb = silenceDb, voicePeakDecayPerControl = 0.0f;

    // Singing level (power average while the voice is present) and the gain.
    double singingPower = 0.0;
    float singingCoeff = 0.0f;
    int presentSteps = 0, learnStartSteps = 1, fastLearnSteps = 1;
    float fastStepDb = 0.0f, slowStepDb = 0.0f, offStepDb = 0.0f;
    float gainDb = 0.0f;
    float rampStartGain = 1.0f, rampEndGain = 1.0f;
    int rampPos = controlInterval;

    std::atomic<float> publishedGainDb { 0.0f };
    std::atomic<float> publishedVoiceDb { silenceDb };
};

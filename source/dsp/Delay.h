#pragma once

#include <array>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "../Parameters.h"

// Vocal delay (SPEC_DSP.md 6.8). One delay line per channel; each echo
// passes through a low-pass (Filter) and a fixed 100 Hz low cut before it
// is heard and fed back, so repeats get softer and darker without mud.
// Ping-pong sends the input into the left line only and cross-feeds the
// lines, so echoes alternate left and right (stereo only).
//
// The time is set in ms or, with Sync on, from the host tempo and a note
// value (the processor works out the ms). Time changes glide over 150 ms,
// so a tempo or note change never clicks.
//
// No runaway feedback: feedback is at most 95%, and both feedback filters
// are one-pole designs that never boost, so every round trip loses level.
//
// Output is the echo signal only (100% wet); the Space module mixes it.
class VocalDelay
{
public:
    struct Settings
    {
        float timeMs = Params::dlyTimeDefaultMs;    // already resolved from sync/tempo
        float feedback = Params::dlyFeedbackDefault * 0.01f;  // 0..0.95
        float filterHz = Params::dlyFilterDefaultHz;
        bool pingPong = false;
    };

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }

    // Stereo (or mono) in, stereo (or mono) echo out.
    void process (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept;

private:
    static constexpr int maxChannels = 2;

    void updateFilter() noexcept;

    double sampleRate = 48000.0;
    Settings target;

    std::array<std::vector<float>, maxChannels> lines;
    int writePos = 0;
    int capacity = 1;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> delaySamples, feedback;
    float filterHzInUse = -1.0f;
    float lowPassCoeff = 0.0f, highPassCoeff = 0.0f;
    std::array<float, maxChannels> lowPassState {}, highPassIn {}, highPassOut {};
};

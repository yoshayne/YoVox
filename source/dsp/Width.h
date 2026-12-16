#pragma once

#include <array>
#include <atomic>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "../Parameters.h"

// Vocal Width (M9; SPEC_DSP.md 6.11). Zero latency.
//
// Two doubled copies are made from the voice (the average of the left and
// right inputs). Each copy is:
//   - a little later than the lead: copy A by Delay on average, copy B by
//     Delay x 1.37, so the two never line up with each other;
//   - detuned by a few cents, A up and B down, with a classic two-head
//     delay-line pitch shifter: two read heads sweep slowly through a 20 ms
//     window at the rate that gives the wanted pitch change, and crossfade
//     (sin^2 / cos^2, gains always add up to 1) so the jump at the end of
//     the window is never heard. At 0 cents the heads stand still and the
//     copy is one clean tap at exactly the Delay;
//   - given a slow, small timing wander (+/- 0.6 ms at 0.13 and 0.21 Hz),
//     so it breathes like a second take.
//
// Width places copy A towards the left and copy B towards the right:
//   left  += Double * ((1 + w)/2 * A + (1 - w)/2 * B)
//   right += Double * ((1 - w)/2 * A + (1 + w)/2 * B)
// so left + right = lead + Double * (A + B) whatever the Width: turning Width
// up widens the image but never changes the mono sum. The lead itself is
// not touched, and stays in the centre.
//
// Double 0, or the module off, adds nothing at all (bit-exact). Changes
// glide (level and width 30 ms, delay 150 ms, detune 50 ms). On a mono
// track both copies are added to the one channel (no width).
//
// A left/right correlation meter (+1 = mono, 0 = unrelated, -1 = opposite)
// is measured on the output for the mono-safety display.
class Width
{
public:
    struct Settings
    {
        bool on = true;
        float amount = Params::dblAmountDefault;      // 0..100
        float detuneCents = Params::dblDetuneDefaultCents;
        float delayMs = Params::dblDelayDefaultMs;
        float spread = Params::stereoSpreadDefault;   // 0..100
    };

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }

    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    bool isActive() const noexcept { return active; }

    // Left/right correlation of the output over the last ~0.3 s (+1 on silence or mono).
    float getCorrelation() const noexcept { return correlation.load (std::memory_order_relaxed); }

    // For tests: the pitch ratio a copy plays at for a detune in cents (A is up, B is down).
    static double pitchRatio (float cents, bool copyA) noexcept;

private:
    struct Voice
    {
        double phase = 0.5;      // read-head position in the window, 0..1 (0.5 = the average delay)
        double wanderPhase = 0.0;
        double wanderStep = 0.0;
    };

    float readDelayed (double delaySamples) const noexcept;
    float voiceSample (Voice& v, double centreDelaySamples, double ratio) noexcept;

    double sampleRate = 48000.0;
    Settings target;

    std::vector<float> history;  // the voice (mid), most recent at writePos - 1
    int writePos = 0;
    int mask = 0;

    std::array<Voice, 2> voices;
    double windowSamples = 960.0;
    double wanderSamples = 28.8;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount, spread, delayMs, detune;
    bool active = false;

    // Correlation meter (exponential averages of L*R, L*L and R*R).
    double sumLR = 0.0, sumLL = 0.0, sumRR = 0.0, meterCoeff = 0.9999;
    std::atomic<float> correlation { 1.0f };
};

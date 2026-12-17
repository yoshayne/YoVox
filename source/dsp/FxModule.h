#pragma once

#include <array>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "../Parameters.h"
#include "ToneEQ.h"

// FX module (M11; SPEC_DSP.md 6.13), between Width and Space. Zero latency:
// every effect works on the live signal (modulated reads from a short
// history, filters, a curve), so the plugin's total latency is unchanged.
//
//   Chorus:    three copies per side, 10/15/20 ms behind, each sweeping by
//              up to 3 ms with its own LFO phase (left and right differ).
//   Phaser:    six first-order allpass stages with feedback, their corner
//              swept exponentially from 300 Hz upwards; the output is half
//              dry, half allpass, which makes the moving notches. Right is a
//              quarter cycle behind left.
//   Telephone: a 4th-order band (high-pass 300..700 Hz, low-pass
//              3.4..2.1 kHz as Amount rises) with a light tanh drive.
//   Tape:      wow (slow) and flutter (6.3 Hz) as a moving delay, a soft
//              tanh and a 2nd-order top roll-off.
//   Amp:       high-pass, drive (+6..+36 dB) into a biased tanh computed
//              with first-order antiderivative anti-aliasing (ADAA), then a
//              speaker-cabinet voicing (4th-order low-pass at 4.8 kHz, a
//              presence bump at 1.6 kHz, a 90 Hz high-pass).
//   Motion:    the voice drifts across the stereo field (constant-power
//              balance), a soft bell sweeps 700 Hz..2.8 kHz at a slower
//              rate, and a tiny opposite delay wobble on each side.
//   Unison:    four copies of the voice (the mid), detuned up to +-25 cents
//              with two-head delay-line shifters, at 9..25 ms, spread
//              left/right; the detune drifts slowly.
//
// Speed 50 = each effect's natural rate; Speed moves it down or up on a
// log scale (see rateHz). Tone is a high shelf on the effect (50 = flat).
// Mix blends the effect with the dry signal; Mix 0 or the module off skips
// it entirely (bit-exact). Type changes fade out (25 ms), reset, switch and
// fade in. Filter updates run on a 32-sample grid that continues across
// blocks, so any buffer size sounds the same.
class FxModule
{
public:
    struct Settings
    {
        bool on = true;
        Params::FxType type = Params::FxType::Chorus;
        float amount = Params::fxAmountDefault;   // 0..100
        float speed = Params::fxSpeedDefault;     // 0..100
        float tone = Params::fxToneDefault;       // 0..100
        float mix = Params::fxMixDefault * 0.01f; // 0..1
    };

    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void setSettings (const Settings& s) noexcept { target = s; }
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    bool isActive() const noexcept { return active; }

    // The effect's modulation rate at a Speed setting (Hz).
    static double rateHz (Params::FxType type, float speed) noexcept;
    // Whether Speed does anything for this type (Telephone and Amp don't move).
    static bool usesSpeed (Params::FxType type) noexcept;

private:
    static constexpr int maxChannels = 2;
    static constexpr int controlInterval = 32;
    static constexpr int numUnisonVoices = 4;

    struct Biquad
    {
        ToneEQ::Coefficients c;
        double z1 = 0.0, z2 = 0.0;

        float run (float input) noexcept
        {
            const double x = input;
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;
            return (float) y;
        }

        void clear() noexcept { z1 = z2 = 0.0; }
    };

    struct Shifter
    {
        double phase = 0.5;
    };

    void processChunk (float* const* channels, int numChannels, int numSamples) noexcept;
    void startType (Params::FxType type) noexcept;
    void updateControls (float amount, float toneDb, double lfo2) noexcept;
    float readDelayed (int ch, double delaySamples) const noexcept;
    float readMid (double delaySamples) const noexcept;
    float shifted (Shifter& s, double centreSamples, double ratio) noexcept;
    float ampCurve (int ch, float x) noexcept;

    double sampleRate = 48000.0;
    int maxBlock = 256;
    Settings target;

    std::array<std::vector<float>, maxChannels> history;
    int historyMask = 0;
    int writePos = 0;
    juce::AudioBuffer<float> dryBuffer;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> amount, mix, fade;
    Params::FxType activeType = Params::FxType::Chorus;
    bool active = false, switching = false;

    double lfoPhase = 0.0, lfo2Phase = 0.0;
    int controlCounter = 0;
    float toneDbInUse = 0.0f;
    bool toneFlat = true;

    // Per-channel state.
    std::array<std::array<float, 6>, maxChannels> allpassState {};
    std::array<float, maxChannels> phaserLast {};
    std::array<Biquad, maxChannels> filterA, filterB, filterC, filterD, bell, toneShelf;
    std::array<double, maxChannels> adaaPrevious {};
    std::array<Shifter, numUnisonVoices> shifters;
    float ampDrive = 1.0f, ampOutputGain = 1.0f;
    float lastAmountForFilters = -1.0f;
};

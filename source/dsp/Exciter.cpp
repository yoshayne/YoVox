#include "Exciter.h"

#include <cmath>
#include <memory>

float Exciter::boostFor (float a) noexcept
{
    return Params::satExciteBoostAt100 * juce::jlimit (0.0f, 100.0f, a) * 0.01f;
}

ToneEQ::Coefficients Exciter::designBandPass (double rate, double frequencyHz, double q)
{
    // RBJ Audio EQ Cookbook band-pass with 0 dB peak gain.
    const double w0 = juce::MathConstants<double>::twoPi * juce::jmin (frequencyHz, 0.45 * rate) / rate;
    const double alpha = std::sin (w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    ToneEQ::Coefficients c;
    c.b0 = alpha / a0;
    c.b1 = 0.0;
    c.b2 = -alpha / a0;
    c.a1 = -2.0 * std::cos (w0) / a0;
    c.a2 = (1.0 - alpha) / a0;
    return c;
}

void Exciter::prepare (double newSampleRate, int /*maxBlockSize*/)
{
    sampleRate = newSampleRate;

    // The saturator's latency comes from its oversampling filters; an
    // identical (unused) set-up gives exactly the same number, so the
    // boost lines up with the saturator output whatever the sample rate.
    {
        juce::dsp::Oversampling<float> sameAsSaturator (
            (size_t) maxChannels, (size_t) Params::satOversamplingOrder,
            juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
            true,   // maximum filter quality
            true);  // whole-sample latency
        latencySamples = juce::roundToInt (sameAsSaturator.getLatencyInSamples());
    }

    const double centres[numAreas] = { Params::satExciteLowHz, Params::satExciteHighHz };
    for (auto& channel : areas)
        for (int a = 0; a < numAreas; ++a)
        {
            channel[(size_t) a].bandPass.c = designBandPass (sampleRate, centres[a], Params::satExciteQ);
            channel[(size_t) a].delay.assign ((size_t) juce::jmax (1, latencySamples), 0.0f);
        }

    auto coeffFor = [this] (double seconds) { return (float) std::exp (-1.0 / (seconds * sampleRate)); };
    shortAttack  = coeffFor (0.005);
    shortRelease = coeffFor (0.080);
    longRise     = coeffFor (0.4);
    longFall     = coeffFor (4.0);
    amount.reset (sampleRate, 0.03);

    reset();
}

void Exciter::clearState() noexcept
{
    for (auto& channel : areas)
        for (auto& area : channel)
            area.clear();
}

void Exciter::reset()
{
    clearState();
    active = target.on && target.amount > 0.0f;
    amount.setCurrentAndTargetValue (active ? target.amount : 0.0f);
    warmUpSamples = 0;
}

void Exciter::process (const float* const* input, float* const* output, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);
    const bool wanted = target.on && target.amount > 0.0f;

    if (! active && wanted)
    {
        // Start from clean filters, and add nothing until the delay lines
        // hold real signal and the band filters and followers have settled
        // (5 ms more), so the boost fades in on steady sound.
        active = true;
        clearState();
        amount.setCurrentAndTargetValue (0.0f);
        warmUpSamples = latencySamples + juce::roundToInt (0.005 * sampleRate);
    }

    if (! active)
        return; // nothing added: the output stays exactly as it was

    amount.setTargetValue (wanted ? juce::jlimit (0.0f, 100.0f, target.amount) : 0.0f);
    const int length = juce::jmax (1, latencySamples);

    for (int i = 0; i < numSamples; ++i)
    {
        float a = 0.0f;
        if (warmUpSamples > 0)
            --warmUpSamples;
        else
            a = amount.getNextValue();

        const float boost = boostFor (a);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = input[ch][i];
            float added = 0.0f;

            for (auto& area : areas[(size_t) ch])
            {
                // The area, before saturation, and its levels.
                const float band = area.bandPass.run (x);
                const float power = band * band;
                area.shortLevel = power + (power > area.shortLevel ? shortAttack : shortRelease) * (area.shortLevel - power);
                area.longLevel  = area.shortLevel + (area.shortLevel > area.longLevel ? longRise : longFall)
                                                    * (area.longLevel - area.shortLevel);
                if (area.longLevel < 1.0e-20f)
                {
                    area.shortLevel = area.longLevel = 0.0f; // silence: no denormals
                }

                // Ease off when the area is louder than its own average.
                float ease = 1.0f;
                if (area.shortLevel > area.longLevel && area.longLevel > 0.0f)
                    ease = juce::jmax (Params::satExciteMinEase,
                                       std::pow (area.longLevel / area.shortLevel, 0.5f * Params::satExciteEaseRatio));

                // The area as it was `latency` samples ago lines up with the
                // saturator output; the followers above are that much ahead.
                const float delayed = area.delay[(size_t) area.writeIndex];
                area.delay[(size_t) area.writeIndex] = band;
                if (++area.writeIndex >= length)
                    area.writeIndex = 0;

                added += ease * delayed;
            }

            output[ch][i] += boost * added;
        }
    }

    if (! wanted && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f && warmUpSamples == 0)
        active = false;
}

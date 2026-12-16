#include "Width.h"

#include <cmath>

double Width::pitchRatio (float cents, bool copyA) noexcept
{
    return std::pow (2.0, (copyA ? cents : -cents) / 1200.0);
}

void Width::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    // Longest read: copy B's average delay at maximum, plus half the
    // shifter window, plus the wander, plus room for the interpolator.
    const double longestMs = Params::dblDelayMaxMs * Params::dblSecondDelayRatio
                             + 0.5 * Params::dblShifterWindowMs + Params::dblWanderMs + 2.0;
    const int needed = (int) std::ceil (longestMs * 0.001 * sampleRate) + 8;
    int size = 1;
    while (size < needed)
        size <<= 1;

    history.assign ((size_t) size, 0.0f);
    mask = size - 1;
    writePos = 0;

    windowSamples = Params::dblShifterWindowMs * 0.001 * sampleRate;
    wanderSamples = Params::dblWanderMs * 0.001 * sampleRate;
    voices[0].wanderStep = Params::dblWanderHzLeft / sampleRate;
    voices[1].wanderStep = Params::dblWanderHzRight / sampleRate;

    amount.reset (sampleRate, 0.03);
    spread.reset (sampleRate, 0.03);
    delayMs.reset (sampleRate, 0.15);
    detune.reset (sampleRate, 0.05);

    meterCoeff = std::exp (-1.0 / (0.3 * sampleRate));

    reset();
}

void Width::reset()
{
    std::fill (history.begin(), history.end(), 0.0f);
    writePos = 0;

    for (auto& v : voices)
    {
        v.phase = 0.5;
        v.wanderPhase = 0.0;
    }
    voices[1].wanderPhase = 0.25; // the two copies wander out of step

    active = target.on && target.amount > 0.0f;
    amount.setCurrentAndTargetValue (active ? target.amount * 0.01f : 0.0f);
    spread.setCurrentAndTargetValue (target.spread * 0.01f);
    delayMs.setCurrentAndTargetValue (target.delayMs);
    detune.setCurrentAndTargetValue (target.detuneCents);

    sumLR = sumLL = sumRR = 0.0;
    correlation.store (1.0f, std::memory_order_relaxed);
}

float Width::readDelayed (double delaySamples) const noexcept
{
    // Cubic Hermite (Catmull-Rom) interpolation between the 4 nearest samples.
    const double position = (double) writePos - delaySamples;
    const double floorPos = std::floor (position);
    const float t = (float) (position - floorPos);
    const int i = (int) floorPos;

    const float y0 = history[(size_t) ((i - 1) & mask)];
    const float y1 = history[(size_t) (i & mask)];
    const float y2 = history[(size_t) ((i + 1) & mask)];
    const float y3 = history[(size_t) ((i + 2) & mask)];

    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

float Width::voiceSample (Voice& v, double centreDelaySamples, double ratio) noexcept
{
    // Read heads move through the window at the rate that plays the voice
    // back at `ratio` (a shrinking delay plays faster = higher).
    v.phase -= (ratio - 1.0) / windowSamples;
    v.phase -= std::floor (v.phase);

    v.wanderPhase += v.wanderStep;
    v.wanderPhase -= std::floor (v.wanderPhase);
    const double wander = wanderSamples * std::sin (juce::MathConstants<double>::twoPi * v.wanderPhase);

    const double p1 = v.phase;
    double p2 = p1 + 0.5;
    if (p2 >= 1.0)
        p2 -= 1.0;

    // sin^2 and cos^2: each head is silent where its delay jumps, and the
    // two gains always add up to exactly 1.
    const double s = std::sin (juce::MathConstants<double>::pi * p1);
    const float g1 = (float) (s * s);
    const float g2 = 1.0f - g1;

    const double base = centreDelaySamples + wander;
    float out = 0.0f;
    if (g1 > 0.0f) out += g1 * readDelayed (base + (p1 - 0.5) * windowSamples);
    if (g2 > 0.0f) out += g2 * readDelayed (base + (p2 - 0.5) * windowSamples);
    return out;
}

void Width::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (history.empty() || numSamples <= 0)
        return;

    const bool stereo = numChannels > 1;
    const bool wanted = target.on && target.amount > 0.0f;

    if (! active && wanted)
    {
        // Start silent and glide in; the history is already filled with the
        // real voice, so the copies start cleanly.
        active = true;
        amount.setCurrentAndTargetValue (0.0f);
        spread.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, target.spread * 0.01f));
        delayMs.setCurrentAndTargetValue (juce::jlimit (Params::dblDelayMinMs, Params::dblDelayMaxMs, target.delayMs));
        detune.setCurrentAndTargetValue (juce::jlimit (0.0f, Params::dblDetuneMaxCents, target.detuneCents));
        for (auto& v : voices)
            v.phase = 0.5;
    }

    if (active)
    {
        amount.setTargetValue (wanted ? juce::jlimit (0.0f, 1.0f, target.amount * 0.01f) : 0.0f);
        spread.setTargetValue (juce::jlimit (0.0f, 1.0f, target.spread * 0.01f));
        delayMs.setTargetValue (juce::jlimit (Params::dblDelayMinMs, Params::dblDelayMaxMs, target.delayMs));
        detune.setTargetValue (juce::jlimit (0.0f, Params::dblDetuneMaxCents, target.detuneCents));
    }

    float* left = channels[0];
    float* right = stereo ? channels[1] : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        // The voice the copies are made from: the centre of the input.
        history[(size_t) writePos] = stereo ? 0.5f * (left[i] + right[i]) : left[i];

        if (active)
        {
            const float a = amount.getNextValue();
            const float w = spread.getNextValue();
            const double delayA = delayMs.getNextValue() * 0.001 * sampleRate;
            const float cents = detune.getNextValue();

            const float copyA = voiceSample (voices[0], delayA, pitchRatio (cents, true));
            const float copyB = voiceSample (voices[1], delayA * Params::dblSecondDelayRatio, pitchRatio (cents, false));

            if (stereo)
            {
                const float wide = 0.5f * (1.0f + w), narrow = 0.5f * (1.0f - w);
                left[i]  += a * (wide * copyA + narrow * copyB);
                right[i] += a * (narrow * copyA + wide * copyB);
            }
            else
            {
                left[i] += a * 0.5f * (copyA + copyB);
            }
        }

        writePos = (writePos + 1) & mask;

        const double l = left[i], r = stereo ? (double) right[i] : l;
        sumLR = meterCoeff * sumLR + l * r;
        sumLL = meterCoeff * sumLL + l * l;
        sumRR = meterCoeff * sumRR + r * r;
    }

    if (active && ! wanted && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f)
        active = false;

    const double power = sumLL * sumRR;
    correlation.store (power > 1.0e-20 ? (float) juce::jlimit (-1.0, 1.0, sumLR / std::sqrt (power)) : 1.0f,
                       std::memory_order_relaxed);
}

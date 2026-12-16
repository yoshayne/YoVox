#include "Limiter.h"

#include <cmath>

void Limiter::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    lookahead = juce::jmax (1, (int) std::lround (Params::limiterLookaheadSeconds * sampleRate));
    window = lookahead + 1;
    ceiling = juce::Decibels::decibelsToGain (Params::limiterCeilingDb);
    releaseCoeff = std::exp (-1.0 / (Params::limiterReleaseSeconds * sampleRate));

    audioDelay.prepare (lookahead);

    minCapacity = window + 2;
    minValues.assign ((size_t) minCapacity, 1.0f);
    minIndices.assign ((size_t) minCapacity, 0);
    averageRing.assign ((size_t) lookahead, 1.0f);

    amount.reset (sampleRate, 0.02);
    reset();
}

void Limiter::reset()
{
    audioDelay.reset();
    minHead = minTail = 0;
    sampleIndex = 0;
    std::fill (averageRing.begin(), averageRing.end(), 1.0f);
    averagePos = 0;
    averageSum = (double) lookahead;
    belowOneCount = 0;
    released = 1.0;
    amount.setCurrentAndTargetValue (wantOn ? 1.0f : 0.0f);
    publishedReductionDb.store (0.0f, std::memory_order_relaxed);
}

void Limiter::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, 2);
    amount.setTargetValue (wantOn ? 1.0f : 0.0f);

    constexpr int chunk = 256;
    std::array<float, chunk> gains {};
    float maxReductionDb = 0.0f;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int count = juce::jmin (chunk, numSamples - start);

        // 1. The smooth gain for every sample, from the undelayed input.
        for (int i = 0; i < count; ++i)
        {
            float peak = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                peak = juce::jmax (peak, std::abs (channels[ch][start + i]));

            const float need = peak > ceiling ? ceiling / peak : 1.0f;

            // Sliding minimum over the last `window` samples.
            while (minTail != minHead)
            {
                const int back = (minTail - 1 + minCapacity) % minCapacity;
                if (minValues[(size_t) back] < need)
                    break;
                minTail = back;
            }

            minValues[(size_t) minTail] = need;
            minIndices[(size_t) minTail] = sampleIndex;
            minTail = (minTail + 1) % minCapacity;

            while (minIndices[(size_t) minHead] <= sampleIndex - window)
                minHead = (minHead + 1) % minCapacity;

            const double held = minValues[(size_t) minHead];
            ++sampleIndex;
            if (sampleIndex > (1 << 30))
            {
                // Keep the index from overflowing: shift every stored index.
                for (int k = minHead; k != minTail; k = (k + 1) % minCapacity)
                    minIndices[(size_t) k] -= (1 << 29);
                sampleIndex -= (1 << 29);
            }

            // Release: fall at once, rise back slowly.
            if (held < released)
                released = held;
            else
                released = held + releaseCoeff * (released - held);

            if (juce::exactlyEqual (held, 1.0) && released > 0.9999999)
                released = 1.0;

            // Moving average over the lookahead. The stored value is rounded
            // down to float, so it never exceeds the gain the release asked for.
            float stored = (float) released;
            if ((double) stored > released)
                stored = std::nextafter (stored, 0.0f);

            const float old = averageRing[(size_t) averagePos];
            averageRing[(size_t) averagePos] = stored;
            averagePos = (averagePos + 1) % lookahead;
            averageSum += (double) stored - (double) old;
            if (old < 1.0f) --belowOneCount;
            if (stored < 1.0f) ++belowOneCount;

            if (belowOneCount == 0)
            {
                averageSum = (double) lookahead; // exactly unity again (no drift)
                gains[(size_t) i] = 1.0f;
            }
            else
            {
                gains[(size_t) i] = juce::jmin (1.0f, (float) (averageSum / (double) lookahead));
            }
        }

        // 2. Delay the audio by the lookahead (always, on or off).
        float* part[2] = { channels[0] + start, numChannels > 1 ? channels[1] + start : nullptr };
        audioDelay.process (part, part, numChannels, count, lookahead);

        // 3. Apply.
        for (int i = 0; i < count; ++i)
        {
            const float a = amount.getNextValue();
            const float g = 1.0f + a * (gains[(size_t) i] - 1.0f);

            if (juce::exactlyEqual (g, 1.0f))
                continue;

            maxReductionDb = juce::jmax (maxReductionDb, -20.0f * std::log10 (g));
            const bool fullyOn = a >= 1.0f;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                float y = part[ch][i] * g;
                if (fullyOn)
                    y = juce::jlimit (-ceiling, ceiling, y);
                part[ch][i] = y;
            }
        }
    }

    publishedReductionDb.store (maxReductionDb, std::memory_order_relaxed);
}

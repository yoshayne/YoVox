#include "PitchDetector.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
    // Insertion sort of the first `count` values (count <= 5 here). Written
    // out because GCC 13 mis-reports std::sort on a part of a tiny array as
    // an out-of-bounds access (-Warray-bounds).
    template <size_t N>
    void sortFirst (std::array<float, N>& values, int count) noexcept
    {
        for (int i = 1; i < count && i < (int) N; ++i)
        {
            const float value = values[(size_t) i];
            int j = i - 1;
            while (j >= 0 && values[(size_t) j] > value)
            {
                values[(size_t) (j + 1)] = values[(size_t) j];
                --j;
            }
            values[(size_t) (j + 1)] = value;
        }
    }
}

void PitchDetector::prepare (double newSampleRate, int /*expectedBlockSize*/)
{
    sampleRate = newSampleRate;

    // Frame/hop sizes scale with sample rate so the window stays about the
    // same duration (SPEC_DSP.md 6.1's "1024-2048 samples at 48 kHz, hop
    // 128-256") whatever rate the host actually uses.
    const double scale = sampleRate / 48000.0;
    frameSize = (int) juce::jlimit (1024.0, 4096.0, std::round (2048.0 * scale / 2.0) * 2.0);
    hopSize = juce::jlimit (64, 1024, frameSize / 8);
    maxTau = frameSize / 2 - 1;

    ringBuffer.assign (static_cast<size_t> (frameSize), 0.0f);
    frameBuffer.assign (static_cast<size_t> (frameSize), 0.0f);
    cmnd.assign (static_cast<size_t> (maxTau + 1), 0.0f);

    analysisFilter.prepare (sampleRate, AnalysisFilter::cutoffForVoiceMaxHz (800.0, sampleRate));

    writePos = 0;
    samplesSinceLastHop = 0;
    totalSamplesSeen = 0;
    wasVoiced = false;
    historyCount = 0;
    historyWritePos = 0;
    f0History.fill (0.0f);

    publishedF0Hz.store (0.0f, std::memory_order_relaxed);
    publishedConfidence.store (0.0f, std::memory_order_relaxed);
    publishedVoiced.store (false, std::memory_order_relaxed);
    publishedAnalysisSamplePosition.store (0, std::memory_order_relaxed);
}

void PitchDetector::processBlock (const float* const* channelData, int numChannels, int numSamples,
                                   float voiceRangeMinHz, float voiceRangeMaxHz)
{
    analysisFilter.setCutoff (AnalysisFilter::cutoffForVoiceMaxHz ((double) voiceRangeMaxHz, sampleRate));

    for (int i = 0; i < numSamples; ++i)
    {
        float monoSample = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            monoSample += channelData[ch][i];

        // Analyse a low-passed copy: breath noise removed, pitch kept.
        monoSample = analysisFilter.process (monoSample);

        ringBuffer[static_cast<size_t> (writePos)] = monoSample;
        writePos = (writePos + 1) % frameSize;
        ++samplesSinceLastHop;
        ++totalSamplesSeen;

        if (samplesSinceLastHop >= hopSize && totalSamplesSeen >= frameSize)
        {
            samplesSinceLastHop = 0;

            // writePos is about to overwrite the oldest sample next, so it's
            // also the index the oldest sample currently sits at - copy the
            // ring buffer out in [oldest .. newest] order for the analysis.
            const int firstPartLen = frameSize - writePos;
            std::copy (ringBuffer.begin() + writePos, ringBuffer.end(), frameBuffer.begin());
            std::copy (ringBuffer.begin(), ringBuffer.begin() + writePos, frameBuffer.begin() + firstPartLen);

            runAnalysis (voiceRangeMinHz, voiceRangeMaxHz);
        }
    }
}

void PitchDetector::runAnalysis (float voiceRangeMinHz, float voiceRangeMaxHz)
{
    // Window length fixed so that j + tau never exceeds frameSize - 1 for any
    // tau up to maxTau (SPEC_DSP.md 6.1).
    const int window = frameSize - maxTau;

    // 1) Difference function d(tau), stored temporarily in cmnd[].
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        float sum = 0.0f;
        for (int j = 0; j < window; ++j)
        {
            const float diff = frameBuffer[static_cast<size_t> (j)] - frameBuffer[static_cast<size_t> (j + tau)];
            sum += diff * diff;
        }
        cmnd[static_cast<size_t> (tau)] = sum;
    }

    // 2) Cumulative mean normalised difference, overwriting d(tau) in place.
    cmnd[0] = 1.0f;
    float runningSum = 0.0f;
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        const float dTau = cmnd[static_cast<size_t> (tau)];
        runningSum += dTau;
        cmnd[static_cast<size_t> (tau)] = runningSum > 1.0e-9f ? dTau * (float) tau / runningSum : 1.0f;
    }

    const int searchTauMin = juce::jlimit (1, maxTau, (int) std::round (sampleRate / (double) voiceRangeMaxHz));
    const int searchTauMax = juce::jlimit (searchTauMin + 1, maxTau, (int) std::round (sampleRate / (double) voiceRangeMinHz));

    // 3) Absolute-threshold search: first dip below threshold that's a local
    // minimum; otherwise fall back to the global minimum in range.
    int bestTau = -1;
    for (int tau = searchTauMin; tau <= searchTauMax; ++tau)
    {
        if (cmnd[static_cast<size_t> (tau)] < absoluteThreshold
            && (tau == searchTauMax || cmnd[static_cast<size_t> (tau)] <= cmnd[static_cast<size_t> (tau + 1)]))
        {
            bestTau = tau;
            break;
        }
    }

    if (bestTau < 0)
    {
        float bestVal = std::numeric_limits<float>::max();
        for (int tau = searchTauMin; tau <= searchTauMax; ++tau)
        {
            if (cmnd[static_cast<size_t> (tau)] < bestVal)
            {
                bestVal = cmnd[static_cast<size_t> (tau)];
                bestTau = tau;
            }
        }
    }

    // 4) Parabolic interpolation around bestTau for sub-sample accuracy.
    float interpolatedTau = (float) bestTau;
    if (bestTau > searchTauMin && bestTau < maxTau)
    {
        const float s0 = cmnd[static_cast<size_t> (bestTau - 1)];
        const float s1 = cmnd[static_cast<size_t> (bestTau)];
        const float s2 = cmnd[static_cast<size_t> (bestTau + 1)];
        const float denom = s0 - 2.0f * s1 + s2;
        if (std::abs (denom) > 1.0e-9f)
            interpolatedTau += 0.5f * (s0 - s2) / denom;
    }

    float f0Candidate = (float) sampleRate / interpolatedTau;
    float confidenceCandidate = juce::jlimit (0.0f, 1.0f, 1.0f - cmnd[static_cast<size_t> (bestTau)]);

    // 5) Octave-jump rejection against the recent voiced-pitch history.
    if (historyCount > 0)
    {
        std::array<float, historySize> sorted = f0History;
        sortFirst (sorted, historyCount);
        const float historyMedian = sorted[static_cast<size_t> (historyCount / 2)];

        if (historyMedian > 0.0f)
        {
            const float ratio = f0Candidate / historyMedian;

            if (ratio > 1.8f && ratio < 2.2f)
            {
                const int altTau = bestTau * 2;
                if (altTau <= maxTau && cmnd[static_cast<size_t> (altTau)] < absoluteThreshold * 1.5f)
                {
                    f0Candidate = (float) sampleRate / (float) altTau;
                    confidenceCandidate = juce::jlimit (0.0f, 1.0f, 1.0f - cmnd[static_cast<size_t> (altTau)]);
                }
            }
            else if (ratio > 0.45f && ratio < 0.55f)
            {
                const int altTau = bestTau / 2;
                if (altTau >= searchTauMin && cmnd[static_cast<size_t> (altTau)] < absoluteThreshold * 1.5f)
                {
                    f0Candidate = (float) sampleRate / (float) altTau;
                    confidenceCandidate = juce::jlimit (0.0f, 1.0f, 1.0f - cmnd[static_cast<size_t> (altTau)]);
                }
            }
        }
    }

    // 6) Voicing hysteresis (SPEC_DSP.md 6.1): a higher bar to become voiced
    // than to stay voiced, so a borderline signal doesn't flicker.
    const bool voicedNow = wasVoiced ? (confidenceCandidate >= voicedOffConfidence)
                                      : (confidenceCandidate >= voicedOnConfidence);
    wasVoiced = voicedNow;

    // 7) Median filter (3-5 frames) on f0, and the published result. Never
    // fabricate a pitch for unvoiced audio (SPEC_DSP.md 6.1).
    float f0ToPublish = 0.0f;
    if (voicedNow)
    {
        f0History[static_cast<size_t> (historyWritePos)] = f0Candidate;
        historyWritePos = (historyWritePos + 1) % historySize;
        if (historyCount < historySize)
            ++historyCount;

        std::array<float, historySize> sortedNow = f0History;
        sortFirst (sortedNow, historyCount);
        f0ToPublish = sortedNow[static_cast<size_t> (historyCount / 2)];
    }
    else
    {
        historyCount = 0;
        historyWritePos = 0;
    }

    publishedF0Hz.store (f0ToPublish, std::memory_order_relaxed);
    publishedConfidence.store (confidenceCandidate, std::memory_order_relaxed);
    publishedVoiced.store (voicedNow, std::memory_order_relaxed);
    publishedAnalysisSamplePosition.store (totalSamplesSeen, std::memory_order_relaxed);
}

PitchDetector::Snapshot PitchDetector::getSnapshot() const noexcept
{
    Snapshot s;
    s.f0Hz = publishedF0Hz.load (std::memory_order_relaxed);
    s.confidence = publishedConfidence.load (std::memory_order_relaxed);
    s.voiced = publishedVoiced.load (std::memory_order_relaxed);
    s.analysisSamplePosition = publishedAnalysisSamplePosition.load (std::memory_order_relaxed);
    return s;
}

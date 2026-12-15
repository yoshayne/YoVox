#include "PitchCorrector.h"

#include <cmath>

namespace
{
    // 1.0 at offset 0, 0.0 at offset == +-halfWidth: a Hann window spanning a
    // 2-period grain at 50% overlap, which keeps constant-overlap-add (COLA)
    // unity gain in the no-shift case (SPEC_DSP.md 6.3).
    float hannWindow (int offset, int halfWidth)
    {
        if (halfWidth <= 0)
            return offset == 0 ? 1.0f : 0.0f;

        const float x = (float) offset / (float) halfWidth;
        return 0.5f * (1.0f + std::cos (juce::MathConstants<float>::pi * x));
    }
}

void PitchCorrector::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    // Latency budget (SPEC_DSP.md 5 and 7): sized from a 60Hz floor so both
    // modes' buffers - and the grain lookahead PSOLA needs - fit inside the
    // reported latency, whichever latencyMode is actually selected. Buffers
    // are always sized for the larger (High-Quality) case so switching modes
    // live never reallocates.
    maxPeriodSamples = (int) std::ceil (sampleRate / 60.0);
    lowLatencySamples = (int) std::ceil (1.25 * (double) maxPeriodSamples);
    highLatencySamples = (int) std::ceil (2.5 * (double) maxPeriodSamples);
    capacity = highLatencySamples + maxPeriodSamples + 64;

    inputHistory.prepare (maxChannels, capacity - 1);
    for (auto& channelAccumulator : olaAccumulator)
        channelAccumulator.assign ((size_t) capacity, 0.0f);

    totalSamplesWritten = 0;
    analysisPhase = 0.0f;
    synthesisPhase = 0.0f;
    lastAnalysisMarkPosition = -1;
    lastAnalysisMarkPeriod = maxPeriodSamples;

    hasLastTarget = false;
    lastTargetMidi = 69;
    detectedF0Hz = 0.0f;
    detectedVoiced = false;

    lastRetuneSpeedMs = -1.0f;
    correctionCentsSmoother.reset (sampleRate, Params::retuneSpeedDefaultMs / 1000.0);
    correctionCentsSmoother.setCurrentAndTargetValue (0.0f);

    // Fixed short crossfade for voiced/unvoiced and bypass transitions - not
    // tied to the user's retuneSpeed, which governs pitch glide, not gain.
    voicedGainSmoother.reset (sampleRate, 0.005);
    voicedGainSmoother.setCurrentAndTargetValue (0.0f);

    publishedTargetF0Hz.store (0.0f);
    publishedCentsDeviation.store (0.0f);
    publishedCorrectionCents.store (0.0f);
    publishedCorrectedF0Hz.store (0.0f);
}

int PitchCorrector::getLatencySamples (Params::LatencyMode mode) const noexcept
{
    return mode == Params::LatencyMode::Low ? lowLatencySamples : highLatencySamples;
}

void PitchCorrector::setQuantiserParams (int newKeyIndex, int newScaleIndex, const std::array<bool, 12>& newNoteMask,
                                          float newAmountPercent, float newRetuneSpeedMs, float newRefTuningHz)
{
    keyIndex = newKeyIndex;
    scaleIndex = newScaleIndex;
    noteMask = newNoteMask;
    amountPercent = newAmountPercent;
    refTuningHz = newRefTuningHz;

    // Only touch the smoother's ramp length when the knob actually moved -
    // reset() snaps its current value to the target, so calling it every
    // block would defeat the smoothing it's there to provide.
    if (! juce::exactlyEqual (newRetuneSpeedMs, lastRetuneSpeedMs))
    {
        correctionCentsSmoother.reset (sampleRate, (double) juce::jmax (0.0f, newRetuneSpeedMs) / 1000.0);
        lastRetuneSpeedMs = newRetuneSpeedMs;
    }
}

void PitchCorrector::setDetectedPitch (float f0Hz, bool voiced)
{
    detectedF0Hz = f0Hz;
    detectedVoiced = voiced;

    if (! voiced || f0Hz <= 0.0f)
    {
        // Nothing to correct while unvoiced (SPEC_DSP.md 6.2) - publish zeros
        // rather than stale numbers so the Studio display doesn't lie.
        publishedTargetF0Hz.store (0.0f);
        publishedCentsDeviation.store (0.0f);
        return;
    }

    const float detectedMidi = 69.0f + 12.0f * std::log2 (f0Hz / refTuningHz);
    const int candidateMidi = findNearestAllowedMidiNote (detectedMidi, keyIndex, scaleIndex, noteMask);

    int targetMidi = candidateMidi;
    if (hasLastTarget && lastTargetMidi != candidateMidi)
    {
        // Hysteresis: keep the previous target unless the new candidate is
        // clearly closer, so a pitch sitting on a scale-degree midpoint
        // doesn't flip-flop every analysis frame (SPEC_DSP.md 6.2).
        const float distanceToLast = std::abs (detectedMidi - (float) lastTargetMidi);
        const float distanceToCandidate = std::abs (detectedMidi - (float) candidateMidi);
        if (distanceToCandidate + 0.15f >= distanceToLast)
            targetMidi = lastTargetMidi;
    }

    lastTargetMidi = targetMidi;
    hasLastTarget = true;

    const float targetF0 = refTuningHz * std::pow (2.0f, ((float) targetMidi - 69.0f) / 12.0f);
    const float centsDeviation = (detectedMidi - (float) targetMidi) * 100.0f;
    const float rawCorrectionCents = -centsDeviation * (amountPercent / 100.0f);

    correctionCentsSmoother.setTargetValue (rawCorrectionCents);

    publishedTargetF0Hz.store (targetF0);
    publishedCentsDeviation.store (centsDeviation);
}

int PitchCorrector::findNearestAllowedMidiNote (float detectedMidi, int keyIndex, int scaleIndex,
                                                 const std::array<bool, 12>& noteMask)
{
    const int centreMidi = juce::roundToInt (detectedMidi);

    for (int radius = 0; radius <= 12; ++radius)
    {
        for (int sign : { 1, -1 })
        {
            if (radius == 0 && sign == -1)
                continue;

            const int candidate = centreMidi + sign * radius;
            const int pitchClass = ((candidate % 12) + 12) % 12;
            if (Params::isPitchClassAllowed (pitchClass, keyIndex, scaleIndex, noteMask))
                return candidate;
        }
    }

    return centreMidi; // unreachable in practice - every scale has at least one allowed note
}

void PitchCorrector::processSample (const float* inputSample, float* outputSample, float* dryDelayed,
                                     int numChannels, Params::LatencyMode mode, bool moduleOn)
{
    const int currentLatency = getLatencySamples (mode);
    const int activeChannels = juce::jmin (numChannels, maxChannels);

    for (int ch = 0; ch < activeChannels; ++ch)
        inputHistory.writeSample (ch, inputSample[ch]);

    // Analysis marking: remember where (in the input timeline) the most
    // recent f0-synchronous mark fell, via a phase accumulator rather than
    // true glottal-closure-instant detection (SPEC_DSP.md 6.3's documented
    // simplification). Guarded against f0<=0 (unvoiced/silence).
    if (moduleOn && detectedVoiced && detectedF0Hz > 0.0f)
    {
        const float period = (float) sampleRate / detectedF0Hz;
        analysisPhase += 1.0f / period;
        if (analysisPhase >= 1.0f)
        {
            analysisPhase -= 1.0f;
            lastAnalysisMarkPosition = totalSamplesWritten;
            lastAnalysisMarkPeriod = juce::jlimit (1, maxPeriodSamples, juce::roundToInt (period));
        }
    }
    else
    {
        analysisPhase = 0.0f;
    }

    voicedGainSmoother.setTargetValue ((moduleOn && detectedVoiced) ? 1.0f : 0.0f);
    const float gain = voicedGainSmoother.getNextValue();

    const float smoothedCorrectionCents = correctionCentsSmoother.getNextValue();
    const float correctedF0 = (moduleOn && detectedVoiced && detectedF0Hz > 0.0f)
                                   ? detectedF0Hz * std::pow (2.0f, smoothedCorrectionCents / 1200.0f)
                                   : 0.0f;

    // Synthesis marking: emit one Hann-windowed grain per corrected-pitch
    // period, overlap-added into olaAccumulator around "now" in the input
    // timeline (SPEC_DSP.md 6.3). The grain is deliberately drawn from just
    // the single most-recently-remembered analysis mark, not a multi-mark
    // nearest-neighbour search.
    if (correctedF0 > 0.0f && lastAnalysisMarkPosition >= 0)
    {
        const float synthesisPeriod = (float) sampleRate / correctedF0;
        synthesisPhase += 1.0f / synthesisPeriod;
        if (synthesisPhase >= 1.0f)
        {
            synthesisPhase -= 1.0f;
            const int halfWidth = lastAnalysisMarkPeriod;

            for (int offset = -halfWidth; offset <= halfWidth; ++offset)
            {
                const juce::int64 srcPos = lastAnalysisMarkPosition + (juce::int64) offset;
                const juce::int64 srcDelay = totalSamplesWritten - srcPos;
                if (srcDelay < 0 || srcDelay >= inputHistory.getCapacity())
                    continue; // leading/trailing edge truncated rather than reading unwritten history

                const float window = hannWindow (offset, halfWidth);
                const int dstIndex = ringIndex (totalSamplesWritten + (juce::int64) offset);

                for (int ch = 0; ch < activeChannels; ++ch)
                    olaAccumulator[(size_t) ch][(size_t) dstIndex] += inputHistory.readDelayed (ch, (int) srcDelay) * window;
            }
        }
    }
    else
    {
        synthesisPhase = 0.0f;
    }

    const int outIndex = ringIndex (totalSamplesWritten - (juce::int64) currentLatency);

    for (int ch = 0; ch < activeChannels; ++ch)
    {
        const float dry = inputHistory.readDelayed (ch, currentLatency);
        dryDelayed[ch] = dry;

        const float shifted = olaAccumulator[(size_t) ch][(size_t) outIndex];
        olaAccumulator[(size_t) ch][(size_t) outIndex] = 0.0f; // consumed - clear the slot for its next lap

        outputSample[ch] = gain * shifted + (1.0f - gain) * dry;
    }

    for (int ch = activeChannels; ch < numChannels; ++ch)
    {
        outputSample[ch] = inputSample[ch];
        dryDelayed[ch] = inputSample[ch];
    }

    publishedCorrectionCents.store (smoothedCorrectionCents);
    publishedCorrectedF0Hz.store (correctedF0);

    inputHistory.advance();
    ++totalSamplesWritten;
}

PitchCorrector::Snapshot PitchCorrector::getSnapshot() const noexcept
{
    Snapshot snapshot;
    snapshot.targetF0Hz = publishedTargetF0Hz.load();
    snapshot.centsDeviation = publishedCentsDeviation.load();
    snapshot.correctionCents = publishedCorrectionCents.load();
    snapshot.correctedF0Hz = publishedCorrectedF0Hz.load();
    return snapshot;
}

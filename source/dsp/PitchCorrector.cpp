#include "PitchCorrector.h"

#include <cmath>
#include <limits>

namespace
{
    // Summed window weight at which the output is fully the shifted signal.
    // Below it (only at the soft edges of a voiced region) the output fades
    // towards the latency-aligned dry signal instead.
    constexpr float fullWetWeight = 0.125f;
}

void PitchCorrector::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    // Latency budget (SPEC_DSP.md 5 and 7): sized from a 60Hz floor.
    // Buffers are always sized for the larger (High-Quality) case so
    // switching modes live never reallocates. See DSP_NOTES.md for how the
    // grain timing fits inside each mode's latency.
    maxPeriodSamples = (int) std::ceil (sampleRate / 60.0);
    maxGrainHalfWidth = 2 * maxPeriodSamples;
    lowLatencySamples = (int) std::ceil (1.25 * (double) maxPeriodSamples);
    highLatencySamples = (int) std::ceil (2.5 * (double) maxPeriodSamples);

    // Oldest input a grain can read: latency + one period back to the
    // nearest mark + one grain half-width, plus headroom. The accumulators
    // must likewise span the output tap (latency back) to the far edge of a
    // freshly placed grain (one half-width ahead).
    capacity = highLatencySamples + 3 * maxPeriodSamples + maxGrainHalfWidth + 64;

    inputHistory.prepare (maxChannels, capacity - 1);
    for (auto& channelAccumulator : olaAccumulator)
        channelAccumulator.assign ((size_t) capacity, 0.0f);
    weightAccumulator.assign ((size_t) capacity, 0.0f);

    totalSamplesWritten = 0;
    analysisPhase = 0.0f;
    analysisPeriod = (float) maxPeriodSamples;
    clearMarks();
    synthesisActive = false;
    nextSynthesisPosition = 0.0;

    hasLastTarget = false;
    lastTargetMidi = 69;
    detectedF0Hz = 0.0f;
    detectedVoiced = false;

    lastRetuneSpeedMs = -1.0f;
    correctionCentsSmoother.reset (sampleRate, Params::retuneSpeedDefaultMs / 1000.0);
    correctionCentsSmoother.setCurrentAndTargetValue (0.0f);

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

void PitchCorrector::pushMark (double position) noexcept
{
    markPositions[(size_t) markWriteIndex] = position;
    markWriteIndex = (markWriteIndex + 1) % maxMarks;
    markCount = juce::jmin (markCount + 1, maxMarks);
}

void PitchCorrector::clearMarks() noexcept
{
    markWriteIndex = 0;
    markCount = 0;
}

void PitchCorrector::runSynthesis (juce::int64 now, int currentLatency, int activeChannels, float ratio)
{
    if (markCount == 0)
        return;

    if (! synthesisActive)
    {
        // Start the synthesis timeline exactly on an analysis mark, so that
        // at zero correction every later synthesis mark lands exactly on an
        // analysis mark too (wet == delayed dry; no comb filter with Mix).
        nextSynthesisPosition = getMark (markCount - 1);
        synthesisActive = true;
    }

    const double nowD = (double) now;
    const double outputTap = (double) (now - (juce::int64) currentLatency);

    // A handful of grains per sample at most (only after a stall); the
    // guard just keeps the loop bounded on the audio thread.
    for (int guard = 0; guard < 8; ++guard)
    {
        const double s = nextSynthesisPosition;
        if (s > nowD)
            return; // this synthesis mark isn't reached yet

        // Nearest analysis mark to s, and the spacing around it (its local
        // period). Marks are stored in time order, oldest first.
        int nearestIndex = 0;
        double nearestDistance = std::numeric_limits<double>::max();
        for (int i = 0; i < markCount; ++i)
        {
            const double distance = std::abs (getMark (i) - s);
            if (distance < nearestDistance)
            {
                nearestDistance = distance;
                nearestIndex = i;
            }
        }

        const double a = getMark (nearestIndex);
        const bool hasNewer = nearestIndex < markCount - 1;
        const bool hasOlder = nearestIndex > 0;

        double spacing = (double) analysisPeriod;
        if (hasNewer)
            spacing = getMark (nearestIndex + 1) - a;
        else if (hasOlder)
            spacing = a - getMark (nearestIndex - 1);
        spacing = juce::jlimit (2.0, (double) maxPeriodSamples, spacing);

        const double synthesisPeriod = spacing / (double) ratio;
        const double desiredHalfWidth = juce::jlimit (2.0, (double) maxGrainHalfWidth, synthesisPeriod);

        // Room limits: the grain's newest input sample (plus two for the
        // interpolator) must already exist, and its leading output edge
        // must not have been read by the output tap yet (the tap reads
        // `outputTap` later this same sample, so that slot still counts).
        const double inputRoom = nowD - 2.0 - a;
        const double outputRoom = s - outputTap;

        // Ready when the whole grain's input exists and the mark after `a`
        // is known (so the next synthesis mark can be placed exactly).
        // Otherwise wait - unless waiting any longer would let the output
        // tap overtake the grain's leading edge, in which case place a
        // narrower (still symmetric) grain now.
        const bool nextMarkKnown = hasNewer || (nowD - s) >= (double) analysisPeriod;
        const bool fullyReady = nextMarkKnown && inputRoom >= desiredHalfWidth;
        const bool mustPlaceNow = (outputRoom - 1.0) < desiredHalfWidth;

        if (! fullyReady && ! mustPlaceNow)
            return;

        const double halfWidth = juce::jmin (desiredHalfWidth, inputRoom, outputRoom);
        const double oldestRead = nowD - (a - halfWidth) + 2.0;

        if (halfWidth >= 2.0 && oldestRead < (double) (inputHistory.getCapacity() - 1))
        {
            // Every output sample j of this grain reads the input at
            // a + (j - s). That offset has the same fractional part for the
            // whole grain, so the 4-point Lagrange interpolation weights
            // are computed once. At zero correction the offset is a whole
            // number and the interpolator returns the input sample exactly.
            const double sourceOffset = a - s;
            const double offsetFloor = std::floor (sourceOffset);
            const float frac = (float) (sourceOffset - offsetFloor);
            const int offsetWhole = (int) offsetFloor;

            const float cm1 = -frac * (frac - 1.0f) * (frac - 2.0f) / 6.0f;
            const float c0  = (frac + 1.0f) * (frac - 1.0f) * (frac - 2.0f) / 2.0f;
            const float c1  = -(frac + 1.0f) * frac * (frac - 2.0f) / 2.0f;
            const float c2  = (frac + 1.0f) * frac * (frac - 1.0f) / 6.0f;

            const juce::int64 firstJ = (juce::int64) std::ceil (s - halfWidth);
            const juce::int64 lastJ = (juce::int64) std::floor (s + halfWidth);
            const float inverseHalfWidth = (float) (1.0 / halfWidth);

            // First pass: overlap-add the windowed grain and note its
            // window-weighted mean per channel.
            std::array<double, maxChannels> weightedSum {};
            double windowSum = 0.0;

            for (juce::int64 j = firstJ; j <= lastJ; ++j)
            {
                const float x = (float) ((double) j - s) * inverseHalfWidth;
                const float window = 0.5f * (1.0f + std::cos (juce::MathConstants<float>::pi * x));
                if (window <= 0.0f)
                    continue;

                // Input sample at whole position j + offsetWhole, expressed
                // as a delay back from `now`.
                const int delay0 = (int) (now - (j + offsetWhole));
                const int dstIndex = ringIndex (j);

                weightAccumulator[(size_t) dstIndex] += window;
                windowSum += (double) window;

                for (int ch = 0; ch < activeChannels; ++ch)
                {
                    const float xm1 = inputHistory.readDelayed (ch, delay0 + 1);
                    const float x0  = inputHistory.readDelayed (ch, delay0);
                    const float x1  = inputHistory.readDelayed (ch, delay0 - 1);
                    const float x2  = inputHistory.readDelayed (ch, delay0 - 2);
                    const float sample = cm1 * xm1 + c0 * x0 + c1 * x1 + c2 * x2;
                    olaAccumulator[(size_t) ch][(size_t) dstIndex] += sample * window;
                    weightedSum[(size_t) ch] += (double) (sample * window);
                }
            }

            // Second pass: make the grain zero-mean. A two-period grain cut
            // at an arbitrary phase has a small average offset; summed over
            // many grains that offset becomes a DC/sub-bass component that
            // the input never had (measured in PitchShiftQualityTests).
            if (windowSum > 0.0)
            {
                for (int ch = 0; ch < activeChannels; ++ch)
                {
                    const float mean = (float) (weightedSum[(size_t) ch] / windowSum);

                    for (juce::int64 j = firstJ; j <= lastJ; ++j)
                    {
                        const float x = (float) ((double) j - s) * inverseHalfWidth;
                        const float window = 0.5f * (1.0f + std::cos (juce::MathConstants<float>::pi * x));
                        if (window > 0.0f)
                            olaAccumulator[(size_t) ch][(size_t) ringIndex (j)] -= mean * window;
                    }
                }
            }
        }

        nextSynthesisPosition += synthesisPeriod;
    }
}

void PitchCorrector::processSample (const float* inputSample, float* outputSample, float* dryDelayed,
                                     int numChannels, Params::LatencyMode mode, bool moduleOn)
{
    const int currentLatency = getLatencySamples (mode);
    const int activeChannels = juce::jmin (numChannels, maxChannels);
    const juce::int64 now = totalSamplesWritten;

    for (int ch = 0; ch < activeChannels; ++ch)
        inputHistory.writeSample (ch, inputSample[ch]);

    const bool shifting = moduleOn && detectedVoiced && detectedF0Hz > 0.0f;

    const float smoothedCorrectionCents = correctionCentsSmoother.getNextValue();
    const float ratio = juce::jlimit (0.5f, 2.0f, std::pow (2.0f, smoothedCorrectionCents / 1200.0f));
    const float correctedF0 = shifting ? detectedF0Hz * ratio : 0.0f;

    if (shifting)
    {
        // Analysis marking: one mark per detected period, via a phase
        // accumulator (a documented simplification of glottal-pulse
        // detection - any consistent phase works for TD-PSOLA as long as
        // the marks are one true period apart). The first voiced sample
        // gets a mark immediately.
        analysisPeriod = juce::jlimit (2.0f, (float) maxPeriodSamples, (float) sampleRate / detectedF0Hz);

        if (markCount == 0)
        {
            pushMark ((double) now);
            analysisPhase = 0.0f;
        }
        else
        {
            analysisPhase += 1.0f / analysisPeriod;
            if (analysisPhase >= 1.0f)
            {
                // The exact crossing fell a fraction of a sample before now.
                analysisPhase -= 1.0f;
                pushMark ((double) now - (double) analysisPhase * (double) analysisPeriod);
            }
        }

        runSynthesis (now, currentLatency, activeChannels, ratio);
    }
    else
    {
        // Unvoiced, silent or module off: no new grains. Grains already
        // placed still play out and fade into the dry signal.
        clearMarks();
        analysisPhase = 0.0f;
        synthesisActive = false;
    }

    const int outIndex = ringIndex (now - (juce::int64) currentLatency);
    const float weight = weightAccumulator[(size_t) outIndex];
    weightAccumulator[(size_t) outIndex] = 0.0f; // consumed - clear the slot for its next lap
    const float wetAmount = juce::jmin (1.0f, weight / fullWetWeight);

    for (int ch = 0; ch < activeChannels; ++ch)
    {
        const float dry = inputHistory.readDelayed (ch, currentLatency);
        dryDelayed[ch] = dry;

        const float accumulated = olaAccumulator[(size_t) ch][(size_t) outIndex];
        olaAccumulator[(size_t) ch][(size_t) outIndex] = 0.0f;

        // Normalising by the summed window weight keeps the level even
        // however the grains overlap; it is a weighted average of whole
        // input periods, so it can never exceed the input's own peaks.
        const float wet = weight > 1.0e-6f ? accumulated / weight : dry;
        outputSample[ch] = wetAmount * wet + (1.0f - wetAmount) * dry;
    }

    for (int ch = activeChannels; ch < numChannels; ++ch)
    {
        outputSample[ch] = inputSample[ch];
        dryDelayed[ch] = inputSample[ch];
    }

    publishedCorrectionCents.store (shifting ? smoothedCorrectionCents : 0.0f);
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

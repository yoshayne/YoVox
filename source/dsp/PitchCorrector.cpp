#include "PitchCorrector.h"

#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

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
    analysisHistory.prepare (1, capacity - 1);
    analysisFilter.prepare (sampleRate, AnalysisFilter::cutoffForVoiceMaxHz ((double) voiceMaxHz, sampleRate));
    for (auto& channelAccumulator : olaAccumulator)
        channelAccumulator.assign ((size_t) capacity, 0.0f);
    weightAccumulator.assign ((size_t) capacity, 0.0f);

    // Local-period search window (one period) plus the longest lag searched.
    monoScratch.assign ((size_t) (3 * maxPeriodSamples + 8), 0.0f);
    lagScores.assign ((size_t) (2 * maxPeriodSamples + 8), 0.0);

    framePeriodSamples = juce::jmax (1, (int) std::lround (sampleRate * 0.005));
    samplesUntilNextFrame = 0;
    frameFifo.reset();
    trackerLevel = 0.0;
    lastFrameDetectedMidi = -1.0f;
    lastFrameCorrectionCents = 0.0f;
    expressionStateValid = false;

    totalSamplesWritten = 0;
    clearMarks();
    lastSmoothedCents = 0.0f;
    synthesisActive = false;
    nextSynthesisPosition = 0.0;

    hasLastTarget = false;
    lastTargetMidi = 69;
    detectedF0Hz = 0.0f;
    detectedVoiced = false;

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
    retuneSpeedMs = juce::jmax (0.0f, newRetuneSpeedMs);
}

void PitchCorrector::setExpressionParams (float newFlexTunePercent, float newHumanizePercent,
                                          float newVoiceMinHz, float newVoiceMaxHz)
{
    flexTunePercent = juce::jlimit (0.0f, 100.0f, newFlexTunePercent);
    humanizePercent = juce::jlimit (0.0f, 100.0f, newHumanizePercent);
    voiceMinHz = juce::jmax (20.0f, newVoiceMinHz);
    voiceMaxHz = juce::jmax (voiceMinHz * 1.5f, newVoiceMaxHz);
    analysisFilter.setCutoff (AnalysisFilter::cutoffForVoiceMaxHz ((double) voiceMaxHz, sampleRate));
}

void PitchCorrector::pushFrame (bool voiced) noexcept
{
    PitchFrame frame;
    frame.voiced = voiced && lastFrameDetectedMidi > 0.0f;
    if (frame.voiced)
    {
        frame.detectedMidi = lastFrameDetectedMidi;
        frame.correctedMidi = lastFrameDetectedMidi + lastFrameCorrectionCents / 100.0f;
        frame.targetMidi = lastTargetMidi;
    }

    // If the UI isn't draining (editor closed), frames are simply dropped.
    const auto scope = frameFifo.write (1);
    if (scope.blockSize1 > 0)
        frameBuffer[(size_t) scope.startIndex1] = frame;
    else if (scope.blockSize2 > 0)
        frameBuffer[(size_t) scope.startIndex2] = frame;
}

int PitchCorrector::popFrames (PitchFrame* destination, int maxFrames)
{
    const auto scope = frameFifo.read (juce::jmin (maxFrames, frameFifo.getNumReady()));
    int copied = 0;
    for (int i = 0; i < scope.blockSize1; ++i)
        destination[copied++] = frameBuffer[(size_t) (scope.startIndex1 + i)];
    for (int i = 0; i < scope.blockSize2; ++i)
        destination[copied++] = frameBuffer[(size_t) (scope.startIndex2 + i)];
    return copied;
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

    // While cycles are being marked, advanceMarks() chooses the note per
    // cycle; this block-rate estimate only seeds it at a voiced onset.
    if (markCount == 0)
        chooseTargetNote (detectedMidi);

    const int targetMidi = lastTargetMidi;

    // Display values (block rate); the correction itself is per cycle.
    const float targetF0 = refTuningHz * std::pow (2.0f, ((float) targetMidi - 69.0f) / 12.0f);
    const float centsDeviation = (detectedMidi - (float) targetMidi) * 100.0f;

    publishedTargetF0Hz.store (targetF0);
    publishedCentsDeviation.store (centsDeviation);
}

void PitchCorrector::chooseTargetNote (float detectedMidi)
{
    const int candidateMidi = findNearestAllowedMidiNote (detectedMidi, keyIndex, scaleIndex, noteMask);

    // The previous note only counts while the current key/scale still
    // allows it: after a scale change the old note must not hang on.
    const bool lastStillAllowed = hasLastTarget
        && Params::isPitchClassAllowed (((lastTargetMidi % 12) + 12) % 12, keyIndex, scaleIndex, noteMask);

    int targetMidi = candidateMidi;
    if (lastStillAllowed && lastTargetMidi != candidateMidi)
    {
        // Hysteresis: keep the previous target unless the new candidate is
        // clearly closer, so a pitch sitting on a scale-degree midpoint
        // doesn't flip-flop every cycle (SPEC_DSP.md 6.2).
        const float distanceToLast = std::abs (detectedMidi - (float) lastTargetMidi);
        const float distanceToCandidate = std::abs (detectedMidi - (float) candidateMidi);
        if (distanceToCandidate + 0.15f >= distanceToLast)
            targetMidi = lastTargetMidi;
    }

    lastTargetMidi = targetMidi;
    hasLastTarget = true;
}

int PitchCorrector::findNearestAllowedMidiNote (float detectedMidi, int keyIndex, int scaleIndex,
                                                 const std::array<bool, 12>& noteMask)
{
    // The allowed note with the smallest distance in cents, looking up to an
    // octave either side. (Searching outward from the rounded note instead
    // would wrongly prefer the note above whenever the sung pitch rounds to
    // an out-of-scale note: C major, 30 cents flat of F# went to G, not F.)
    const int lowest = (int) std::floor (detectedMidi) - 12;
    const int highest = (int) std::ceil (detectedMidi) + 12;

    int best = juce::roundToInt (detectedMidi);
    float bestDistance = std::numeric_limits<float>::max();

    for (int candidate = lowest; candidate <= highest; ++candidate)
    {
        const int pitchClass = ((candidate % 12) + 12) % 12;
        if (! Params::isPitchClassAllowed (pitchClass, keyIndex, scaleIndex, noteMask))
            continue;

        // Candidates run low to high, so an exact tie goes to the upper note.
        const float distance = std::abs (detectedMidi - (float) candidate);
        if (distance <= bestDistance)
        {
            bestDistance = distance;
            best = candidate;
        }
    }

    return best; // a Custom mask with every note switched off leaves the pitch on its nearest semitone
}

double PitchCorrector::measureLocalPeriod (juce::int64 now, int activeChannels, double coarsePeriod, double minimumScore)
{
    const int maxSearchLag = (int) lagScores.size() - 2;
    const int window = juce::jlimit (16, maxPeriodSamples,
                                     (int) std::lround (lastLocalPeriod > 0.0 ? lastLocalPeriod : coarsePeriod));
    const int needed = window + maxSearchLag + 2;

    if (needed > (int) monoScratch.size() || needed >= inputHistory.getCapacity() || (juce::int64) needed > now + 1)
    {
        lastLocalPeriod = 0.0;
        return coarsePeriod;
    }

    // Low-passed mono copy, newest sample first (index = delay back from now).
    juce::ignoreUnused (activeChannels);
    for (int d = 0; d < needed; ++d)
        monoScratch[(size_t) d] = analysisHistory.readDelayed (0, d);

    double recentEnergy = 0.0;
    for (int d = 0; d < window; ++d)
        recentEnergy += (double) monoScratch[(size_t) d] * (double) monoScratch[(size_t) d];

    // Ignore the very quiet tail of a fading note (more than 30 dB below
    // the recent level): there the correlation can lock onto a wrong lag
    // (seen at a phrase end in the Studio note view).
    const double meanSquare = recentEnergy / (double) window;
    trackerLevel = juce::jmax (meanSquare, trackerLevel * std::exp (-(double) window / (0.3 * sampleRate)));

    if (recentEnergy < 1.0e-10 || meanSquare < trackerLevel * 0.001)
    {
        lastLocalPeriod = 0.0;
        return coarsePeriod;
    }

    // Normalised cross-correlation between the last `window` samples and
    // the same length one candidate period earlier, over lags [lo, hi].
    // Returns the best lag; scores land in lagScores for refinement.
    auto search = [&] (double lowPeriod, double highPeriod)
    {
        // Never search outside the selected voice range (with a little
        // margin), so the tracker can't lock onto an out-of-range octave.
        const double shortestPeriod = 0.9 * sampleRate / (double) voiceMaxHz;
        const double longestPeriod = 1.1 * sampleRate / (double) voiceMinHz;
        const int lo = juce::jmax (3, (int) std::floor (juce::jmax (lowPeriod, shortestPeriod)));
        const int hi = juce::jmin (maxSearchLag, (int) std::ceil (juce::jmin (highPeriod, longestPeriod)));
        if (hi <= lo + 1)
            return std::make_pair (lo, 0.0);
        int best = lo;

        for (int lag = lo - 1; lag <= hi + 1; ++lag)
        {
            double cross = 0.0, earlierEnergy = 0.0;
            for (int d = 0; d < window; ++d)
            {
                const double earlier = monoScratch[(size_t) (d + lag)];
                cross += (double) monoScratch[(size_t) d] * earlier;
                earlierEnergy += earlier * earlier;
            }

            lagScores[(size_t) lag] = cross / std::sqrt (recentEnergy * earlierEnergy + 1.0e-20);
            if (lag >= lo && lag <= hi && lagScores[(size_t) lag] > lagScores[(size_t) best])
                best = lag;
        }

        const bool atEdge = best == lo || best == hi;
        return std::make_pair (best, atEdge ? 0.0 : lagScores[(size_t) best]);
    };

    // 1. Cheap: follow the last cycle's own measurement while it still
    //    roughly agrees with YIN (vibrato, small drifts).
    // 2. Otherwise (note change, onset, lost track) search wide enough for
    //    a jump of about +-6 semitones, without reaching an octave error.
    const bool tracking = lastLocalPeriod > 0.0 && std::abs (lastLocalPeriod / coarsePeriod - 1.0) < 0.12;
    auto [bestLag, bestScore] = tracking ? search (lastLocalPeriod * 0.94, lastLocalPeriod * 1.06)
                                         : std::make_pair (0, 0.0);

    if (bestScore < minimumScore)
    {
        const double centre = lastLocalPeriod > 0.0 ? lastLocalPeriod : coarsePeriod;
        std::tie (bestLag, bestScore) = search (centre * 0.7, centre * 1.42);
    }

    if (bestScore < minimumScore)
    {
        lastLocalPeriod = 0.0; // not clearly periodic here - fall back to YIN
        return coarsePeriod;
    }

    const double y0 = lagScores[(size_t) bestLag - 1];
    const double y1 = lagScores[(size_t) bestLag];
    const double y2 = lagScores[(size_t) bestLag + 1];
    const double curvature = y0 - 2.0 * y1 + y2;
    const double offset = curvature < -1.0e-12 ? juce::jlimit (-0.5, 0.5, 0.5 * (y0 - y2) / curvature) : 0.0;

    lastLocalPeriod = juce::jlimit (2.0, (double) maxPeriodSamples, (double) bestLag + offset);
    return lastLocalPeriod;
}

void PitchCorrector::advanceMarks (juce::int64 now, int activeChannels)
{
    const bool yinVoiced = detectedVoiced && detectedF0Hz > 0.0f;
    const double coarsePeriod = juce::jlimit (2.0, (double) maxPeriodSamples,
                                              yinVoiced ? sampleRate / (double) detectedF0Hz
                                                        : (lastLocalPeriod > 0.0 ? lastLocalPeriod : (double) maxPeriodSamples));

    // The window ends now and spans the last two cycles, so this period
    // estimate is centred on the newest mark (about one period ago).
    // Without YIN's agreement the tracker must be more certain to continue.
    const double localPeriod = measureLocalPeriod (now, activeChannels, coarsePeriod, yinVoiced ? 0.7 : 0.85);

    double nextPosition = (double) now;

    if (markCount > 0)
    {
        Mark& newest = marks[(size_t) ((markWriteIndex - 1 + maxMarks) % maxMarks)];

        // How far this cycle is from the target note, and the correction
        // the Amount control asks for.
        const double localMidi = 69.0 + 12.0 * std::log2 ((sampleRate / localPeriod) / (double) refTuningHz);

        // Flex-Tune / Humanize bookkeeping, relative to the current note.
        auto restartExpression = [&] (double deviation)
        {
            slowDeviationStage1 = slowDeviationStage2 = deviation;
            sustainedSamples = 0.0;
            expressionTargetMidi = lastTargetMidi;
            expressionStateValid = true;
        };

        double deviationCents = (localMidi - (double) lastTargetMidi) * 100.0;

        if (! expressionStateValid || expressionTargetMidi != lastTargetMidi)
            restartExpression (deviationCents);
        else
            sustainedSamples += localPeriod;

        // Slow part of the deviation = where the note is centred; fast part
        // = vibrato and scoops around it. Two one-pole stages at 2.5 Hz pass
        // only ~12% of a typical 5.5 Hz vibrato into the slow part.
        const double slowCoefficient = 1.0 - std::exp (-juce::MathConstants<double>::twoPi * 2.5 * localPeriod / sampleRate);
        slowDeviationStage1 += (deviationCents - slowDeviationStage1) * slowCoefficient;
        slowDeviationStage2 += (slowDeviationStage1 - slowDeviationStage2) * slowCoefficient;

        // Flex-Tune 0: correct everything (identical to plain correction).
        // Flex-Tune 100: tune only the note centre; vibrato passes intact.
        const double flex = (double) flexTunePercent / 100.0;
        double correctedDeviation = slowDeviationStage2 + (1.0 - flex) * (deviationCents - slowDeviationStage2);

        // Pick the note per cycle (when the cycle was measured reliably), so
        // a note change is followed within a cycle or two. It is picked from
        // the same blend the correction uses: the instantaneous pitch at
        // Flex 0, the note centre at Flex 100 - so a wide vibrato near a
        // note boundary doesn't flip between two notes when Flex is up.
        if (lastLocalPeriod > 0.0)
        {
            const int previousTarget = lastTargetMidi;
            chooseTargetNote ((float) ((double) previousTarget + correctedDeviation / 100.0));

            if (lastTargetMidi != previousTarget)
            {
                deviationCents = (localMidi - (double) lastTargetMidi) * 100.0;
                restartExpression (deviationCents);
                correctedDeviation = deviationCents;
            }
        }

        const float rawCents = (float) (-correctedDeviation) * (amountPercent / 100.0f);

        // Humanize: after the first 150 ms of a note, ease the retune time
        // up by as much as 250 ms over the next 350 ms (at Humanize 100), so
        // long notes relax while note onsets still snap at Retune speed.
        const double heldSeconds = sustainedSamples / sampleRate;
        const double humanizeRamp = juce::jlimit (0.0, 1.0, (heldSeconds - 0.15) / 0.35);
        const double effectiveRetuneMs = (double) retuneSpeedMs + (double) humanizePercent / 100.0 * 250.0 * humanizeRamp;

        // Retune smoothing (SPEC_DSP.md 6.2): one-pole, stepped once per
        // cycle. See retuneTimeConstantDivisor for how the knob maps.
        float smoothedCents = rawCents;
        if (effectiveRetuneMs > 0.0)
        {
            const double timeConstantSamples = effectiveRetuneMs * 0.001 * sampleRate / retuneTimeConstantDivisor;
            const float alpha = (float) (1.0 - std::exp (-localPeriod / timeConstantSamples));
            smoothedCents = lastSmoothedCents + (rawCents - lastSmoothedCents) * alpha;
        }
        lastSmoothedCents = smoothedCents;

        newest.period = localPeriod;
        newest.correctionCents = smoothedCents;
        newest.finalised = true;

        lastFrameDetectedMidi = (float) localMidi;
        lastFrameCorrectionCents = smoothedCents;

        // Exactly one period on, so mark spacing equals the stored period.
        nextPosition = newest.position + localPeriod;
    }

    Mark& mark = marks[(size_t) markWriteIndex];
    mark.position = nextPosition;
    mark.period = localPeriod;                 // provisional until the next call
    mark.correctionCents = lastSmoothedCents;  // provisional until the next call
    mark.finalised = false;
    markWriteIndex = (markWriteIndex + 1) % maxMarks;
    markCount = juce::jmin (markCount + 1, maxMarks);

    nextMarkPosition = nextPosition + localPeriod;
}

void PitchCorrector::clearMarks() noexcept
{
    markWriteIndex = 0;
    markCount = 0;
    lastLocalPeriod = 0.0;
    expressionStateValid = false;
    lastFrameDetectedMidi = -1.0f;
}

void PitchCorrector::runSynthesis (juce::int64 now, int currentLatency, int activeChannels)
{
    if (markCount == 0)
        return;

    if (! synthesisActive)
    {
        // Start the synthesis timeline exactly on an analysis mark, so that
        // at zero correction every later synthesis mark lands exactly on an
        // analysis mark too (wet == delayed dry; no comb filter with Mix).
        nextSynthesisPosition = getMark (markCount - 1).position;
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

        // Nearest analysis mark to s. Marks are stored in time order,
        // oldest first.
        int nearestIndex = 0;
        double nearestDistance = std::numeric_limits<double>::max();
        for (int i = 0; i < markCount; ++i)
        {
            const double distance = std::abs (getMark (i).position - s);
            if (distance < nearestDistance)
            {
                nearestDistance = distance;
                nearestIndex = i;
            }
        }

        const Mark& nearest = getMark (nearestIndex);
        const Mark& newest = getMark (markCount - 1);
        const double a = nearest.position;

        // Each grain is shifted by the correction measured for the very
        // cycle it is cut from. Its own period is exactly the spacing to the
        // next mark, so at zero correction s steps from mark to mark exactly.
        const float ratio = juce::jlimit (0.5f, 2.0f, std::pow (2.0f, nearest.correctionCents / 1200.0f));
        const double synthesisPeriod = nearest.period / (double) ratio;
        const double desiredHalfWidth = juce::jlimit (2.0, (double) maxGrainHalfWidth, synthesisPeriod);

        // Room limits: the grain's newest input sample (plus two for the
        // interpolator) must already exist, and its leading output edge
        // must not have been read by the output tap yet (the tap reads
        // `outputTap` later this same sample, so that slot still counts).
        const double inputRoom = nowD - 2.0 - a;
        const double outputRoom = s - outputTap;

        // Ready when no future mark could be nearer to s and the whole
        // grain's input exists. Otherwise wait - unless waiting any longer
        // would let the output tap overtake the grain's leading edge, in
        // which case place a narrower (still symmetric) grain now.
        const bool nearestKnown = s <= newest.position + 0.5 * newest.period;
        const bool fullyReady = nearestKnown && nearest.finalised && inputRoom >= desiredHalfWidth;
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

    float monoInput = 0.0f;
    for (int ch = 0; ch < activeChannels; ++ch)
    {
        inputHistory.writeSample (ch, inputSample[ch]);
        monoInput += inputSample[ch];
    }
    analysisHistory.writeSample (0, analysisFilter.process (monoInput));

    // Shift while YIN calls the audio voiced, or while the per-cycle
    // tracker still holds a clear lock (it needs a strongly repeating
    // waveform, so breaths and fricatives still drop it). This bridges the
    // few tens of ms YIN can lose voicing across a fast note change, which
    // otherwise let the uncorrected note leak through.
    const bool yinVoiced = detectedVoiced && detectedF0Hz > 0.0f;
    const bool lockHeld = markCount > 0 && lastLocalPeriod > 0.0;
    const bool shifting = moduleOn && hasLastTarget && (yinVoiced || lockHeld);

    if (shifting)
    {
        // Analysis marking: one mark per local period, each placed exactly
        // one measured period after the previous one (so mark spacing and
        // each mark's stored period agree to the last bit). The first voiced
        // sample gets a mark immediately.
        if (markCount == 0 || (double) now >= nextMarkPosition)
            advanceMarks (now, activeChannels);

        runSynthesis (now, currentLatency, activeChannels);
    }
    else
    {
        // Unvoiced, silent or module off: no new grains. Grains already
        // placed still play out and fade into the dry signal.
        clearMarks();
        synthesisActive = false;
    }

    if (--samplesUntilNextFrame <= 0)
    {
        samplesUntilNextFrame = framePeriodSamples;
        pushFrame (shifting);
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

    if (shifting && markCount > 0)
    {
        const Mark& newest = getMark (markCount - 1);
        publishedCorrectionCents.store (newest.correctionCents);
        publishedCorrectedF0Hz.store ((float) (sampleRate / newest.period) * std::pow (2.0f, newest.correctionCents / 1200.0f));
    }
    else
    {
        publishedCorrectionCents.store (0.0f);
        publishedCorrectedF0Hz.store (0.0f);
    }

    inputHistory.advance();
    analysisHistory.advance();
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

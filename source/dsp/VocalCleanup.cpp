#include "VocalCleanup.h"

#include <cmath>

namespace
{
    // One-pole coefficient for a time constant: y = x + c * (y - x).
    float timeCoefficient (double sampleRate, double seconds) noexcept
    {
        return (float) std::exp (-1.0 / (seconds * sampleRate));
    }

    inline float follow (float envelope, float input, float attack, float release) noexcept
    {
        const float c = input > envelope ? attack : release;
        return input + c * (envelope - input);
    }

    inline float powerToDb (float power) noexcept
    {
        return 10.0f * std::log10 (power + 1.0e-12f);
    }

    inline float dbToGain (float db) noexcept
    {
        return std::exp (db * 0.115129255f); // ln(10) / 20
    }

    constexpr float silenceDb = -100.0f;
    constexpr float detectFloorDb = -75.0f;    // below this nothing is judged (true silence)
    constexpr float voicedLowPassHz = 1200.0f; // sung notes and their first harmonics live below this
    constexpr float sibilantHighPassHz = 5000.0f;
    constexpr float voicedShare = 0.65f;       // most of the energy below 1.2 kHz = voiced (sung notes: 90%+)
    constexpr float sibilantShare = 0.5f;      // more than half above 5 kHz = an "s", never a breath
    constexpr float referenceFloorDb = -60.0f;
    constexpr float referenceDecayDbPerSecond = 3.0f;

    // Gate noise-floor tracking (added after M12c): the room noise is the
    // quietest of the last 8 windows of 0.25 s (2 seconds), each window
    // measured as its average gate level in dB. The gate opens at least
    // floorMarginDb above it - but never closer than belowVoiceDb to the
    // recent voice peaks, and never above the Threshold knob's maximum - so
    // a noisy phone or laptop recording, whose noise sits above the
    // Threshold, is still gated. Tuned on Shayne's recording: it closes in
    // about two thirds of the gaps and in under 1 in 10 of the quiet
    // stretches within phrases (a window's minimum instead closed only 1 in 5
    // gaps, because the noise floats up to 6 dB above its own minimum).
    constexpr double floorWindowSeconds = 0.25;
    constexpr float floorMarginDb = 8.0f;
    constexpr float belowVoiceDb = 10.0f;
    constexpr float voicePeakDecayDbPerSecond = 1.0f;
    // The noise estimate is used only once it sits this far below the voice
    // peaks: until the gate has heard a real gap (for example at the start
    // of a take, when every window so far was singing) its "noise" is the
    // voice itself, and using it would cut the quiet end of a word.
    constexpr float noiseBelowVoiceDb = 18.0f;

    // Plosive balance (added after M12c): how far this voice's low band
    // normally sits above the rest of it, followed over about a second while
    // it sounds and no plosive is found. A thump has to stand plosiveRatioDb
    // above that (and above plosiveRatioDb itself), so a bass-heavy mic or a
    // deep voice is judged against its own normal sound. It starts at
    // plosiveRatioDb, so the first notes are judged as strictly as before.
    constexpr double balanceSeconds = 1.0;
    constexpr float balanceMinLevelDb = -55.0f;
    constexpr float plosiveStayDb = 1.0f;       // a detected thump lasts while it stays this far above its baseline
    constexpr float plosiveMaxMs = 150.0f;      // no thump lasts longer than this
    constexpr float shelfMidpointRatio = 0.75f; // the plosive shelf's midpoint, relative to plosiveFreq
    constexpr float offGlideMs = 20.0f;         // switching the module off glides back to unity this fast
    constexpr float snapDb = 0.01f; // a glide this close to unity finishes exactly at unity (a 0.1% step: inaudible)
}

VocalCleanup::Biquad VocalCleanup::designLowPass (double sr, double hz)
{
    // RBJ Audio EQ Cookbook low-pass, Q = 1/sqrt(2) (Butterworth).
    const double f = juce::jlimit (10.0, sr * 0.45, hz);
    const double w0 = juce::MathConstants<double>::twoPi * f / sr;
    const double alpha = std::sin (w0) / (2.0 * 0.70710678);
    const double cosW = std::cos (w0);
    const double a0 = 1.0 + alpha;

    Biquad c;
    c.b0 = (1.0 - cosW) * 0.5 / a0;
    c.b1 = (1.0 - cosW) / a0;
    c.b2 = c.b0;
    c.a1 = -2.0 * cosW / a0;
    c.a2 = (1.0 - alpha) / a0;
    return c;
}

VocalCleanup::Biquad VocalCleanup::designLowShelf (double sr, double hz, double gainDb)
{
    // RBJ Audio EQ Cookbook low shelf, shelf slope S = 1.
    const double A = std::pow (10.0, gainDb / 40.0);
    const double f = juce::jlimit (10.0, sr * 0.45, hz);
    const double w0 = juce::MathConstants<double>::twoPi * f / sr;
    const double cosW = std::cos (w0);
    const double twoSqrtAAlpha = 2.0 * std::sqrt (A) * std::sin (w0) / 2.0 * std::sqrt (2.0);
    const double a0 = (A + 1.0) + (A - 1.0) * cosW + twoSqrtAAlpha;

    Biquad c;
    c.b0 = A * ((A + 1.0) - (A - 1.0) * cosW + twoSqrtAAlpha) / a0;
    c.b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW) / a0;
    c.b2 = A * ((A + 1.0) - (A - 1.0) * cosW - twoSqrtAAlpha) / a0;
    c.a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW) / a0;
    c.a2 = ((A + 1.0) + (A - 1.0) * cosW - twoSqrtAAlpha) / a0;
    return c;
}

VocalCleanup::Biquad VocalCleanup::designHighPass (double sr, double hz)
{
    const double f = juce::jlimit (10.0, sr * 0.45, hz);
    const double w0 = juce::MathConstants<double>::twoPi * f / sr;
    const double alpha = std::sin (w0) / (2.0 * 0.70710678);
    const double cosW = std::cos (w0);
    const double a0 = 1.0 + alpha;

    Biquad c;
    c.b0 = (1.0 + cosW) * 0.5 / a0;
    c.b1 = -(1.0 + cosW) / a0;
    c.b2 = c.b0;
    c.a1 = -2.0 * cosW / a0;
    c.a2 = (1.0 - alpha) / a0;
    return c;
}

void VocalCleanup::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    // Mean-square (power) averages: the same time constant up and down, so
    // they measure loudness rather than peaks.
    fastAttack  = fastRelease = timeCoefficient (sampleRate, 0.003); // plosive band and the rest of the voice
    slowCoeff   = timeCoefficient (sampleRate, 0.400);               // the plosive band's recent average
    envAttack   = envRelease = timeCoefficient (sampleRate, 0.008);  // breath test
    gateEnvRelease = timeCoefficient (sampleRate, 0.010);

    plosiveAttack  = timeCoefficient (sampleRate, 0.001);
    plosiveRelease = timeCoefficient (sampleRate, 0.030);
    plosiveMaxSteps = (int) std::round (plosiveMaxMs * 0.001 * sampleRate / controlInterval);
    breathGainAttack  = timeCoefficient (sampleRate, 0.025); // eases into a breath
    breathGainRelease = timeCoefficient (sampleRate, 0.010); // gets out of the way fast when singing returns

    holdSamples = (int) std::round (Params::gateHoldMs * 0.001 * sampleRate);
    floorWindowSteps = juce::jmax (1, (int) std::round (floorWindowSeconds * sampleRate / controlInterval));
    voicePeakDecayPerControl = (float) (voicePeakDecayDbPerSecond * controlInterval / sampleRate);
    balanceCoeff = (float) std::exp (-(double) controlInterval / (balanceSeconds * sampleRate));
    referenceDecayPerControl = (float) (referenceDecayDbPerSecond * controlInterval / sampleRate);

    voicedLowPass = designLowPass (sampleRate, voicedLowPassHz);
    sibilantHighPass = designHighPass (sampleRate, sibilantHighPassHz);
    plosiveFreq.reset (sampleRate / controlInterval, 0.05);

    reset();
}

void VocalCleanup::reset()
{
    plosiveFreq.setCurrentAndTargetValue (target.plosiveFreqHz);
    plosiveFilterHz = target.plosiveFreqHz;
    plosiveLowPass = designLowPass (sampleRate, plosiveFilterHz);
    plosiveRestHighPass = designHighPass (sampleRate, 2.0 * plosiveFilterHz);

    shelfState = {};
    detectPlosiveState = {};
    detectRestState = {};
    detectVoicedState = {};
    detectSibilantState = {};

    gateEnvelope = 0.0f;
    lowFast = lowSlow = restFast = 0.0f;
    totalPower = voicedPower = sibilantPower = 0.0f;
    plosiveDetected = false;
    plosiveControlSteps = 0;
    plosiveBalanceDb = Params::plosiveRatioDb;

    gateOpen = true;
    holdRemaining = holdSamples;
    floorWindows.fill (0.0f);
    floorWindowsFilled = floorWindowPos = floorWindowCount = 0;
    floorWindowSumDb = 0.0f;
    noiseFloorDb = voicePeakDb = silenceDb;
    gateThresholdInUseDb = target.gateThresholdDb;
    vocalReferenceDb = -20.0f;
    breathLimitDb = -42.0f;

    gateDb = plosiveDb = breathDb = 0.0f;
    plosiveTargetDb = breathTargetDb = gateTargetDb = 0.0f;
    controlCounter = 0;
    running = target.on;
    updateControl();

    publishedLevelDb.store (silenceDb, std::memory_order_relaxed);
    publishedGateDb.store (0.0f, std::memory_order_relaxed);
    publishedGateOpen.store (true, std::memory_order_relaxed);
    publishedPlosiveDb.store (0.0f, std::memory_order_relaxed);
    publishedBreathDb.store (0.0f, std::memory_order_relaxed);
    publishedGateThresholdDb.store (gateThresholdInUseDb, std::memory_order_relaxed);
}

void VocalCleanup::updateControl() noexcept
{
    const bool on = target.on;

    // --- Gate thresholds and release speed --------------------------------
    const float rangeDb = on ? juce::jlimit (0.0f, Params::gateRangeMaxDb, target.gateRangeDb) : 0.0f;

    // Room noise and voice level, from the gate's own detector.
    const float envDb = juce::jmax (silenceDb, juce::Decibels::gainToDecibels (gateEnvelope, silenceDb));
    floorWindowSumDb = floorWindowCount == 0 ? envDb : floorWindowSumDb + envDb;
    if (++floorWindowCount >= floorWindowSteps)
    {
        floorWindows[(size_t) floorWindowPos] = floorWindowSumDb / (float) floorWindowCount;
        floorWindowPos = (floorWindowPos + 1) % (int) floorWindows.size();
        floorWindowsFilled = juce::jmin (floorWindowsFilled + 1, (int) floorWindows.size());
        floorWindowCount = 0;
        noiseFloorDb = 0.0f;
        for (int w = 0; w < floorWindowsFilled; ++w)
            noiseFloorDb = juce::jmin (noiseFloorDb, floorWindows[(size_t) w]);
    }
    voicePeakDb = juce::jmax (envDb, voicePeakDb - voicePeakDecayPerControl);

    float thresholdDb = target.gateThresholdDb;
    if (floorWindowsFilled > 0 && noiseFloorDb > silenceDb && noiseFloorDb < voicePeakDb - noiseBelowVoiceDb)
    {
        const float fromNoise = juce::jmin (noiseFloorDb + floorMarginDb, voicePeakDb - belowVoiceDb, Params::gateThreshMaxDb);
        thresholdDb = juce::jmax (thresholdDb, fromNoise);
    }
    gateThresholdInUseDb = thresholdDb;
    gateOpenLin  = juce::Decibels::decibelsToGain (thresholdDb);
    gateCloseLin = juce::Decibels::decibelsToGain (thresholdDb - Params::gateHysteresisDb);
    const double releaseSeconds = juce::jmax (0.001, (double) target.gateReleaseMs * 0.001);
    gateCloseStepDb = (float) (juce::jmax (0.01, (double) rangeDb) / (releaseSeconds * sampleRate));
    gateOpenStepDb  = on ? (float) (juce::jmax (0.01, (double) rangeDb) / (Params::gateAttackMs * 0.001 * sampleRate)) // fully open in 1 ms
                         : (float) (Params::gateRangeMaxDb / (offGlideMs * 0.001 * sampleRate));
    gateTargetDb = (gateOpen || rangeDb <= 0.0f) ? 0.0f : -rangeDb;

    // --- Plosive band filter follows plosiveFreq smoothly -----------------
    plosiveFreq.setTargetValue (juce::jlimit (Params::plosiveFreqMinHz, Params::plosiveFreqMaxHz, target.plosiveFreqHz));
    const float hz = plosiveFreq.getNextValue();
    if (std::abs (hz - plosiveFilterHz) > 0.25f)
    {
        plosiveFilterHz = hz;
        plosiveLowPass = designLowPass (sampleRate, hz);
        plosiveRestHighPass = designHighPass (sampleRate, 2.0 * hz);
    }

    // --- Plosive decision ----------------------------------------------------
    const float amount = on ? juce::jlimit (0.0f, 1.0f, target.plosiveAmount) : 0.0f;
    // A plosive: the thump band jumps far above its own recent average and
    // stands far above the rest of the voice. The cut brings it back down
    // to the louder of those two (scaled by Amount).
    const float lowDb = powerToDb (lowFast), slowDb = powerToDb (lowSlow), restDb = powerToDb (restFast);
    // Once found, it lasts while the thump band stays clearly above its
    // baseline (hysteresis), for at most plosiveMaxMs.
    const float jumpNeeded  = plosiveDetected ? plosiveStayDb : Params::plosiveJumpDb;
    const float ratioFound  = juce::jmax (Params::plosiveRatioDb, plosiveBalanceDb + Params::plosiveRatioDb);
    const float ratioNeeded = plosiveDetected ? ratioFound - plosiveStayDb : ratioFound;
    const bool thump = lowDb > detectFloorDb && lowDb > slowDb + jumpNeeded && lowDb > restDb + ratioNeeded;
    if (! thump && lowDb > balanceMinLevelDb)
        plosiveBalanceDb = (lowDb - restDb) + balanceCoeff * (plosiveBalanceDb - (lowDb - restDb));
    plosiveControlSteps = thump ? plosiveControlSteps + 1 : 0;
    plosiveDetected = thump && plosiveControlSteps <= plosiveMaxSteps;
    plosiveTargetDb = amount > 0.0f && plosiveDetected
                    ? -amount * juce::jmin (lowDb - juce::jmax (slowDb, restDb), Params::plosiveMaxReductionDb)
                    : 0.0f;

    // --- Breath decision -----------------------------------------------------
    const float totalDb = powerToDb (totalPower);
    const float total = totalPower + 1.0e-12f;
    const bool loudEnough = totalDb > detectFloorDb;
    const bool voiced = loudEnough && voicedPower / total > voicedShare;
    const bool sibilant = sibilantPower / total > sibilantShare;

    // The recent singing level: jumps up with voiced sound, sinks slowly
    // in gaps, so the breath test is relative to how loud this singer is.
    if (voiced && totalDb > vocalReferenceDb)
        vocalReferenceDb = totalDb;
    else
        vocalReferenceDb = juce::jmax (referenceFloorDb, vocalReferenceDb - referenceDecayPerControl);

    const float sens = juce::jlimit (0.0f, 1.0f, target.breathSensitivity);
    breathLimitDb = vocalReferenceDb - juce::jmap (sens, Params::breathBelowVocalAt0Db, Params::breathBelowVocalAt100Db);

    const bool isBreath = loudEnough && ! voiced && ! sibilant && totalDb < breathLimitDb;
    const float breathAmountDb = on ? juce::jlimit (0.0f, Params::breathAmountMaxDb, target.breathReductionDb) : 0.0f;
    breathTargetDb = isBreath && breathAmountDb > 0.0f ? -breathAmountDb : 0.0f;
}

void VocalCleanup::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    if (! running)
    {
        if (! target.on)
            return; // fully off: untouched

        reset(); // switched back on: start from a clean, open state
    }

    float blockPeak = 0.0f;
    float minGateDb = 0.0f, minPlosiveDb = 0.0f, minBreathDb = 0.0f;
    const double channelScale = numChannels > 1 ? 0.5 : 1.0;

    for (int i = 0; i < numSamples; ++i)
    {
        // --- Detection (stereo-linked) --------------------------------------
        double mono = 0.0;
        for (int ch = 0; ch < numChannels; ++ch)
            mono += channels[ch][i];
        mono *= channelScale;

        const float level = (float) std::abs (mono);
        gateEnvelope = level > gateEnvelope ? level : level + gateEnvRelease * (gateEnvelope - level);
        blockPeak = juce::jmax (blockPeak, gateEnvelope);

        const double low = detectPlosiveState.run (plosiveLowPass, mono);
        const double rest = detectRestState.run (plosiveRestHighPass, mono);
        const float lowPower = (float) (low * low);
        lowFast  = follow (lowFast, lowPower, fastAttack, fastRelease);
        if (! plosiveDetected)
            lowSlow = lowPower + slowCoeff * (lowSlow - lowPower); // a plosive doesn't raise its own baseline
        restFast = follow (restFast, (float) (rest * rest), fastAttack, fastRelease);

        const double voicedBand = detectVoicedState[1].run (voicedLowPass, detectVoicedState[0].run (voicedLowPass, mono));
        const double sibilantBand = detectSibilantState.run (sibilantHighPass, mono);
        totalPower    = follow (totalPower, (float) (mono * mono), envAttack, envRelease);
        voicedPower   = follow (voicedPower, (float) (voicedBand * voicedBand), envAttack, envRelease);
        sibilantPower = follow (sibilantPower, (float) (sibilantBand * sibilantBand), envAttack, envRelease);

        // Gate open/close with hysteresis and hold.
        if (gateEnvelope > gateOpenLin)
        {
            gateOpen = true;
            holdRemaining = holdSamples;
        }
        else if (gateEnvelope < gateCloseLin)
        {
            if (holdRemaining > 0)
                --holdRemaining;
            else
                gateOpen = false;
        }
        else if (gateOpen)
        {
            holdRemaining = holdSamples;
        }

        if (++controlCounter >= controlInterval)
        {
            controlCounter = 0;
            updateControl();
        }
        else if (gateOpen)
        {
            gateTargetDb = 0.0f; // open at once, not at the next control step
        }

        // --- Gains glide toward their targets --------------------------------
        if (gateDb < gateTargetDb)
            gateDb = juce::jmin (gateTargetDb, gateDb + gateOpenStepDb);
        else if (gateDb > gateTargetDb)
            gateDb = juce::jmax (gateTargetDb, gateDb - gateCloseStepDb);

        plosiveDb = plosiveTargetDb + (plosiveTargetDb < plosiveDb ? plosiveAttack : plosiveRelease) * (plosiveDb - plosiveTargetDb);
        if (juce::exactlyEqual (plosiveTargetDb, 0.0f) && plosiveDb > -snapDb)
            plosiveDb = 0.0f;

        breathDb = breathTargetDb + (breathTargetDb < breathDb ? breathGainAttack : breathGainRelease) * (breathDb - breathTargetDb);
        if (juce::exactlyEqual (breathTargetDb, 0.0f) && breathDb > -snapDb)
            breathDb = 0.0f;

        minGateDb = juce::jmin (minGateDb, gateDb);
        minPlosiveDb = juce::jmin (minPlosiveDb, plosiveDb);
        minBreathDb = juce::jmin (minBreathDb, breathDb);

        // --- Apply ------------------------------------------------------------
        const bool plosiveActive = ! juce::exactlyEqual (plosiveDb, 0.0f);
        const float wideDb = gateDb + breathDb;
        const bool wideActive = ! juce::exactlyEqual (wideDb, 0.0f);
        const float wideGain = wideActive ? dbToGain (wideDb) : 1.0f;

        Biquad shelf;
        if (plosiveActive)
            shelf = designLowShelf (sampleRate, shelfMidpointRatio * plosiveFilterHz, plosiveDb);
        else
            shelfState = {}; // out of the path: restart from rest next time (a 0 dB shelf with no state is exactly 1)

        if (! plosiveActive && ! wideActive)
            continue; // untouched (bit-exact)

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = channels[ch][i];
            const float y = plosiveActive ? (float) shelfState[(size_t) ch].run (shelf, x) : x;
            channels[ch][i] = wideActive ? y * wideGain : y;
        }
    }

    // Fully off and back at unity: stop processing (bit-exact from here on).
    if (! target.on && juce::exactlyEqual (gateDb, 0.0f) && juce::exactlyEqual (plosiveDb, 0.0f)
        && juce::exactlyEqual (breathDb, 0.0f))
        running = false;

    publishedLevelDb.store (blockPeak > 1.0e-5f ? 20.0f * std::log10 (blockPeak) : silenceDb, std::memory_order_relaxed);
    publishedGateDb.store (-minGateDb, std::memory_order_relaxed);
    publishedGateThresholdDb.store (gateThresholdInUseDb, std::memory_order_relaxed);
    publishedGateOpen.store (gateOpen, std::memory_order_relaxed);
    publishedPlosiveDb.store (-minPlosiveDb, std::memory_order_relaxed);
    publishedBreathDb.store (-minBreathDb, std::memory_order_relaxed);
    publishedBreathLimitDb.store (breathLimitDb, std::memory_order_relaxed);
}

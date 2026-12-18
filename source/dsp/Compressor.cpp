#include "Compressor.h"

#include <cmath>

namespace
{
    float timeCoefficient (double sampleRate, double seconds) noexcept
    {
        return (float) std::exp (-1.0 / (juce::jmax (1.0e-5, seconds) * sampleRate));
    }

    constexpr float silenceDb = -100.0f;
}

float Compressor::gainComputerDb (float x, float threshold, float r, float knee) noexcept
{
    if (r <= 1.0f)
        return x;

    const float over = x - threshold;
    const float slope = 1.0f / r - 1.0f;

    if (knee > 0.0f && 2.0f * std::abs (over) <= knee)
    {
        const float k = over + knee * 0.5f;
        return x + slope * k * k / (2.0f * knee);
    }

    if (over <= 0.0f)
        return x;

    return threshold + over / r;
}

float Compressor::autoMakeupDbFor (const Settings& s) noexcept
{
    if (! s.on)
        return 0.0f;

    const auto profile = profileFor (s.style);
    const float r = profile.ratioCap > 0.0f ? juce::jmin (s.ratio, profile.ratioCap) : s.ratio;
    if (r <= 1.0f)
        return 0.0f;

    const float knee = juce::jmax (0.0f, s.kneeDb) * profile.kneeScale + profile.kneeAddDb;
    const float x = Params::compAutoMakeupReferenceDb;
    return juce::jmax (0.0f, x - gainComputerDb (x, s.thresholdDb, r, knee)) * juce::jlimit (0.0f, 1.0f, s.mix);
}

Compressor::StyleProfile Compressor::profileFor (Params::CompStyle style) noexcept
{
    StyleProfile p;
    using S = Params::CompStyle;

    switch (style)
    {
        case S::Clean:
            break;

        case S::OptoFet:   // smooth opto levelling with a fast FET catcher; detailed, little colour
            p.attackScale = 3.0f;  p.minAttackMs = 8.0f;
            p.releaseScale = 2.0f; p.programRelease = 2.5f;
            p.peakWeight = 0.2f;   p.kneeAddDb = 8.0f;
            p.fastShare = 0.35f;   p.fastAttackMs = 0.3f; p.fastReleaseMs = 60.0f;
            p.oddColour = 0.012f;  p.evenColour = 0.006f; // 3rd about -38 dB
            p.lowDb = 0.5f;  p.presenceDb = 1.0f;  p.airDb = -1.0f; // detailed, rounded top
            break;

        case S::Dense:     // ultra smooth, adds density without weight: RMS, wide knee, lows ignored
            p.attackScale = 1.5f;  p.minAttackMs = 3.0f;
            p.releaseScale = 1.2f; p.programRelease = 0.8f;
            p.peakWeight = 0.1f;   p.kneeAddDb = 12.0f;
            p.sidechainMinHz = 150.0f;
            p.evenColour = 0.012f;  // 2nd about -38 dB
            p.lowDb = -1.0f; p.presenceDb = 1.5f;  p.airDb = 0.5f;  // dense, no extra weight
            break;

        case S::Smooth:    // body and power, with the transients held in check
            p.attackScale = 1.3f;  p.minAttackMs = 4.0f;
            p.programRelease = 0.8f;
            p.peakWeight = 0.2f;   p.kneeAddDb = 6.0f;
            p.transient = 1.5f;
            p.evenColour = 0.025f;  // 2nd about -32 dB
            p.lowDb = 1.5f;  p.presenceDb = -0.5f; p.airDb = -1.0f; // full-bodied
            break;

        case S::Fet:       // fast, aggressive, colourful
            p.attackScale = 0.2f;  p.releaseScale = 0.5f;
            p.peakWeight = 0.9f;   p.kneeScale = 0.5f;
            p.oddColour = 0.03f;   p.evenColour = 0.006f; // 3rd about -30 dB
            p.lowDb = 0.5f;  p.presenceDb = 2.0f;  p.airDb = 1.0f;  // forward, biting
            break;

        case S::VcaFet:    // fast and reactive with extra punch from a fast catcher
            p.attackScale = 0.6f;  p.releaseScale = 0.5f;
            p.peakWeight = 0.6f;   p.kneeScale = 0.2f;
            p.fastShare = 0.4f;    p.fastAttackMs = 0.1f; p.fastReleaseMs = 40.0f;
            p.oddColour = 0.018f;  // 3rd about -35 dB
            p.lowDb = 1.0f;  p.presenceDb = 1.5f;  p.airDb = 0.0f;  // punch
            break;

        case S::VocalBus:  // glue for stacks: slow attack, gentle ratio, auto release
            p.attackScale = 3.0f;  p.minAttackMs = 15.0f;
            p.peakWeight = 0.3f;   p.kneeAddDb = 4.0f;
            p.ratioCap = 4.0f;     p.forceAutoRelease = true;
            p.oddColour = 0.006f;  // 3rd about -44 dB
            p.lowDb = 0.0f;  p.presenceDb = 0.5f;  p.airDb = 1.0f;  // open, glued
            break;

        case S::TubeFet:   // warm tube body with FET punch
            p.attackScale = 1.5f;  p.minAttackMs = 3.0f;
            p.releaseScale = 1.3f; p.programRelease = 0.6f;
            p.peakWeight = 0.3f;   p.kneeAddDb = 12.0f;
            p.fastShare = 0.3f;    p.fastAttackMs = 0.3f; p.fastReleaseMs = 80.0f;
            p.evenColour = 0.04f;  p.oddColour = 0.008f; // 2nd about -28 dB
            p.lowDb = 1.5f;  p.presenceDb = 0.5f;  p.airDb = -1.5f; // warm
            break;
    }

    return p;
}

void Compressor::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    for (auto* s : { &thresholdDb, &ratio, &kneeDb, &makeupDb, &mix })
        s->reset (sampleRate, 0.03);

    amount.reset (sampleRate, 0.02);
    for (auto* s : { &fastShare, &transientAmount, &oddColour, &evenColour })
        s->reset (sampleRate, 0.05);
    transientAttackCoeff = timeCoefficient (sampleRate, 0.0005);
    transientReleaseCoeff = timeCoefficient (sampleRate, 0.040);
    colourReleaseCoeff = timeCoefficient (sampleRate, 0.050);
    dcCoeff = 1.0f - timeCoefficient (sampleRate, 1.0 / (juce::MathConstants<double>::twoPi * 10.0)); // 10 Hz

    peakReleaseCoeff = timeCoefficient (sampleRate, 0.020);
    rmsCoeff = timeCoefficient (sampleRate, 0.015);
    averageCoeff = timeCoefficient (sampleRate, 1.0);
    fastAutoReleaseCoeff = timeCoefficient (sampleRate, 0.050);
    slowAutoReleaseCoeff = timeCoefficient (sampleRate, 0.600);

    reset();
}

void Compressor::reset()
{
    thresholdDb.setCurrentAndTargetValue (target.thresholdDb);
    ratio.setCurrentAndTargetValue (target.ratio);
    kneeDb.setCurrentAndTargetValue (target.kneeDb);
    makeupDb.setCurrentAndTargetValue (target.makeupDb);
    mix.setCurrentAndTargetValue (target.mix);
    amount.setCurrentAndTargetValue (target.on ? 1.0f : 0.0f);
    active = target.on;

    const auto profile = profileFor (target.style);
    fastShare.setCurrentAndTargetValue (profile.fastShare);
    transientAmount.setCurrentAndTargetValue (profile.transient);
    oddColour.setCurrentAndTargetValue (profile.oddColour);
    evenColour.setCurrentAndTargetValue (profile.evenColour);
    fastReductionDb = transientReductionDb = 0.0f;
    evenDc = {};
    colourEnvelope = 0.0f;
    memoryCounter = 0;
    voicingDb = { profile.lowDb + 1.0f, profile.presenceDb + 1.0f, profile.airDb + 1.0f }; // forces a fresh design
    voicingState = {};
    updateVoicing (profile, (int) (sampleRate * 10.0));

    sidechainState = {};
    sidechainHpHzInUse = -1.0f;
    updateSidechainFilter (juce::jmax (target.sidechainHpHz, profile.sidechainMinHz));

    peakEnvelope = 0.0f;
    meanSquare = 0.0f;
    smoothedReductionDb = 0.0f;
    averageReductionDb = 0.0f;
    publishedReductionDb.store (0.0f, std::memory_order_relaxed);
    publishedInputDb.store (silenceDb, std::memory_order_relaxed);
}

void Compressor::updateVoicing (const StyleProfile& profile, int numSamples) noexcept
{
    const std::array<float, 3> wanted { profile.lowDb, profile.presenceDb, profile.airDb };
    // Glide at 20 dB per second: a full style change takes about 0.1 s.
    const float step = (float) (20.0 * numSamples / sampleRate);
    voicingActive = false;

    for (size_t b = 0; b < 3; ++b)
    {
        float& g = voicingDb[b];
        if (! juce::exactlyEqual (g, wanted[b]))
        {
            g = std::abs (wanted[b] - g) <= step ? wanted[b] : g + (wanted[b] > g ? step : -step);
            voicingCoefficients[b] = b == 0 ? ToneEQ::designLowShelf (sampleRate, voicingLowHz, g, ToneEQ::butterworth2Q)
                                   : b == 1 ? ToneEQ::designBell (sampleRate, voicingPresenceHz, g, voicingPresenceQ)
                                            : ToneEQ::designHighShelf (sampleRate, voicingAirHz, g, ToneEQ::butterworth2Q);
        }
        voicingActive = voicingActive || ! juce::exactlyEqual (g, 0.0f);
    }

    if (! voicingActive)
        voicingState = {};
}

void Compressor::updateSidechainFilter (float hz) noexcept
{
    if (juce::exactlyEqual (hz, sidechainHpHzInUse))
        return;

    sidechainHpHzInUse = hz;
    sidechainCoefficients = ToneEQ::designHighPass (sampleRate, sidechainHpHzInUse, ToneEQ::butterworth2Q);
}

void Compressor::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    if (! active && target.on)
    {
        // Starting from silence-state: clean detector, fade in.
        active = true;
        sidechainState = {};
        peakEnvelope = meanSquare = smoothedReductionDb = averageReductionDb = 0.0f;
        fastReductionDb = transientReductionDb = 0.0f;
        evenDc = {};
        colourEnvelope = 0.0f;
        memoryCounter = 0;
        amount.setCurrentAndTargetValue (0.0f);
        thresholdDb.setCurrentAndTargetValue (target.thresholdDb);
        ratio.setCurrentAndTargetValue (target.ratio);
        kneeDb.setCurrentAndTargetValue (target.kneeDb);
        makeupDb.setCurrentAndTargetValue (target.makeupDb);
        mix.setCurrentAndTargetValue (target.mix);
        const auto startProfile = profileFor (target.style);
        voicingDb = { startProfile.lowDb + 1.0f, startProfile.presenceDb + 1.0f, startProfile.airDb + 1.0f };
        voicingState = {};
        updateVoicing (startProfile, (int) (sampleRate * 10.0));
    }

    if (! active)
    {
        publishedReductionDb.store (0.0f, std::memory_order_relaxed);
        publishedInputDb.store (silenceDb, std::memory_order_relaxed);
        return;
    }

    amount.setTargetValue (target.on ? 1.0f : 0.0f);
    thresholdDb.setTargetValue (target.thresholdDb);
    ratio.setTargetValue (juce::jmax (1.0f, target.ratio));
    kneeDb.setTargetValue (juce::jmax (0.0f, target.kneeDb));
    makeupDb.setTargetValue (target.makeupDb);
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, target.mix));

    // The style's view of the user's settings (all identity for Clean).
    const auto profile = profileFor (target.style);
    updateSidechainFilter (juce::jmax (target.sidechainHpHz, profile.sidechainMinHz));
    fastShare.setTargetValue (profile.fastShare);
    transientAmount.setTargetValue (profile.transient);
    oddColour.setTargetValue (profile.oddColour);
    evenColour.setTargetValue (profile.evenColour);
    updateVoicing (profile, numSamples);

    const float styledAttackMs = juce::jmax (profile.minAttackMs, target.attackMs * profile.attackScale);
    const float styledReleaseMs = target.releaseMs * profile.releaseScale;
    const bool programRelease = profile.programRelease > 0.0f;
    const bool autoRelease = target.autoRelease || profile.forceAutoRelease;
    const float styledPeakWeight = profile.peakWeight;

    const float attackCoeff = timeCoefficient (sampleRate, styledAttackMs * 0.001);
    float releaseCoeff = timeCoefficient (sampleRate, styledReleaseMs * 0.001);
    const float fastAttackCoeff = timeCoefficient (sampleRate, profile.fastAttackMs * 0.001);
    const float fastReleaseCoeff = timeCoefficient (sampleRate, profile.fastReleaseMs * 0.001);
    const auto& c = sidechainCoefficients;

    float blockMaxReduction = 0.0f;
    float blockMaxInputDb = silenceDb;

    for (int i = 0; i < numSamples; ++i)
    {
        // Sidechain: high-passed, stereo-linked (loudest channel wins).
        float linkedPeak = 0.0f;
        float linkedSquare = 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            double& z1 = sidechainState[(size_t) (ch * 2)];
            double& z2 = sidechainState[(size_t) (ch * 2 + 1)];
            const double x = channels[ch][i];
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;

            const float magnitude = (float) std::abs (y);
            linkedPeak = juce::jmax (linkedPeak, magnitude);
            linkedSquare = juce::jmax (linkedSquare, magnitude * magnitude);
        }

        peakEnvelope = juce::jmax (linkedPeak, peakEnvelope * peakReleaseCoeff);
        meanSquare = rmsCoeff * meanSquare + (1.0f - rmsCoeff) * linkedSquare;

        const float level = styledPeakWeight * peakEnvelope + (1.0f - styledPeakWeight) * std::sqrt (meanSquare);
        const float levelDb = level > 1.0e-5f ? 20.0f * std::log10 (level) : silenceDb;
        blockMaxInputDb = juce::jmax (blockMaxInputDb, levelDb);

        const float userRatio = ratio.getNextValue();
        const float currentRatio = profile.ratioCap > 0.0f ? juce::jmin (userRatio, profile.ratioCap) : userRatio;
        const float currentThreshold = thresholdDb.getNextValue();
        const float currentKnee = kneeDb.getNextValue() * profile.kneeScale + profile.kneeAddDb;
        const float currentMakeup = makeupDb.getNextValue();
        const float currentMix = mix.getNextValue();
        const float currentAmount = amount.getNextValue();

        const float wantedReduction = currentRatio > 1.0f
            ? juce::jmax (0.0f, levelDb - gainComputerDb (levelDb, currentThreshold, currentRatio, currentKnee))
            : 0.0f;

        // Opto-like memory: the release slows the longer and deeper the
        // compressor has been working. Updated on a fixed 32-sample grid
        // that runs on across blocks, so any host buffer size sounds the same.
        if (programRelease)
        {
            if (memoryCounter == 0)
            {
                const float memory = juce::jlimit (0.0f, 1.0f, averageReductionDb / 6.0f);
                memoryReleaseCoeff = timeCoefficient (sampleRate, styledReleaseMs * (1.0f + profile.programRelease * memory) * 0.001);
            }
            memoryCounter = (memoryCounter + 1) % memoryInterval;
            releaseCoeff = memoryReleaseCoeff;
        }

        // Attack/release smoothing of the reduction (branching, log domain).
        if (wantedReduction > smoothedReductionDb)
        {
            smoothedReductionDb = attackCoeff * smoothedReductionDb + (1.0f - attackCoeff) * wantedReduction;
        }
        else
        {
            float coeff = releaseCoeff;

            if (autoRelease)
                coeff = smoothedReductionDb > averageReductionDb ? fastAutoReleaseCoeff : slowAutoReleaseCoeff;

            smoothedReductionDb = coeff * smoothedReductionDb + (1.0f - coeff) * wantedReduction;
        }

        if (juce::exactlyEqual (wantedReduction, 0.0f) && smoothedReductionDb < 1.0e-6f)
            smoothedReductionDb = 0.0f; // settle exactly (Intensity 0% = gain exactly 1)

        averageReductionDb = averageCoeff * averageReductionDb + (1.0f - averageCoeff) * smoothedReductionDb;

        // Styles: a fast peak path sharing the reduction, and extra fast
        // reduction on sharp transients. Both are exactly 0 for Clean.
        float totalReductionDb = smoothedReductionDb;
        const float share = fastShare.getNextValue();
        const float transientShare = transientAmount.getNextValue();

        if (share > 0.0f || fastReductionDb > 0.0f)
        {
            const float peakDb = peakEnvelope > 1.0e-5f ? 20.0f * std::log10 (peakEnvelope) : silenceDb;
            const float wantedFast = currentRatio > 1.0f
                ? juce::jmax (0.0f, peakDb - gainComputerDb (peakDb, currentThreshold, currentRatio, currentKnee))
                : 0.0f;
            const float fc = wantedFast > fastReductionDb ? fastAttackCoeff : fastReleaseCoeff;
            fastReductionDb = fc * fastReductionDb + (1.0f - fc) * wantedFast;
            if (juce::exactlyEqual (wantedFast, 0.0f) && fastReductionDb < 1.0e-6f)
                fastReductionDb = 0.0f;
            totalReductionDb = (1.0f - share) * smoothedReductionDb + share * fastReductionDb;
        }

        if (transientShare > 0.0f || transientReductionDb > 0.0f)
        {
            // Crest: how far the peak stands above the average level.
            const float peakDb = peakEnvelope > 1.0e-5f ? 20.0f * std::log10 (peakEnvelope) : silenceDb;
            const float rmsDb = meanSquare > 1.0e-10f ? 10.0f * std::log10 (meanSquare) : silenceDb;
            const float wantedTransient = levelDb > currentThreshold - 6.0f
                ? juce::jlimit (0.0f, 6.0f, (peakDb - rmsDb - 8.0f) * 0.6f)
                : 0.0f;
            const float tc = wantedTransient > transientReductionDb ? transientAttackCoeff : transientReleaseCoeff;
            transientReductionDb = tc * transientReductionDb + (1.0f - tc) * wantedTransient;
            if (juce::exactlyEqual (wantedTransient, 0.0f) && transientReductionDb < 1.0e-6f)
                transientReductionDb = 0.0f;
            totalReductionDb += transientShare * transientReductionDb;
        }

        blockMaxReduction = juce::jmax (blockMaxReduction, totalReductionDb * currentAmount);

        const float gainDb = currentMakeup - totalReductionDb;
        const float odd = oddColour.getNextValue();
        const float even = evenColour.getNextValue();
        const bool coloured = odd > 0.0f || even > 0.0f || voicingActive;

        if (juce::exactlyEqual (gainDb, 0.0f) && ! coloured)
            continue; // exactly unity: leave the samples untouched

        const float compressedGain = std::pow (10.0f, gainDb * 0.05f);

        if (! coloured)
        {
            const float gain = 1.0f + currentAmount * currentMix * (compressedGain - 1.0f);

            for (int ch = 0; ch < numChannels; ++ch)
                channels[ch][i] *= gain;
            continue;
        }

        // Colour grows with the gain reduction (a little is always there).
        // The shaper works on the signal divided by its own envelope, so the
        // amount of colour is the same at any input level: for a full-scale
        // t, "odd" is the 3rd harmonic's level and "even" the 2nd's.
        const float drive = 0.3f + 0.7f * juce::jmin (1.0f, totalReductionDb / 10.0f);
        const float oddK = 4.0f * odd * drive;
        const float evenK = 2.0f * even * drive;
        const float wet = currentAmount * currentMix;

        float linkedInput = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            linkedInput = juce::jmax (linkedInput, std::abs (channels[ch][i]));
        colourEnvelope = juce::jmax (linkedInput, colourEnvelope * colourReleaseCoeff);
        const float envelope = juce::jmax (colourEnvelope * compressedGain, 1.0e-4f);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float x = channels[ch][i];
            const float y = x * compressedGain;
            const float t = juce::jlimit (-1.0f, 1.0f, y / envelope);
            // Even harmonics: t^2 with its DC removed (10 Hz one-pole).
            const float evenTerm = envelope * evenK * t * t;
            evenDc[(size_t) ch] += dcCoeff * (evenTerm - evenDc[(size_t) ch]);
            float coloured = y - envelope * oddK * t * t * t + (evenTerm - evenDc[(size_t) ch]);

            if (voicingActive)
            {
                // The style's voicing, three biquads (transposed direct form II).
                double v = coloured;
                for (size_t b = 0; b < 3; ++b)
                {
                    const auto& k = voicingCoefficients[b];
                    auto& z = voicingState[(size_t) ch * 3 + b];
                    const double out = k.b0 * v + z[0];
                    z[0] = k.b1 * v - k.a1 * out + z[1];
                    z[1] = k.b2 * v - k.a2 * out;
                    v = out;
                }
                coloured = (float) v;
            }

            channels[ch][i] = x + wet * (coloured - x);
        }
    }

    publishedReductionDb.store (blockMaxReduction, std::memory_order_relaxed);
    publishedInputDb.store (blockMaxInputDb, std::memory_order_relaxed);

    if (! target.on && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f)
        active = false;
}

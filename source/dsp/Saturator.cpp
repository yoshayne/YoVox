#include "Saturator.h"

#include <cmath>

float Saturator::shape (Params::SatType type, float x) noexcept
{
    switch (type)
    {
        case Params::SatType::Tube:
        {
            // Asymmetric: a biased tanh, re-centred so 0 stays at 0 and scaled
            // so the slope at 0 is 1. The bias makes positive and negative
            // halves clip differently, which adds even harmonics.
            const float t = std::tanh (tubeBias);
            return (std::tanh (x + tubeBias) - t) / (1.0f - t * t);
        }

        case Params::SatType::SoftClip:
        {
            // An odd quintic that reaches exactly 1.0 at x = c = 15/8 with
            // both its slope and its curvature at 0 there, so it meets the
            // flat clipped part smoothly (smoother joins make fewer high
            // harmonics, so less to filter out).
            constexpr float c = 1.875f;
            if (x >= c)  return 1.0f;
            if (x <= -c) return -1.0f;
            const float x2 = x * x;
            return x * (1.0f - x2 * (2.0f / (3.0f * c * c)) + x2 * x2 * (1.0f / (5.0f * c * c * c * c)));
        }

        case Params::SatType::Grit:
        {
            // A firm, smooth knee: v / cbrt (1 + |v|^3), which has slope 1 at
            // 0 and flattens out at 1. The negative half is the same curve
            // scaled to flatten at 0.75 (still slope 1), so the halves
            // differ (even harmonics). The pre-gain is undone for small
            // signals, so the slope at 0 stays 1.
            auto knee = [] (float v) noexcept { const float a = std::abs (v); return v / std::cbrt (1.0f + a * a * a); };
            const float v = x * gritPreGain;
            const float y = v >= 0.0f ? knee (v) : gritNegativeCeiling * knee (v / gritNegativeCeiling);
            return y / gritPreGain;
        }

        case Params::SatType::RichTube:
        {
            // Stage 1: a strongly biased tanh (slope 1 at 0); stage 2: a
            // plain tanh (slope 1 at 0), so the pair still has slope 1.
            // tanh (x + b) - tanh (b), divided by its slope 1 - tanh (b)^2, is
            // exactly u / (1 + tanh (b) u) with u = tanh (x) (the tanh
            // addition rule); this form keeps full precision for tiny signals.
            const float t = std::tanh (richTubeBias);
            const float u = std::tanh (x);
            return std::tanh (richTubeSecondStage * u / (1.0f + t * u)) / richTubeSecondStage;
        }

        case Params::SatType::WarmTape:
        {
            const float t = std::tanh (warmTapeBias);
            const float u = std::tanh (x);
            return u / (1.0f + t * u);
        }

        case Params::SatType::Tape:
        default:
            return std::tanh (x);
    }
}

void Saturator::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);

    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        (size_t) maxChannels, (size_t) Params::satOversamplingOrder,
        juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
        true,   // maximum filter quality
        true);  // whole-sample latency, so the dry path lines up exactly
    oversampler->initProcessing ((size_t) maxBlock);
    latencySamples = juce::roundToInt (oversampler->getLatencyInSamples());

    dryDelay.prepare (latencySamples);
    dryBuffer.setSize (maxChannels, maxBlock);
    wetBuffer.setSize (maxChannels, maxBlock);
    driveGain.assign ((size_t) maxBlock, 1.0f);
    outputGain.assign ((size_t) maxBlock, 1.0f);
    effectWeight.assign ((size_t) maxBlock, 0.0f);

    for (auto* s : { &drive, &mix, &toneDb })
        s->reset (sampleRate, 0.03);
    amount.reset (sampleRate, 0.02);

    dcCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * 10.0 / sampleRate);

    reset();
}

void Saturator::reset()
{
    if (oversampler != nullptr)
        oversampler->reset();

    dryDelay.reset();
    startType (target.type);

    drive.setCurrentAndTargetValue (target.drive);
    mix.setCurrentAndTargetValue (target.mix);
    toneDb.setCurrentAndTargetValue ((target.tone - 50.0f) / 50.0f * Params::satToneMaxDb);
    updateToneFilter (toneDb.getCurrentValue());
    toneShelf.clear();

    active = target.on && target.drive > 0.0f;
    amount.setCurrentAndTargetValue (active ? 1.0f : 0.0f);
    switchingType = false;
    warmUpSamples = 0;
}

void Saturator::startType (Params::SatType type) noexcept
{
    using T = Params::SatType;
    activeType = type;

    // The filters each type uses around its curve.
    useEmphasis = type == T::Tape || type == T::Grit || type == T::WarmTape;
    useRollOff  = type == T::Tape || type == T::WarmTape;
    useBump     = type == T::WarmTape;
    useDcBlocker = type == T::Tube || type == T::Grit || type == T::RichTube || type == T::WarmTape;
    useTopTilt  = type == T::Grit || type == T::RichTube;
    const double tiltDb = type == T::Grit ? gritTopTiltDb : richTubeTopTiltDb;
    tiltDown.c = ToneEQ::designHighShelf (sampleRate, topTiltHz, -tiltDb, ToneEQ::butterworth2Q);
    tiltUp.c   = ToneEQ::designHighShelf (sampleRate, topTiltHz, tiltDb, ToneEQ::butterworth2Q);
    tiltDown.clear();
    tiltUp.clear();

    if (type == T::Grit)
    {
        // RBJ bells with opposite gains are exact inverses.
        preEmphasis.c = ToneEQ::designBell (sampleRate, gritEmphasisHz, gritEmphasisDb, gritEmphasisQ);
        deEmphasis.c  = ToneEQ::designBell (sampleRate, gritEmphasisHz, -gritEmphasisDb, gritEmphasisQ);
    }
    else if (type == T::WarmTape)
    {
        preEmphasis.c = ToneEQ::designLowShelf (sampleRate, warmEmphasisHz, warmEmphasisDb, ToneEQ::butterworth2Q);
        deEmphasis.c  = ToneEQ::designLowShelf (sampleRate, warmEmphasisHz, -warmEmphasisDb, ToneEQ::butterworth2Q);
        rollOff.c     = ToneEQ::designHighShelf (sampleRate, warmRollOffHz, warmRollOffDb, ToneEQ::butterworth2Q);
        headBump.c    = ToneEQ::designBell (sampleRate, warmBumpHz, warmBumpDb, warmBumpQ);
    }
    else
    {
        preEmphasis.c = ToneEQ::designLowShelf (sampleRate, tapeEmphasisHz, tapeEmphasisDb, ToneEQ::butterworth2Q);
        deEmphasis.c  = ToneEQ::designLowShelf (sampleRate, tapeEmphasisHz, -tapeEmphasisDb, ToneEQ::butterworth2Q);
        rollOff.c     = ToneEQ::designHighShelf (sampleRate, tapeRollOffHz, tapeRollOffDb, ToneEQ::butterworth2Q);
    }

    preEmphasis.clear();
    deEmphasis.clear();
    rollOff.clear();
    headBump.clear();
    dcIn = {};
    dcOut = {};
}

void Saturator::updateToneFilter (float gainDb) noexcept
{
    toneDbInUse = gainDb;
    toneShelf.c = ToneEQ::designHighShelf (sampleRate, Params::satToneShelfHz, gainDb, ToneEQ::butterworth2Q);
}

void Saturator::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);

    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int count = juce::jmin (maxBlock, numSamples - start);
        float* part[maxChannels] = { channels[0] + start, numChannels > 1 ? channels[1] + start : nullptr };
        processActive (part, numChannels, count);
    }
}

void Saturator::processActive (float* const* channels, int numChannels, int numSamples) noexcept
{
    const bool wanted = target.on && target.drive > 0.0f;

    // The wet path needs the undelayed input; the dry path is the input
    // delayed by exactly the oversampling latency.
    for (int ch = 0; ch < numChannels; ++ch)
        wetBuffer.copyFrom (ch, 0, channels[ch], numSamples);

    float* dry[maxChannels] = { dryBuffer.getWritePointer (0), dryBuffer.getWritePointer (1) };
    dryDelay.process (channels, dry, numChannels, numSamples, latencySamples);

    if (! active && wanted)
    {
        // Restart from clean filters, and hold the effect at 0 until the
        // oversampler's filters have filled with real signal again.
        active = true;
        oversampler->reset();
        startType (target.type);
        toneShelf.clear();
        switchingType = false;
        amount.setCurrentAndTargetValue (0.0f);
        drive.setCurrentAndTargetValue (target.drive);
        mix.setCurrentAndTargetValue (target.mix);
        toneDb.setCurrentAndTargetValue ((target.tone - 50.0f) / 50.0f * Params::satToneMaxDb);
        updateToneFilter (toneDb.getCurrentValue());
        warmUpSamples = latencySamples;
    }

    if (! active)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            juce::FloatVectorOperations::copy (channels[ch], dry[ch], numSamples);
        return;
    }

    // A type change fades the effect out, switches, and fades back in.
    if (target.type != activeType && ! switchingType)
        switchingType = true;

    if (switchingType && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f)
    {
        startType (target.type);
        switchingType = false;
    }

    amount.setTargetValue (wanted && ! switchingType ? 1.0f : 0.0f);
    drive.setTargetValue (juce::jlimit (0.0f, 100.0f, target.drive));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, target.mix));
    toneDb.setTargetValue ((juce::jlimit (0.0f, 100.0f, target.tone) - 50.0f) / 50.0f * Params::satToneMaxDb);

    const auto type = activeType;

    for (int i = 0; i < numSamples; ++i)
    {
        const float d = drive.getNextValue();
        const float g = std::pow (10.0f, d * 0.01f * Params::satDriveMaxDb * 0.05f);
        driveGain[(size_t) i] = g;
        // Average of both halves, so the lopsided Tube curve is levelled too.
        outputGain[(size_t) i] = 2.0f * referenceLevel
                                 / (shape (type, g * referenceLevel) - shape (type, -g * referenceLevel));
        effectWeight[(size_t) i] = juce::jlimit (0.0f, 1.0f, d / Params::satDriveFadeInPts);
    }

    if (useEmphasis)
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* w = wetBuffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
                w[i] = preEmphasis.run (ch, w[i]);
        }

    if (useTopTilt)
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* w = wetBuffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
                w[i] = tiltDown.run (ch, w[i]);
        }

    // Shape at 4x the sample rate.
    juce::dsp::AudioBlock<float> block (wetBuffer.getArrayOfWritePointers(), (size_t) numChannels, (size_t) numSamples);
    auto up = oversampler->processSamplesUp (block);
    const int factor = 1 << Params::satOversamplingOrder;

    for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
    {
        auto* data = up.getChannelPointer (ch);

        for (int j = 0; j < (int) up.getNumSamples(); ++j)
        {
            const auto base = (size_t) (j / factor);
            const float x = data[j];
            const float y = shape (type, x * driveGain[base]) * outputGain[base];
            data[j] = x + effectWeight[base] * (y - x);
        }
    }

    oversampler->processSamplesDown (block);

    // Base-rate colouring of the wet signal, then the dry/wet blend.
    for (int i = 0; i < numSamples; ++i)
    {
        if (toneDb.isSmoothing())
        {
            const float t = toneDb.getNextValue();
            if ((i % 16) == 0)
                updateToneFilter (t);
        }
        else if (! juce::exactlyEqual (toneDbInUse, toneDb.getTargetValue()))
        {
            updateToneFilter (toneDb.getTargetValue());
        }

        float a = 0.0f;
        if (warmUpSamples > 0)
            --warmUpSamples;
        else
            a = amount.getNextValue();

        const float m = mix.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float w = wetBuffer.getSample (ch, i);

            if (useTopTilt)
                w = tiltUp.run (ch, w);
            if (useEmphasis)
                w = deEmphasis.run (ch, w);
            if (useRollOff)
                w = rollOff.run (ch, w);
            if (useBump)
                w = headBump.run (ch, w);

            if (useDcBlocker)
            {
                // DC blocker (the asymmetric curve shifts the average level).
                const float y = w - dcIn[(size_t) ch] + dcCoeff * dcOut[(size_t) ch];
                dcIn[(size_t) ch] = w;
                dcOut[(size_t) ch] = y;
                w = y;
            }

            w = toneShelf.run (ch, w);

            const float dr = dry[ch][i];
            channels[ch][i] = dr + a * m * (w - dr);
        }
    }

    if (! wanted && ! amount.isSmoothing() && amount.getCurrentValue() <= 0.0f && warmUpSamples == 0)
        active = false;
}

#include "FxModule.h"

#include <cmath>

namespace
{
    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    constexpr float ampBias = 0.2f;
    constexpr double unisonWindowMs = 30.0;
    constexpr std::array<double, 4> unisonCentreMs { 9.0, 14.0, 19.0, 25.0 };
    constexpr std::array<double, 4> unisonDetuneShape { 1.0, -1.0, 0.5, -0.5 };
    constexpr std::array<float, 4> unisonPan { -1.0f, 1.0f, -0.5f, 0.5f };

    // log (cosh (u)), safe for large |u|.
    inline double logCosh (double u) noexcept
    {
        const double a = std::abs (u);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994530942;
    }

    inline float ampShape (double v) noexcept
    {
        return (float) (std::tanh (v + ampBias) - std::tanh ((double) ampBias));
    }
}

double FxModule::rateHz (Params::FxType type, float speed) noexcept
{
    using T = Params::FxType;
    double centre = 0.0, low = 0.0, high = 0.0;

    switch (type)
    {
        case T::Chorus:  centre = 0.8;  low = 0.1;  high = 4.0; break;
        case T::Phaser:  centre = 0.3;  low = 0.04; high = 2.0; break;
        case T::Tape:    centre = 0.6;  low = 0.15; high = 2.5; break;
        case T::Motion:  centre = 0.25; low = 0.04; high = 2.0; break;
        case T::Unison:  centre = 0.2;  low = 0.03; high = 1.5; break;
        case T::Telephone:
        case T::Amp:     return 0.0;
    }

    const double s = juce::jlimit (0.0, 100.0, (double) speed);
    return s >= 50.0 ? centre * std::pow (high / centre, (s - 50.0) / 50.0)
                     : centre * std::pow (low / centre, (50.0 - s) / 50.0);
}

bool FxModule::usesSpeed (Params::FxType type) noexcept
{
    return type != Params::FxType::Telephone && type != Params::FxType::Amp;
}

void FxModule::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);

    const int needed = (int) std::ceil (0.1 * sampleRate) + 8;   // 100 ms of history
    int size = 1;
    while (size < needed)
        size <<= 1;
    for (auto& h : history)
        h.assign ((size_t) size, 0.0f);
    historyMask = size - 1;

    dryBuffer.setSize (maxChannels, maxBlock);
    amount.reset (sampleRate, 0.05);
    mix.reset (sampleRate, 0.03);
    fade.reset (sampleRate, 0.025);
    reset();
}

void FxModule::reset()
{
    for (auto& h : history)
        std::fill (h.begin(), h.end(), 0.0f);
    writePos = 0;
    active = target.on && target.mix > 0.0f;
    switching = false;
    amount.setCurrentAndTargetValue (target.amount);
    mix.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, target.mix));
    fade.setCurrentAndTargetValue (active ? 1.0f : 0.0f);
    startType (target.type);
}

void FxModule::startType (Params::FxType type) noexcept
{
    activeType = type;
    lfoPhase = lfo2Phase = 0.0;
    controlCounter = 0;
    allpassState = {};
    phaserLast = {};
    adaaPrevious = {};
    for (auto& s : shifters)
        s.phase = 0.5;
    for (auto* set : { &filterA, &filterB, &filterC, &filterD, &bell, &toneShelf })
        for (auto& f : *set)
            f.clear();
    lastAmountForFilters = -1.0f;
    toneDbInUse = 0.0f;
    toneFlat = true;

    if (type == Params::FxType::Amp)
    {
        for (int ch = 0; ch < maxChannels; ++ch)
        {
            filterA[(size_t) ch].c = ToneEQ::designHighPass (sampleRate, 110.0, ToneEQ::butterworth2Q);
            filterB[(size_t) ch].c = ToneEQ::designLowPass (sampleRate, 4800.0, 0.54);
            filterC[(size_t) ch].c = ToneEQ::designLowPass (sampleRate, 4800.0, 1.31);
            bell[(size_t) ch].c    = ToneEQ::designBell (sampleRate, 1600.0, 3.0, 1.0);
            filterD[(size_t) ch].c = ToneEQ::designHighPass (sampleRate, 90.0, ToneEQ::butterworth2Q);
        }
    }
}

void FxModule::updateControls (float amountPct, float toneDb, double lfo2) noexcept
{
    using T = Params::FxType;
    const float a = juce::jlimit (0.0f, 1.0f, amountPct * 0.01f);

    if (! juce::exactlyEqual (amountPct, lastAmountForFilters))
    {
        lastAmountForFilters = amountPct;

        if (activeType == T::Telephone)
        {
            const double hp = 300.0 + 400.0 * a, lp = 3400.0 - 1300.0 * a;
            for (int ch = 0; ch < maxChannels; ++ch)
            {
                filterA[(size_t) ch].c = ToneEQ::designHighPass (sampleRate, hp, 0.54);
                filterB[(size_t) ch].c = ToneEQ::designHighPass (sampleRate, hp, 1.31);
                filterC[(size_t) ch].c = ToneEQ::designLowPass (sampleRate, lp, 0.54);
                filterD[(size_t) ch].c = ToneEQ::designLowPass (sampleRate, lp, 1.31);
            }
        }
        else if (activeType == T::Tape)
        {
            const double top = juce::jmin (12000.0 - 6000.0 * a, sampleRate * 0.45);
            for (int ch = 0; ch < maxChannels; ++ch)
                filterA[(size_t) ch].c = ToneEQ::designLowPass (sampleRate, top, ToneEQ::butterworth2Q);
        }
        else if (activeType == T::Amp)
        {
            ampDrive = std::pow (10.0f, (6.0f + 30.0f * a) / 20.0f);
            // Keep a -12 dBFS signal at about the same level at any drive.
            const float ref = 0.25f;
            ampOutputGain = 2.0f * ref / (ampShape (ampDrive * ref) - ampShape (-ampDrive * ref));
        }
    }

    if (activeType == T::Motion)
    {
        // The sweeping bell follows the second LFO (updated on the grid).
        const double hz = 700.0 * std::pow (4.0, 0.5 + 0.5 * std::sin (twoPi * lfo2));
        for (int ch = 0; ch < maxChannels; ++ch)
            bell[(size_t) ch].c = ToneEQ::designBell (sampleRate, hz, 5.0 * a, 1.2);
    }

    if (! juce::exactlyEqual (toneDb, toneDbInUse))
    {
        toneDbInUse = toneDb;
        toneFlat = juce::exactlyEqual (toneDb, 0.0f);
        for (auto& f : toneShelf)
        {
            if (toneFlat)
                f.clear();
            else
                f.c = ToneEQ::designHighShelf (sampleRate, 2500.0, toneDb, ToneEQ::butterworth2Q);
        }
    }
}

float FxModule::readDelayed (int ch, double delaySamples) const noexcept
{
    // Cubic Hermite (Catmull-Rom) interpolation between the 4 nearest samples.
    const auto& h = history[(size_t) ch];
    const double position = (double) writePos - delaySamples;
    const double floorPos = std::floor (position);
    const float t = (float) (position - floorPos);
    const int i = (int) floorPos;

    const float y0 = h[(size_t) ((i - 1) & historyMask)];
    const float y1 = h[(size_t) (i & historyMask)];
    const float y2 = h[(size_t) ((i + 1) & historyMask)];
    const float y3 = h[(size_t) ((i + 2) & historyMask)];

    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

float FxModule::readMid (double delaySamples) const noexcept
{
    return 0.5f * (readDelayed (0, delaySamples) + readDelayed (1, delaySamples));
}

float FxModule::shifted (Shifter& s, double centreSamples, double ratio) noexcept
{
    // Two read heads sweep through the window at the rate that plays the
    // voice at `ratio`, crossfading with sin^2 / cos^2 (gains add up to 1).
    const double window = unisonWindowMs * 0.001 * sampleRate;
    s.phase -= (ratio - 1.0) / window;
    s.phase -= std::floor (s.phase);

    const double p1 = s.phase;
    double p2 = p1 + 0.5;
    if (p2 >= 1.0)
        p2 -= 1.0;

    const double sn = std::sin (juce::MathConstants<double>::pi * p1);
    const float g1 = (float) (sn * sn);
    const float g2 = 1.0f - g1;

    return g1 * readMid (centreSamples + (p1 - 0.5) * window) + g2 * readMid (centreSamples + (p2 - 0.5) * window);
}

float FxModule::ampCurve (int ch, float x) noexcept
{
    // First-order antiderivative anti-aliasing: the average of the curve
    // between this input and the last, (F(v) - F(v_prev)) / (v - v_prev),
    // with F the curve's antiderivative. Much less aliasing than the plain
    // curve, with no oversampling (so no latency); half a sample of delay.
    const double v = (double) x * ampDrive;
    double& previous = adaaPrevious[(size_t) ch];
    const double tb = std::tanh ((double) ampBias);
    const double dv = v - previous;
    float y;

    if (std::abs (dv) > 1.0e-6)
        y = (float) (((logCosh (v + ampBias) - tb * v) - (logCosh (previous + ampBias) - tb * previous)) / dv);
    else
        y = ampShape (0.5 * (v + previous));

    previous = v;
    return y;
}

void FxModule::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (history[0].empty() || numSamples <= 0)
        return;

    numChannels = juce::jmin (numChannels, maxChannels);

    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int count = juce::jmin (maxBlock, numSamples - start);
        float* part[maxChannels] = { channels[0] + start, numChannels > 1 ? channels[1] + start : nullptr };
        processChunk (part, numChannels, count);
    }
}

void FxModule::processChunk (float* const* channels, int numChannels, int numSamples) noexcept
{
    using T = Params::FxType;
    const bool wanted = target.on && target.mix > 0.0f;

    if (! active && ! wanted)
    {
        // Keep the history filled, so a later start is clean; output untouched.
        for (int i = 0; i < numSamples; ++i)
        {
            for (int ch = 0; ch < maxChannels; ++ch)
                history[(size_t) ch][(size_t) writePos] = channels[juce::jmin (ch, numChannels - 1)][i];
            writePos = (writePos + 1) & historyMask;
        }
        return;
    }

    if (! active)
    {
        active = true;
        startType (target.type);
        switching = false;
        fade.setCurrentAndTargetValue (0.0f);
        mix.setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, target.mix));
        amount.setCurrentAndTargetValue (target.amount);
    }

    if (target.type != activeType && ! switching)
        switching = true;

    if (switching && ! fade.isSmoothing() && fade.getCurrentValue() <= 0.0f)
    {
        startType (target.type);
        switching = false;
    }

    fade.setTargetValue (wanted && ! switching ? 1.0f : 0.0f);
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, target.mix));
    amount.setTargetValue (juce::jlimit (0.0f, 100.0f, target.amount));

    const auto type = activeType;
    const double rate = rateHz (type, target.speed);
    const double lfoStep = rate / sampleRate;
    const double lfo2Step = (type == T::Tape ? 6.3 : 0.37 * rate) / sampleRate;
    const float toneDb = (juce::jlimit (0.0f, 100.0f, target.tone) - 50.0f) / 50.0f * Params::fxToneMaxDb;
    const double ms = sampleRate * 0.001;
    const bool stereo = numChannels > 1;

    for (int ch = 0; ch < numChannels; ++ch)
        dryBuffer.copyFrom (ch, 0, channels[ch], numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        for (int ch = 0; ch < maxChannels; ++ch)
            history[(size_t) ch][(size_t) writePos] = channels[juce::jmin (ch, numChannels - 1)][i];
        writePos = (writePos + 1) & historyMask;

        if (controlCounter == 0)
            updateControls (amount.getCurrentValue(), toneDb, lfo2Phase);
        controlCounter = (controlCounter + 1) % controlInterval;

        const float a = amount.getNextValue() * 0.01f;
        const double lfo = lfoPhase;
        lfoPhase += lfoStep;
        lfoPhase -= std::floor (lfoPhase);
        lfo2Phase += lfo2Step;
        lfo2Phase -= std::floor (lfo2Phase);

        float wet[maxChannels] = { 0.0f, 0.0f };

        switch (type)
        {
            case T::Chorus:
            {
                const double depth = 3.0 * ms * a;
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    float sum = 0.0f;
                    for (int v = 0; v < 3; ++v)
                    {
                        const double ph = lfo + v / 3.0 + ch * 0.17;
                        const double d = (10.0 + 5.0 * v) * ms + depth * (0.5 + 0.5 * std::sin (twoPi * ph));
                        sum += readDelayed (ch, d);
                    }
                    wet[ch] = 0.5f * sum;
                }
                break;
            }

            case T::Phaser:
            {
                const double octaves = 1.0 + 3.0 * a;
                const float feedback = 0.2f + 0.5f * a;
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const double sweep = 0.5 + 0.5 * std::sin (twoPi * (lfo + ch * 0.25));
                    const double hz = juce::jmin (300.0 * std::pow (2.0, octaves * sweep), sampleRate * 0.45);
                    const double t = std::tan (juce::MathConstants<double>::pi * hz / sampleRate);
                    const float c = (float) ((t - 1.0) / (t + 1.0));
                    const float x = channels[ch][i];
                    float y = x + feedback * phaserLast[(size_t) ch];
                    for (auto& s : allpassState[(size_t) ch])
                    {
                        const float out = c * y + s;
                        s = y - c * out;
                        y = out;
                    }
                    phaserLast[(size_t) ch] = y;
                    wet[ch] = 0.5f * (x + y);
                }
                break;
            }

            case T::Telephone:
            {
                const float drive = 1.0f + 3.0f * a;
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const auto c = (size_t) ch;
                    float y = filterD[c].run (filterC[c].run (filterB[c].run (filterA[c].run (channels[ch][i]))));
                    wet[ch] = 2.2f * std::tanh (drive * y) / drive; // make-up: the band removes most of the voice's low energy
                }
                break;
            }

            case T::Tape:
            {
                const double d = (0.1 + a * (1.2 * (0.5 + 0.5 * std::sin (twoPi * lfo)) + 0.06 * (0.5 + 0.5 * std::sin (twoPi * lfo2Phase)))) * ms;
                const float drive = 1.0f + 1.5f * a;
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const float y = std::tanh (drive * readDelayed (ch, juce::jmax (1.0, d))) / drive;
                    wet[ch] = filterA[(size_t) ch].run (y);
                }
                break;
            }

            case T::Amp:
            {
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const auto c = (size_t) ch;
                    float y = ampCurve (ch, filterA[c].run (channels[ch][i]));
                    y = filterD[c].run (bell[c].run (filterC[c].run (filterB[c].run (y))));
                    wet[ch] = ampOutputGain * y;
                }
                break;
            }

            case T::Motion:
            {
                const double sweep = std::sin (twoPi * lfo);
                const float s = (float) (0.7 * a * sweep);
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const double wobble = (2.0 + 0.25 * a * (ch == 0 ? sweep : -sweep)) * ms;
                    const float y = bell[(size_t) ch].run (readDelayed (ch, wobble));
                    const float g = stereo ? std::sqrt (ch == 0 ? 1.0f + s : 1.0f - s) : 1.0f + 0.5f * s;
                    wet[ch] = g * y;
                }
                break;
            }

            case T::Unison:
            {
                const double maxCents = 25.0 * a;
                float left = 0.0f, right = 0.0f, mono = 0.0f;
                for (int v = 0; v < numUnisonVoices; ++v)
                {
                    const double drift = 1.0 + 0.25 * std::sin (twoPi * (lfo + v * 0.25));
                    const double cents = maxCents * unisonDetuneShape[(size_t) v] * drift;
                    const float y = shifted (shifters[(size_t) v], unisonCentreMs[(size_t) v] * ms, std::pow (2.0, cents / 1200.0));
                    const float p = unisonPan[(size_t) v];
                    left += std::sqrt (0.5f * (1.0f - p)) * y;
                    right += std::sqrt (0.5f * (1.0f + p)) * y;
                    mono += y;
                }
                if (stereo) { wet[0] = 0.6f * left; wet[1] = 0.6f * right; }
                else        { wet[0] = 0.4f * mono; }
                break;
            }
        }

        const float f = fade.getNextValue();
        const float m = mix.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float w = wet[ch];
            if (! toneFlat)
                w = toneShelf[(size_t) ch].run (w);
            const float dry = dryBuffer.getSample (ch, i);
            channels[ch][i] = dry + f * m * (w - dry);
        }
    }

    if (! wanted && ! fade.isSmoothing() && fade.getCurrentValue() <= 0.0f)
        active = false;
}

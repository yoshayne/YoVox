#include "ToneEQ.h"

#include <complex>

namespace
{
    constexpr double twoPi = 6.283185307179586476925286766559;

    struct Raw { double b0, b1, b2, a0, a1, a2; };

    ToneEQ::Coefficients normalise (const Raw& r) noexcept
    {
        ToneEQ::Coefficients c;
        c.b0 = r.b0 / r.a0;
        c.b1 = r.b1 / r.a0;
        c.b2 = r.b2 / r.a0;
        c.a1 = r.a1 / r.a0;
        c.a2 = r.a2 / r.a0;
        return c;
    }

    // Keep every design safely below Nyquist (20 kHz at 44.1 kHz would
    // otherwise sit almost on it).
    double clampFrequency (double sampleRate, double frequencyHz) noexcept
    {
        return juce::jlimit (10.0, sampleRate * 0.45, frequencyHz);
    }

    bool sectionsSettled (double z1, double z2) noexcept
    {
        return std::abs (z1) + std::abs (z2) < 1.0e-9;
    }
}

double ToneEQ::Coefficients::magnitudeDb (double frequencyHz, double sampleRate) const
{
    const double w = twoPi * frequencyHz / sampleRate;
    const std::complex<double> z1 = std::polar (1.0, -w);
    const std::complex<double> z2 = z1 * z1;
    const auto numerator = b0 + b1 * z1 + b2 * z2;
    const auto denominator = 1.0 + a1 * z1 + a2 * z2;
    const double magnitude = std::abs (numerator) / std::max (1.0e-30, std::abs (denominator));
    return 20.0 * std::log10 (std::max (1.0e-30, magnitude));
}

ToneEQ::Coefficients ToneEQ::designBell (double sampleRate, double frequencyHz, double gainDb, double q)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = twoPi * clampFrequency (sampleRate, frequencyHz) / sampleRate;
    const double cosW = std::cos (w0);
    const double alpha = std::sin (w0) / (2.0 * q);
    return normalise ({ 1.0 + alpha * A, -2.0 * cosW, 1.0 - alpha * A,
                        1.0 + alpha / A, -2.0 * cosW, 1.0 - alpha / A });
}

ToneEQ::Coefficients ToneEQ::designLowShelf (double sampleRate, double frequencyHz, double gainDb, double q)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = twoPi * clampFrequency (sampleRate, frequencyHz) / sampleRate;
    const double cosW = std::cos (w0);
    const double alpha = std::sin (w0) / (2.0 * q);
    const double k = 2.0 * std::sqrt (A) * alpha;
    return normalise ({ A * ((A + 1.0) - (A - 1.0) * cosW + k),
                        2.0 * A * ((A - 1.0) - (A + 1.0) * cosW),
                        A * ((A + 1.0) - (A - 1.0) * cosW - k),
                        (A + 1.0) + (A - 1.0) * cosW + k,
                        -2.0 * ((A - 1.0) + (A + 1.0) * cosW),
                        (A + 1.0) + (A - 1.0) * cosW - k });
}

ToneEQ::Coefficients ToneEQ::designHighShelf (double sampleRate, double frequencyHz, double gainDb, double q)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = twoPi * clampFrequency (sampleRate, frequencyHz) / sampleRate;
    const double cosW = std::cos (w0);
    const double alpha = std::sin (w0) / (2.0 * q);
    const double k = 2.0 * std::sqrt (A) * alpha;
    return normalise ({ A * ((A + 1.0) + (A - 1.0) * cosW + k),
                        -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW),
                        A * ((A + 1.0) + (A - 1.0) * cosW - k),
                        (A + 1.0) - (A - 1.0) * cosW + k,
                        2.0 * ((A - 1.0) - (A + 1.0) * cosW),
                        (A + 1.0) - (A - 1.0) * cosW - k });
}

ToneEQ::Coefficients ToneEQ::designHighPass (double sampleRate, double frequencyHz, double q)
{
    const double w0 = twoPi * clampFrequency (sampleRate, frequencyHz) / sampleRate;
    const double cosW = std::cos (w0);
    const double alpha = std::sin (w0) / (2.0 * q);
    return normalise ({ (1.0 + cosW) * 0.5, -(1.0 + cosW), (1.0 + cosW) * 0.5,
                        1.0 + alpha, -2.0 * cosW, 1.0 - alpha });
}

ToneEQ::Coefficients ToneEQ::designLowPass (double sampleRate, double frequencyHz, double q)
{
    const double w0 = twoPi * clampFrequency (sampleRate, frequencyHz) / sampleRate;
    const double cosW = std::cos (w0);
    const double alpha = std::sin (w0) / (2.0 * q);
    return normalise ({ (1.0 - cosW) * 0.5, 1.0 - cosW, (1.0 - cosW) * 0.5,
                        1.0 + alpha, -2.0 * cosW, 1.0 - alpha });
}

ToneEQ::Coefficients ToneEQ::designBand (Params::EqBandType type, double sampleRate, double frequencyHz, double gainDb, double q)
{
    switch (type)
    {
        case Params::EqBandType::LowShelf:  return designLowShelf (sampleRate, frequencyHz, gainDb, q);
        case Params::EqBandType::HighShelf: return designHighShelf (sampleRate, frequencyHz, gainDb, q);
        case Params::EqBandType::Bell:
        default:                            return designBell (sampleRate, frequencyHz, gainDb, q);
    }
}

double ToneEQ::responseDb (const Settings& settings, double frequencyHz, double sampleRate)
{
    if (! settings.toneOn)
        return 0.0;

    double totalDb = 0.0;

    for (const auto& band : settings.bands)
        if (band.on && ! juce::exactlyEqual (band.gainDb, 0.0f))
            totalDb += designBand (band.type, sampleRate, band.freqHz, band.gainDb, band.q).magnitudeDb (frequencyHz, sampleRate);

    auto addPass = [&] (bool on, float freqHz, Params::EqSlope slope, bool highPass)
    {
        if (! on)
            return;

        if (slope == Params::EqSlope::Db24)
        {
            for (double q : butterworth4Q)
                totalDb += (highPass ? designHighPass (sampleRate, freqHz, q) : designLowPass (sampleRate, freqHz, q))
                               .magnitudeDb (frequencyHz, sampleRate);
        }
        else
        {
            totalDb += (highPass ? designHighPass (sampleRate, freqHz, butterworth2Q) : designLowPass (sampleRate, freqHz, butterworth2Q))
                           .magnitudeDb (frequencyHz, sampleRate);
        }
    };

    addPass (settings.hpOn, settings.hpFreqHz, settings.hpSlope, true);
    addPass (settings.lpOn, settings.lpFreqHz, settings.lpSlope, false);
    return totalDb;
}

void ToneEQ::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;

    for (size_t i = 0; i < bands.size(); ++i)
    {
        auto& band = bands[i];
        band.freq.reset (sampleRate, glideSeconds);
        band.gain.reset (sampleRate, glideSeconds);
        band.q.reset (sampleRate, glideSeconds);
        band.detector.prepare (sampleRate);
        band.dynAmount.reset (sampleRate, glideSeconds);
        band.dynThreshold.reset (sampleRate, glideSeconds);
        band.dynRange.reset (sampleRate, glideSeconds);
    }

    for (auto* pass : { &highPass, &lowPass })
    {
        pass->freq.reset (sampleRate, glideSeconds);
        pass->amount.reset (sampleRate, glideSeconds);
    }

    reset();
}

void ToneEQ::reset()
{
    // Jump straight to the target settings with clean filter state.
    for (size_t i = 0; i < bands.size(); ++i)
    {
        auto& band = bands[i];
        const auto& t = target.bands[i];
        band.type = t.type;
        band.freq.setCurrentAndTargetValue (t.freqHz);
        band.q.setCurrentAndTargetValue (t.q);
        band.gain.setCurrentAndTargetValue ((target.toneOn && t.on) ? t.gainDb : 0.0f);
        band.state = {};

        const bool dynWanted = target.toneOn && t.on && t.dynamic;
        band.dynAmount.setCurrentAndTargetValue (dynWanted ? 1.0f : 0.0f);
        band.dynThreshold.setCurrentAndTargetValue (t.dynThresholdDb);
        band.dynRange.setCurrentAndTargetValue (t.dynRangeDb);
        band.dynAttackCoeff = DynamicBand::timeCoefficient (sampleRate, t.dynAttackMs * 0.001);
        band.dynReleaseCoeff = DynamicBand::timeCoefficient (sampleRate, t.dynReleaseMs * 0.001);
        band.detector.reset();
        band.detector.setDetectorBand (t.freqHz, detectorQFor (t.type, t.q));
        band.appliedDynamicDb = 0.0f;
        band.dynRunning = dynWanted;
        publishedDynamicDb[i].store (0.0f, std::memory_order_relaxed);

        band.active = band.dynRunning || ! juce::exactlyEqual (band.gain.getCurrentValue(), 0.0f);
    }

    auto resetPass = [this] (PassRuntime& pass, bool on, float freqHz, Params::EqSlope slope)
    {
        pass.slope = slope;
        pass.freq.setCurrentAndTargetValue (freqHz);
        pass.amount.setCurrentAndTargetValue ((target.toneOn && on) ? 1.0f : 0.0f);
        pass.state = {};
        pass.active = pass.amount.getCurrentValue() > 0.0f;
    };

    resetPass (highPass, target.hpOn, target.hpFreqHz, target.hpSlope);
    resetPass (lowPass, target.lpOn, target.lpFreqHz, target.lpSlope);
    updateCoefficients();
    gridPhase = 0;
    coefficientsNeedUpdate = true;
}

void ToneEQ::updateTargets() noexcept
{
    for (size_t i = 0; i < bands.size(); ++i)
    {
        auto& band = bands[i];
        const auto& t = target.bands[i];

        if (! band.active && band.type != t.type)
            band.type = t.type; // switch type only while the band is silent

        const bool sameType = band.type == t.type;
        const float wantedGain = (target.toneOn && t.on && sameType) ? t.gainDb : 0.0f;

        if (! band.active)
        {
            // A silent band needs no glide on frequency or Q.
            band.freq.setCurrentAndTargetValue (t.freqHz);
            band.q.setCurrentAndTargetValue (t.q);

            if (! juce::exactlyEqual (wantedGain, 0.0f))
            {
                band.active = true;
                band.gain.setCurrentAndTargetValue (0.0f);
                coefficientsNeedUpdate = true;
            }
        }
        else
        {
            band.freq.setTargetValue (t.freqHz);
            band.q.setTargetValue (t.q);
        }

        band.gain.setTargetValue (wantedGain);

        // Dynamic (M10).
        const bool dynWanted = target.toneOn && t.on && sameType && t.dynamic;

        if (dynWanted && ! band.dynRunning)
            startDynamic (band, t);

        if (band.dynRunning)
        {
            band.dynAmount.setTargetValue (dynWanted ? 1.0f : 0.0f);
            band.dynThreshold.setTargetValue (t.dynThresholdDb);
            band.dynRange.setTargetValue (juce::jlimit (-Params::eqDynRangeMaxDb, Params::eqDynRangeMaxDb, t.dynRangeDb));
            band.dynAttackCoeff = DynamicBand::timeCoefficient (sampleRate, juce::jmax (0.05f, t.dynAttackMs) * 0.001);
            band.dynReleaseCoeff = DynamicBand::timeCoefficient (sampleRate, juce::jmax (1.0f, t.dynReleaseMs) * 0.001);
        }
    }

    auto updatePass = [this] (PassRuntime& pass, bool on, float freqHz, Params::EqSlope slope)
    {
        if (! pass.active && pass.slope != slope)
        {
            pass.slope = slope;
            pass.state = {};
        }

        const bool wanted = target.toneOn && on && pass.slope == slope;

        if (! pass.active)
        {
            pass.freq.setCurrentAndTargetValue (freqHz);

            if (wanted)
            {
                pass.active = true;
                pass.state = {};
                pass.amount.setCurrentAndTargetValue (0.0f);
                coefficientsNeedUpdate = true;
            }
        }
        else
        {
            pass.freq.setTargetValue (freqHz);
        }

        pass.amount.setTargetValue (wanted ? 1.0f : 0.0f);
    };

    updatePass (highPass, target.hpOn, target.hpFreqHz, target.hpSlope);
    updatePass (lowPass, target.lpOn, target.lpFreqHz, target.lpSlope);
}

double ToneEQ::detectorQFor (Params::EqBandType type, double bandQ) noexcept
{
    if (type == Params::EqBandType::Bell)
        return juce::jlimit ((double) Params::eqDynDetectorQMin, (double) Params::eqDynDetectorQMax, bandQ);

    return Params::eqDynShelfDetectorQ;
}

void ToneEQ::startDynamic (BandRuntime& band, const Settings::Band& t) noexcept
{
    if (! band.active)
    {
        band.active = true;
        band.state = {};
        band.gain.setCurrentAndTargetValue (0.0f);
    }

    band.dynRunning = true;
    coefficientsNeedUpdate = true;
    band.detector.reset();
    band.detector.setDetectorBand (band.freq.getCurrentValue(), detectorQFor (band.type, band.q.getCurrentValue()));
    band.dynAmount.setCurrentAndTargetValue (0.0f); // glides in
    band.dynThreshold.setCurrentAndTargetValue (t.dynThresholdDb);
    band.dynRange.setCurrentAndTargetValue (juce::jlimit (-Params::eqDynRangeMaxDb, Params::eqDynRangeMaxDb, t.dynRangeDb));
    band.appliedDynamicDb = 0.0f;
}

void ToneEQ::runDynamic (BandRuntime& band, float* const* channels, int numChannels, int start, int count) noexcept
{
    // The detector follows the band's own (gliding) frequency and Q.
    const double wantedF = band.freq.getCurrentValue();
    const double wantedQ = detectorQFor (band.type, band.q.getCurrentValue());
    if (! juce::exactlyEqual (wantedF, band.detector.getDetectorFrequency())
        || ! juce::exactlyEqual (wantedQ, band.detector.getDetectorQ()))
        band.detector.setDetectorBand (wantedF, wantedQ);

    // How far into its range the band is (0..1), smoothed with the band's
    // attack and release. Working in a fraction of the range keeps the gain
    // continuous while Range itself is moved, even through 0 dB.
    constexpr float unlimited = 200.0f;
    float fraction = band.detector.getSmoothedDb();
    float range = band.dynRange.getCurrentValue();

    for (int i = 0; i < count; ++i)
    {
        const float levelDb = band.detector.detect (channels, numChannels, start + i);
        const float thresholdDb = band.dynThreshold.getNextValue();
        range = band.dynRange.getNextValue();

        const float over = DynamicBand::changeDb (levelDb, thresholdDb, unlimited, Params::eqDynRatio, Params::eqDynKneeDb);
        const float absRange = std::abs (range);
        const float wanted = absRange > 1.0e-4f ? juce::jmin (1.0f, over / absRange) : (over > 0.0f ? 1.0f : 0.0f);
        fraction = band.detector.smooth (wanted, band.dynAttackCoeff, band.dynReleaseCoeff);
    }

    const float amount = band.dynAmount.skip (count);
    band.appliedDynamicDb = amount * range * fraction;

    if (! band.dynAmount.isSmoothing() && amount <= 0.0f)
    {
        band.dynRunning = false;
        band.appliedDynamicDb = 0.0f;
        band.detector.reset();
    }
}

void ToneEQ::updateCoefficients (bool dynamicBandsOnly) noexcept
{
    for (auto& band : bands)
    {
        if (! band.active || (dynamicBandsOnly && ! band.dynRunning))
            continue;

        // A static band uses exactly its set gain (bit-identical to M6).
        const float gainDb = band.dynRunning
                               ? juce::jlimit (-Params::eqDynTotalGainLimitDb, Params::eqDynTotalGainLimitDb,
                                               band.gain.getCurrentValue() + band.appliedDynamicDb)
                               : band.gain.getCurrentValue();
        band.coefficients = designBand (band.type, sampleRate, band.freq.getCurrentValue(), gainDb, band.q.getCurrentValue());
    }

    if (dynamicBandsOnly)
        return;

    for (int p = 0; p < 2; ++p)
    {
        auto& pass = p == 0 ? highPass : lowPass;

        if (! pass.active)
            continue;

        const double f = pass.freq.getCurrentValue();
        const bool highPassFilter = isHighPass[p];

        if (pass.slope == Params::EqSlope::Db24)
        {
            for (size_t s = 0; s < 2; ++s)
                pass.coefficients[s] = highPassFilter ? designHighPass (sampleRate, f, butterworth4Q[s])
                                                      : designLowPass (sampleRate, f, butterworth4Q[s]);
        }
        else
        {
            pass.coefficients[0] = highPassFilter ? designHighPass (sampleRate, f, butterworth2Q)
                                                  : designLowPass (sampleRate, f, butterworth2Q);
        }
    }
}

void ToneEQ::processPass (PassRuntime& pass, float* const* channels, int numChannels, int start, int count) noexcept
{
    const int numSections = pass.slope == Params::EqSlope::Db24 ? 2 : 1;
    const bool ramping = pass.amount.isSmoothing();
    const float amountStart = pass.amount.getCurrentValue();
    const float amountEnd = ramping ? pass.amount.skip (count) : amountStart;
    const float amountStep = (amountEnd - amountStart) / (float) count;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        float* data = channels[ch] + start;
        auto& states = pass.state[(size_t) ch];

        for (int i = 0; i < count; ++i)
        {
            const float dry = data[i];
            float wet = dry;

            for (int s = 0; s < numSections; ++s)
                wet = runSection (pass.coefficients[(size_t) s], states[(size_t) s], wet);

            if (! ramping && amountStart >= 1.0f)
                data[i] = wet;
            else
                data[i] = dry + (amountStart + amountStep * (float) (i + 1)) * (wet - dry);
        }
    }

    if (! pass.amount.isSmoothing() && pass.amount.getCurrentValue() <= 0.0f)
    {
        pass.active = false;
        pass.state = {};
    }
}

void ToneEQ::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, maxChannels);
    updateTargets();

    for (int start = 0, count = 0; start < numSamples; start += count)
    {
        // While any band is dynamic the grid is every 4 samples (dynamic
        // bands only; the other bands keep their 16-sample updates).
        bool anyDynamic = false;
        for (const auto& band : bands)
            anyDynamic = anyDynamic || band.dynRunning;
        const int step = anyDynamic ? dynamicCoefficientInterval : coefficientInterval;
        count = juce::jmin (step - gridPhase % step, numSamples - start);

        // Coefficients follow the dynamic gain measured up to this grid
        // point (at most 16 samples behind), so the result is the same for
        // any buffer size.
        if (gridPhase == 0 || coefficientsNeedUpdate)
        {
            updateCoefficients();
            coefficientsNeedUpdate = false;
        }
        else if (anyDynamic && gridPhase % dynamicCoefficientInterval == 0)
        {
            updateCoefficients (true);
        }
        gridPhase = (gridPhase + count) % coefficientInterval;

        // Dynamic bands listen to the EQ's input: this chunk has not been
        // filtered yet, so every detector hears the same unprocessed signal.
        for (auto& band : bands)
            if (band.dynRunning)
                runDynamic (band, channels, numChannels, start, count);

        for (auto& band : bands)
        {
            if (! band.active)
                continue;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                float* data = channels[ch] + start;
                auto& state = band.state[(size_t) ch];

                for (int i = 0; i < count; ++i)
                    data[i] = runSection (band.coefficients, state, data[i]);
            }

            band.freq.skip (count);
            band.q.skip (count);
            band.gain.skip (count);

            // At 0 dB the band is a pure pass-through; once its filter memory
            // has died away it is switched off and skipped (bit-exact).
            if (! band.dynRunning && ! band.gain.isSmoothing() && juce::exactlyEqual (band.gain.getCurrentValue(), 0.0f)
                && juce::exactlyEqual (band.gain.getTargetValue(), 0.0f))
            {
                bool settled = true;

                for (const auto& s : band.state)
                    settled = settled && sectionsSettled (s.z1, s.z2);

                if (settled)
                {
                    band.active = false;
                    band.state = {};
                }
            }
        }

        for (auto* pass : { &highPass, &lowPass })
        {
            if (! pass->active)
                continue;

            processPass (*pass, channels, numChannels, start, count);
            pass->freq.skip (count);
        }

        if (start + count < numSamples)
            updateTargets(); // pick up type/slope switches inside long blocks
    }

    for (size_t b = 0; b < bands.size(); ++b)
        publishedDynamicDb[b].store (bands[b].appliedDynamicDb, std::memory_order_relaxed);
}

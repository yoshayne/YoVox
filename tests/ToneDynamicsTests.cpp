#include "PluginProcessor.h"
#include "dsp/ToneEQ.h"
#include "dsp/Compressor.h"
#include "dsp/DeEsser.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

// M6a-M6d acceptance tests (CLAUDE.md Section 4 and Section 6): EQ responses
// against the expected curves, the Studio curve matching the audio, no zipper
// noise, compressor static curve and GR meter, intensity 0% = no change,
// de-esser frequency/range and no lisping, plus chain-level bypass null and
// constant-latency checks with the new modules.
namespace
{
    constexpr double fs = 48000.0;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    std::vector<float> makeSine (double frequencyHz, float amplitude, int numSamples)
    {
        std::vector<float> v ((size_t) numSamples);
        for (int i = 0; i < numSamples; ++i)
            v[(size_t) i] = amplitude * (float) std::sin (twoPi * frequencyHz * i / fs);
        return v;
    }

    double rms (const std::vector<float>& v, int start, int end)
    {
        double sum = 0.0;
        for (int i = start; i < end; ++i)
            sum += (double) v[(size_t) i] * v[(size_t) i];
        return std::sqrt (sum / juce::jmax (1, end - start));
    }

    double toDb (double x) { return 20.0 * std::log10 (juce::jmax (1.0e-12, x)); }

    // Amplitude of one frequency component (Goertzel over a whole number of
    // cycles is not required: a long window keeps leakage negligible).
    double componentAmplitude (const std::vector<float>& v, int start, int end, double frequencyHz)
    {
        double re = 0.0, im = 0.0;
        for (int i = start; i < end; ++i)
        {
            const double w = twoPi * frequencyHz * i / fs;
            re += v[(size_t) i] * std::cos (w);
            im += v[(size_t) i] * std::sin (w);
        }
        return 2.0 * std::sqrt (re * re + im * im) / (end - start);
    }

    // Runs a mono or stereo signal through any module with a
    // process (float* const*, int, int) method, in blocks of blockSize.
    template <typename Module>
    std::vector<float> runModule (Module& module, std::vector<float> signal, int blockSize = 256)
    {
        std::vector<float> right = signal;
        for (int start = 0; start < (int) signal.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) signal.size() - start);
            float* channels[2] = { signal.data() + start, right.data() + start };
            module.process (channels, 2, count);
        }
        return signal;
    }

    double measuredGainDb (ToneEQ& eq, double frequencyHz)
    {
        const int n = (int) fs; // 1 s; measure the last half
        const auto in = makeSine (frequencyHz, 0.25f, n);
        const auto out = runModule (eq, in);
        return toDb (rms (out, n / 2, n) / rms (in, n / 2, n));
    }

    // Largest second difference: a smooth sine's is tiny, a zipper step or
    // click is not.
    double maxSecondDifference (const std::vector<float>& v, int start)
    {
        double worst = 0.0;
        for (size_t i = (size_t) start + 2; i < v.size(); ++i)
            worst = juce::jmax (worst, std::abs ((double) v[i] - 2.0 * v[i - 1] + v[i - 2]));
        return worst;
    }

    template <typename ParamType, typename Value>
    void setParam (YoVoxAudioProcessor& p, const juce::String& id, Value value)
    {
        auto* param = dynamic_cast<ParamType*> (p.apvts.getParameter (id));
        jassert (param != nullptr);
        *param = value;
    }

    void setFloat (YoVoxAudioProcessor& p, const juce::String& id, float v) { setParam<juce::AudioParameterFloat> (p, id, v); }
    void setBool (YoVoxAudioProcessor& p, const juce::String& id, bool v) { setParam<juce::AudioParameterBool> (p, id, v); }
    void setChoice (YoVoxAudioProcessor& p, const juce::String& id, int v) { setParam<juce::AudioParameterChoice> (p, id, v); }
}

class ToneEqTests final : public juce::UnitTest
{
public:
    ToneEqTests() : juce::UnitTest ("Tone EQ - M6a", "YoVox") {}

    void runTest() override
    {
        beginTest ("Default EQ (all bands 0 dB, HP/LP off) is a bit-exact pass-through");
        {
            ToneEQ eq;
            eq.setSettings (defaultSettings());
            eq.prepare (fs, 2);
            juce::Random r (5);
            std::vector<float> in (20000);
            for (auto& s : in) s = r.nextFloat() * 2.0f - 1.0f;
            const auto out = runModule (eq, in, 37);
            bool same = true;
            for (size_t i = 0; i < in.size(); ++i)
                same = same && juce::exactlyEqual (in[i], out[i]);
            expect (same);
        }

        beginTest ("Bell +6 dB at 1 kHz: +6 dB at the centre, flat far away; shelves reach their gain");
        {
            auto s = defaultSettings();
            s.bands[2] = { true, Params::EqBandType::Bell, 1000.0f, 6.0f, 1.0f };
            expectWithinAbsoluteError (measure (s, 1000.0), 6.0, 0.1);
            expectWithinAbsoluteError (measure (s, 60.0), 0.0, 0.2);
            expectWithinAbsoluteError (measure (s, 15000.0), 0.0, 0.2);

            auto low = defaultSettings();
            low.bands[0] = { true, Params::EqBandType::LowShelf, 200.0f, 6.0f, 0.707f };
            expectWithinAbsoluteError (measure (low, 30.0), 6.0, 0.3);
            expectWithinAbsoluteError (measure (low, 5000.0), 0.0, 0.2);

            auto high = defaultSettings();
            high.bands[4] = { true, Params::EqBandType::HighShelf, 4000.0f, -6.0f, 0.707f };
            expectWithinAbsoluteError (measure (high, 16000.0), -6.0, 0.4);
            expectWithinAbsoluteError (measure (high, 200.0), 0.0, 0.2);
        }

        beginTest ("High-pass/low-pass: -3 dB at the corner and the textbook Butterworth slope (12 or 24 dB/oct)");
        {
            // A digital (bilinear-transform) Butterworth of order n has
            // |H|^2 = 1 / (1 + (tan(pi f / fs) / tan(pi fc / fs))^(+-2n)):
            // -3 dB at fc, and about -12 / -24 dB one octave past it.
            auto butterworthDb = [] (double f, double fc, int order, bool highPass)
            {
                const double ratio = std::tan (juce::MathConstants<double>::pi * f / fs)
                                   / std::tan (juce::MathConstants<double>::pi * fc / fs);
                const double r = highPass ? 1.0 / ratio : ratio;
                return -10.0 * std::log10 (1.0 + std::pow (r, 2.0 * order));
            };

            for (auto slope : { Params::EqSlope::Db12, Params::EqSlope::Db24 })
            {
                const int order = slope == Params::EqSlope::Db12 ? 2 : 4;

                auto hp = defaultSettings();
                hp.hpOn = true; hp.hpFreqHz = 200.0f; hp.hpSlope = slope;
                for (double f : { 200.0, 100.0, 50.0, 5000.0 })
                    expectWithinAbsoluteError (measure (hp, f), butterworthDb (f, 200.0, order, true), 0.15,
                                               "HP at " + juce::String (f));
                expectWithinAbsoluteError (measure (hp, 200.0), -3.01, 0.15);
                expectWithinAbsoluteError (measure (hp, 100.0), order == 2 ? -12.3 : -24.1, 0.3);

                auto lp = defaultSettings();
                lp.lpOn = true; lp.lpFreqHz = 4000.0f; lp.lpSlope = slope;
                for (double f : { 4000.0, 8000.0, 200.0 })
                    expectWithinAbsoluteError (measure (lp, f), butterworthDb (f, 4000.0, order, false), 0.15,
                                               "LP at " + juce::String (f));
                expectWithinAbsoluteError (measure (lp, 4000.0), -3.01, 0.15);
            }
        }

        beginTest ("The Studio graph's curve (responseDb) matches the measured audio");
        {
            auto s = defaultSettings();
            s.hpOn = true; s.hpFreqHz = 90.0f; s.hpSlope = Params::EqSlope::Db24;
            s.bands[0] = { true, Params::EqBandType::LowShelf, 150.0f, -3.0f, 0.707f };
            s.bands[1] = { true, Params::EqBandType::Bell, 400.0f, -4.5f, 2.0f };
            s.bands[2] = { true, Params::EqBandType::Bell, 2500.0f, 3.0f, 1.2f };
            s.bands[3] = { true, Params::EqBandType::Bell, 5500.0f, 2.0f, 4.0f };
            s.bands[4] = { true, Params::EqBandType::HighShelf, 10000.0f, 4.0f, 0.707f };

            for (double f : { 60.0, 120.0, 400.0, 1000.0, 2500.0, 5500.0, 12000.0 })
                expectWithinAbsoluteError (measure (s, f), ToneEQ::responseDb (s, f, fs), 0.1,
                                           "at " + juce::String (f) + " Hz");
        }

        beginTest ("No zipper noise: gain sweeps, band type switches and band on/off are smooth");
        {
            const int n = (int) fs;
            const auto in = makeSine (1000.0, 0.5f, n);
            const double sineLimit = 0.5 * std::pow (twoPi * 1000.0 / fs, 2.0); // a clean sine's 2nd difference

            ToneEQ eq;
            auto s = defaultSettings();
            eq.setSettings (s);
            eq.prepare (fs, 2);

            std::vector<float> out = in, right = in;
            for (int start = 0; start < n; start += 64)
            {
                const double t = (double) start / n;
                s.bands[2] = { true, Params::EqBandType::Bell, 1000.0f, (float) (-12.0 + 24.0 * t), 1.0f };

                if (start == n / 3) s.bands[2].type = Params::EqBandType::HighShelf;
                if (start > n / 2) s.bands[2].type = Params::EqBandType::Bell;
                s.bands[2].on = ! (start > (2 * n) / 3 && start < (5 * n) / 6);

                eq.setSettings (s);
                float* ch[2] = { out.data() + start, right.data() + start };
                eq.process (ch, 2, juce::jmin (64, n - start));
            }

            // +12 dB is a gain of 4: allow 4x a clean sine's 2nd difference plus margin.
            expectLessThan (maxSecondDifference (out, 0), sineLimit * 4.0 * 1.5);
        }
    }

private:
    static ToneEQ::Settings defaultSettings()
    {
        ToneEQ::Settings s;
        for (int b = 0; b < Params::numEqBands; ++b)
        {
            const auto& d = Params::eqBandDefaults[(size_t) b];
            s.bands[(size_t) b] = { true, d.type, d.freqHz, 0.0f, d.q };
        }
        return s;
    }

    static double measure (const ToneEQ::Settings& s, double f)
    {
        ToneEQ eq;
        eq.setSettings (s);
        eq.prepare (fs, 2);
        return measuredGainDb (eq, f);
    }
};

class CompressorTests final : public juce::UnitTest
{
public:
    CompressorTests() : juce::UnitTest ("Compressor - M6c", "YoVox") {}

    void runTest() override
    {
        beginTest ("Static curve matches the gain computer, and the GR meter matches the measured drop");
        {
            for (float levelDb : { -40.0f, -24.0f, -18.0f, -12.0f, -6.0f, 0.0f })
            {
                Compressor::Settings s;
                s.thresholdDb = -20.0f; s.ratio = 4.0f; s.kneeDb = 0.0f;
                s.attackMs = 1.0f; s.releaseMs = 50.0f; s.makeupDb = 0.0f; s.mix = 1.0f;
                s.sidechainHpHz = 20.0f;

                Compressor comp;
                comp.setSettings (s);
                comp.prepare (fs);

                const int n = (int) fs / 2;
                const auto in = makeSine (1000.0, juce::Decibels::decibelsToGain (levelDb), n);
                const auto out = runModule (comp, in);

                const double measuredReduction = -toDb (rms (out, n / 2, n) / rms (in, n / 2, n));

                // Detector level for a sine: blend of its peak and its RMS.
                const double sineDetectorDb = levelDb + toDb (Compressor::peakWeight + (1.0 - Compressor::peakWeight) / std::sqrt (2.0));
                const double expected = sineDetectorDb - Compressor::gainComputerDb ((float) sineDetectorDb, -20.0f, 4.0f, 0.0f);

                expectWithinAbsoluteError (measuredReduction, expected, 0.5, "level " + juce::String (levelDb));
                expectWithinAbsoluteError ((double) comp.getGainReductionDb(), measuredReduction, 0.5, "GR meter at " + juce::String (levelDb));
            }
        }

        beginTest ("Soft knee: the curve is continuous, never boosts, and stays within the knee's textbook bounds");
        {
            const float knee = 12.0f, ratio = 4.0f, threshold = -20.0f;
            const float maxDip = knee * (1.0f - 1.0f / ratio) / 8.0f; // deepest point, at the threshold
            float previous = Compressor::gainComputerDb (-40.0f, threshold, ratio, knee);
            bool ok = true;

            for (float x = -39.9f; x <= 0.0f; x += 0.1f)
            {
                const float soft = Compressor::gainComputerDb (x, threshold, ratio, knee);
                const float hard = Compressor::gainComputerDb (x, threshold, ratio, 0.0f);
                ok = ok && soft <= x + 1.0e-4f && soft <= hard + 1.0e-4f && soft >= hard - maxDip - 1.0e-4f;
                ok = ok && soft - previous <= 0.1f + 1.0e-4f && soft - previous >= 0.1f / ratio - 1.0e-4f; // slope between 1/R and 1
                previous = soft;
            }

            expect (ok);
        }

        beginTest ("Intensity 0% (ratio 1:1, no makeup) and module off are bit-exact");
        {
            for (bool on : { true, false })
            {
                Compressor::Settings s;
                s.on = on;
                s.ratio = on ? 1.0f : 8.0f;
                s.makeupDb = on ? 0.0f : 6.0f;

                Compressor comp;
                comp.setSettings (s);
                comp.prepare (fs);
                const auto in = makeSine (300.0, 0.9f, 20000);
                const auto out = runModule (comp, in, 33);
                bool same = true;
                for (size_t i = 0; i < in.size(); ++i)
                    same = same && juce::exactlyEqual (in[i], out[i]);
                expect (same, on ? "intensity 0%" : "module off");
            }
        }

        beginTest ("No abrupt jumps: a loud entry and an intensity sweep stay smooth");
        {
            Compressor comp;
            Compressor::Settings s; // defaults: -18 dB, 4:1, 10 ms / 80 ms
            comp.setSettings (s);
            comp.prepare (fs);

            const int n = (int) fs;
            auto in = makeSine (200.0, 0.02f, n);
            for (int i = n / 4; i < n; ++i)
                in[(size_t) i] *= 40.0f; // -34 dBFS -> -2 dBFS step at 0.25 s

            std::vector<float> out = in, right = in;
            for (int start = 0; start < n; start += 128)
            {
                const float intensity = juce::jlimit (0.0f, 1.0f, (float) (start - n / 2) / (float) (n / 4));
                s.ratio = 1.0f + (Params::compRatioDefault - 1.0f) * intensity;
                s.makeupDb = Params::compMakeupDefaultDb * intensity;
                comp.setSettings (s);
                float* ch[2] = { out.data() + start, right.data() + start };
                comp.process (ch, 2, juce::jmin (128, n - start));
            }

            // Compare against the input's own 2nd difference at the loud level.
            const double inputLimit = maxSecondDifference (in, n / 4 + 2);
            expectLessThan (maxSecondDifference (out, n / 4 + 2), inputLimit * 1.5);
        }

        beginTest ("Auto release recovers faster after a short transient than after sustained compression");
        {
            auto reductionAfter = [] (int loudSamples)
            {
                Compressor comp;
                Compressor::Settings s;
                s.autoRelease = true;
                s.makeupDb = 0.0f;
                comp.setSettings (s);
                comp.prepare (fs);

                const int quiet = (int) (0.15 * fs);
                auto in = makeSine (500.0, 0.8f, loudSamples + quiet);
                for (int i = loudSamples; i < (int) in.size(); ++i)
                    in[(size_t) i] *= 0.01f;

                runModule (comp, in, 64);
                return comp.getGainReductionDb();
            };

            const float afterTransient = reductionAfter ((int) (0.02 * fs));
            const float afterSustain = reductionAfter ((int) (2.0 * fs));
            expectLessThan (afterTransient, afterSustain);
        }
    }
};

class DeEsserTests final : public juce::UnitTest
{
public:
    DeEsserTests() : juce::UnitTest ("De-esser - M6d", "YoVox") {}

    void runTest() override
    {
        beginTest ("Frequency selectivity: sibilant-band tones are reduced, low tones are not");
        {
            expectGreaterThan (reductionFor (6500.0, -10.0f, Params::DeEssMode::Wideband), 6.0);
            expectLessThan (reductionFor (500.0, -10.0f, Params::DeEssMode::Wideband), 0.5);
        }

        beginTest ("Reduction never exceeds the range (capped at 12 dB)");
        {
            for (float range : { 4.0f, 8.0f, 12.0f, 24.0f })
            {
                const double reduction = reductionFor (6500.0, 0.0f, Params::DeEssMode::Wideband, range, -60.0f);
                expectLessThan (reduction, juce::jmin (range, Params::dsRangeMaxDb) + 0.1);
                expectGreaterThan (reduction, juce::jmin (range, Params::dsRangeMaxDb) - 0.5);
            }
        }

        beginTest ("Intensity 0% (range 0) and module off are bit-exact");
        {
            for (bool on : { true, false })
            {
                DeEsser::Settings s;
                s.on = on;
                s.rangeDb = on ? 0.0f : 12.0f;
                s.thresholdDb = -60.0f;
                DeEsser ds;
                ds.setSettings (s);
                ds.prepare (fs);
                const auto in = makeSine (7000.0, 0.7f, 20000);
                const auto out = runModule (ds, in, 29);
                bool same = true;
                for (size_t i = 0; i < in.size(); ++i)
                    same = same && juce::exactlyEqual (in[i], out[i]);
                expect (same, on ? "intensity 0%" : "module off");
            }
        }

        beginTest ("Split mode at maximum never lisps: the body of the voice is untouched");
        {
            const int n = (int) fs;
            std::vector<float> in ((size_t) n);
            for (int i = 0; i < n; ++i)
                in[(size_t) i] = 0.3f * (float) std::sin (twoPi * 250.0 * i / fs)
                               + 0.2f * (float) std::sin (twoPi * 1000.0 * i / fs)
                               + 0.3f * (float) std::sin (twoPi * 7000.0 * i / fs);

            DeEsser::Settings s;
            s.thresholdDb = -60.0f; s.rangeDb = Params::dsRangeMaxDb; s.frequencyHz = 7000.0f;
            s.mode = Params::DeEssMode::Split;
            DeEsser ds;
            ds.setSettings (s);
            ds.prepare (fs);
            const auto out = runModule (ds, in);

            auto changeDb = [&] (double f) { return toDb (componentAmplitude (out, n / 2, n, f) / componentAmplitude (in, n / 2, n, f)); };
            expectWithinAbsoluteError (changeDb (250.0), 0.0, 0.1);
            expectWithinAbsoluteError (changeDb (1000.0), 0.0, 0.3);
            expectLessThan (changeDb (7000.0), -8.0);
            expectGreaterThan (changeDb (7000.0), -12.1);

            // Wideband ducks everything, including the 250 Hz body.
            s.mode = Params::DeEssMode::Wideband;
            DeEsser wide;
            wide.setSettings (s);
            wide.prepare (fs);
            const auto wideOut = runModule (wide, in);
            expectLessThan (toDb (componentAmplitude (wideOut, n / 2, n, 250.0) / componentAmplitude (in, n / 2, n, 250.0)), -6.0);
        }

        beginTest ("Activity display matches the engine: reduction readout equals the measured drop (wideband)");
        {
            DeEsser ds;
            DeEsser::Settings s;
            s.mode = Params::DeEssMode::Wideband;
            ds.setSettings (s);
            ds.prepare (fs);
            const int n = (int) fs / 2;
            const auto in = makeSine (6500.0, 0.3f, n);
            const auto out = runModule (ds, in);
            const double measured = -toDb (rms (out, n / 2, n) / rms (in, n / 2, n));
            expectWithinAbsoluteError ((double) ds.getReductionDb(), measured, 0.5);
            expectGreaterThan ((double) ds.getDetectorLevelDb(), -20.0);
        }
    }

private:
    static double reductionFor (double f, float levelDb, Params::DeEssMode mode,
                                float range = Params::dsRangeDefaultDb, float threshold = Params::dsThreshDefaultDb)
    {
        DeEsser::Settings s;
        s.mode = mode;
        s.rangeDb = range;
        s.thresholdDb = threshold;
        DeEsser ds;
        ds.setSettings (s);
        ds.prepare (fs);
        const int n = (int) fs / 2;
        const auto in = makeSine (f, juce::Decibels::decibelsToGain (levelDb), n);
        const auto out = runModule (ds, in);
        return -toDb (rms (out, n / 2, n) / rms (in, n / 2, n));
    }
};

class ChainTestsM6 final : public juce::UnitTest
{
public:
    ChainTestsM6() : juce::UnitTest ("YoVoxAudioProcessor - M6", "YoVox") {}

    void runTest() override
    {
        beginTest ("Bypass null test: every module off, Mix 100% -> output is the input delayed by exactly the reported latency");
        {
            for (auto mode : { Params::LatencyMode::Low, Params::LatencyMode::HighQuality })
            {
                YoVoxAudioProcessor p;
                for (const auto& id : Params::moduleOnParamIds)
                    setBool (p, id, false);
                setChoice (p, Params::latencyMode, static_cast<int> (mode));
                p.prepareToPlay (fs, 512);

                const auto in = noise (12 * 512);
                const auto out = runProcessor (p, in, 512);
                const int latency = p.getLatencySamples();

                double worst = 0.0;
                for (int i = latency; i < (int) in.size(); ++i)
                    worst = juce::jmax (worst, std::abs ((double) out[(size_t) i] - in[(size_t) (i - latency)]));

                expectLessThan (worst, 1.0e-6 /* -120 dBFS */, "latency mode " + juce::String ((int) mode));
            }
        }

        beginTest ("Latency never changes when Tone/Comp/De-Ess are bypassed or the intensity macros move");
        {
            YoVoxAudioProcessor p;
            setBool (p, Params::moduleOnParamId (Params::ModuleSlot::Pitch), false);
            setFloat (p, Params::quickCompIntensity, 0.0f);
            setBool (p, Params::moduleOnParamId (Params::ModuleSlot::Comp), false);
            setBool (p, Params::moduleOnParamId (Params::ModuleSlot::DeEss), false);
            p.prepareToPlay (fs, 512);
            const int reported = p.getLatencySamples();

            auto impulsePosition = [&p]
            {
                const int n = 8 * 512;
                std::vector<float> in ((size_t) n, 0.0f);
                in[100] = 0.5f;
                const auto out = runProcessor (p, in, 512);
                int best = -1; float peak = 0.0f;
                for (int i = 0; i < n; ++i)
                    if (std::abs (out[(size_t) i]) > peak) { peak = std::abs (out[(size_t) i]); best = i; }
                return best - 100;
            };

            expectEquals (impulsePosition(), reported);

            // Toggle the new modules and intensities: reported and measured latency stay the same.
            setBool (p, Params::moduleOnParamId (Params::ModuleSlot::Tone), false);
            setFloat (p, Params::quickDeEssIntensity, 100.0f);
            runProcessor (p, std::vector<float> (4096, 0.0f), 512);
            expectEquals (p.getLatencySamples(), reported);
            expectEquals (impulsePosition(), reported);

            setBool (p, Params::moduleOnParamId (Params::ModuleSlot::Tone), true);
            setBool (p, Params::moduleOnParamId (Params::ModuleSlot::Comp), true);
            setBool (p, Params::moduleOnParamId (Params::ModuleSlot::DeEss), true);
            expectEquals (p.getLatencySamples(), reported);
        }

        beginTest ("Full default chain: any block size (1, odd, larger than the internal chunk) gives the same, finite output");
        {
            std::vector<float> reference;

            for (int blockSize : { 512, 1, 37, 1000, 4096 })
            {
                YoVoxAudioProcessor p;
                setBool (p, Params::moduleOnParamId (Params::ModuleSlot::Pitch), false); // detection timing depends on block size
                setFloat (p, Params::eqBandParamId (2, "Gain"), 5.0f);
                setBool (p, Params::eqHpOn, true);
                p.prepareToPlay (fs, blockSize);
                const auto out = runProcessor (p, voiceLike (16384), blockSize);

                bool finite = true;
                for (auto s : out) finite = finite && std::isfinite (s) && std::abs (s) < 4.0f;
                expect (finite);

                if (reference.empty())
                    reference = out;
                else
                {
                    double worst = 0.0;
                    for (size_t i = 0; i < out.size(); ++i)
                        worst = juce::jmax (worst, std::abs ((double) out[i] - reference[i]));
                    expectLessThan (worst, 1.0e-5, "block size " + juce::String (blockSize));
                }
            }
        }

        beginTest ("Quick Low/Low Mid/High Mid/Presence/Air are views of EQ band 1/2/3/4/5 gain: same parameter, same sound");
        {
            YoVoxAudioProcessor p;
            setBool (p, Params::moduleOnParamId (Params::ModuleSlot::Pitch), false);
            p.prepareToPlay (fs, 512);

            expectEquals ((int) Params::quickToneBands.size(), 5);
            for (int q = 0; q < 5; ++q)
                expectEquals (Params::quickToneBands[(size_t) q], q);
            expectEquals (Params::quickToneNames[3], juce::String ("Presence"));

            setFloat (p, Params::eqBandParamId (Params::quickToneBands[3], "Gain"), 4.5f);
            auto t = p.readToneSettings();
            expectWithinAbsoluteError (t.bands[3].gainDb, 4.5f, 1.0e-4f);
            expectWithinAbsoluteError (t.bands[4].gainDb, 0.0f, 1.0e-6f);

            setFloat (p, Params::eqBandParamId (Params::quickToneBands[4], "Gain"), -2.0f);
            t = p.readToneSettings();
            expectWithinAbsoluteError (t.bands[4].gainDb, -2.0f, 1.0e-4f);
        }

        beginTest ("State save/restore round-trips every parameter (including all M6 ones) and the EQ display state");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            juce::Random r (77);

            for (auto* param : p.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                    if (ranged->getParameterID() != Params::latencyMode)
                        ranged->setValueNotifyingHost (r.nextFloat());

            p.apvts.state.setProperty (Params::eqAnalyzerOnProperty, true, nullptr);
            p.apvts.state.setProperty (Params::eqAnalyzerSourceProperty, 0, nullptr);
            p.apvts.state.setProperty (Params::eqDisplayRangeProperty, 24, nullptr);

            juce::MemoryBlock saved;
            p.getStateInformation (saved);
            YoVoxAudioProcessor restored;
            restored.setStateInformation (saved.getData(), (int) saved.getSize());

            int checked = 0;
            for (auto* param : p.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
                {
                    auto* copy = restored.apvts.getParameter (ranged->getParameterID());
                    expect (copy != nullptr);
                    if (copy != nullptr)
                        expectEquals (copy->getCurrentValueAsText(), ranged->getCurrentValueAsText(), ranged->getParameterID());
                    ++checked;
                }

            expectGreaterThan (checked, 60);
            expect ((bool) restored.apvts.state.getProperty (Params::eqAnalyzerOnProperty));
            expectEquals ((int) restored.apvts.state.getProperty (Params::eqAnalyzerSourceProperty), 0);
            expectEquals ((int) restored.apvts.state.getProperty (Params::eqDisplayRangeProperty), 24);
        }
    }

private:
    static std::vector<float> noise (int n)
    {
        juce::Random r (321);
        std::vector<float> v ((size_t) n);
        for (auto& s : v) s = 0.5f * (r.nextFloat() * 2.0f - 1.0f);
        return v;
    }

    static std::vector<float> voiceLike (int n)
    {
        juce::Random r (42);
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            double s = 0.0;
            for (int k = 1; k <= 20; ++k)
                s += std::sin (twoPi * 180.0 * k * i / fs) / k;
            v[(size_t) i] = (float) (0.25 * s) + 0.05f * (r.nextFloat() * 2.0f - 1.0f);
        }
        return v;
    }

    // Stereo, identical channels; returns channel 0.
    static std::vector<float> runProcessor (YoVoxAudioProcessor& p, const std::vector<float>& in, int blockSize)
    {
        std::vector<float> out (in.size());
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer (2, blockSize);

        for (int start = 0; start < (int) in.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) in.size() - start);
            buffer.setSize (2, count, false, false, true);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < count; ++i)
                    buffer.setSample (ch, i, in[(size_t) (start + i)]);
            p.processBlock (buffer, midi);
            for (int i = 0; i < count; ++i)
                out[(size_t) (start + i)] = buffer.getSample (0, i);
        }
        return out;
    }
};

class ModuleCpuTestsM6 final : public juce::UnitTest
{
public:
    ModuleCpuTestsM6() : juce::UnitTest ("CPU - M6", "YoVox") {}

    void runTest() override
    {
        beginTest ("CPU: Tone (HP + LP 24 dB + five active bands), Comp and De-Ess (logged for TEST_LOG.md)");
        {
            ToneEQ::Settings eqSettings;
            eqSettings.hpOn = eqSettings.lpOn = true;
            eqSettings.hpSlope = eqSettings.lpSlope = Params::EqSlope::Db24;
            for (int b = 0; b < Params::numEqBands; ++b)
            {
                const auto& d = Params::eqBandDefaults[(size_t) b];
                eqSettings.bands[(size_t) b] = { true, d.type, d.freqHz, 3.0f, d.q };
            }

            ToneEQ eq;  eq.setSettings (eqSettings);  eq.prepare (fs, 2);
            Compressor comp; Compressor::Settings cs; cs.autoRelease = true; comp.setSettings (cs); comp.prepare (fs);
            DeEsser ds; ds.setSettings ({}); ds.prepare (fs);

            const int seconds = 10;
            juce::Random r (3);
            std::vector<float> left ((size_t) fs * seconds), right;
            for (auto& s : left) s = 0.3f * (r.nextFloat() * 2.0f - 1.0f);
            right = left;

            auto timeIt = [&] (auto& module)
            {
                auto l = left, rr = right;
                const auto start = juce::Time::getHighResolutionTicks();
                for (size_t pos = 0; pos < l.size(); pos += 512)
                {
                    float* ch[2] = { l.data() + pos, rr.data() + pos };
                    module.process (ch, 2, (int) juce::jmin ((size_t) 512, l.size() - pos));
                }
                const double elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
                return 100.0 * elapsed / seconds;
            };

            const double eqPct = timeIt (eq), compPct = timeIt (comp), dsPct = timeIt (ds);
            logMessage ("  % of one core in real time, 48 kHz stereo: Tone " + juce::String (eqPct, 2)
                        + "%, Comp " + juce::String (compPct, 2) + "%, De-Ess " + juce::String (dsPct, 2) + "%");
            expectLessThan (eqPct + compPct + dsPct, 10.0);
        }
    }
};

static ToneEqTests toneEqTests;
static CompressorTests compressorTests;
static DeEsserTests deEsserTests;
static ChainTestsM6 chainTestsM6;
static ModuleCpuTestsM6 moduleCpuTestsM6;

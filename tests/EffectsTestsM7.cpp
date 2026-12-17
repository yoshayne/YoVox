#include "PluginProcessor.h"
#include "dsp/Saturator.h"
#include "dsp/Reverb.h"
#include "dsp/Delay.h"
#include "dsp/Space.h"
#include "dsp/Limiter.h"

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <vector>

// M7 acceptance tests (CLAUDE.md Section 4 and Section 6): no aliasing
// spikes from the saturator, reverb stable at maximum decay, no runaway
// delay feedback, Easy macros exactly neutral at 50%, latency never changes
// on bypass or macro moves, ducking lowers the effects while singing and
// recovers in the gaps without clicks, and the limiter ceiling is never
// exceeded.
namespace
{
    constexpr double sr = 48000.0;
    constexpr double pi2 = juce::MathConstants<double>::twoPi;

    std::vector<float> sine (double hz, float amplitude, int n, double rate = sr)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = amplitude * (float) std::sin (pi2 * hz * i / rate);
        return v;
    }

    std::vector<float> whiteNoise (int n, float amplitude, int seed)
    {
        juce::Random r (seed);
        std::vector<float> v ((size_t) n);
        for (auto& s : v) s = amplitude * (r.nextFloat() * 2.0f - 1.0f);
        return v;
    }

    std::vector<float> vocalLike (int n, int seed = 42)
    {
        juce::Random r (seed);
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            double s = 0.0;
            for (int k = 1; k <= 20; ++k)
                s += std::sin (pi2 * 200.0 * k * i / sr) / k;
            v[(size_t) i] = (float) (0.2 * s) + 0.03f * (r.nextFloat() * 2.0f - 1.0f);
        }
        return v;
    }

    double energy (const std::vector<float>& v, int start, int end)
    {
        double e = 0.0;
        for (int i = juce::jmax (0, start); i < juce::jmin ((int) v.size(), end); ++i)
            e += (double) v[(size_t) i] * v[(size_t) i];
        return e;
    }

    double dbOf (double x) { return 20.0 * std::log10 (juce::jmax (1.0e-12, x)); }

    template <typename ParamType, typename Value>
    void setP (YoVoxAudioProcessor& p, const juce::String& id, Value value)
    {
        auto* param = dynamic_cast<ParamType*> (p.apvts.getParameter (id));
        jassert (param != nullptr);
        *param = value;
    }

    void setF (YoVoxAudioProcessor& p, const juce::String& id, float v) { setP<juce::AudioParameterFloat> (p, id, v); }
    void setB (YoVoxAudioProcessor& p, const juce::String& id, bool v)  { setP<juce::AudioParameterBool> (p, id, v); }
    void setC (YoVoxAudioProcessor& p, const juce::String& id, int v)   { setP<juce::AudioParameterChoice> (p, id, v); }

    // Stereo processor run with identical channels; returns { left, right }.
    std::pair<std::vector<float>, std::vector<float>> runStereo (YoVoxAudioProcessor& p, const std::vector<float>& in, int blockSize = 512)
    {
        std::vector<float> left (in.size()), right (in.size());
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
            {
                left[(size_t) (start + i)] = buffer.getSample (0, i);
                right[(size_t) (start + i)] = buffer.getSample (1, i);
            }
        }

        return { left, right };
    }

    std::vector<float> run (YoVoxAudioProcessor& p, const std::vector<float>& in, int blockSize = 512)
    {
        return runStereo (p, in, blockSize).first;
    }

    template <typename Module>
    std::vector<float> runMono (Module& m, std::vector<float> x, int blockSize = 256)
    {
        auto right = x;
        for (int start = 0; start < (int) x.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) x.size() - start);
            float* ch[2] = { x.data() + start, right.data() + start };
            m.process (ch, 2, count);
        }
        return x;
    }

    int loudestIndex (const std::vector<float>& v)
    {
        int best = -1; float peak = 0.0f;
        for (int i = 0; i < (int) v.size(); ++i)
            if (std::abs (v[(size_t) i]) > peak) { peak = std::abs (v[(size_t) i]); best = i; }
        return best;
    }

    // Worst aliasing product for a sine at a bin-centred frequency: the
    // loudest spectral component between 20 Hz and 20 kHz that is NOT a
    // harmonic of the input, in dB relative to the fundamental.
    // 4-term Blackman-Harris window (sidelobes below -92 dB).
    double worstAliasDb (const std::vector<float>& signal, int binOfFundamental)
    {
        constexpr int order = 14, n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> data ((size_t) (2 * n), 0.0f);
        const int start = (int) signal.size() - n;

        for (int i = 0; i < n; ++i)
        {
            const double t = pi2 * i / (n - 1);
            const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
            data[(size_t) i] = (float) (signal[(size_t) (start + i)] * w);
        }

        fft.performFrequencyOnlyForwardTransform (data.data());

        const double fundamental = data[(size_t) binOfFundamental];
        const int lowBin = (int) std::ceil (20.0 * n / sr), highBin = (int) (20000.0 * n / sr);
        double worst = 0.0;

        for (int b = lowBin; b <= highBin; ++b)
        {
            bool nearHarmonic = false;
            for (int h = binOfFundamental; h < n / 2; h += binOfFundamental)
                nearHarmonic = nearHarmonic || std::abs (b - h) <= 6;

            if (! nearHarmonic)
                worst = juce::jmax (worst, (double) data[(size_t) b]);
        }

        return dbOf (worst / fundamental);
    }
}

//==============================================================================
class SaturatorTestsM7 final : public juce::UnitTest
{
public:
    SaturatorTestsM7() : juce::UnitTest ("Saturate - M7", "YoVox") {}

    void runTest() override
    {
        beginTest ("Fixed whole-sample latency; off, Drive 0 and Mix 0 are the input delayed by exactly that latency (bit-exact)");
        {
            for (int variant = 0; variant < 3; ++variant)
            {
                Saturator s;
                Saturator::Settings st;
                if (variant == 0) st.on = false;
                if (variant == 1) st.drive = 0.0f;
                if (variant == 2) st.mix = 0.0f;
                s.setSettings (st);
                s.prepare (sr, 256);

                const int latency = s.getLatencySamples();
                expectGreaterThan (latency, 0);
                expectLessThan (latency, 200);

                const auto in = whiteNoise (8192, 0.5f, 5);
                const auto out = runMono (s, in);

                bool exact = true;
                for (int i = 0; i < (int) in.size(); ++i)
                    exact = exact && juce::exactlyEqual (out[(size_t) i], i < latency ? 0.0f : in[(size_t) (i - latency)]);
                expect (exact, "variant " + juce::String (variant));
            }
        }

        beginTest ("The shaping curves have a slope of 1 for small signals and stay bounded");
        {
            for (int typeIndex = 0; typeIndex < Params::numSatTypes; ++typeIndex) // all types, including the M11 ones
            {
                const auto type = static_cast<Params::SatType> (typeIndex);
                const float small = 1.0e-4f;
                expectWithinAbsoluteError (Saturator::shape (type, small) / small, 1.0f, 1.0e-3f);
                expectLessThan (std::abs (Saturator::shape (type, 50.0f)), 2.0f);
                expectLessThan (std::abs (Saturator::shape (type, -50.0f)), 2.0f);
            }
        }

        beginTest ("No aliasing spikes: sines across the vocal range at full drive stay clean (4x oversampling)");
        {
            const int n = 1 << 14;
            double worstOverall = -200.0;

            for (int typeIndex = 0; typeIndex < Params::numSatTypes; ++typeIndex) // all types, including the M11 ones
            {
                const auto type = static_cast<Params::SatType> (typeIndex);
                for (int bin : { 341, 853, 1365, 2389 }) // about 1, 2.5, 4 and 7 kHz
                {
                    const double hz = bin * sr / n;
                    Saturator s;
                    Saturator::Settings st;
                    st.drive = 100.0f;
                    st.type = type;
                    s.setSettings (st);
                    s.prepare (sr, 256);

                    const auto out = runMono (s, sine (hz, 0.25f, 3 * n));
                    const double alias = worstAliasDb (out, bin);

                    // The same curve without oversampling, for comparison.
                    auto naive = sine (hz, 0.25f, 3 * n);
                    const float g = std::pow (10.0f, Params::satDriveMaxDb / 20.0f);
                    const float comp = 0.5f / (Saturator::shape (type, g * 0.25f) - Saturator::shape (type, -g * 0.25f));
                    for (auto& x : naive) x = Saturator::shape (type, x * g) * comp;
                    const double naiveAlias = worstAliasDb (naive, bin);

                    logMessage ("  " + Params::satTypeChoices[(int) type] + " at " + juce::String (hz, 0) + " Hz: worst alias "
                                + juce::String (alias, 1) + " dB (without oversampling " + juce::String (naiveAlias, 1) + " dB)");
                    worstOverall = juce::jmax (worstOverall, alias);
                    expectLessThan (alias, -60.0, Params::satTypeChoices[(int) type] + " " + juce::String (hz, 0) + " Hz");
                    expectLessThan (alias, naiveAlias - 10.0, "oversampling should clearly reduce aliasing");
                }
            }

            logMessage ("  worst alias overall: " + juce::String (worstOverall, 1) + " dB below the fundamental");
        }

        beginTest ("Auto gain: a -12 dBFS sine keeps about the same level at any drive");
        {
            for (int typeIndex = 0; typeIndex < Params::numSatTypes; ++typeIndex) // all types, including the M11 ones
                for (float drive : { 10.0f, 50.0f, 100.0f })
                {
                    const auto type = static_cast<Params::SatType> (typeIndex);
                    Saturator s;
                    Saturator::Settings st;
                    st.drive = drive;
                    st.type = type;
                    s.setSettings (st);
                    s.prepare (sr, 256);

                    const auto in = sine (1000.0, 0.25f, 24000);
                    const auto out = runMono (s, in);
                    const double change = dbOf (std::sqrt (energy (out, 12000, 24000) / energy (in, 12000, 24000)));
                    expectWithinAbsoluteError (change, 0.0, 3.0);
                }
        }

        beginTest ("Turning it on/off, changing type and sweeping drive never clicks");
        {
            Saturator s;
            s.setSettings ({});
            s.prepare (sr, 256);
            std::vector<float> x = sine (220.0, 0.3f, 96000), right = x;
            double worstJump = 0.0;
            float previous = 0.0f;

            for (int start = 0, block = 0; start < (int) x.size(); start += 256, ++block)
            {
                Saturator::Settings st;
                st.drive = (float) (block % 100);
                st.type = static_cast<Params::SatType> ((block / 40) % Params::numSatTypes);
                st.on = (block / 60) % 2 == 0;
                s.setSettings (st);

                float* ch[2] = { x.data() + start, right.data() + start };
                s.process (ch, 2, 256);

                for (int i = start; i < start + 256; ++i)
                {
                    worstJump = juce::jmax (worstJump, (double) std::abs (x[(size_t) i] - previous));
                    previous = x[(size_t) i];
                }
            }

            // A 220 Hz, 0.3 sine moves at most ~0.009 per sample; allow
            // harmonics but nothing like a click (a step of 0.1 or more).
            expectLessThan (worstJump, 0.06);
        }
    }
};

//==============================================================================
class SpaceTestsM7 final : public juce::UnitTest
{
public:
    SpaceTestsM7() : juce::UnitTest ("Space - M7", "YoVox") {}

    void runTest() override
    {
        beginTest ("Reverb is stable at maximum decay and size: the tail keeps falling and stays bounded");
        {
            FdnReverb r;
            FdnReverb::Settings st;
            st.decaySeconds = Params::revDecayMaxS * 1.25f; // the Dry/Wet macro's boost, clamped inside
            st.size = 100.0f;
            st.damp = 0.0f;
            r.setSettings (st);
            r.prepare (sr);

            const int n = (int) sr * 24;
            std::vector<float> in ((size_t) n, 0.0f), left ((size_t) n), right ((size_t) n);
            for (int i = 0; i < 4800; ++i) in[(size_t) i] = 0.8f * (float) std::sin (pi2 * 300.0 * i / sr);
            r.process (in.data(), left.data(), right.data(), n);

            bool finite = true; float peak = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                finite = finite && std::isfinite (left[(size_t) i]) && std::isfinite (right[(size_t) i]);
                peak = juce::jmax (peak, std::abs (left[(size_t) i]), std::abs (right[(size_t) i]));
            }
            expect (finite);
            expectLessThan (peak, 2.0f);

            // Energy per 2-second window keeps falling (by roughly 12 dB per
            // 2 s at a 10 s decay).
            double previous = 1.0e30;
            for (int second = 2; second + 2 <= 24; second += 2)
            {
                const double e = energy (left, second * (int) sr, (second + 2) * (int) sr);
                expectLessThan (e, previous, "window starting at " + juce::String (second) + " s");
                previous = e;
            }

            const double early = energy (left, 2 * (int) sr, 4 * (int) sr);
            const double late = energy (left, 22 * (int) sr, 24 * (int) sr);
            const double dropDb = 10.0 * std::log10 (early / juce::jmax (1.0e-30, late));
            logMessage ("  10 s decay: tail fell " + juce::String (dropDb, 1) + " dB over 20 s (ideal 120 dB)");
            expectWithinAbsoluteError (dropDb, 120.0, 30.0);
        }

        beginTest ("Reverb decay time follows the Decay setting");
        {
            for (float decay : { 0.8f, 2.0f, 4.0f })
            {
                FdnReverb r;
                FdnReverb::Settings st;
                st.decaySeconds = decay;
                st.damp = 0.0f;
                st.preDelayMs = 0.0f;
                r.setSettings (st);
                r.prepare (sr);

                const int n = (int) (sr * (decay * 1.5f + 1.0f));
                auto in = whiteNoise (n, 0.0f, 1);
                for (int i = 0; i < 2400; ++i) in[(size_t) i] = 0.5f * (float) std::sin (pi2 * 500.0 * i / sr);
                std::vector<float> left ((size_t) n), right ((size_t) n);
                r.process (in.data(), left.data(), right.data(), n);

                // Energy fall between two 100 ms windows, scaled to 60 dB.
                const int a = (int) (sr * 0.3), b = (int) (sr * (0.3 + decay * 0.5));
                const int w = (int) (sr * 0.1);
                const double fall = 10.0 * std::log10 (energy (left, a, a + w) / energy (left, b, b + w));
                const double measuredT60 = (decay * 0.5) * 60.0 / fall;
                logMessage ("  Decay " + juce::String (decay, 1) + " s -> measured T60 " + juce::String (measuredT60, 2) + " s");
                expectWithinAbsoluteError (measuredT60, (double) decay, decay * 0.35);
            }
        }

        beginTest ("Delay: echoes land at the set time, synced notes follow the tempo, and max feedback dies away");
        {
            VocalDelay d;
            VocalDelay::Settings st;
            st.timeMs = 250.0f;
            st.feedback = Params::dlyFeedbackMax / 100.0f;
            st.filterHz = 20000.0f;
            d.setSettings (st);
            d.prepare (sr);

            const int n = (int) sr * 30;
            std::vector<float> in ((size_t) n, 0.0f), outL ((size_t) n), outR ((size_t) n);
            in[0] = 1.0f;
            std::vector<float> inR = in;
            const float* ins[2] = { in.data(), inR.data() };
            float* outs[2] = { outL.data(), outR.data() };
            d.process (ins, outs, 2, n);

            std::vector<float> first (outL.begin(), outL.begin() + 18000);
            expectEquals (loudestIndex (first), 12000, "first echo at 250 ms");

            // Each echo is quieter than the one before; nothing grows.
            float previousPeak = 10.0f;
            bool falling = true, finite = true;
            for (int k = 1; k < 100; ++k)
            {
                float peak = 0.0f;
                for (int i = k * 12000 - 200; i < k * 12000 + 200 && i < n; ++i)
                    peak = juce::jmax (peak, std::abs (outL[(size_t) i]));
                falling = falling && peak <= previousPeak + 1.0e-6f;
                previousPeak = peak;
            }
            for (auto s : outL) finite = finite && std::isfinite (s);
            expect (falling, "echoes grew at maximum feedback");
            expect (finite);
            float tail = 0.0f;
            for (int i = n - 48000; i < n; ++i) tail = juce::jmax (tail, std::abs (outL[(size_t) i]));
            expectLessThan (tail, 0.01f, "still loud after 30 s at maximum feedback");

            // Synced (no host tempo here, so 120 BPM): 1/4 = 500 ms, 1/8 dotted = 375 ms.
            YoVoxAudioProcessor p;
            setB (p, Params::dlySync, true);
            setC (p, Params::dlyNote, 8);
            expectWithinAbsoluteError (p.resolveDelayTimeMs(), 500.0f, 0.01f);
            setC (p, Params::dlyNote, 6);
            expectWithinAbsoluteError (p.resolveDelayTimeMs(), 375.0f, 0.01f);
            setB (p, Params::dlySync, false);
            setF (p, Params::dlyTime, 333.0f);
            expectWithinAbsoluteError (p.resolveDelayTimeMs(), 333.0f, 0.5f);
        }

        beginTest ("Ping-pong: echoes alternate left and right");
        {
            VocalDelay d;
            VocalDelay::Settings st;
            st.timeMs = 100.0f;
            st.feedback = 0.5f;
            st.filterHz = 20000.0f;
            st.pingPong = true;
            d.setSettings (st);
            d.prepare (sr);

            const int n = 24000;
            std::vector<float> l ((size_t) n, 0.0f), r ((size_t) n, 0.0f), outL ((size_t) n), outR ((size_t) n);
            l[0] = r[0] = 1.0f;
            const float* ins[2] = { l.data(), r.data() };
            float* outs[2] = { outL.data(), outR.data() };
            d.process (ins, outs, 2, n);

            auto peakNear = [] (const std::vector<float>& v, int centre)
            {
                float p = 0.0f;
                for (int i = centre - 50; i < centre + 50; ++i) p = juce::jmax (p, std::abs (v[(size_t) i]));
                return p;
            };

            expectGreaterThan (peakNear (outL, 4800), 10.0f * peakNear (outR, 4800), "first echo on the left");
            expectGreaterThan (peakNear (outR, 9600), 10.0f * peakNear (outL, 9600), "second echo on the right");
        }

        beginTest ("Ducking: the effects drop by the Duck amount while the vocal is present and come back in the gap, without clicks");
        {
            auto makeSpace = [] (float duck)
            {
                Space::Settings st;
                st.reverbMix = 0.5f;
                st.delayMix = 0.0f;
                st.reverbDuck = duck;
                st.duckReleaseMs = 300.0f;
                st.reverb.decaySeconds = 3.0f;
                return st;
            };

            // 1 s of "singing", then 2 s of silence.
            const int n = (int) sr * 3;
            auto in = vocalLike (n);
            for (int i = (int) sr; i < n; ++i) in[(size_t) i] = 0.0f;

            Space ducked, plain;
            ducked.setSettings (makeSpace (0.5f));
            plain.setSettings (makeSpace (0.0f));
            ducked.prepare (sr, 256);
            plain.prepare (sr, 256);

            std::vector<float> duckedOut = in, plainOut = in, r1 = in, r2 = in;
            float duckDuringSinging = 0.0f, duckLate = 0.0f;

            for (int start = 0; start < n; start += 256)
            {
                const int count = juce::jmin (256, n - start);
                float* a[2] = { duckedOut.data() + start, r1.data() + start };
                float* b[2] = { plainOut.data() + start, r2.data() + start };
                ducked.process (a, 2, count);
                plain.process (b, 2, count);

                if (start > (int) (sr * 0.5) && start < (int) (sr * 0.9))
                    duckDuringSinging = juce::jmin (duckDuringSinging, ducked.getReverbDuckDb());
                if (start > (int) (sr * 2.5))
                    duckLate = juce::jmin (duckLate, ducked.getReverbDuckDb());
            }

            logMessage ("  Duck 50%: reverb at " + juce::String (duckDuringSinging, 2) + " dB while singing, "
                        + juce::String (duckLate, 2) + " dB 1.5 s after the vocal stopped");
            expectWithinAbsoluteError (duckDuringSinging, -6.02f, 0.5f);   // 50% = half level while singing
            expectGreaterThan (duckLate, -0.3f);                             // back to full level in the gap

            // In the gap, the ducked and plain reverb tails converge (the
            // ducked one has come back up).
            const double tailDucked = energy (duckedOut, (int) (sr * 2.2), (int) (sr * 2.6));
            const double tailPlain = energy (plainOut, (int) (sr * 2.2), (int) (sr * 2.6));
            expectWithinAbsoluteError (10.0 * std::log10 (tailDucked / tailPlain), 0.0, 1.5);

            // While singing, the ducked output carries less reverb.
            double wetDucked = 0.0, wetPlain = 0.0;
            for (int i = (int) (sr * 0.5); i < (int) (sr * 0.9); ++i)
            {
                const double dryPart = 1.0 * in[(size_t) i]; // Mix 50% keeps the dry at full level
                wetDucked += std::pow (duckedOut[(size_t) i] - dryPart, 2.0);
                wetPlain += std::pow (plainOut[(size_t) i] - dryPart, 2.0);
            }
            expectWithinAbsoluteError (10.0 * std::log10 (wetDucked / wetPlain), -6.02, 1.0);

            // No clicks: ducking adds no sharper sample-to-sample steps than
            // the un-ducked output already has.
            auto maxStep = [] (const std::vector<float>& v)
            {
                double m = 0.0;
                for (size_t i = 1; i < v.size(); ++i) m = juce::jmax (m, (double) std::abs (v[i] - v[i - 1]));
                return m;
            };
            expectLessThan (maxStep (duckedOut), maxStep (plainOut) * 1.05 + 1.0e-4);
        }

        beginTest ("Space with both mixes at 0, and Space off, are bit-exact");
        {
            for (int variant = 0; variant < 2; ++variant)
            {
                Space s;
                Space::Settings st;
                if (variant == 0) { st.reverbMix = 0.0f; st.delayMix = 0.0f; }
                else st.on = false;
                s.setSettings (st);
                s.prepare (sr, 256);

                const auto in = vocalLike (20000);
                const auto out = runMono (s, in);
                bool exact = true;
                for (size_t i = 0; i < in.size(); ++i)
                    exact = exact && juce::exactlyEqual (in[i], out[i]);
                expect (exact, "variant " + juce::String (variant));
            }
        }
    }
};

//==============================================================================
class LimiterTestsM7 final : public juce::UnitTest
{
public:
    LimiterTestsM7() : juce::UnitTest ("Limiter - M7", "YoVox") {}

    void runTest() override
    {
        const float ceiling = juce::Decibels::decibelsToGain (Params::limiterCeilingDb);

        beginTest ("The ceiling is never exceeded (loud noise, square-ish bursts, single-sample spikes)");
        {
            Limiter l;
            l.prepare (sr);

            auto in = whiteNoise ((int) sr * 4, 4.0f, 9);
            for (int i = 0; i < (int) sr; ++i) in[(size_t) i] = (i / 100) % 2 == 0 ? 3.0f : -3.0f;
            for (int i = (int) sr * 2; i < (int) sr * 3; i += 997) in[(size_t) i] = 20.0f;

            const auto out = runMono (l, in, 333);
            float peak = 0.0f;
            for (auto s : out) peak = juce::jmax (peak, std::abs (s));
            logMessage ("  peak out " + juce::String (dbOf (peak), 3) + " dBFS (ceiling " + juce::String (Params::limiterCeilingDb, 1) + ")");
            expectLessOrEqual (peak, ceiling);
        }

        beginTest ("Below the ceiling it changes nothing (bit-exact, delayed by the lookahead); off is a plain delay");
        {
            for (bool on : { true, false })
            {
                Limiter l;
                l.setEnabled (on);
                l.prepare (sr);
                const int la = l.getLatencySamples();
                expectEquals (la, 48);

                auto in = whiteNoise (20000, on ? 0.9f : 3.0f, 2);
                const auto out = runMono (l, in);
                bool exact = true;
                for (int i = 0; i < (int) in.size(); ++i)
                    exact = exact && juce::exactlyEqual (out[(size_t) i], i < la ? 0.0f : in[(size_t) (i - la)]);
                expect (exact, on ? "on, below the ceiling" : "off");
            }
        }

        beginTest ("After a loud peak, the gain recovers to exactly 1 (bit-exact again)");
        {
            Limiter l;
            l.prepare (sr);
            auto in = whiteNoise ((int) sr * 2, 0.5f, 4);
            for (int i = 1000; i < 1100; ++i) in[(size_t) i] = 2.0f;
            const auto out = runMono (l, in);
            bool exact = true;
            int firstMismatch = -1;
            for (int i = (int) sr; i < 2 * (int) sr; ++i) // about 20 release time constants later
                if (! juce::exactlyEqual (out[(size_t) i], in[(size_t) (i - 48)]) && firstMismatch < 0)
                    firstMismatch = i;
            exact = firstMismatch < 0;
            if (! exact)
                logMessage ("  first mismatch at " + juce::String (firstMismatch) + ": " + juce::String (out[(size_t) firstMismatch], 9)
                            + " vs " + juce::String (in[(size_t) (firstMismatch - 48)], 9));
            expect (exact);
        }
    }
};

//==============================================================================
class ChainTestsM7 final : public juce::UnitTest
{
public:
    ChainTestsM7() : juce::UnitTest ("YoVoxAudioProcessor - M7", "YoVox") {}

    void runTest() override
    {
        beginTest ("Bypass null test with the full M7 chain: every module and the limiter off, Mix 100% -> exactly the input, delayed");
        {
            for (auto mode : { Params::LatencyMode::Low, Params::LatencyMode::HighQuality })
            {
                YoVoxAudioProcessor p;
                for (const auto& id : Params::moduleOnParamIds)
                    setB (p, id, false);
                setB (p, Params::limiterOn, false);
                setC (p, Params::latencyMode, (int) mode);
                p.prepareToPlay (sr, 512);

                const auto in = whiteNoise (16 * 512, 0.9f, 11);
                const auto out = run (p, in);
                const int latency = p.getLatencySamples();
                double worst = 0.0;
                for (int i = latency; i < (int) in.size(); ++i)
                    worst = juce::jmax (worst, std::abs ((double) out[(size_t) i] - in[(size_t) (i - latency)]));
                expectLessThan (worst, 1.0e-6, "latency mode " + juce::String ((int) mode));
            }
        }

        beginTest ("Latency: the reported value is pitch + oversampling + limiter, the measured delay matches, and it never changes on bypass or macro moves");
        {
            for (auto mode : { Params::LatencyMode::Low, Params::LatencyMode::HighQuality })
            {
                YoVoxAudioProcessor p;
                setC (p, Params::latencyMode, (int) mode);
                setB (p, Params::moduleOnParamId (Params::ModuleSlot::Pitch), false);
                setF (p, Params::revMix, 0.0f);   // keep the impulse the loudest thing in the output
                setF (p, Params::dlyMix, 0.0f);
                p.prepareToPlay (sr, 512);

                const int reported = p.getLatencySamples();
                logMessage ("  latency mode " + juce::String ((int) mode) + ": " + juce::String (reported) + " samples = "
                            + juce::String (1000.0 * reported / sr, 2) + " ms at 48 kHz (oversampling "
                            + juce::String (p.getSaturatorLatencySamples()) + ", limiter 48)");
                expectEquals (reported, p.getTotalLatencySamples (mode));

                auto measure = [&p]
                {
                    std::vector<float> in (8 * 512, 0.0f);
                    in[300] = 0.5f;
                    return loudestIndex (run (p, in)) - 300;
                };

                expectEquals (measure(), reported, "all on");

                // Flip every module, the limiter and every macro: neither the
                // reported nor the measured latency moves.
                const std::vector<juce::String> toggles { Params::moduleOnParamId (Params::ModuleSlot::Tone),
                                                          Params::moduleOnParamId (Params::ModuleSlot::Comp),
                                                          Params::moduleOnParamId (Params::ModuleSlot::DeEss),
                                                          Params::moduleOnParamId (Params::ModuleSlot::Saturate),
                                                          Params::moduleOnParamId (Params::ModuleSlot::Space),
                                                          Params::limiterOn };
                for (const auto& id : toggles)
                {
                    setB (p, id, false);
                    run (p, std::vector<float> (4096, 0.0f));
                    expectEquals (p.getLatencySamples(), reported, id + " off");
                    expectEquals (measure(), reported, id + " off (measured)");
                }

                for (const auto& id : { Params::macroCleanHype, Params::macroNaturalHardTune, Params::macroDryWetSpace,
                                        Params::quickCompIntensity, Params::quickDeEssIntensity })
                    for (float v : { 0.0f, 100.0f })
                    {
                        setF (p, id, v);
                        run (p, std::vector<float> (2048, 0.0f));
                        expectEquals (p.getLatencySamples(), reported, id + " = " + juce::String (v));
                    }
            }
        }

        beginTest ("Macro neutral test: Easy macros at 50% and intensity macros at 100% give output identical to macros disabled");
        {
            auto render = [] (bool macrosOn)
            {
                YoVoxAudioProcessor p;
                setF (p, Params::quickCompIntensity, 100.0f);
                setF (p, Params::quickDeEssIntensity, 100.0f);
                // Non-default user values, so a stray offset would show.
                setF (p, Params::compRatio, 5.3f);
                setF (p, Params::eqBandParamId (3, "Gain"), 2.7f);
                setF (p, Params::satDrive, 37.0f);
                setF (p, Params::revMix, 23.0f);
                setF (p, Params::revDecay, 2.6f);
                setF (p, Params::retuneSpeed, 33.0f);
                p.setMacrosEnabledForTesting (macrosOn);
                p.prepareToPlay (sr, 512);
                return runStereo (p, vocalLike (24000));
            };

            const auto on = render (true), off = render (false);
            bool identical = true;
            for (size_t i = 0; i < on.first.size(); ++i)
                identical = identical && juce::exactlyEqual (on.first[i], off.first[i]) && juce::exactlyEqual (on.second[i], off.second[i]);
            expect (identical, "macros at neutral changed the output");
        }

        beginTest ("The Easy macros reach the engine: Dry 0% removes both effects exactly; Hype and Wet change the sound");
        {
            auto render = [] (std::function<void (YoVoxAudioProcessor&)> setup)
            {
                YoVoxAudioProcessor p;
                setup (p);
                p.prepareToPlay (sr, 512);
                return run (p, vocalLike (24000));
            };

            const auto dry0 = render ([] (auto& p) { setF (p, Params::macroDryWetSpace, 0.0f); });
            const auto spaceOff = render ([] (auto& p) { setB (p, Params::moduleOnParamId (Params::ModuleSlot::Space), false); });
            bool identical = true;
            for (size_t i = 0; i < dry0.size(); ++i)
                identical = identical && juce::exactlyEqual (dry0[i], spaceOff[i]);
            expect (identical, "Dry/Wet 0% should be exactly no reverb and no delay");

            const auto neutral = render ([] (auto&) {});
            const auto hype = render ([] (auto& p) { setF (p, Params::macroCleanHype, 100.0f); });
            const auto wet = render ([] (auto& p) { setF (p, Params::macroDryWetSpace, 100.0f); });
            auto difference = [] (const std::vector<float>& a, const std::vector<float>& b)
            {
                double d = 0.0;
                for (size_t i = 0; i < a.size(); ++i) d += std::pow ((double) a[i] - b[i], 2.0);
                return d;
            };
            expectGreaterThan (difference (neutral, hype), 1.0e-3);
            expectGreaterThan (difference (neutral, wet), 1.0e-3);
        }

        beginTest ("Full default chain: finite, bounded output at 44.1, 96 and 192 kHz, mono and stereo, and the limiter holds the ceiling");
        {
            const float ceiling = juce::Decibels::decibelsToGain (Params::limiterCeilingDb);

            for (double rate : { 44100.0, 96000.0, 192000.0 })
            {
                YoVoxAudioProcessor p;
                setF (p, Params::outGain, 12.0f);
                setF (p, Params::macroCleanHype, 100.0f);
                setF (p, Params::macroDryWetSpace, 100.0f);
                p.prepareToPlay (rate, 512);

                juce::AudioBuffer<float> buffer (2, 512);
                juce::MidiBuffer midi;
                float peak = 0.0f;
                bool finite = true;

                for (int block = 0; block < (int) (rate / 512.0 * 2.0); ++block)
                {
                    for (int i = 0; i < 512; ++i)
                    {
                        const float x = 0.8f * (float) std::sin (pi2 * 220.0 * (block * 512 + i) / rate);
                        buffer.setSample (0, i, x);
                        buffer.setSample (1, i, x);
                    }
                    p.processBlock (buffer, midi);
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < 512; ++i)
                        {
                            finite = finite && std::isfinite (buffer.getSample (ch, i));
                            peak = juce::jmax (peak, std::abs (buffer.getSample (ch, i)));
                        }
                }

                expect (finite, juce::String (rate));
                expectLessOrEqual (peak, ceiling, juce::String (rate));
            }

            // Mono bus.
            YoVoxAudioProcessor mono;
            mono.setPlayConfigDetails (1, 1, sr, 512);
            mono.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> m (1, 512);
            juce::MidiBuffer midi;
            bool finite = true;
            for (int block = 0; block < 100; ++block)
            {
                for (int i = 0; i < 512; ++i) m.setSample (0, i, 0.5f * (float) std::sin (pi2 * 300.0 * (block * 512 + i) / sr));
                mono.processBlock (m, midi);
                for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (m.getSample (0, i));
            }
            expect (finite, "mono");
        }
    }
};

//==============================================================================
class CpuTestsM7 final : public juce::UnitTest
{
public:
    CpuTestsM7() : juce::UnitTest ("CPU - M7", "YoVox") {}

    void runTest() override
    {
        beginTest ("CPU: Saturate (4x oversampled), Space (reverb + delay + ducking), Limiter, and the full chain (logged for TEST_LOG.md)");
        {
            const int seconds = 10;
            const auto left = vocalLike ((int) sr * seconds);

            auto timeIt = [&] (auto& module)
            {
                auto l = left, r = left;
                const auto start = juce::Time::getHighResolutionTicks();
                for (size_t pos = 0; pos < l.size(); pos += 512)
                {
                    float* ch[2] = { l.data() + pos, r.data() + pos };
                    module.process (ch, 2, (int) juce::jmin ((size_t) 512, l.size() - pos));
                }
                return 100.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) / seconds;
            };

            Saturator sat; sat.setSettings ({}); sat.prepare (sr, 512);
            Space space; Space::Settings ss; ss.reverbMix = 0.3f; ss.delayMix = 0.2f; space.setSettings (ss); space.prepare (sr, 512);
            Limiter lim; lim.prepare (sr);

            const double satPct = timeIt (sat), spacePct = timeIt (space), limPct = timeIt (lim);

            YoVoxAudioProcessor p;
            p.prepareToPlay (sr, 512);
            const auto start = juce::Time::getHighResolutionTicks();
            run (p, left);
            const double fullPct = 100.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) / seconds;

            logMessage ("  % of one core in real time, 48 kHz stereo: Saturate " + juce::String (satPct, 2) + "%, Space "
                        + juce::String (spacePct, 2) + "%, Limiter " + juce::String (limPct, 2) + "%, full default chain "
                        + juce::String (fullPct, 2) + "%");
            expectLessThan (satPct + spacePct + limPct, 15.0);
        }
    }
};

static SaturatorTestsM7 saturatorTestsM7;
static SpaceTestsM7 spaceTestsM7;
static LimiterTestsM7 limiterTestsM7;
static ChainTestsM7 chainTestsM7;
static CpuTestsM7 cpuTestsM7;

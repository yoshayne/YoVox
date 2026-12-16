#include "PluginProcessor.h"
#include "dsp/Width.h"

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <vector>

// M9 acceptance tests (CLAUDE.md Section 4): doubles sound wide on a stereo
// track and collapse cleanly to mono (no comb-filter hollowness at the
// stated settings); Double 0 is bit-exact; the latency is unchanged.
namespace
{
    constexpr double sr = 48000.0;
    constexpr double pi2 = juce::MathConstants<double>::twoPi;

    struct Stereo
    {
        std::vector<float> left, right;
    };

    std::vector<float> sine (double hz, float amplitude, int n)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = amplitude * (float) std::sin (pi2 * hz * i / sr);
        return v;
    }

    std::vector<float> noise (int n, float amplitude, int seed)
    {
        juce::Random r (seed);
        std::vector<float> v ((size_t) n);
        for (auto& s : v) s = amplitude * (r.nextFloat() * 2.0f - 1.0f);
        return v;
    }

    // A sung-like tone with vibrato and a little breath noise.
    std::vector<float> voice (int n, int seed = 3)
    {
        juce::Random r (seed);
        std::vector<float> v ((size_t) n);
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double f0 = 220.0 * (1.0 + 0.01 * std::sin (pi2 * 5.5 * i / sr));
            phase += pi2 * f0 / sr;
            double s = 0.0;
            for (int k = 1; k <= 15; ++k)
                s += std::sin (k * phase) / k;
            v[(size_t) i] = (float) (0.15 * s) + 0.01f * (r.nextFloat() * 2.0f - 1.0f);
        }
        return v;
    }

    Width::Settings settings (float amount, float detune = Params::dblDetuneDefaultCents,
                              float delay = Params::dblDelayDefaultMs, float spread = Params::stereoSpreadDefault)
    {
        Width::Settings s;
        s.amount = amount;
        s.detuneCents = detune;
        s.delayMs = delay;
        s.spread = spread;
        return s;
    }

    Stereo run (Width& w, const std::vector<float>& left, const std::vector<float>& right, int blockSize = 256)
    {
        Stereo out { left, right };
        for (int start = 0; start < (int) left.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) left.size() - start);
            float* ch[2] = { out.left.data() + start, out.right.data() + start };
            w.process (ch, 2, count);
        }
        return out;
    }

    Stereo runFresh (const Width::Settings& s, const std::vector<float>& left, const std::vector<float>& right, int blockSize = 256)
    {
        Width w;
        w.setSettings (s);
        w.prepare (sr);
        return run (w, left, right, blockSize);
    }

    // Average frequency from rising zero crossings (linear interpolation).
    double frequencyOf (const std::vector<float>& x, int start, int end)
    {
        double first = -1.0, last = -1.0;
        int crossings = 0;
        for (int i = start + 1; i < end; ++i)
        {
            if (x[(size_t) (i - 1)] < 0.0f && x[(size_t) i] >= 0.0f)
            {
                const double t = (i - 1) + x[(size_t) (i - 1)] / (double) (x[(size_t) (i - 1)] - x[(size_t) i]);
                if (first < 0.0) first = t;
                last = t;
                ++crossings;
            }
        }
        return crossings > 1 ? (crossings - 1) * sr / (last - first) : 0.0;
    }

    double correlationOf (const std::vector<float>& l, const std::vector<float>& r, int start)
    {
        double lr = 0.0, ll = 0.0, rr = 0.0;
        for (size_t i = (size_t) start; i < l.size(); ++i)
        {
            lr += (double) l[i] * r[i];
            ll += (double) l[i] * l[i];
            rr += (double) r[i] * r[i];
        }
        return lr / std::sqrt (ll * rr);
    }

    // Long-term average power spectrum (Welch, 16384-point Hann frames,
    // 50% overlap: 2.9 Hz bins, fine enough to see comb notches 36 Hz apart).
    constexpr int spectrumOrder = 14;

    std::vector<double> averagePower (const std::vector<float>& x, int start)
    {
        constexpr int order = spectrumOrder, n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<double> power ((size_t) (n / 2), 0.0);
        std::vector<float> frame ((size_t) (2 * n));

        for (int s = start; s + n <= (int) x.size(); s += n / 2)
        {
            for (int i = 0; i < n; ++i)
            {
                const double w = 0.5 - 0.5 * std::cos (pi2 * i / (n - 1));
                frame[(size_t) i] = (float) (x[(size_t) (s + i)] * w);
            }
            std::fill (frame.begin() + n, frame.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (frame.data());
            for (int b = 0; b < n / 2; ++b)
                power[(size_t) b] += (double) frame[(size_t) b] * frame[(size_t) b];
        }
        return power;
    }

    // Peak-to-peak ripple (dB) of the mono sum's average response from
    // fromHz to toHz, at the FFT's 2.9 Hz resolution.
    double monoRippleDb (const std::vector<float>& input, const Stereo& out, double fromHz, double toHz)
    {
        std::vector<float> mono (input.size());
        for (size_t i = 0; i < input.size(); ++i)
            mono[i] = 0.5f * (out.left[i] + out.right[i]);

        const int start = (int) (0.5 * sr);
        const auto in = averagePower (input, start), outP = averagePower (mono, start);
        const double binHz = sr / (double) (1 << spectrumOrder);
        double lo = 1.0e9, hi = -1.0e9;

        for (int b = (int) (fromHz / binHz); b <= (int) (toHz / binHz); ++b)
        {
            const double ratio = outP[(size_t) b] / in[(size_t) b];
            const double db = 10.0 * std::log10 (ratio);
            lo = juce::jmin (lo, db);
            hi = juce::jmax (hi, db);
        }
        return hi - lo;
    }

    template <typename ParamType, typename Value>
    void setP (YoVoxAudioProcessor& p, const juce::String& id, Value value)
    {
        auto* param = dynamic_cast<ParamType*> (p.apvts.getParameter (id));
        jassert (param != nullptr);
        *param = value;
    }

    void setF (YoVoxAudioProcessor& p, const juce::String& id, float v) { setP<juce::AudioParameterFloat> (p, id, v); }
    void setB (YoVoxAudioProcessor& p, const juce::String& id, bool v)  { setP<juce::AudioParameterBool> (p, id, v); }

    Stereo runPlugin (YoVoxAudioProcessor& p, const std::vector<float>& left, const std::vector<float>& right, int blockSize = 512)
    {
        Stereo out { std::vector<float> (left.size()), std::vector<float> (left.size()) };
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int start = 0; start < (int) left.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) left.size() - start);
            buffer.setSize (2, count, false, false, true);
            buffer.copyFrom (0, 0, left.data() + start, count);
            buffer.copyFrom (1, 0, right.data() + start, count);
            p.processBlock (buffer, midi);
            std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + count, out.left.begin() + start);
            std::copy (buffer.getReadPointer (1), buffer.getReadPointer (1) + count, out.right.begin() + start);
        }
        return out;
    }
}

class WidthTestsM9 final : public juce::UnitTest
{
public:
    WidthTestsM9() : juce::UnitTest ("Vocal Width - M9", "YoVox") {}

    void runTest() override
    {
        const auto vocal = voice (48000 * 4);
        const auto vocalRight = [&]
        {
            auto r = vocal;
            for (size_t i = 0; i < r.size(); ++i) r[i] = 0.9f * r[i] + 0.002f * (float) std::sin (0.01 * (double) i);
            return r;
        }();

        beginTest ("Double 0, and the module off, are bit-exact");
        {
            auto off = settings (60.0f);
            off.on = false;
            for (const auto& s : { settings (0.0f), settings (0.0f, 20.0f, 35.0f, 30.0f), off })
            {
                const auto out = runFresh (s, vocal, vocalRight);
                expect (out.left == vocal && out.right == vocalRight);
            }
        }

        beginTest ("Switching it off mid-stream glides out, then is bit-exact again");
        {
            Width w;
            w.setSettings (settings (80.0f));
            w.prepare (sr);
            const int half = (int) vocal.size() / 2;
            std::vector<float> l1 (vocal.begin(), vocal.begin() + half), r1 (vocalRight.begin(), vocalRight.begin() + half);
            std::vector<float> l2 (vocal.begin() + half, vocal.end()), r2 (vocalRight.begin() + half, vocalRight.end());
            const auto first = run (w, l1, r1);

            auto off = settings (80.0f);
            off.on = false;
            w.setSettings (off);
            const auto second = run (w, l2, r2);

            double worstJump = 0.0;
            float previous = first.left.back();
            for (int i = 0; i < 4800; ++i)
            {
                worstJump = juce::jmax (worstJump, (double) std::abs (second.left[(size_t) i] - previous));
                previous = second.left[(size_t) i];
            }
            expectLessThan (worstJump, 0.2, "no click while it glides out");

            bool exact = true;
            for (size_t i = (size_t) (0.05 * sr); i < l2.size(); ++i)
                exact = exact && juce::exactlyEqual (second.left[i], l2[i]) && juce::exactlyEqual (second.right[i], r2[i]);
            expect (exact, "bit-exact 50 ms after switching off");
            expect (! w.isActive());
        }

        beginTest ("Micro-pitch: one copy is Detune cents higher, the other the same amount lower");
        {
            // 500 Hz fits the shifter's head spacing (10 ms) exactly (5 cycles),
            // so the two read heads are in step and the crossfades don't
            // disturb the measurement.
            const auto tone = sine (500.0, 0.3f, (int) (sr * 9.0));
            for (float cents : { 8.0f, 20.0f })
            {
                const auto out = runFresh (settings (100.0f, cents, 20.0f, 100.0f), tone, tone);
                std::vector<float> copyA (tone.size()), copyB (tone.size());
                for (size_t i = 0; i < tone.size(); ++i)
                {
                    copyA[i] = out.left[i] - tone[i];   // Width 100: the left side holds only copy A
                    copyB[i] = out.right[i] - tone[i];
                }
                const int from = (int) (0.5 * sr), to = (int) tone.size();
                const double centsA = 1200.0 * std::log2 (frequencyOf (copyA, from, to) / 500.0);
                const double centsB = 1200.0 * std::log2 (frequencyOf (copyB, from, to) / 500.0);
                logMessage ("  Detune " + juce::String (cents, 0) + " cents: copy A " + juce::String (centsA, 2)
                            + " cents, copy B " + juce::String (centsB, 2) + " cents");
                expectWithinAbsoluteError (centsA, (double) cents, 1.0);
                expectWithinAbsoluteError (centsB, (double) -cents, 1.0);
            }
        }

        beginTest ("Delay: copy A sits Delay behind the lead, copy B 1.37x further (Detune 0)");
        {
            std::vector<float> impulse ((size_t) (sr * 0.2), 0.0f);
            impulse[0] = 1.0f;
            const auto out = runFresh (settings (100.0f, 0.0f, 20.0f, 100.0f), impulse, impulse);
            auto loudest = [&] (const std::vector<float>& side)
            {
                int best = 1; float peak = 0.0f;
                for (int i = 1; i < (int) side.size(); ++i)
                    if (std::abs (side[(size_t) i]) > peak) { peak = std::abs (side[(size_t) i]); best = i; }
                return best;
            };
            const double msA = 1000.0 * loudest (out.left) / sr, msB = 1000.0 * loudest (out.right) / sr;
            logMessage ("  copy A at " + juce::String (msA, 2) + " ms, copy B at " + juce::String (msB, 2) + " ms (Delay 20 ms)");
            expectWithinAbsoluteError (msA, 20.0, 0.05);
            expectWithinAbsoluteError (msB, 20.0 * Params::dblSecondDelayRatio, 0.7); // plus up to 0.6 ms of wander
        }

        beginTest ("Wide on a stereo track: the copies spread the image; Width 0 keeps it centred");
        {
            const auto wide = runFresh (settings (60.0f), vocal, vocal);
            const auto centred = runFresh (settings (60.0f, Params::dblDetuneDefaultCents, Params::dblDelayDefaultMs, 0.0f), vocal, vocal);
            const double cWide = correlationOf (wide.left, wide.right, (int) sr);
            const double cCentred = correlationOf (centred.left, centred.right, (int) sr);
            logMessage ("  L/R correlation: Double 60%, Width 100% " + juce::String (cWide, 3) + "; Width 0% "
                        + juce::String (cCentred, 4) + " (the input alone is 1.000)");
            expectLessThan (cWide, 0.85, "clearly wider than the input");
            expectGreaterThan (cWide, 0.0, "never so wide that the sides cancel");
            expectGreaterThan (cCentred, 0.9999);
        }

        beginTest ("Width never changes the mono sum");
        {
            const auto a = runFresh (settings (70.0f, 12.0f, 25.0f, 0.0f), vocal, vocalRight);
            const auto b = runFresh (settings (70.0f, 12.0f, 25.0f, 100.0f), vocal, vocalRight);
            double worst = 0.0;
            for (size_t i = 0; i < vocal.size(); ++i)
                worst = juce::jmax (worst, (double) std::abs ((a.left[i] + a.right[i]) - (b.left[i] + b.right[i])));
            logMessage ("  largest mono-sum difference between Width 0 and 100: " + juce::String (worst, 9));
            expectLessThan (worst, 1.0e-5);
        }

        beginTest ("Collapses cleanly to mono: no fixed comb-filter notches at the default settings");
        {
            const auto in = noise ((int) (sr * 20.0), 0.3f, 11);
            const auto moving = runFresh (settings (50.0f), in, in);
            const auto noDetune = runFresh (settings (50.0f, 0.0f), in, in);

            // For comparison, a plain double: the same two copies at fixed
            // delays (20 and 27.4 ms), with no detune and no wander.
            Stereo plain { in, in };
            const int delayA = (int) std::round (Params::dblDelayDefaultMs * 0.001 * sr);
            const int delayB = (int) std::round (Params::dblDelayDefaultMs * Params::dblSecondDelayRatio * 0.001 * sr);
            for (size_t i = 0; i < in.size(); ++i)
            {
                if (i >= (size_t) delayA) plain.left[i]  += 0.5f * in[i - (size_t) delayA];
                if (i >= (size_t) delayB) plain.right[i] += 0.5f * in[i - (size_t) delayB];
            }

            const double rippleMoving = monoRippleDb (in, moving, 300.0, 8000.0);
            const double rippleNoDetune = monoRippleDb (in, noDetune, 300.0, 8000.0);
            const double ripplePlain = monoRippleDb (in, plain, 300.0, 8000.0);
            logMessage ("  mono sum, Double 50%: ripple " + juce::String (rippleMoving, 2) + " dB at the default Detune ("
                        + juce::String (Params::dblDetuneDefaultCents, 0) + " cents), " + juce::String (rippleNoDetune, 2)
                        + " dB at Detune 0 (the wander still moves the notches); a plain fixed-delay double: "
                        + juce::String (ripplePlain, 2) + " dB");
            expectLessThan (rippleMoving, 3.0);
            expectLessThan (rippleNoDetune, ripplePlain * 0.5, "even at Detune 0 the wander keeps it well clear of a plain double");
            expectGreaterThan (ripplePlain, 6.0, "the plain double really is hollow (the test can see it)");
            expectLessThan (rippleMoving, ripplePlain * 0.25, "far flatter than a plain double");
        }

        beginTest ("The same result for every host buffer size; a mono track gets centred copies");
        {
            const auto s = settings (65.0f, 10.0f, 22.0f, 80.0f);
            const auto reference = runFresh (s, vocal, vocalRight, 256);
            for (int blockSize : { 1, 32, 333, 2048 })
            {
                const auto out = runFresh (s, vocal, vocalRight, blockSize);
                expect (out.left == reference.left && out.right == reference.right, "block size " + juce::String (blockSize));
            }

            Width w;
            w.setSettings (s);
            w.prepare (sr);
            auto mono = vocal;
            for (int start = 0; start < (int) mono.size(); start += 256)
            {
                float* ch[1] = { mono.data() + start };
                w.process (ch, 1, juce::jmin (256, (int) mono.size() - start));
            }
            bool finite = true;
            double difference = 0.0;
            for (size_t i = 0; i < mono.size(); ++i)
            {
                finite = finite && std::isfinite (mono[i]);
                difference = juce::jmax (difference, (double) std::abs (mono[i] - vocal[i]));
            }
            expect (finite);
            expectGreaterThan (difference, 0.01, "the copies are added on a mono track too");
            expectEquals (w.getCorrelation(), 1.0f);
        }

        beginTest ("In the plugin: no added latency; Width at defaults is identical to Width off");
        {
            for (int mode = 0; mode < 2; ++mode)
            {
                YoVoxAudioProcessor p;
                setP<juce::AudioParameterChoice> (p, Params::latencyMode, mode);
                p.prepareToPlay (sr, 512);
                const int latency = p.getLatencySamples();
                expectEquals (latency, mode == 0 ? 1109 : 2109);

                const auto defaults = runPlugin (p, vocal, vocalRight);

                YoVoxAudioProcessor q;
                setP<juce::AudioParameterChoice> (q, Params::latencyMode, mode);
                setB (q, Params::moduleOnParamId (Params::ModuleSlot::Width), false);
                q.prepareToPlay (sr, 512);
                const auto off = runPlugin (q, vocal, vocalRight);
                expect (defaults.left == off.left && defaults.right == off.right, "defaults vs off, mode " + juce::String (mode));

                setF (p, Params::dblAmount, 100.0f);
                setF (p, Params::dblDelay, 40.0f);
                runPlugin (p, vocal, vocalRight);
                expectEquals (p.getLatencySamples(), latency, "Double at maximum");
                setB (p, Params::moduleOnParamId (Params::ModuleSlot::Width), false);
                runPlugin (p, vocal, vocalRight);
                expectEquals (p.getLatencySamples(), latency, "Width off");
            }

            // Measured: an impulse through the plugin with every module off
            // except Width (Double 0) arrives exactly at the reported latency.
            YoVoxAudioProcessor p;
            for (int i = 0; i < Params::numModuleSlots; ++i)
                if (static_cast<Params::ModuleSlot> (i) != Params::ModuleSlot::Width)
                    setB (p, Params::moduleOnParamId (static_cast<Params::ModuleSlot> (i)), false);
            setB (p, Params::limiterOn, false);
            p.prepareToPlay (sr, 512);
            std::vector<float> impulse ((size_t) (sr * 0.2), 0.0f);
            impulse[100] = 1.0f;
            const auto out = runPlugin (p, impulse, impulse);
            int peakAt = -1;
            for (int i = 0; i < (int) out.left.size(); ++i)
                if (out.left[(size_t) i] > 0.5f) { peakAt = i; break; }
            expectEquals (peakAt - 100, p.getLatencySamples());
        }

        beginTest ("CPU: Width at full Double (logged for TEST_LOG.md)");
        {
            const auto in = voice ((int) sr * 10);
            Width w;
            w.setSettings (settings (100.0f, 15.0f, 30.0f, 100.0f));
            w.prepare (sr);
            double best = 1.0e9;
            for (int attempt = 0; attempt < 3; ++attempt)
            {
                auto l = in, r = in;
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (int start = 0; start < (int) l.size(); start += 256)
                {
                    float* ch[2] = { l.data() + start, r.data() + start };
                    w.process (ch, 2, juce::jmin (256, (int) l.size() - start));
                }
                best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            const double percent = 100.0 * best / (1000.0 * in.size() / sr);
            logMessage ("  Width: " + juce::String (percent, 2) + "% of one core in real time, 48 kHz stereo");
            expectLessThan (percent, 10.0);
        }
    }
};

static WidthTestsM9 widthTestsM9;

#include "PluginProcessor.h"
#include "dsp/Exciter.h"
#include "dsp/Saturator.h"

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <vector>

// Exciter (its own Excite knob in Saturate, added after M8; since 2026-12-19
// a clean presence enhancer): lifts the areas of EQ band 3 (High Mid) and
// band 4 (Presence) with no new harmonics at all, the same on quiet and loud
// steady singing, easing off on loud moments; the lows are untouched;
// Excite 0 is bit-exact; no clicks; the latency is the saturator's, so the
// plugin's latency does not change.
namespace
{
    constexpr double sr = 48000.0;
    constexpr double pi2 = juce::MathConstants<double>::twoPi;
    constexpr int fftOrder = 14, fftSize = 1 << fftOrder;

    std::vector<float> sine (double hz, float amplitude, int n)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = amplitude * (float) std::sin (pi2 * hz * i / sr);
        return v;
    }

    double dbOf (double x) { return 20.0 * std::log10 (juce::jmax (1.0e-12, x)); }

    double rmsOf (const std::vector<float>& v, int from, int to)
    {
        double sum = 0.0;
        for (int i = from; i < to; ++i)
            sum += (double) v[(size_t) i] * v[(size_t) i];
        return std::sqrt (sum / juce::jmax (1, to - from));
    }

    // Magnitude spectrum of the last 2^14 samples (Blackman-Harris window).
    std::vector<float> spectrum (const std::vector<float>& signal)
    {
        juce::dsp::FFT fft (fftOrder);
        std::vector<float> data ((size_t) (2 * fftSize), 0.0f);
        const int start = (int) signal.size() - fftSize;

        for (int i = 0; i < fftSize; ++i)
        {
            const double t = pi2 * i / (fftSize - 1);
            const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
            data[(size_t) i] = (float) (signal[(size_t) (start + i)] * w);
        }

        fft.performFrequencyOnlyForwardTransform (data.data());
        return data;
    }

    // Saturator (at the given drive) followed by the Exciter, the way the
    // plugin runs them. Mono signal on both channels; returns the left one.
    std::vector<float> runSaturateStage (const std::vector<float>& in, float drive, float excite, int blockSize = 256)
    {
        Saturator sat;
        Saturator::Settings s;
        s.drive = drive;
        sat.setSettings (s);
        sat.prepare (sr, 256);

        Exciter ex;
        Exciter::Settings e;
        e.amount = excite;
        ex.setSettings (e);
        ex.prepare (sr, 256);

        std::vector<float> left = in, right = in, preL = in, preR = in;
        for (int start = 0; start < (int) in.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) in.size() - start);
            float* ch[2] = { left.data() + start, right.data() + start };
            const float* pre[2] = { preL.data() + start, preR.data() + start };
            sat.process (ch, 2, count);
            ex.process (pre, ch, 2, count);
        }
        return left;
    }

    // How much louder a steady tone comes out with the Exciter than without
    // (Drive 0, so the saturator is clean), in dB.
    double liftDb (double hz, float amplitude, float excite)
    {
        const auto in = sine (hz, amplitude, 3 * fftSize);
        const auto with = runSaturateStage (in, 0.0f, excite), without = runSaturateStage (in, 0.0f, 0.0f);
        const int n = (int) in.size();
        return dbOf (rmsOf (with, n - fftSize, n) / rmsOf (without, n - fftSize, n));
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

    std::vector<float> runPlugin (YoVoxAudioProcessor& p, const std::vector<float>& in, int blockSize = 512)
    {
        std::vector<float> out (in.size());
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int start = 0; start < (int) in.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) in.size() - start);
            buffer.setSize (2, count, false, false, true);
            for (int ch = 0; ch < 2; ++ch)
                buffer.copyFrom (ch, 0, in.data() + start, count);
            p.processBlock (buffer, midi);
            std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + count, out.begin() + start);
        }
        return out;
    }
}

class ExciterTests final : public juce::UnitTest
{
public:
    ExciterTests() : juce::UnitTest ("Exciter - Saturate", "YoVox") {}

    void runTest() override
    {
        beginTest ("Excite 0 adds nothing: the Saturate output is bit-exact");
        {
            const auto in = sine (3100.0, 0.3f, 20000);
            for (float drive : { 0.0f, 20.0f, 80.0f })
            {
                const auto withExciter = runSaturateStage (in, drive, 0.0f);

                Saturator sat;
                Saturator::Settings s;
                s.drive = drive;
                sat.setSettings (s);
                sat.prepare (sr, 256);
                std::vector<float> left = in, right = in;
                for (int start = 0; start < (int) in.size(); start += 256)
                {
                    const int count = juce::jmin (256, (int) in.size() - start);
                    float* ch[2] = { left.data() + start, right.data() + start };
                    sat.process (ch, 2, count);
                }

                expect (withExciter == left, "drive " + juce::String (drive));
            }
        }

        beginTest ("It lifts the High Mid (band 3) and Presence (band 4) areas, more as Excite goes up");
        {
            for (double hz : { (double) Params::satExciteLowHz, (double) Params::satExciteHighHz })
            {
                double previous = 0.0;
                for (float excite : { 25.0f, 50.0f, 100.0f })
                {
                    const double lift = liftDb (hz, 0.1f, excite);
                    logMessage ("  " + juce::String (hz, 0) + " Hz tone, Excite " + juce::String (excite, 0)
                                + ": " + juce::String (lift, 2) + " dB louder");
                    expectGreaterThan (lift, previous + 1.0, "more Excite, more lift");
                    previous = lift;
                }
                expectWithinAbsoluteError (previous, 6.0, 1.5, "about +6 dB at Excite 100");
            }
        }

        beginTest ("Clean: no new harmonics at all, even at Excite 100 on a loud tone");
        {
            const int bin = 853; // 2499 Hz
            const auto in = sine (bin * sr / fftSize, 0.3f, 3 * fftSize);
            const auto spec = spectrum (runSaturateStage (in, 0.0f, 100.0f));
            double loudest = -200.0;
            for (int h = 2; h <= 9; ++h)
                if (h * bin < fftSize / 2)
                    loudest = juce::jmax (loudest, dbOf (spec[(size_t) (h * bin)] / spec[(size_t) bin]));
            logMessage ("  2.5 kHz tone at Excite 100: loudest harmonic " + juce::String (loudest, 1) + " dB below the tone");
            expectLessThan (loudest, -90.0);
        }

        beginTest ("It only ever adds: no dip anywhere from 100 Hz to 16 kHz at Excite 100 (so it never sounds hollow)");
        {
            double lowest = 100.0, lowestHz = 0.0;
            for (double hz : { 100.0, 250.0, 400.0, 600.0, 800.0, 1000.0, 1300.0, 1600.0, 2000.0, 3200.0, 4000.0,
                               7000.0, 9000.0, 12000.0, 16000.0 })
            {
                const double lift = liftDb (hz, 0.1f, 100.0f);
                if (lift < lowest) { lowest = lift; lowestHz = hz; }
            }
            logMessage ("  smallest lift " + juce::String (lowest, 3) + " dB, at " + juce::String (lowestHz, 0) + " Hz");
            expectGreaterThan (lowest, -0.05);
        }

        beginTest ("The lows are untouched (a 200 Hz tone at Excite 100)");
        {
            const double lift = liftDb (200.0, 0.25f, 100.0f);
            logMessage ("  200 Hz tone: " + juce::String (lift, 3) + " dB");
            expectWithinAbsoluteError (lift, 0.0, 0.2);
        }

        beginTest ("The same lift on quiet and loud steady singing (40 dB apart)");
        {
            const double loud = liftDb (Params::satExciteHighHz, 0.3f, 60.0f), quiet = liftDb (Params::satExciteHighHz, 0.003f, 60.0f);
            logMessage ("  5.5 kHz at Excite 60: loud tone " + juce::String (loud, 2) + " dB, 40 dB quieter " + juce::String (quiet, 2) + " dB");
            expectWithinAbsoluteError (quiet, loud, 0.1);
        }

        beginTest ("It eases off on a sudden loud moment, so a pushed word does not get harsh");
        {
            // 1.5 s at a normal level, then 150 ms 20 dB louder.
            const int normal = (int) (1.5 * sr), burst = (int) (0.15 * sr);
            auto in = sine (Params::satExciteHighHz, 0.03f, normal + burst);
            for (int i = normal; i < normal + burst; ++i)
                in[(size_t) i] *= 10.0f;

            const auto with = runSaturateStage (in, 0.0f, 100.0f), without = runSaturateStage (in, 0.0f, 0.0f);
            const int quarter = (int) (0.05 * sr);
            const double steadyLift = dbOf (rmsOf (with, normal - quarter, normal) / rmsOf (without, normal - quarter, normal));
            const double burstLift  = dbOf (rmsOf (with, normal + 2 * quarter, normal + burst) / rmsOf (without, normal + 2 * quarter, normal + burst));
            logMessage ("  lift at the normal level " + juce::String (steadyLift, 2) + " dB, on the loud moment " + juce::String (burstLift, 2) + " dB");
            expectGreaterThan (steadyLift - burstLift, 1.0, "less lift on the loud moment");
            expectGreaterThan (burstLift, 1.0, "but still some");
        }

        beginTest ("Turning Excite up and down, and on and off, never clicks; any block size gives the same result");
        {
            // A 3.5 kHz tone has nothing near 18 kHz; a click is broadband
            // and would show there. Drive 0, so the saturator is clean.
            auto run = [] (bool moving)
            {
                Saturator sat;
                Saturator::Settings clean;
                clean.drive = 0.0f;
                sat.setSettings (clean);
                sat.prepare (sr, 256);
                Exciter ex;
                ex.prepare (sr, 256);

                std::vector<float> x = sine (3500.0, 0.3f, 96000), right = x, preL = x, preR = x;
                for (int start = 0, block = 0; start < (int) x.size(); start += 256, ++block)
                {
                    Exciter::Settings e;
                    e.amount = moving ? (float) ((block * 7) % 101) : 100.0f;
                    e.on = moving ? (block / 50) % 2 == 0 : true;
                    ex.setSettings (e);
                    float* ch[2] = { x.data() + start, right.data() + start };
                    const float* pre[2] = { preL.data() + start, preR.data() + start };
                    sat.process (ch, 2, 256);
                    ex.process (pre, ch, 2, 256);
                }

                // Four high-pass stages at 18 kHz (8th order).
                juce::dsp::IIR::Filter<float> hp[4];
                for (auto& f : hp)
                    f.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, 18000.0f);
                double worst = 0.0;
                for (size_t i = 0; i < x.size(); ++i)
                {
                    float h = x[i];
                    for (auto& f : hp)
                        h = f.processSample (h);
                    if (i > 4800)
                        worst = juce::jmax (worst, (double) std::abs (h));
                }
                return worst;
            };

            const double steady = run (false), moving = run (true);
            logMessage ("  content above 18 kHz: Excite held at 100 " + juce::String (dbOf (steady), 1)
                        + " dBFS, Excite moving and switching " + juce::String (dbOf (moving), 1) + " dBFS");
            expectLessThan (dbOf (moving), -70.0, "no clicks when moving or switching Excite");

            const auto in = sine (4100.0, 0.2f, 30000);
            const auto reference = runSaturateStage (in, 30.0f, 60.0f, 256);
            for (int blockSize : { 1, 32, 333, 2048 })
                expect (runSaturateStage (in, 30.0f, 60.0f, blockSize) == reference, "block size " + juce::String (blockSize));
        }

        beginTest ("In the plugin: Excite works with Drive 0, Saturate off turns it off, and the latency never changes");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (sr, 512);
            const int latency = p.getLatencySamples();
            expectEquals (p.getSaturatorLatencySamples(), 61);

            // Only Saturate in the chain, Drive 0.
            for (auto slot : { Params::ModuleSlot::Cleanup, Params::ModuleSlot::Pitch, Params::ModuleSlot::Tone,
                               Params::ModuleSlot::Comp, Params::ModuleSlot::DeEss, Params::ModuleSlot::Space })
                setB (p, Params::moduleOnParamId (slot), false);
            setB (p, Params::limiterOn, false);
            setF (p, Params::satDrive, 0.0f);

            const auto in = sine (4000.0, 0.2f, 48000);
            const auto plain = runPlugin (p, in);

            setF (p, Params::satExcite, 80.0f);
            const auto excited = runPlugin (p, in);
            expectEquals (p.getLatencySamples(), latency, "Excite on");

            double difference = 0.0;
            for (size_t i = 24000; i < in.size(); ++i)
                difference = juce::jmax (difference, (double) std::abs (excited[i] - plain[i]));
            expectGreaterThan (difference, 0.001, "Excite changes the sound with Drive at 0");

            setB (p, Params::moduleOnParamId (Params::ModuleSlot::Saturate), false);
            runPlugin (p, in); // let it glide out
            const auto off = runPlugin (p, in);
            expectEquals (p.getLatencySamples(), latency, "Saturate off");

            // The input history carries on from the previous run, so compare
            // once the latency has passed.
            bool exact = true;
            for (size_t i = (size_t) latency; i < in.size(); ++i)
                exact = exact && juce::exactlyEqual (off[i], in[i - (size_t) latency]);
            expect (exact, "Saturate off: the input, delayed by the latency, bit for bit");
        }
    }
};

static ExciterTests exciterTests;

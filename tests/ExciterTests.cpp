#include "PluginProcessor.h"
#include "dsp/Exciter.h"
#include "dsp/Saturator.h"

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <vector>

// Exciter (its own Excite knob in Saturate, added after M8, rebuilt after
// M12c): adds only new overtones to the top of the voice, in the same
// proportion on quiet and loud words; the voice itself, and everything below
// the band, are untouched; very quiet hiss is left alone; Excite 0 is
// bit-exact; no aliasing; the latency is the saturator's, so the plugin's
// latency does not change.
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

        beginTest ("It adds new overtones to the top of the voice, more as Excite goes up, without changing the note itself");
        {
            const int bin = 1365; // 3999 Hz
            const auto in = sine (bin * sr / fftSize, 0.1f, 3 * fftSize);
            const auto inSpec = spectrum (in);
            double previous = -200.0;

            for (float excite : { 20.0f, 50.0f, 100.0f })
            {
                const auto spec = spectrum (runSaturateStage (in, 0.0f, excite));
                const double second = dbOf (spec[(size_t) (2 * bin)] / spec[(size_t) bin]);
                const double change = dbOf (spec[(size_t) bin] / inSpec[(size_t) bin]);
                logMessage ("  4 kHz tone, Excite " + juce::String (excite, 0) + ": 2nd harmonic " + juce::String (second, 1)
                            + " dB below the tone; the tone itself changed " + juce::String (change, 2) + " dB");
                expectGreaterThan (second, previous + 3.0, "more Excite, more harmonics");
                expectWithinAbsoluteError (change, 0.0, 0.5, "the note itself stays at its level");
                previous = second;
            }

            expectGreaterThan (previous, -30.0, "Excite 100 adds clearly audible harmonics");
        }

        beginTest ("The 3rd overtone joins in only from Excite 30 up; low settings are pure air (2nd overtone)");
        {
            const int bin = 1365; // 3999 Hz
            const auto in = sine (bin * sr / fftSize, 0.1f, 3 * fftSize);
            double thirdAt20 = 0.0, thirdAt100 = 0.0;
            for (float excite : { 20.0f, 100.0f })
            {
                const auto spec = spectrum (runSaturateStage (in, 0.0f, excite));
                const double third = dbOf (spec[(size_t) (3 * bin)] / spec[(size_t) bin]);
                logMessage ("  4 kHz tone, Excite " + juce::String (excite, 0) + ": 3rd overtone " + juce::String (third, 1) + " dB below the tone");
                (excite < 50.0f ? thirdAt20 : thirdAt100) = third;
            }
            expectLessThan (thirdAt20, -50.0, "Excite 20: no 3rd overtone");
            expectGreaterThan (thirdAt100, -20.0, "Excite 100: a clear 3rd overtone");
        }

        beginTest ("Same sparkle on quiet and loud words: the overtones keep their share 40 dB down; quiet hiss is left alone");
        {
            const int bin = 1365; // 3999 Hz
            auto secondShare = [&] (float amplitude)
            {
                const auto in = sine (bin * sr / fftSize, amplitude, 3 * fftSize);
                const auto spec = spectrum (runSaturateStage (in, 0.0f, 60.0f));
                return dbOf (spec[(size_t) (2 * bin)] / spec[(size_t) bin]);
            };

            const double loud = secondShare (0.3f), quiet = secondShare (0.003f), hiss = secondShare (0.0001f);
            logMessage ("  2nd overtone share at Excite 60: loud tone " + juce::String (loud, 1) + " dB, 40 dB quieter "
                        + juce::String (quiet, 1) + " dB, 70 dB quieter (hiss level) " + juce::String (hiss, 1) + " dB");
            expectWithinAbsoluteError (quiet, loud, 1.0, "a word 40 dB quieter gets the same share of overtones");
            expectLessThan (hiss, loud - 8.0, "hiss-level signals get much less");
        }

        beginTest ("Below its band the voice is untouched (a 200 Hz tone at Excite 100)");
        {
            const int bin = 68; // 199 Hz
            const auto in = sine (bin * sr / fftSize, 0.25f, 3 * fftSize);
            const auto inSpec = spectrum (in), outSpec = spectrum (runSaturateStage (in, 0.0f, 100.0f));
            const double change = dbOf (outSpec[(size_t) bin] / inSpec[(size_t) bin]);
            double loudest = -200.0;
            for (int h = 2; h <= 20; ++h)
                loudest = juce::jmax (loudest, dbOf (outSpec[(size_t) (h * bin)] / outSpec[(size_t) bin]));

            logMessage ("  200 Hz tone: level change " + juce::String (change, 3) + " dB, loudest added harmonic "
                        + juce::String (loudest, 1) + " dB");
            expectWithinAbsoluteError (change, 0.0, 0.05);
            expectLessThan (loudest, -60.0);
        }

        beginTest ("No aliasing: a 7 kHz tone at Excite 100 makes only true harmonics (4x oversampling)");
        {
            const int bin = 2389; // 6999 Hz
            const auto spec = spectrum (runSaturateStage (sine (bin * sr / fftSize, 0.25f, 3 * fftSize), 0.0f, 100.0f));
            const int lowBin = (int) std::ceil (20.0 * fftSize / sr), highBin = (int) (20000.0 * fftSize / sr);
            double worst = 0.0;
            for (int b = lowBin; b <= highBin; ++b)
            {
                bool nearHarmonic = false;
                for (int h = bin; h < fftSize / 2; h += bin)
                    nearHarmonic = nearHarmonic || std::abs (b - h) <= 6;
                if (! nearHarmonic)
                    worst = juce::jmax (worst, (double) spec[(size_t) b]);
            }
            const double alias = dbOf (worst / spec[(size_t) bin]);
            logMessage ("  worst alias " + juce::String (alias, 1) + " dB below the tone");
            expectLessThan (alias, -60.0);
        }

        beginTest ("Turning Excite up and down, and on and off, never clicks; any block size gives the same result");
        {
            // A 3.5 kHz tone and its 2nd and 3rd overtones (7 and 10.5 kHz)
            // have nothing near 18 kHz; a click is broadband and would
            // show there. Drive 0, so the saturator adds no overtones of its
            // own. Compare with Excite held at 100 the whole time.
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

                // Four high-pass stages at 18 kHz (8th order), so the 10.5 kHz
                // overtone itself is 40 dB down and cannot hide a click.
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

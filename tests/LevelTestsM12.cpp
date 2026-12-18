#include "PluginProcessor.h"
#include "dsp/AutoLevel.h"
#include "dsp/Compressor.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

// Auto Level and Comp Auto Makeup (added after M12c, Shayne 2026-12-18):
// a quietly recorded vocal comes up to the level the presets were tuned on,
// without pulling up the noise between phrases; more compression is always
// louder, never quieter; neither adds latency; both off are bit-exact.
namespace
{
    constexpr double sr = 48000.0;
    constexpr double pi2 = juce::MathConstants<double>::twoPi;

    int secs (double s) { return (int) std::round (s * sr); }

    double rmsDb (const std::vector<float>& v, int start, int end)
    {
        double e = 0.0;
        int count = 0;
        for (int i = juce::jmax (0, start); i < juce::jmin ((int) v.size(), end); ++i, ++count)
            e += (double) v[(size_t) i] * v[(size_t) i];
        return 10.0 * std::log10 (juce::jmax (1.0e-24, e / juce::jmax (1, count)));
    }

    // A take: 1.5 s sung phrases (a note with 12 harmonics, at singingDb RMS)
    // with 0.6 s gaps of room noise noiseBelowDb under the singing.
    struct Take
    {
        std::vector<float> samples;
        std::vector<std::pair<int, int>> phrases, gaps;
    };

    Take makeTake (double seconds, double singingDb, double noiseBelowDb = 25.0)
    {
        Take t;
        const int n = secs (seconds);
        t.samples.assign ((size_t) n, 0.0f);
        const double noteGain = std::pow (10.0, singingDb / 20.0) / 0.9; // 12 harmonics at 1/k: RMS ~ 0.9
        const double noiseGain = std::pow (10.0, (singingDb - noiseBelowDb) / 20.0) * std::sqrt (3.0);
        juce::Random random (7);
        const double notes[] = { 220.0, 247.0, 196.0, 262.0 };
        int pos = 0, index = 0;

        while (pos < n)
        {
            const int phraseEnd = juce::jmin (n, pos + secs (1.5));
            const double f0 = notes[index++ % 4];
            for (int i = pos; i < phraseEnd; ++i)
            {
                double s = 0.0;
                for (int k = 1; k <= 12; ++k)
                    s += std::sin (pi2 * f0 * k * (i - pos) / sr) / k;
                t.samples[(size_t) i] = (float) (noteGain * s);
            }
            t.phrases.push_back ({ pos, phraseEnd });
            pos = phraseEnd;

            const int gapEnd = juce::jmin (n, pos + secs (0.6));
            for (int i = pos; i < gapEnd; ++i)
                t.samples[(size_t) i] = (float) (noiseGain * (random.nextFloat() * 2.0f - 1.0f));
            if (gapEnd > pos)
                t.gaps.push_back ({ pos, gapEnd });
            pos = gapEnd;
        }

        // Noise under the singing too (a real room), so the gaps aren't special.
        for (auto& [a, b] : t.phrases)
            for (int i = a; i < b; ++i)
                t.samples[(size_t) i] += (float) (noiseGain * (random.nextFloat() * 2.0f - 1.0f));
        return t;
    }

    std::vector<float> runAutoLevel (AutoLevel& level, const std::vector<float>& in, int blockSize,
                                     std::vector<float>* gainTrace = nullptr)
    {
        std::vector<float> out (in);
        for (int pos = 0; pos < (int) out.size(); pos += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) out.size() - pos);
            float* channels[1] = { out.data() + pos };
            level.process (channels, 1, count);
            if (gainTrace != nullptr)
                gainTrace->push_back (level.getGainDb());
        }
        return out;
    }

    void setPlain (YoVoxAudioProcessor& p, const juce::String& id, float value)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    std::vector<float> render (YoVoxAudioProcessor& p, const std::vector<float>& in)
    {
        constexpr int blockSize = 512;
        std::vector<float> out;
        out.reserve (in.size());
        for (int pos = 0; pos < (int) in.size(); pos += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) in.size() - pos);
            juce::AudioBuffer<float> buffer (2, count);
            buffer.copyFrom (0, 0, in.data() + pos, count);
            buffer.copyFrom (1, 0, in.data() + pos, count);
            juce::MidiBuffer midi;
            p.processBlock (buffer, midi);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + count);
        }
        return out;
    }

    // Average RMS of the phrases from `fromSeconds` on (output shifted by the latency).
    double phrasesDb (const Take& t, const std::vector<float>& out, double fromSeconds, int latency = 0)
    {
        double e = 0.0;
        int count = 0;
        for (auto& [a, b] : t.phrases)
            if (a >= secs (fromSeconds))
                for (int i = a + secs (0.1); i < b; ++i, ++count) // skip each note's onset
                {
                    const int j = i + latency;
                    if (j < (int) out.size())
                        e += (double) out[(size_t) j] * out[(size_t) j];
                }
        return 10.0 * std::log10 (juce::jmax (1.0e-24, e / juce::jmax (1, count)));
    }

    double gapsDb (const Take& t, const std::vector<float>& out, double fromSeconds, int latency = 0)
    {
        double e = 0.0;
        int count = 0;
        for (auto& [a, b] : t.gaps)
            if (a >= secs (fromSeconds))
                for (int i = a + secs (0.15); i < b; ++i, ++count) // after each word's tail
                {
                    const int j = i + latency;
                    if (j < (int) out.size())
                        e += (double) out[(size_t) j] * out[(size_t) j];
                }
        return 10.0 * std::log10 (juce::jmax (1.0e-24, e / juce::jmax (1, count)));
    }
}

class LevelTestsM12 final : public juce::UnitTest
{
public:
    LevelTestsM12() : juce::UnitTest ("Auto Level and Auto Makeup - after M12c", "YoVox") {}

    void runTest() override
    {
        beginTest ("Auto Level: a take sung 11.5 dB below the target comes up to it");
        {
            AutoLevel level;
            level.prepare (sr);
            const auto take = makeTake (24.0, Params::autoLevelTargetDb - 11.5);
            const auto out = runAutoLevel (level, take.samples, 512);
            logMessage ("  gain after 24 s: " + juce::String (level.getGainDb(), 2) + " dB; singing heard at "
                        + juce::String (level.getVoiceLevelDb(), 1) + " dB");
            expectWithinAbsoluteError (level.getGainDb(), 11.5f, 1.0f);
            expectWithinAbsoluteError ((float) phrasesDb (take, out, 12.0), Params::autoLevelTargetDb, 1.0f);
        }

        beginTest ("Auto Level: the gaps come up no more than the voice (room noise is not pulled up)");
        {
            AutoLevel level;
            level.prepare (sr);
            const auto take = makeTake (24.0, Params::autoLevelTargetDb - 10.0);
            std::vector<float> trace;
            const auto out = runAutoLevel (level, take.samples, 32, &trace);
            const double inRatio = gapsDb (take, take.samples, 12.0) - phrasesDb (take, take.samples, 12.0);
            const double outRatio = gapsDb (take, out, 12.0) - phrasesDb (take, out, 12.0);
            logMessage ("  gap vs phrase: in " + juce::String (inRatio, 2) + " dB, out " + juce::String (outRatio, 2) + " dB");
            expectLessOrEqual (outRatio, inRatio + 0.5);

            // Inside each gap (after the first 10 s) the gain holds still.
            float worstDrift = 0.0f;
            for (auto& [a, b] : take.gaps)
                if (a > secs (10.0))
                {
                    const int first = (a + secs (0.1)) / 32, last = b / 32 - 1;
                    if (last > first && last < (int) trace.size())
                        worstDrift = juce::jmax (worstDrift, std::abs (trace[(size_t) last] - trace[(size_t) first]));
                }
            logMessage ("  largest gain change inside a gap: " + juce::String (worstDrift, 3) + " dB");
            expectLessThan (worstDrift, 0.05f);
        }

        beginTest ("Auto Level: a take at or above the target is untouched (bit-exact)");
        {
            for (double above : { 1.5, 6.0 }) // the detector reads this synthetic take about 0.5 dB low
            {
                AutoLevel level;
                level.prepare (sr);
                const auto take = makeTake (12.0, Params::autoLevelTargetDb + above);
                const auto out = runAutoLevel (level, take.samples, 512);
                expect (out == take.samples, "unchanged at " + juce::String (above, 1) + " dB above the target");
                expectEquals (level.getGainDb(), 0.0f);
            }
        }

        beginTest ("Auto Level: never more than the maximum boost; silence and very quiet noise get none");
        {
            AutoLevel level;
            level.prepare (sr);
            const auto take = makeTake (16.0, -45.0); // would need +24.5 dB
            std::vector<float> trace;
            runAutoLevel (level, take.samples, 512, &trace);
            float maxGain = 0.0f;
            for (auto g : trace)
                maxGain = juce::jmax (maxGain, g);
            expectLessOrEqual (maxGain, Params::autoLevelMaxBoostDb);
            expectWithinAbsoluteError (level.getGainDb(), Params::autoLevelMaxBoostDb, 0.01f);

            AutoLevel quietNoise;
            quietNoise.prepare (sr);
            std::vector<float> noise ((size_t) secs (8.0));
            juce::Random random (3);
            for (auto& s : noise)
                s = 0.002f * (random.nextFloat() * 2.0f - 1.0f); // about -59 dB RMS: never "singing"
            const auto out = runAutoLevel (quietNoise, noise, 512);
            expect (out == noise, "very quiet noise is untouched");
        }

        beginTest ("Auto Level: off is bit-exact, and switching off returns to 0 dB within 30 ms");
        {
            const auto take = makeTake (12.0, Params::autoLevelTargetDb - 8.0);
            AutoLevel off;
            off.prepare (sr);
            off.setOn (false);
            expect (runAutoLevel (off, take.samples, 512) == take.samples);

            AutoLevel level;
            level.prepare (sr);
            runAutoLevel (level, take.samples, 512);
            expectGreaterThan (level.getGainDb(), 5.0f);
            level.setOn (false);
            std::vector<float> more (take.samples.begin(), take.samples.begin() + secs (0.03));
            runAutoLevel (level, more, 32);
            expectEquals (level.getGainDb(), 0.0f);
            std::vector<float> after (take.samples.begin(), take.samples.begin() + secs (0.5));
            expect (runAutoLevel (level, after, 512) == after, "untouched once back at 0 dB");
        }

        beginTest ("Auto Level: any host buffer size gives exactly the same result");
        {
            const auto take = makeTake (10.0, Params::autoLevelTargetDb - 9.0);
            AutoLevel reference;
            reference.prepare (sr);
            const auto expected = runAutoLevel (reference, take.samples, 4096);
            for (int blockSize : { 17, 32, 64, 441, 1000 })
            {
                AutoLevel level;
                level.prepare (sr);
                expect (runAutoLevel (level, take.samples, blockSize) == expected, "block size " + juce::String (blockSize));
            }
        }

        beginTest ("Auto Makeup: follows the settings, 0 with Compression at 0%, the module off or Auto Makeup off");
        {
            YoVoxAudioProcessor p;
            p.setPlayConfigDetails (2, 2, sr, 512);
            p.prepareToPlay (sr, 512);
            const auto take = makeTake (2.0, Params::autoLevelTargetDb);
            render (p, take.samples);

            Compressor::Settings c;
            c.thresholdDb = Params::compThreshDefaultDb;
            c.ratio = 1.0f + (Params::compRatioDefault - 1.0f) * Params::quickCompIntensityDefault / 100.0f;
            c.kneeDb = Params::compKneeDefaultDb;
            const float expected = Compressor::autoMakeupDbFor (c);
            logMessage ("  default settings: Auto Makeup +" + juce::String (p.getCompAutoMakeupDb(), 2) + " dB");
            expectGreaterThan (expected, 1.0f);
            expectWithinAbsoluteError (p.getCompAutoMakeupDb(), expected, 0.01f);

            setPlain (p, Params::quickCompIntensity, 0.0f);
            render (p, take.samples);
            expectEquals (p.getCompAutoMakeupDb(), 0.0f);

            setPlain (p, Params::quickCompIntensity, 100.0f);
            setPlain (p, Params::compAutoMakeup, 0.0f);
            render (p, take.samples);
            expectEquals (p.getCompAutoMakeupDb(), 0.0f);

            setPlain (p, Params::compAutoMakeup, 1.0f);
            setPlain (p, Params::moduleOnParamId (Params::ModuleSlot::Comp), 0.0f);
            render (p, take.samples);
            expectEquals (p.getCompAutoMakeupDb(), 0.0f);
        }

        beginTest ("Auto Makeup is added at the output: everything before it hears the same level");
        {
            // With the limiter off, Auto Makeup on and off differ by one
            // constant gain: Saturate and the rest saw exactly the same signal.
            const auto take = makeTake (6.0, Params::autoLevelTargetDb);
            std::vector<float> outs[2];
            float makeup = 0.0f;
            for (int on = 0; on < 2; ++on)
            {
                YoVoxAudioProcessor p;
                setPlain (p, Params::limiterOn, 0.0f);
                setPlain (p, Params::compAutoMakeup, on == 1 ? 1.0f : 0.0f);
                setPlain (p, Params::satDrive, 60.0f); // plenty of saturation, which a level change would alter
                p.setPlayConfigDetails (2, 2, sr, 512);
                p.prepareToPlay (sr, 512);
                outs[on] = render (p, take.samples);
                if (on == 1)
                    makeup = p.getCompAutoMakeupDb();
            }
            const float gain = juce::Decibels::decibelsToGain (makeup);
            double worst = 0.0, peak = 0.0;
            for (size_t i = (size_t) secs (0.1); i < outs[0].size(); ++i)
            {
                worst = juce::jmax (worst, (double) std::abs (outs[1][i] - outs[0][i] * gain));
                peak = juce::jmax (peak, (double) std::abs (outs[1][i]));
            }
            logMessage ("  Auto Makeup +" + juce::String (makeup, 2) + " dB; largest difference from a pure gain "
                        + juce::String (juce::Decibels::gainToDecibels (worst / juce::jmax (1.0e-12, peak), -200.0), 1) + " dB below the peak");
            expectGreaterThan (makeup, 1.0f);
            expectLessThan (worst, peak * 1.0e-5);
        }

        beginTest ("Auto Makeup: turning Compression up never makes the vocal quieter");
        {
            const auto take = makeTake (8.0, Params::autoLevelTargetDb);
            double previous = -1000.0;
            juce::String levels;
            for (float intensity : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
            {
                YoVoxAudioProcessor p;
                setPlain (p, Params::limiterOn, 0.0f);
                setPlain (p, Params::quickCompIntensity, intensity);
                p.setPlayConfigDetails (2, 2, sr, 512);
                p.prepareToPlay (sr, 512);
                const auto out = render (p, take.samples);
                const double level = phrasesDb (take, out, 3.0, p.getLatencySamples());
                levels << juce::String (intensity, 0) << "%: " << juce::String (level, 2) << " dB  ";
                expectGreaterOrEqual (level, previous - 0.1, "Compression " + juce::String (intensity, 0) + "%");
                previous = level;
            }
            logMessage ("  " + levels);
        }

        beginTest ("A quiet take (12 dB down) comes out of the default chain as loud as a normal one; latency unchanged");
        {
            double levels[2] {};
            int latencies[2] {};
            for (int quiet = 0; quiet < 2; ++quiet)
            {
                const auto take = makeTake (24.0, Params::autoLevelTargetDb + 1.0 - (quiet == 1 ? 12.0 : 0.0));
                YoVoxAudioProcessor p;
                p.setPlayConfigDetails (2, 2, sr, 512);
                p.prepareToPlay (sr, 512);
                const auto out = render (p, take.samples);
                latencies[quiet] = p.getLatencySamples();
                levels[quiet] = phrasesDb (take, out, 12.0, latencies[quiet]);
            }
            logMessage ("  default chain output: normal take " + juce::String (levels[0], 2) + " dB, 12 dB quieter take "
                        + juce::String (levels[1], 2) + " dB");
            expectWithinAbsoluteError (levels[1], levels[0], 1.5);
            expectEquals (latencies[1], latencies[0]);

            YoVoxAudioProcessor off;
            setPlain (off, Params::inputAutoLevel, 0.0f);
            off.setPlayConfigDetails (2, 2, sr, 512);
            off.prepareToPlay (sr, 512);
            expectEquals (off.getLatencySamples(), latencies[0]);
        }
    }
};

static LevelTestsM12 levelTestsM12;

#include "PluginProcessor.h"
#include "dsp/VocalCleanup.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

// M8 acceptance tests (CLAUDE.md Section 4): the gate closes on room noise
// without chopping word ends; plosive thumps are reduced while normal low
// end is untouched; breaths are lowered but "s" and "sh" are not; every
// amount at 0 is bit-exact; no latency is added.
namespace
{
    constexpr double sr = 48000.0;
    constexpr double pi2 = juce::MathConstants<double>::twoPi;

    int ms (double milliseconds) { return (int) std::round (milliseconds * 0.001 * sr); }

    double rmsDb (const std::vector<float>& v, int start, int end)
    {
        double e = 0.0;
        int count = 0;
        for (int i = juce::jmax (0, start); i < juce::jmin ((int) v.size(), end); ++i, ++count)
            e += (double) v[(size_t) i] * v[(size_t) i];
        return 10.0 * std::log10 (juce::jmax (1.0e-24, e / juce::jmax (1, count)));
    }

    void scaleToRmsDb (std::vector<float>& v, double targetDb)
    {
        const double now = rmsDb (v, 0, (int) v.size());
        const float g = (float) std::pow (10.0, (targetDb - now) / 20.0);
        for (auto& s : v) s *= g;
    }

    // A sung note: fundamental plus 11 harmonics falling at 1/k.
    std::vector<float> note (double f0, int n, double rmsLevelDb)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            double s = 0.0;
            for (int k = 1; k <= 12; ++k)
                if (f0 * k < 0.45 * sr)
                    s += std::sin (pi2 * f0 * k * i / sr) / k;
            v[(size_t) i] = (float) s;
        }
        scaleToRmsDb (v, rmsLevelDb);
        return v;
    }

    // Simple RBJ filters to shape test noise.
    struct Filter
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        static Filter make (bool highPass, double hz)
        {
            const double w0 = pi2 * hz / sr, alpha = std::sin (w0) / (2.0 * 0.7071), c = std::cos (w0), a0 = 1.0 + alpha;
            Filter f;
            f.b0 = (highPass ? (1.0 + c) : (1.0 - c)) * 0.5 / a0;
            f.b1 = (highPass ? -(1.0 + c) : (1.0 - c)) / a0;
            f.b2 = f.b0;
            f.a1 = -2.0 * c / a0;
            f.a2 = (1.0 - alpha) / a0;
            return f;
        }

        double run (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    // Band-limited noise: high-passed at loHz (twice) and low-passed at hiHz (twice).
    std::vector<float> bandNoise (int n, double loHz, double hiHz, double rmsLevelDb, int seed)
    {
        juce::Random r (seed);
        auto h1 = Filter::make (true, loHz), h2 = Filter::make (true, loHz);
        auto l1 = Filter::make (false, hiHz), l2 = Filter::make (false, hiHz);
        std::vector<float> v ((size_t) n);
        for (auto& s : v)
        {
            double x = r.nextFloat() * 2.0 - 1.0;
            if (loHz > 0.0) x = h2.run (h1.run (x));
            if (hiHz > 0.0) x = l2.run (l1.run (x));
            s = (float) x;
        }
        scaleToRmsDb (v, rmsLevelDb);
        return v;
    }

    std::vector<float> lowBandOf (const std::vector<float>& v, double hz)
    {
        auto a = Filter::make (false, hz), b = Filter::make (false, hz);
        std::vector<float> out (v.size());
        for (size_t i = 0; i < v.size(); ++i)
            out[i] = (float) b.run (a.run (v[i]));
        return out;
    }

    void append (std::vector<float>& to, const std::vector<float>& part)
    {
        to.insert (to.end(), part.begin(), part.end());
    }

    void addInto (std::vector<float>& to, const std::vector<float>& part, int at)
    {
        for (size_t i = 0; i < part.size() && at + (int) i < (int) to.size(); ++i)
            to[(size_t) at + i] += part[i];
    }

    std::vector<float> runCleanup (const VocalCleanup::Settings& s, std::vector<float> x, int blockSize = 256)
    {
        VocalCleanup c;
        c.setSettings (s);
        c.prepare (sr);
        auto right = x;
        for (int start = 0; start < (int) x.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) x.size() - start);
            float* ch[2] = { x.data() + start, right.data() + start };
            c.process (ch, 2, count);
        }
        return x;
    }

    VocalCleanup::Settings offSettings()
    {
        VocalCleanup::Settings s;
        s.gateRangeDb = 0.0f;
        s.plosiveAmount = 0.0f;
        s.breathReductionDb = 0.0f;
        return s;
    }

    bool identical (const std::vector<float>& a, const std::vector<float>& b)
    {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (! juce::exactlyEqual (a[i], b[i]))
                return false;
        return true;
    }

    // A phrase-like test take: two notes with breath, "sh" and "s" between.
    struct Take
    {
        std::vector<float> audio;
        int breathStart = 0, breathEnd = 0, shStart = 0, shEnd = 0, sStart = 0, sEnd = 0;
        std::vector<std::pair<int, int>> notes;
    };

    Take makeTake()
    {
        Take t;
        auto addNote = [&t] (double f0, int length)
        {
            const int start = (int) t.audio.size();
            append (t.audio, note (f0, length, -18.0));
            t.notes.push_back ({ start, start + length });
        };

        addNote (220.0, ms (600));
        t.breathStart = (int) t.audio.size();
        append (t.audio, bandNoise (ms (400), 300.0, 3000.0, -46.0, 1));   // breath: soft, broad, mid-band noise
        t.breathEnd = (int) t.audio.size();
        addNote (247.0, ms (400));
        t.shStart = (int) t.audio.size();
        append (t.audio, bandNoise (ms (150), 2000.0, 5000.0, -26.0, 2));  // "sh"
        t.shEnd = (int) t.audio.size();
        addNote (196.0, ms (300));
        t.sStart = (int) t.audio.size();
        append (t.audio, bandNoise (ms (150), 5500.0, 0.0, -24.0, 3));     // "s"
        t.sEnd = (int) t.audio.size();
        addNote (220.0, ms (300));

        // A little room noise everywhere, as in any real recording.
        addInto (t.audio, bandNoise ((int) t.audio.size(), 0.0, 0.0, -72.0, 4), 0);
        return t;
    }
}

//==============================================================================
class CleanupTestsM8 final : public juce::UnitTest
{
public:
    CleanupTestsM8() : juce::UnitTest ("Vocal Cleanup - M8", "YoVox") {}

    void runTest() override
    {

        beginTest ("Every amount at 0, and the module off, are bit-exact");
        {
            const auto take = makeTake();
            expect (identical (runCleanup (offSettings(), take.audio), take.audio), "all amounts 0");

            auto off = offSettings();
            off.on = false;
            off.gateRangeDb = 30.0f;
            off.plosiveAmount = 1.0f;
            off.breathReductionDb = 20.0f;
            expect (identical (runCleanup (off, take.audio), take.audio), "module off");
        }

        beginTest ("Gate: closes on room noise by the Range, without chopping the end of a word");
        {
            // Note, then a natural fade-out tail into room noise, then a gap,
            // then the next note.
            std::vector<float> x;
            const int noteLen = ms (500), tailLen = ms (400), gapLen = ms (1000);
            append (x, note (200.0, noteLen + tailLen, -20.0));
            for (int i = 0; i < tailLen; ++i)
                x[(size_t) (noteLen + i)] *= (float) std::pow (10.0, -50.0 / 20.0 * i / tailLen); // -50 dB over the tail
            append (x, std::vector<float> ((size_t) gapLen, 0.0f));
            const int nextNote = (int) x.size();
            append (x, note (200.0, ms (300), -20.0));
            addInto (x, bandNoise ((int) x.size(), 0.0, 0.0, -66.0, 5), 0); // room noise

            auto s = offSettings();
            s.gateThresholdDb = -50.0f;
            s.gateRangeDb = 20.0f;
            s.gateReleaseMs = 150.0f;
            const auto y = runCleanup (s, x);

            // While the word is still audible (tail above the threshold) the
            // gate is fully open: untouched.
            int tailAboveThreshold = noteLen;
            for (int i = noteLen; i < noteLen + tailLen; ++i)
                if (std::abs (x[(size_t) i]) > 0.0063f) // -44 dBFS: comfortably above the -50 dB threshold
                    tailAboveThreshold = i;
            expectGreaterThan (tailAboveThreshold - noteLen, ms (150), "the tail stays above the threshold for a while");
            expect (identical (std::vector<float> (y.begin(), y.begin() + tailAboveThreshold),
                               std::vector<float> (x.begin(), x.begin() + tailAboveThreshold)),
                    "note and audible tail untouched");

            // Room noise in the middle of the gap is turned down by the Range.
            const double drop = rmsDb (y, noteLen + tailLen + ms (400), nextNote) - rmsDb (x, noteLen + tailLen + ms (400), nextNote);
            logMessage ("  room noise in the gap: " + juce::String (drop, 2) + " dB (Range 20 dB)");
            expectWithinAbsoluteError (drop, -20.0, 0.3);

            // The next note gets through at once: fully open within 2 ms.
            const int openBy = nextNote + ms (2);
            expectWithinAbsoluteError (rmsDb (y, openBy, openBy + ms (100)), rmsDb (x, openBy, openBy + ms (100)), 0.01);

            // No clicks: the gain never jumps by more than 0.5 dB between samples.
            double worstStep = 0.0, previous = 0.0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                if (std::abs (x[i]) < 1.0e-4f)
                    continue;
                const double gDb = 20.0 * std::log10 (juce::jmax (1.0e-9, (double) y[i] / x[i]));
                if (i > 0) worstStep = juce::jmax (worstStep, std::abs (gDb - previous) > 25.0 ? 0.0 : std::abs (gDb - previous));
                previous = gDb;
            }
            logMessage ("  largest gain step between samples: " + juce::String (worstStep, 3) + " dB");
            expectLessThan (worstStep, 0.5);
        }

        beginTest ("Gate on a noisy (phone-like) recording: it follows the room noise when the noise is louder than the Threshold");
        {
            // Three sung phrases with gaps, over room noise at -36 dB RMS:
            // the noise is far above the -50 dB Threshold, so a fixed
            // threshold would never close (Shayne's recording, 2026-12-18).
            std::vector<float> x;
            const int phrase = ms (1500), gap = ms (1500);
            std::vector<int> phraseStarts;
            for (int k = 0; k < 3; ++k)
            {
                phraseStarts.push_back ((int) x.size());
                append (x, note (180.0 + 40.0 * k, phrase, -14.0));
                append (x, std::vector<float> ((size_t) gap, 0.0f));
            }
            addInto (x, bandNoise ((int) x.size(), 0.0, 0.0, -36.0, 11), 0);

            auto s = offSettings();
            s.gateThresholdDb = -50.0f;
            s.gateRangeDb = 10.0f;
            s.gateReleaseMs = 150.0f;
            const auto y = runCleanup (s, x);

            // Once the gate has heard a gap, the room noise in the middle of
            // the later gaps is turned down by about the Range.
            for (int k = 1; k < 3; ++k)
            {
                const int from = phraseStarts[(size_t) k] + phrase + ms (500), to = phraseStarts[(size_t) k] + phrase + gap - ms (100);
                const double drop = rmsDb (y, from, to) - rmsDb (x, from, to);
                logMessage ("  noise in gap " + juce::String (k + 1) + ": " + juce::String (drop, 1) + " dB (Range 10 dB)");
                expectLessThan (drop, -8.0, "the gate closes on noise louder than the Threshold");
                expectGreaterThan (drop, -10.5, "never more than the Range");
            }

            // The singing itself is untouched (after the first 5 ms of each phrase).
            for (int k = 0; k < 3; ++k)
            {
                const int from = phraseStarts[(size_t) k] + ms (5), to = phraseStarts[(size_t) k] + phrase;
                expectWithinAbsoluteError (rmsDb (y, from, to), rmsDb (x, from, to), 0.05, "phrase " + juce::String (k + 1) + " untouched");
            }

            // On a quiet recording nothing changes: the Threshold knob is used
            // as it is (the existing gate test above covers that sound).
        }

        beginTest ("Plosives: a thump is reduced; the steady low end of a deep voice is untouched");
        {
            // A deep voice (100 Hz fundamental, below the 150 Hz plosive band
            // edge) with a "p" thump added half a second in.
            const int n = ms (1800), at = ms (600);
            auto x = note (100.0, n, -18.0);
            // A "p" pop: a 60 Hz burst that rises in 3 ms and dies away over
            // about 100 ms, much louder than the voice's own low end.
            std::vector<float> thump ((size_t) ms (200));
            for (size_t i = 0; i < thump.size(); ++i)
            {
                const double t = (double) i / sr;
                thump[i] = (float) (0.5 * std::exp (-t / 0.040) * std::sin (pi2 * 60.0 * t) * (1.0 - std::exp (-t / 0.003)));
            }
            addInto (x, thump, at);

            auto s = offSettings();
            s.plosiveAmount = 1.0f;
            s.plosiveFreqHz = 150.0f;
            const auto y = runCleanup (s, x);

            // At 100% the thump is cut back down to the voice's normal low
            // end (it never cuts deeper than that). Cleanup adds no latency,
            // so the first few milliseconds of a thump get through (one 60 Hz
            // cycle alone lasts 17 ms); after that, the thump is gone.
            const auto xLow = lowBandOf (x, 150.0), yLow = lowBandOf (y, 150.0);
            const double normal = rmsDb (xLow, at - ms (200), at);
            const double bodyIn = rmsDb (xLow, at + ms (10), at + ms (120));
            const double bodyOut = rmsDb (yLow, at + ms (10), at + ms (120));
            const double whole = rmsDb (yLow, at, at + ms (120)) - rmsDb (xLow, at, at + ms (120));
            logMessage ("  low end: normal " + juce::String (normal, 1) + " dB; during the thump " + juce::String (bodyIn, 1)
                        + " dB in, " + juce::String (bodyOut, 1) + " dB out (after its first 10 ms); whole thump "
                        + juce::String (whole, 1) + " dB (Amount 100%)");
            expectGreaterThan (bodyIn - normal, 4.0, "the test thump is well above the normal low end");
            expectLessThan (bodyOut - normal, 1.5, "the thump is cut back to the normal low end");
            expectGreaterThan (bodyOut - normal, -1.5, "and not deeper");
            expectLessThan (whole, -2.5);

            // Amount 50% removes about half of it (in dB).
            auto half = s;
            half.plosiveAmount = 0.5f;
            const auto yHalf = lowBandOf (runCleanup (half, x), 150.0);
            const double halfOut = rmsDb (yHalf, at + ms (10), at + ms (120));
            expect (halfOut < bodyIn - 1.0 && halfOut > bodyOut + 1.0, "50% sits between untouched and 100%");

            // The steady note before the thump (after the note's own start)
            // is not touched at all.
            expect (identical (std::vector<float> (y.begin() + ms (300), y.begin() + at),
                               std::vector<float> (x.begin() + ms (300), x.begin() + at)), "steady low end untouched");

            // And it lets go afterwards: the tail of the note is untouched again.
            expect (identical (std::vector<float> (y.begin() + at + ms (800), y.end()),
                               std::vector<float> (x.begin() + at + ms (800), x.end())), "back to untouched after the thump");

            // A sung note's onset is not mistaken for a plosive (normal
            // voice, fundamental above the plosive band).
            auto onset = std::vector<float> ((size_t) ms (200), 0.0f);
            append (onset, note (220.0, ms (500), -18.0));
            const auto onsetOut = runCleanup (s, onset);
            expect (identical (onsetOut, onset), "note onset untouched");
        }

        beginTest ("Breaths are lowered; 's', 'sh' and the singing are not");
        {
            const auto take = makeTake();
            auto s = offSettings();
            s.breathReductionDb = 12.0f;
            s.breathSensitivity = 0.5f;
            const auto y = runCleanup (s, take.audio);

            auto change = [&] (int start, int end) { return rmsDb (y, start, end) - rmsDb (take.audio, start, end); };
            // The note before ends abruptly, so the breath test needs about
            // 0.1 s to hear that the voice has gone (its loudness average).
            const double breath = change (take.breathStart + ms (120), take.breathEnd - ms (20));
            const double sh = change (take.shStart, take.shEnd);
            const double ss = change (take.sStart, take.sEnd);
            logMessage ("  breath " + juce::String (breath, 2) + " dB, sh " + juce::String (sh, 2) + " dB, s "
                        + juce::String (ss, 2) + " dB (Breath reduction 12 dB, Sensitivity 50%)");
            expectLessThan (breath, -10.0);
            expectWithinAbsoluteError (sh, 0.0, 0.5);
            expectWithinAbsoluteError (ss, 0.0, 0.5);

            // The sung notes are untouched (after the first 40 ms of each, where
            // the reduction from a breath right before lets go).
            for (const auto& [start, end] : take.notes)
                expectWithinAbsoluteError (change (start + ms (40), end), 0.0, 0.05, "note at " + juce::String (start));
        }

        beginTest ("The same result for every host buffer size");
        {
            const auto take = makeTake();
            auto s = offSettings();
            s.gateRangeDb = 15.0f;
            s.plosiveAmount = 0.8f;
            s.breathReductionDb = 10.0f;
            const auto reference = runCleanup (s, take.audio, 256);
            for (int block : { 1, 32, 333, 2048 })
                expect (identical (runCleanup (s, take.audio, block), reference), "block size " + juce::String (block));
        }

        beginTest ("Switching the module off mid-stream glides back without a click, then is bit-exact");
        {
            auto x = bandNoise (ms (1500), 0.0, 0.0, -66.0, 7); // room noise only: the gate is closed
            auto s = offSettings();
            s.gateRangeDb = 30.0f;

            VocalCleanup c;
            c.setSettings (s);
            c.prepare (sr);
            auto y = x;
            auto right = x;
            const int switchAt = ms (800);
            for (int start = 0; start < (int) y.size(); start += 128)
            {
                if (start == (switchAt / 128) * 128)
                {
                    s.on = false;
                    c.setSettings (s);
                }
                const int count = juce::jmin (128, (int) y.size() - start);
                float* ch[2] = { y.data() + start, right.data() + start };
                c.process (ch, 2, count);
            }

            const double closed = rmsDb (y, ms (500), ms (780)) - rmsDb (x, ms (500), ms (780));
            expectWithinAbsoluteError (closed, -30.0, 0.5, "closed before the switch");
            expect (identical (std::vector<float> (y.begin() + switchAt + ms (50), y.end()),
                               std::vector<float> (x.begin() + switchAt + ms (50), x.end())), "bit-exact once off");
        }

        beginTest ("No added latency, and the plugin's latency is unchanged with Cleanup on, off or at maximum");
        {
            for (auto mode : { Params::LatencyMode::Low, Params::LatencyMode::HighQuality })
            {
                YoVoxAudioProcessor p;
                auto set = [&p] (const juce::String& id, float plain)
                {
                    auto* param = p.apvts.getParameter (id);
                    param->setValueNotifyingHost (param->convertTo0to1 (plain));
                };
                set (Params::latencyMode, (float) mode);
                set (Params::moduleOnParamId (Params::ModuleSlot::Pitch), 0.0f);
                set (Params::revMix, 0.0f);
                set (Params::dlyMix, 0.0f);
                p.prepareToPlay (sr, 512);
                const int reported = p.getLatencySamples();

                auto measure = [&p]
                {
                    juce::AudioBuffer<float> buffer (2, 512);
                    juce::MidiBuffer midi;
                    int loudest = -1, index = 0;
                    float best = 0.0f;
                    for (int block = 0; block < 8; ++block)
                    {
                        buffer.clear();
                        if (block == 0)
                            for (int ch = 0; ch < 2; ++ch)
                                buffer.setSample (ch, 300, 0.5f);
                        p.processBlock (buffer, midi);
                        for (int i = 0; i < 512; ++i, ++index)
                            if (std::abs (buffer.getSample (0, i)) > best)
                            {
                                best = std::abs (buffer.getSample (0, i));
                                loudest = index;
                            }
                    }
                    return loudest - 300;
                };

                expectEquals (measure(), reported, "defaults");

                for (auto [id, value] : std::initializer_list<std::pair<juce::String, float>> {
                         { Params::gateRange, 40.0f }, { Params::gateThresh, -80.0f }, { Params::plosiveAmount, 100.0f },
                         { Params::breathAmount, 24.0f }, { Params::moduleOnParamId (Params::ModuleSlot::Cleanup), 0.0f } })
                {
                    set (id, value);
                    expectEquals (p.getLatencySamples(), reported, id);
                    expectEquals (measure(), reported, id + " (measured)");
                }
            }
        }

        beginTest ("In the plugin: Cleanup at its defaults leaves the output identical to Cleanup off");
        {
            auto render = [] (bool cleanupOn)
            {
                YoVoxAudioProcessor p;
                auto* param = p.apvts.getParameter (Params::moduleOnParamId (Params::ModuleSlot::Cleanup));
                param->setValueNotifyingHost (cleanupOn ? 1.0f : 0.0f);
                p.prepareToPlay (sr, 512);

                const auto take = makeTake();
                std::vector<float> out (take.audio.size());
                juce::AudioBuffer<float> buffer (2, 512);
                juce::MidiBuffer midi;
                for (int start = 0; start < (int) take.audio.size(); start += 512)
                {
                    const int count = juce::jmin (512, (int) take.audio.size() - start);
                    buffer.setSize (2, count, false, false, true);
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < count; ++i)
                            buffer.setSample (ch, i, take.audio[(size_t) (start + i)]);
                    p.processBlock (buffer, midi);
                    for (int i = 0; i < count; ++i)
                        out[(size_t) (start + i)] = buffer.getSample (0, i);
                }
                return out;
            };

            expect (identical (render (true), render (false)));
        }

        beginTest ("CPU: Cleanup with gate, plosive and breath control all working (logged for TEST_LOG.md)");
        {
            const auto take = makeTake();
            std::vector<float> x;
            while (x.size() < (size_t) (10.0 * sr))
                append (x, take.audio);

            auto s = offSettings();
            s.gateRangeDb = 20.0f;
            s.plosiveAmount = 1.0f;
            s.breathReductionDb = 12.0f;

            double best = 1.0e9;
            for (int run = 0; run < 3; ++run)
            {
                const auto start = juce::Time::getHighResolutionTicks();
                const auto y = runCleanup (s, x, 512);
                best = juce::jmin (best, juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start));
                expect (std::isfinite (y[y.size() / 2]));
            }

            const double pct = 100.0 * best / ((double) x.size() / sr);
            logMessage ("  Cleanup: " + juce::String (pct, 2) + "% of one core in real time, 48 kHz stereo");
            expectLessThan (pct, 5.0);
        }
    }
};

static CleanupTestsM8 cleanupTestsM8;

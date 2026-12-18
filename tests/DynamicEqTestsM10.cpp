#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "dsp/DynamicBand.h"
#include "dsp/ToneEQ.h"
#include "ui/ChainStrip.h"
#include "ui/EqGraph.h"
#include "ui/ModuleStudioViews.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <vector>

// M10 acceptance tests (CLAUDE.md Section 4): static-band results are
// unchanged when Dynamic is off; a dynamic band cuts only above its
// threshold and never more than its range; the graph shows the live
// dynamic gain from the engine.
namespace
{
    constexpr double sr = 48000.0;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    struct Stereo { std::vector<float> left, right; };

    std::vector<float> sine (double hz, double amplitude, int n, int offset = 0)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = (float) (amplitude * std::sin (twoPi * hz * (i + offset) / sr));
        return v;
    }

    double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

    // Amplitude of one frequency component over [start, end).
    double componentAmplitude (const std::vector<float>& v, int start, int end, double hz)
    {
        double re = 0.0, im = 0.0;
        for (int i = start; i < end; ++i)
        {
            re += v[(size_t) i] * std::cos (twoPi * hz * i / sr);
            im += v[(size_t) i] * std::sin (twoPi * hz * i / sr);
        }
        return 2.0 * std::sqrt (re * re + im * im) / (end - start);
    }

    // A voice-like test signal: a 180 Hz harmonic tone with a moving
    // vowel-ish emphasis and some noise, so every band has something to hear.
    std::vector<float> voice (int n)
    {
        juce::Random r (17);
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            double s = 0.0;
            const double vowel = 0.5 + 0.5 * std::sin (twoPi * 0.7 * i / sr);
            for (int k = 1; k <= 30; ++k)
            {
                const double f = 180.0 * k;
                const double formant = 1.0 + 3.0 * vowel * std::exp (-std::pow ((f - 2500.0) / 600.0, 2.0));
                s += formant * std::sin (twoPi * f * i / sr) / k;
            }
            const double envelope = 0.5 + 0.5 * std::sin (twoPi * 1.3 * i / sr);
            v[(size_t) i] = (float) (0.15 * envelope * s + 0.01 * (r.nextFloat() * 2.0f - 1.0f));
        }
        return v;
    }

    ToneEQ::Settings oneDynamicBand (int bandIndex, float hz, float gainDb, float thresholdDb, float rangeDb,
                                     float attackMs = 5.0f, float releaseMs = 100.0f)
    {
        ToneEQ::Settings s;
        for (auto& b : s.bands)
            b.gainDb = 0.0f;
        auto& b = s.bands[(size_t) bandIndex];
        b.type = Params::EqBandType::Bell;
        b.freqHz = hz;
        b.gainDb = gainDb;
        b.q = 1.0f;
        b.dynamic = true;
        b.dynThresholdDb = thresholdDb;
        b.dynRangeDb = rangeDb;
        b.dynAttackMs = attackMs;
        b.dynReleaseMs = releaseMs;
        return s;
    }

    // Runs a ToneEQ over a stereo signal (same on both sides unless given).
    Stereo runEq (ToneEQ& eq, const std::vector<float>& left, const std::vector<float>* right = nullptr, int blockSize = 256,
                  std::vector<float>* publishedPerBlock = nullptr, int bandForPublished = 0)
    {
        Stereo out { left, right != nullptr ? *right : left };
        for (int start = 0; start < (int) left.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) left.size() - start);
            float* ch[2] = { out.left.data() + start, out.right.data() + start };
            eq.process (ch, 2, count);
            if (publishedPerBlock != nullptr)
                publishedPerBlock->push_back (eq.getDynamicGainDb (bandForPublished));
        }
        return out;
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

    double maxSecondDifference (const std::vector<float>& v, int start)
    {
        double m = 0.0;
        for (size_t i = (size_t) start + 2; i < v.size(); ++i)
            m = juce::jmax (m, std::abs ((double) v[i] - 2.0 * v[i - 1] + v[i - 2]));
        return m;
    }

    template <typename Condition>
    bool waitUntil (Condition condition, int maxMs = 3000)
    {
        for (int waited = 0; waited < maxMs && ! condition(); waited += 20)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        return condition();
    }

    juce::Component* findDeep (juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            return &root;
        for (auto* child : root.getChildren())
            if (auto* found = findDeep (*child, id))
                return found;
        return nullptr;
    }
}

class DynamicEqTestsM10 final : public juce::UnitTest
{
public:
    DynamicEqTestsM10() : juce::UnitTest ("Dynamic EQ - M10", "YoVox") {}

    void runTest() override
    {
        const int n = (int) sr * 2;
        const auto vocal = voice (n);

        beginTest ("Dynamic off: every band is exactly the static M6 band, whatever the dynamic settings say");
        {
            ToneEQ::Settings plain;
            const float gains[] = { 4.0f, -3.0f, 2.5f, -5.0f, 6.0f };
            for (int b = 0; b < Params::numEqBands; ++b)
            {
                plain.bands[(size_t) b].gainDb = gains[b];
                plain.bands[(size_t) b].freqHz = Params::eqBandDefaults[(size_t) b].freqHz;
                plain.bands[(size_t) b].type = Params::eqBandDefaults[(size_t) b].type;
            }

            auto odd = plain;
            for (auto& b : odd.bands)
            {
                b.dynThresholdDb = -55.0f;
                b.dynRangeDb = 12.0f;
                b.dynAttackMs = 0.5f;
                b.dynReleaseMs = 2000.0f;
            }

            ToneEQ a, b;
            a.setSettings (plain); a.prepare (sr, 2);
            b.setSettings (odd);   b.prepare (sr, 2);
            const auto outA = runEq (a, vocal);
            const auto outB = runEq (b, vocal);
            expect (outA.left == outB.left && outA.right == outB.right, "dynamic settings changed a static band");
            for (int band = 0; band < Params::numEqBands; ++band)
                expect (juce::exactlyEqual (b.getDynamicGainDb (band), 0.0f));

            // The default EQ (all bands at 0 dB, Dynamic off) is still a bit-exact pass-through.
            ToneEQ flat;
            flat.prepare (sr, 2);
            const auto outFlat = runEq (flat, vocal);
            expect (outFlat.left == vocal, "default EQ is a bit-exact pass-through");
        }

        beginTest ("Below its threshold a dynamic band is exactly its set gain");
        {
            // Threshold 0 dBFS: a -20 dBFS tone never reaches it.
            const auto quiet = sine (2000.0, 0.1, n);
            auto staticSettings = oneDynamicBand (2, 2000.0f, 4.0f, 0.0f, -6.0f);
            staticSettings.bands[2].dynamic = false;
            const auto dynSettings = oneDynamicBand (2, 2000.0f, 4.0f, 0.0f, -6.0f);

            ToneEQ a, b;
            a.setSettings (staticSettings); a.prepare (sr, 2);
            b.setSettings (dynSettings);    b.prepare (sr, 2);
            const auto outA = runEq (a, quiet);
            const auto outB = runEq (b, quiet);
            expect (outA.left == outB.left, "a dynamic band below its threshold must be the static band, bit for bit");
        }

        beginTest ("Cuts only above the threshold, and never more than the range (Range -6 dB, threshold -30 dBFS)");
        {
            const float threshold = -30.0f, range = -6.0f;
            juce::String table;
            float deepest = 0.0f;

            for (float levelDb : { -60.0f, -45.0f, -36.0f, -33.5f, -32.0f, -30.0f, -28.0f, -26.0f, -24.0f, -18.0f, -12.0f, -6.0f, -1.0f })
            {
                ToneEQ eq;
                eq.setSettings (oneDynamicBand (2, 2000.0f, 0.0f, threshold, range));
                eq.prepare (sr, 2);
                const auto in = sine (2000.0, dbToGain (levelDb), (int) sr);
                const auto out = runEq (eq, in);
                const int a = (int) (sr * 0.7), e = (int) sr;
                const double changeDb = 20.0 * std::log10 (componentAmplitude (out.left, a, e, 2000.0)
                                                           / componentAmplitude (in, a, e, 2000.0));
                const double expected = -juce::jmin (6.0, (double) DynamicBand::changeDb (levelDb, threshold, 200.0f, 4.0f, 6.0f));
                table << juce::String (levelDb, 1) << " dBFS: " << juce::String (changeDb, 2) << " dB; ";
                deepest = juce::jmin (deepest, (float) changeDb);

                if (levelDb <= threshold - 3.0f)
                    expectWithinAbsoluteError (changeDb, 0.0, 0.01, "below the threshold: no change at " + juce::String (levelDb));
                else
                    expectWithinAbsoluteError (changeDb, expected, 0.25, "change at " + juce::String (levelDb) + " dBFS");

                expectGreaterOrEqual (changeDb, (double) range - 0.02, "never more than the range");
                expectWithinAbsoluteError ((double) eq.getDynamicGainDb (2), changeDb, 0.1, "published gain matches the measured gain");
            }
            logMessage ("  " + table);
            logMessage ("  deepest cut " + juce::String (deepest, 2) + " dB (range -6)");
        }

        beginTest ("Range above 0 boosts above the threshold instead (Range +6 dB)");
        {
            for (float levelDb : { -50.0f, -6.0f })
            {
                ToneEQ eq;
                eq.setSettings (oneDynamicBand (2, 2000.0f, 0.0f, -30.0f, 6.0f));
                eq.prepare (sr, 2);
                const auto in = sine (2000.0, dbToGain (levelDb), (int) sr);
                const auto out = runEq (eq, in);
                const int a = (int) (sr * 0.7), e = (int) sr;
                const double changeDb = 20.0 * std::log10 (componentAmplitude (out.left, a, e, 2000.0) / componentAmplitude (in, a, e, 2000.0));
                expectWithinAbsoluteError (changeDb, levelDb > -30.0f ? 6.0 : 0.0, 0.25, "boost at " + juce::String (levelDb));
            }
        }

        beginTest ("Only the band's own frequency region triggers it");
        {
            // A loud 200 Hz tone and a quiet 4 kHz tone: a 4 kHz band must not react.
            const auto low = sine (200.0, dbToGain (-6.0), (int) sr);
            const auto high = sine (4000.0, dbToGain (-40.0), (int) sr);
            std::vector<float> mix (low.size());
            for (size_t i = 0; i < mix.size(); ++i)
                mix[i] = low[i] + high[i];

            ToneEQ eq;
            eq.setSettings (oneDynamicBand (3, 4000.0f, 0.0f, -30.0f, -6.0f));
            eq.prepare (sr, 2);
            const auto out = runEq (eq, mix);
            const int a = (int) (sr * 0.7), e = (int) sr;
            const double highChange = 20.0 * std::log10 (componentAmplitude (out.left, a, e, 4000.0) / componentAmplitude (mix, a, e, 4000.0));
            const double lowChange  = 20.0 * std::log10 (componentAmplitude (out.left, a, e, 200.0) / componentAmplitude (mix, a, e, 200.0));
            logMessage ("  loud 200 Hz: 4 kHz changed " + juce::String (highChange, 3) + " dB, 200 Hz changed " + juce::String (lowChange, 3) + " dB");
            expectWithinAbsoluteError (highChange, 0.0, 0.05, "a loud low note must not trigger a 4 kHz band");
            expectWithinAbsoluteError (lowChange, 0.0, 0.05);

            // Now the 4 kHz tone itself is loud: the band cuts it, and the
            // 200 Hz tone stays where it was.
            const auto loudHigh = sine (4000.0, dbToGain (-6.0), (int) sr);
            for (size_t i = 0; i < mix.size(); ++i)
                mix[i] = low[i] + loudHigh[i];
            ToneEQ eq2;
            eq2.setSettings (oneDynamicBand (3, 4000.0f, 0.0f, -30.0f, -6.0f));
            eq2.prepare (sr, 2);
            const auto out2 = runEq (eq2, mix);
            const double highCut = 20.0 * std::log10 (componentAmplitude (out2.left, a, e, 4000.0) / componentAmplitude (mix, a, e, 4000.0));
            const double lowAfter = 20.0 * std::log10 (componentAmplitude (out2.left, a, e, 200.0) / componentAmplitude (mix, a, e, 200.0));
            logMessage ("  loud 4 kHz: cut " + juce::String (highCut, 2) + " dB, 200 Hz changed " + juce::String (lowAfter, 3) + " dB");
            expectWithinAbsoluteError (highCut, -6.0, 0.25);
            expectWithinAbsoluteError (lowAfter, 0.0, 0.1);
        }

        beginTest ("Attack and release follow their settings (10 ms / 150 ms)");
        {
            const int blockSize = 48; // one reading per millisecond
            std::vector<float> in ((size_t) (sr * 2.5));
            for (int i = 0; i < (int) in.size(); ++i)
            {
                const bool loud = i >= (int) (sr * 0.5) && i < (int) (sr * 1.0);
                in[(size_t) i] = (float) (dbToGain (loud ? -6.0 : -60.0) * std::sin (twoPi * 2000.0 * i / sr));
            }

            ToneEQ eq;
            eq.setSettings (oneDynamicBand (2, 2000.0f, 0.0f, -30.0f, -6.0f, 10.0f, 150.0f));
            eq.prepare (sr, 2);
            std::vector<float> perMs;
            runEq (eq, in, nullptr, blockSize, &perMs, 2);

            auto at = [&] (double seconds) { return perMs[(size_t) juce::jlimit (0, (int) perMs.size() - 1, (int) std::round (seconds * 1000.0) - 1)]; };
            logMessage ("  10 ms after the loud note: " + juce::String (at (0.51), 2) + " dB, 30 ms: " + juce::String (at (0.53), 2)
                        + " dB; 100 ms after it ends: " + juce::String (at (1.1), 2) + " dB, 1 s: " + juce::String (at (2.0), 3) + " dB");
            expectWithinAbsoluteError (at (0.49), 0.0f, 0.001f, "nothing before the loud note");
            expect (at (0.51) < -2.5f && at (0.51) > -5.0f, "about 63% of the range one attack time in");
            expect (at (0.53) < -5.5f, "nearly the full range after three attack times");
            expect (at (1.1) < -2.0f && at (1.1) > -5.0f, "still releasing 100 ms after the note ends");
            expectGreaterThan (at (2.0), -0.05f, "back to the set gain within a second");

            float deepest = 0.0f;
            for (float v : perMs) deepest = juce::jmin (deepest, v);
            expectGreaterOrEqual (deepest, -6.0001f, "never more than the range");
        }

        beginTest ("Never more than the range, even with the fastest attack on loud bursts");
        {
            juce::Random r (4);
            std::vector<float> in ((size_t) sr * 2);
            for (int i = 0; i < (int) in.size(); ++i)
            {
                const float burst = ((i / 2400) % 3 == 0) ? 0.9f : 0.01f;
                in[(size_t) i] = burst * (r.nextFloat() * 2.0f - 1.0f);
            }

            for (const float range : { -12.0f, 9.0f })
            {
                ToneEQ eq;
                eq.setSettings (oneDynamicBand (2, 2500.0f, 3.0f, -40.0f, range, 0.5f, 10.0f));
                eq.prepare (sr, 2);
                std::vector<float> perBlock;
                const auto out = runEq (eq, in, nullptr, 16, &perBlock, 2);
                float extreme = 0.0f;
                for (float v : perBlock)
                    extreme = range < 0.0f ? juce::jmin (extreme, v) : juce::jmax (extreme, v);
                logMessage ("  range " + juce::String (range, 0) + " dB: furthest move " + juce::String (extreme, 3) + " dB");
                expect (std::abs (extreme) <= std::abs (range) + 1.0e-4f, "moved further than the range");
                expect (std::abs (extreme) > std::abs (range) * 0.9f, "the bursts should reach the range");

                bool finite = true;
                for (float v : out.left) finite = finite && std::isfinite (v) && std::abs (v) < 4.0f;
                expect (finite);
            }
        }

        beginTest ("No clicks: Dynamic switched on and off on a loud note, and a sudden loud entry");
        {
            const double amplitude = 0.5;
            const auto in = sine (2000.0, amplitude, (int) sr * 2);
            ToneEQ eq;
            auto s = oneDynamicBand (2, 2000.0f, 3.0f, -30.0f, -9.0f, 0.5f, 50.0f);
            eq.setSettings (s);
            eq.prepare (sr, 2);

            Stereo out { in, in };
            for (int start = 0; start < (int) in.size(); start += 256)
            {
                if (start % 9600 == 0)
                {
                    s.bands[2].dynamic = ! s.bands[2].dynamic;
                    eq.setSettings (s);
                }
                float* ch[2] = { out.left.data() + start, out.right.data() + start };
                eq.process (ch, 2, juce::jmin (256, (int) in.size() - start));
            }

            // A clean sine of the loudest output level has this much second difference.
            const double w = twoPi * 2000.0 / sr;
            const double sineLimit = amplitude * dbToGain (3.0) * w * w;
            const double measured = maxSecondDifference (out.left, 0);
            logMessage ("  max second difference " + juce::String (measured, 4) + " (a clean sine at the loudest level: " + juce::String (sineLimit, 4) + ")");
            expectLessThan (measured, sineLimit * 1.15, "switching Dynamic must not click");

            // Sudden entry: silence, then a loud tone straight into a fast band.
            std::vector<float> entry ((size_t) sr, 0.0f);
            for (int i = (int) (sr * 0.5); i < (int) entry.size(); ++i)
                entry[(size_t) i] = (float) (amplitude * std::sin (twoPi * 2000.0 * i / sr));
            ToneEQ eq2;
            eq2.setSettings (oneDynamicBand (2, 2000.0f, 0.0f, -30.0f, -12.0f, 0.5f, 50.0f));
            eq2.prepare (sr, 2);
            const auto outEntry = runEq (eq2, entry);
            const double entryMeasured = maxSecondDifference (outEntry.left, (int) (sr * 0.5) + 2);
            logMessage ("  sudden entry: max second difference " + juce::String (entryMeasured, 4)
                        + " (input's own: " + juce::String (maxSecondDifference (entry, (int) (sr * 0.5) + 2), 4) + ")");
            expectLessThan (entryMeasured, amplitude * w * w * 1.25, "the fast attack must not click");
        }

        beginTest ("Block size does not change the result beyond a tiny amount");
        {
            ToneEQ a, b;
            const auto s = oneDynamicBand (2, 2500.0f, 2.0f, -30.0f, -8.0f, 3.0f, 80.0f);
            a.setSettings (s); a.prepare (sr, 2);
            b.setSettings (s); b.prepare (sr, 2);
            const auto outA = runEq (a, vocal, nullptr, 512);
            const auto outB = runEq (b, vocal, nullptr, 37);
            double peakDiff = 0.0, peak = 0.0;
            for (size_t i = 0; i < vocal.size(); ++i)
            {
                peakDiff = juce::jmax (peakDiff, (double) std::abs (outA.left[i] - outB.left[i]));
                peak = juce::jmax (peak, (double) std::abs (outA.left[i]));
            }
            const double diffDb = 20.0 * std::log10 (juce::jmax (1.0e-12, peakDiff / peak));
            logMessage ("  512 vs 37-sample blocks: largest difference " + juce::String (diffDb, 1) + " dB below the peak");
            expectLessThan (diffDb, -60.0);
        }

        beginTest ("In the plugin: Dynamic settings do nothing while Dynamic is off; latency never changes");
        {
            const auto right = voice (n);
            YoVoxAudioProcessor a, b;
            for (auto* p : { &a, &b })
            {
                setF (*p, Params::eqBandParamId (1, "Gain"), 4.0f);
                setF (*p, Params::eqBandParamId (3, "Gain"), -3.0f);
            }
            for (int band = 0; band < Params::numEqBands; ++band)
            {
                setF (b, Params::eqBandParamId (band, "DynThresh"), -50.0f);
                setF (b, Params::eqBandParamId (band, "DynRange"), 10.0f);
                setF (b, Params::eqBandParamId (band, "DynAttack"), 1.0f);
                setF (b, Params::eqBandParamId (band, "DynRelease"), 900.0f);
            }
            a.prepareToPlay (sr, 512);
            b.prepareToPlay (sr, 512);
            const auto outA = runPlugin (a, vocal, right);
            const auto outB = runPlugin (b, vocal, right);
            expect (outA.left == outB.left && outA.right == outB.right, "dynamic settings changed the sound while Dynamic was off");

            for (int mode = 0; mode < 2; ++mode)
            {
                YoVoxAudioProcessor p;
                setP<juce::AudioParameterChoice> (p, Params::latencyMode, mode);
                p.prepareToPlay (sr, 512);
                const int latency = p.getLatencySamples();
                expectEquals (latency, mode == 0 ? 1109 : 2109);
                for (int band = 0; band < Params::numEqBands; ++band)
                {
                    setB (p, Params::eqBandParamId (band, "Dyn"), true);
                    setF (p, Params::eqBandParamId (band, "DynThresh"), -40.0f);
                }
                runPlugin (p, vocal, right);
                expectEquals (p.getLatencySamples(), latency, "all five bands dynamic");
            }

            // Measured: an impulse with only Tone on (all bands dynamic) arrives at the reported latency.
            YoVoxAudioProcessor p;
            for (int i = 0; i < Params::numModuleSlots; ++i)
                if (static_cast<Params::ModuleSlot> (i) != Params::ModuleSlot::Tone)
                    setB (p, Params::moduleOnParamId (static_cast<Params::ModuleSlot> (i)), false);
            setB (p, Params::limiterOn, false);
            for (int band = 0; band < Params::numEqBands; ++band)
                setB (p, Params::eqBandParamId (band, "Dyn"), true);
            p.prepareToPlay (sr, 512);
            std::vector<float> impulse ((size_t) (sr * 0.2), 0.0f);
            impulse[100] = 1.0f;
            const auto out = runPlugin (p, impulse, impulse);
            int peakAt = -1;
            float peakValue = 0.0f;
            for (int i = 0; i < (int) out.left.size(); ++i)
                if (std::abs (out.left[(size_t) i]) > peakValue) { peakValue = std::abs (out.left[(size_t) i]); peakAt = i; }
            expectEquals (peakAt - 100, p.getLatencySamples());
        }

        beginTest ("The engine publishes each band's live gain to the plugin");
        {
            YoVoxAudioProcessor p;
            setF (p, Params::eqBandParamId (2, "Freq"), 2000.0f);
            setB (p, Params::eqBandParamId (2, "Dyn"), true);
            setF (p, Params::eqBandParamId (2, "DynThresh"), -40.0f);
            setF (p, Params::eqBandParamId (2, "DynRange"), -6.0f);
            p.prepareToPlay (sr, 512);
            const auto tone = sine (2000.0, 0.3, (int) sr);
            runPlugin (p, tone, tone);
            logMessage ("  band 3 live gain " + juce::String (p.getEqDynamicGainDb (2), 2) + " dB");
            expectWithinAbsoluteError (p.getEqDynamicGainDb (2), -6.0f, 0.1f);
            expectWithinAbsoluteError (p.getEqDynamicGainDb (0), 0.0f, 0.0001f, "a static band publishes 0");
        }

        beginTest ("CPU: all five bands dynamic (logged for TEST_LOG.md)");
        {
            ToneEQ::Settings s;
            for (int b = 0; b < Params::numEqBands; ++b)
            {
                auto& band = s.bands[(size_t) b];
                band.freqHz = Params::eqBandDefaults[(size_t) b].freqHz;
                band.type = Params::eqBandDefaults[(size_t) b].type;
                band.gainDb = 2.0f;
                band.dynamic = true;
                band.dynThresholdDb = -35.0f;
            }
            const auto in = voice ((int) sr * 10);
            double best = 1.0e9;
            for (int attempt = 0; attempt < 3; ++attempt)
            {
                ToneEQ eq;
                eq.setSettings (s);
                eq.prepare (sr, 2);
                auto l = in, r = in;
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (int start = 0; start < (int) l.size(); start += 256)
                {
                    float* ch[2] = { l.data() + start, r.data() + start };
                    eq.process (ch, 2, juce::jmin (256, (int) l.size() - start));
                }
                best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            const double percent = 100.0 * best / 10000.0;
            logMessage ("  Tone with five dynamic bands: " + juce::String (percent, 2) + "% of one core in real time, 48 kHz stereo");
            expectLessThan (percent, 10.0);
        }

        // --- Studio UI ------------------------------------------------------
        beginTest ("Studio band panel: Dynamic and its four knobs are the selected band's parameters");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (sr, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* studio = dynamic_cast<ToneStudioView*> (findDeep (*editor, "toneStudioView"));
            expect (studio != nullptr);

            if (studio != nullptr)
            {
                studio->selectBand (3);
                studio->getDynamicButton().setToggleState (true, juce::sendNotificationSync);
                studio->getDynKnob (ToneStudioView::dynThresh).setValue (-33.0, juce::sendNotificationSync);
                studio->getDynKnob (ToneStudioView::dynRange).setValue (-8.0, juce::sendNotificationSync);
                studio->getDynKnob (ToneStudioView::dynAttack).setValue (4.0, juce::sendNotificationSync);
                studio->getDynKnob (ToneStudioView::dynRelease).setValue (300.0, juce::sendNotificationSync);

                auto value = [&] (const char* suffix) { return p.apvts.getRawParameterValue (Params::eqBandParamId (3, suffix))->load(); };
                expect (value ("Dyn") > 0.5f);
                expectWithinAbsoluteError (value ("DynThresh"), -33.0f, 0.05f);
                expectWithinAbsoluteError (value ("DynRange"), -8.0f, 0.05f);
                expectWithinAbsoluteError (value ("DynAttack"), 4.0f, 0.05f);
                expectWithinAbsoluteError (value ("DynRelease"), 300.0f, 0.5f);
                expect (p.apvts.getRawParameterValue (Params::eqBandParamId (2, "Dyn"))->load() < 0.5f, "other bands untouched");

                // Selecting another band re-points the controls.
                studio->selectBand (1);
                expect (! studio->getDynamicButton().getToggleState());
                expectWithinAbsoluteError ((float) studio->getDynKnob (ToneStudioView::dynThresh).getValue(), Params::eqDynThreshDefaultDb, 0.05f);
            }
        }

        beginTest ("The graph and the panel show the engine's live dynamic gain; the Tone tab says Dyn 1");
        {
            YoVoxAudioProcessor p;
            setF (p, Params::eqBandParamId (2, "Freq"), 2000.0f);
            setB (p, Params::eqBandParamId (2, "Dyn"), true);
            setF (p, Params::eqBandParamId (2, "DynThresh"), -40.0f);
            setF (p, Params::eqBandParamId (2, "DynRange"), -6.0f);
            p.prepareToPlay (sr, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            p.setStudioMode (true);
            auto* studio = dynamic_cast<ToneStudioView*> (findDeep (*editor, "toneStudioView"));
            auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip"));
            expect (studio != nullptr && strip != nullptr);

            if (studio != nullptr && strip != nullptr)
            {
                strip->setSelectedModule (Params::ModuleSlot::Tone);
                studio->selectBand (2);
                const auto tone = sine (2000.0, 0.3, (int) sr);
                runPlugin (p, tone, tone);
                const float engine = p.getEqDynamicGainDb (2);
                auto& graph = studio->getGraph();
                waitUntil ([&] { return std::abs (graph.getShownDynamicGainDb (2) - engine) < 0.05f; });
                logMessage ("  engine " + juce::String (engine, 2) + " dB, graph shows " + juce::String (graph.getShownDynamicGainDb (2), 2)
                            + " dB, panel: " + studio->getDynamicNowText());
                expectWithinAbsoluteError (graph.getShownDynamicGainDb (2), engine, 0.05f);
                expect (graph.isShowingLiveCurve());
                waitUntil ([&] { return studio->getDynamicNowText() == "Now " + juce::String (engine, 1) + " dB"; });
                expectEquals (studio->getDynamicNowText(), "Now " + juce::String (engine, 1) + " dB");

                waitUntil ([&] { return strip->getSummary (Params::ModuleSlot::Tone).contains ("Dyn 1"); });
                expect (strip->getSummary (Params::ModuleSlot::Tone).contains ("Dyn 1"), strip->getSummary (Params::ModuleSlot::Tone));

                // Quiet again: the live curve goes away once the band is back at its set gain.
                std::vector<float> silence ((size_t) sr * 2, 0.0f);
                runPlugin (p, silence, silence);
                waitUntil ([&] { return ! graph.isShowingLiveCurve(); });
                expect (! graph.isShowingLiveCurve());
            }
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the M10 Tone Studio view");
        {
            YoVoxAudioProcessor p;
            setF (p, Params::eqBandParamId (3, "Freq"), 3000.0f);
            setF (p, Params::eqBandParamId (3, "Gain"), 2.0f);
            setB (p, Params::eqBandParamId (3, "Dyn"), true);
            setF (p, Params::eqBandParamId (3, "DynThresh"), -40.0f);
            setF (p, Params::eqBandParamId (3, "DynRange"), -8.0f);
            setF (p, Params::eqBandParamId (1, "Gain"), 3.0f);
            p.prepareToPlay (sr, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            p.setStudioMode (true);
            auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip"));
            auto* studio = dynamic_cast<ToneStudioView*> (findDeep (*editor, "toneStudioView"));
            if (strip != nullptr)
                strip->setSelectedModule (Params::ModuleSlot::Tone);
            if (studio != nullptr)
                studio->selectBand (3);

            // Keep audio running while the timers pick up the live gain.
            for (int i = 0; i < 20; ++i)
            {
                runPlugin (p, std::vector<float> (vocal.begin(), vocal.begin() + 4800), std::vector<float> (vocal.begin(), vocal.begin() + 4800));
                juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
            }

            const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
            juce::File file (snapshotDir + "/m10-tone-dynamic-studio.png");
            file.deleteFile();
            if (auto stream = file.createOutputStream())
                juce::PNGImageFormat().writeImageToStream (image, *stream);
            expect (file.existsAsFile());
            editor->removeFromDesktop();
        }
    }
};

static DynamicEqTestsM10 dynamicEqTestsM10;

// After M10 (Shayne): the de-esser starts at full strength and the
// Sibilance knob turns it down gradually.
class SibilanceKnobTests final : public juce::UnitTest
{
public:
    SibilanceKnobTests() : juce::UnitTest ("De-esser Sibilance knob - after M10", "YoVox") {}

    void runTest() override
    {
        beginTest ("Half strength by default; turning the knob down cuts the \"s\" sounds less and less; the voice itself is left alone");
        {
            // A sung 200 Hz note with an "s" (noise above about 5 kHz) every
            // half second, at a typical level for a close-miked vocal.
            const int n = (int) sr * 4;
            const auto hp = ToneEQ::designHighPass (sr, 5000.0, 0.707);
            juce::Random r (8);
            double z1 = 0.0, z2 = 0.0, z3 = 0.0, z4 = 0.0;
            std::vector<float> in ((size_t) n);
            std::vector<bool> isS ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                double body = 0.0;
                for (int k = 1; k <= 8; ++k)
                    body += std::sin (twoPi * 200.0 * k * i / sr) / k;
                double x = r.nextFloat() * 2.0 - 1.0;
                for (int pass = 0; pass < 2; ++pass)   // 24 dB/oct high-pass
                {
                    auto& a = pass == 0 ? z1 : z3;
                    auto& b = pass == 0 ? z2 : z4;
                    const double y = hp.b0 * x + a;
                    a = hp.b1 * x - hp.a1 * y + b;
                    b = hp.b2 * x - hp.a2 * y;
                    x = y;
                }
                const bool s = (i % 24000) >= 14000 && (i % 24000) < 20000;
                isS[(size_t) i] = s;
                in[(size_t) i] = (float) ((s ? 0.05 : 0.2) * body + (s ? 0.35 * x : 0.0));
            }

            auto render = [&] (bool deEssOn, float sibilance)
            {
                YoVoxAudioProcessor p;
                for (int m = 0; m < Params::numModuleSlots; ++m)
                    if (static_cast<Params::ModuleSlot> (m) != Params::ModuleSlot::DeEss)
                        setB (p, Params::moduleOnParamId (static_cast<Params::ModuleSlot> (m)), false);
                setB (p, Params::limiterOn, false);
                setB (p, Params::moduleOnParamId (Params::ModuleSlot::DeEss), deEssOn);
                if (sibilance >= 0.0f)
                    setF (p, Params::quickDeEssIntensity, sibilance);
                p.prepareToPlay (sr, 512);
                return runPlugin (p, in, in).left;
            };

            const auto off = render (false, -1.0f);
            YoVoxAudioProcessor fresh;
            // Shayne, 2026-12-18: 100% took too much brightness out, so a new
            // YoVox starts at 50% (it was 100% after M10).
            expectWithinAbsoluteError (fresh.apvts.getRawParameterValue (Params::quickDeEssIntensity)->load(), 50.0f, 0.001f,
                                       "a new YoVox starts with Sibilance at 50%");

            const int latency = 1109;
            auto levelDb = [&] (const std::vector<float>& v, bool sPart)
            {
                double sum = 0.0; int count = 0;
                for (int i = (int) sr; i < n - latency; ++i)   // skip the first second
                    if (isS[(size_t) i] == sPart)
                    {
                        sum += (double) v[(size_t) (i + latency)] * v[(size_t) (i + latency)];
                        ++count;
                    }
                return 10.0 * std::log10 (sum / count + 1.0e-20);
            };

            juce::String line;
            double previousCut = -1.0e9;
            for (const float knob : { -1.0f, 100.0f, 75.0f, 50.0f, 25.0f, 0.0f })
            {
                const auto out = render (true, knob);
                const double sCut = levelDb (out, true) - levelDb (off, true);
                const double bodyChange = levelDb (out, false) - levelDb (off, false);
                line << (knob < 0.0f ? juce::String ("default") : juce::String (knob, 0) + "%") << ": s " << juce::String (sCut, 1)
                     << " dB, voice " << juce::String (bodyChange, 2) << " dB; ";

                if (knob < 0.0f)
                {
                    expectLessThan (sCut, -3.0, "the default must still clearly reduce the s sounds");
                }
                else
                {
                    expectGreaterOrEqual (sCut, previousCut - 0.01, "turning the knob down must never cut more");
                    previousCut = sCut;
                }
                expectWithinAbsoluteError (bodyChange, 0.0, 0.5, "the sung note is not de-essed");
                if (juce::exactlyEqual (knob, 0.0f))
                    expectWithinAbsoluteError (sCut, 0.0, 0.01, "0% does nothing");
            }
            logMessage ("  " + line);
        }
    }
};

static SibilanceKnobTests sibilanceKnobTests;

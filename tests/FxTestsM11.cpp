#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "dsp/FxModule.h"
#include "ui/ChainStrip.h"
#include "ui/ModuleQuickViews.h"
#include "ui/ModuleStudioViews.h"

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>
#include <vector>

// M11c acceptance tests (CLAUDE.md Section 4, Character pack): FX off (and
// Mix 0) is bit-exact; every effect is measurably different in its stated
// way; no aliasing spikes, no runaway feedback, no clicks when switching;
// latency unchanged.
namespace
{
    constexpr double fs = 48000.0;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    using FxType = Params::FxType;

    struct Stereo { std::vector<float> left, right; };

    std::vector<float> sine (double hz, float amplitude, int n)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = amplitude * (float) std::sin (twoPi * hz * i / fs);
        return v;
    }

    std::vector<float> noise (int n, float amplitude, int seed)
    {
        juce::Random r (seed);
        std::vector<float> v ((size_t) n);
        for (auto& s : v) s = amplitude * (r.nextFloat() * 2.0f - 1.0f);
        return v;
    }

    std::vector<float> voiceLike (int n, int seed = 7)
    {
        juce::Random r (seed);
        std::vector<float> v ((size_t) n);
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            const double f0 = 220.0 * (1.0 + 0.01 * std::sin (twoPi * 5.5 * t));
            phase += twoPi * f0 / fs;
            const double env = 0.5 + 0.5 * std::sin (twoPi * 1.7 * t);
            const double tone = std::sin (phase) + 0.5 * std::sin (2.0 * phase) + 0.25 * std::sin (3.0 * phase);
            v[(size_t) i] = (float) (0.45 * env * tone) + 0.01f * (r.nextFloat() * 2.0f - 1.0f);
        }
        return v;
    }

    double toDb (double x) { return 20.0 * std::log10 (juce::jmax (1.0e-12, x)); }

    double rms (const std::vector<float>& v, int start, int end)
    {
        double sum = 0.0;
        for (int i = start; i < end; ++i)
            sum += (double) v[(size_t) i] * v[(size_t) i];
        return std::sqrt (sum / juce::jmax (1, end - start));
    }

    FxModule::Settings settingsFor (FxType type, float mix = 1.0f, float amount = 50.0f)
    {
        FxModule::Settings s;
        s.type = type;
        s.mix = mix;
        s.amount = amount;
        return s;
    }

    Stereo runFx (const FxModule::Settings& s, const std::vector<float>& left, const std::vector<float>& right, int blockSize = 256)
    {
        FxModule fx;
        fx.setSettings (s);
        fx.prepare (fs, 256);
        Stereo out { left, right };
        for (int start = 0; start < (int) left.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) left.size() - start);
            float* ch[2] = { out.left.data() + start, out.right.data() + start };
            fx.process (ch, 2, count);
        }
        return out;
    }

    // Spectrum magnitude (Blackman-Harris window) of the last 2^order samples.
    std::vector<float> spectrum (const std::vector<float>& v, int order = 15)
    {
        const int n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> data ((size_t) (2 * n), 0.0f);
        const int start = (int) v.size() - n;
        for (int i = 0; i < n; ++i)
        {
            const double t = twoPi * i / (n - 1);
            const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
            data[(size_t) i] = (float) (v[(size_t) (start + i)] * w);
        }
        fft.performFrequencyOnlyForwardTransform (data.data());
        data.resize ((size_t) (n / 2));
        return data;
    }

    double bandEnergy (const std::vector<float>& spec, double lowHz, double highHz, int order = 15)
    {
        const double binHz = fs / (1 << order);
        double e = 0.0;
        for (int b = (int) std::ceil (lowHz / binHz); b <= (int) (highHz / binHz) && b < (int) spec.size(); ++b)
            e += (double) spec[(size_t) b] * spec[(size_t) b];
        return e;
    }

    // How much of a 1 kHz tone's energy is moved off its exact frequency
    // (into 900..1100 Hz outside +-4 Hz): pitch or time modulation.
    double modulationSpreadDb (const std::vector<float>& v)
    {
        const auto spec = spectrum (v);
        const double total = bandEnergy (spec, 900.0, 1100.0);
        const double centre = bandEnergy (spec, 996.0, 1004.0);
        return 10.0 * std::log10 (juce::jmax (1.0e-20, total - centre) / juce::jmax (1.0e-20, total));
    }

    double correlation (const std::vector<float>& a, const std::vector<float>& b, int start, int end)
    {
        double ab = 0.0, aa = 0.0, bb = 0.0;
        for (int i = start; i < end; ++i)
        {
            ab += (double) a[(size_t) i] * b[(size_t) i];
            aa += (double) a[(size_t) i] * a[(size_t) i];
            bb += (double) b[(size_t) i] * b[(size_t) i];
        }
        return ab / std::sqrt (juce::jmax (1.0e-20, aa * bb));
    }

    double maxStep (const std::vector<float>& v, int start = 1)
    {
        double worst = 0.0;
        for (size_t i = (size_t) juce::jmax (1, start); i < v.size(); ++i)
            worst = juce::jmax (worst, (double) std::abs (v[i] - v[i - 1]));
        return worst;
    }

    juce::String nameOf (FxType t) { return Params::fxTypeChoices[(int) t]; }

    template <typename Condition>
    bool waitFor (Condition condition, int maxMs = 3000)
    {
        for (int waited = 0; waited < maxMs && ! condition(); waited += 20)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        return condition();
    }

    juce::Component* findById (juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            return &root;
        for (auto* child : root.getChildren())
            if (auto* found = findById (*child, id))
                return found;
        return nullptr;
    }

    template <typename ParamType, typename Value>
    void setParam (YoVoxAudioProcessor& p, const juce::String& id, Value value)
    {
        auto* param = dynamic_cast<ParamType*> (p.apvts.getParameter (id));
        jassert (param != nullptr);
        *param = value;
    }

    Stereo runPlugin (YoVoxAudioProcessor& p, const std::vector<float>& in, int blockSize = 256)
    {
        Stereo out { in, in };
        for (int start = 0; start < (int) in.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) in.size() - start);
            juce::AudioBuffer<float> buffer (2, count);
            buffer.copyFrom (0, 0, in.data() + start, count);
            buffer.copyFrom (1, 0, in.data() + start, count);
            juce::MidiBuffer midi;
            p.processBlock (buffer, midi);
            std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + count, out.left.begin() + start);
            std::copy (buffer.getReadPointer (1), buffer.getReadPointer (1) + count, out.right.begin() + start);
        }
        return out;
    }
}

class FxTestsM11 final : public juce::UnitTest
{
public:
    FxTestsM11() : juce::UnitTest ("FX module - M11c", "YoVox") {}

    void runTest() override
    {
        beginTest ("The FX parameters sit at the end of the layout; FX starts with Mix 0");
        {
            YoVoxAudioProcessor p;
            const auto& params = p.getParameters();
            int revTypeIndex = -1, fxOnIndex = -1;
            for (int i = 0; i < params.size(); ++i)
                if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (params[i]))
                {
                    if (withId->paramID == Params::revType) revTypeIndex = i;
                    if (withId->paramID == Params::moduleOnParamId (Params::ModuleSlot::Fx)) fxOnIndex = i;
                }
            expectGreaterThan (fxOnIndex, revTypeIndex);
            expectEquals (dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::fxType))->choices.size(), Params::numFxTypes);
            expectEquals (p.apvts.getRawParameterValue (Params::fxMix)->load(), 0.0f);
        }

        beginTest ("Mix 0 and FX off are bit-exact for every effect, and switching on and off never clicks");
        {
            const auto in = voiceLike ((int) fs);
            for (int t = 0; t < Params::numFxTypes; ++t)
                for (int variant = 0; variant < 2; ++variant)
                {
                    auto s = settingsFor ((FxType) t, variant == 0 ? 0.0f : 1.0f, 80.0f);
                    s.on = variant == 0;
                    const auto out = runFx (s, in, in, 37);
                    bool same = true;
                    for (size_t i = 0; i < in.size(); ++i)
                        same = same && juce::exactlyEqual (out.left[i], in[i]) && juce::exactlyEqual (out.right[i], in[i]);
                    expect (same, nameOf ((FxType) t) + (variant == 0 ? " Mix 0" : " off"));
                }

            for (int t = 0; t < Params::numFxTypes; ++t)
            {
                FxModule fx;
                auto s = settingsFor ((FxType) t, 0.0f);
                fx.setSettings (s);
                fx.prepare (fs, 256);
                const auto tone = sine (220.0, 0.4f, (int) (2.0 * fs));
                auto l = tone, r = tone;
                for (int start = 0, block = 0; start < (int) l.size(); start += 128, ++block)
                {
                    s.mix = (block / 50) % 2 == 0 ? 0.0f : 1.0f;       // on and off every 133 ms
                    s.on = (block / 75) % 3 != 2;
                    fx.setSettings (s);
                    float* ch[2] = { l.data() + start, r.data() + start };
                    fx.process (ch, 2, juce::jmin (128, (int) l.size() - start));
                }
                const auto steady = runFx (settingsFor ((FxType) t), tone, tone);
                const double limit = juce::jmax (maxStep (tone), maxStep (steady.left, (int) (0.2 * fs)));
                expectLessThan (maxStep (l), limit * 1.3, nameOf ((FxType) t));
            }
        }

        beginTest ("Each effect does what it says");
        {
            juce::String text;
            const int n = (int) (1.5 * fs);
            const auto tone = sine (1000.0, 0.25f, n);

            // Modulation: Chorus, Tape, Unison and Motion move the pitch or timing; Telephone and Amp don't.
            std::array<double, Params::numFxTypes> spread {};
            for (int t = 0; t < Params::numFxTypes; ++t)
            {
                spread[(size_t) t] = modulationSpreadDb (runFx (settingsFor ((FxType) t), tone, tone).left);
                text << nameOf ((FxType) t) << " " << juce::String (spread[(size_t) t], 1) << " dB; ";
            }
            logMessage ("Energy moved off a 1 kHz tone: " + text); text.clear();
            for (auto t : { FxType::Chorus, FxType::Tape, FxType::Unison })
                expectGreaterThan (spread[(size_t) t], -25.0, nameOf (t));
            for (auto t : { FxType::Telephone, FxType::Amp })
                expectLessThan (spread[(size_t) t], -50.0, nameOf (t));

            // Telephone: a narrow band.
            auto bandGain = [&] (FxType t, double hz)
            {
                const auto in = sine (hz, 0.05f, (int) fs);
                const auto out = runFx (settingsFor (t), in, in).left;
                return toDb (rms (out, (int) fs / 2, (int) fs) / rms (in, (int) fs / 2, (int) fs));
            };
            const double tel100 = bandGain (FxType::Telephone, 100.0), tel1k = bandGain (FxType::Telephone, 1000.0), tel8k = bandGain (FxType::Telephone, 8000.0);
            logMessage ("Telephone: 100 Hz " + juce::String (tel100, 1) + " dB, 1 kHz " + juce::String (tel1k, 1) + " dB, 8 kHz " + juce::String (tel8k, 1) + " dB");
            expectLessThan (tel100, tel1k - 20.0);
            expectLessThan (tel8k, tel1k - 20.0);

            // Tape: a darker top.
            const double tape10k = bandGain (FxType::Tape, 10000.0), tape1k = bandGain (FxType::Tape, 1000.0);
            logMessage ("Tape: 1 kHz " + juce::String (tape1k, 1) + " dB, 10 kHz " + juce::String (tape10k, 1) + " dB");
            expectLessThan (tape10k, tape1k - 2.0);

            // Amp: strong harmonics, a speaker-like top, and no aliasing spikes.
            {
                const int m = 1 << 15;
                const int bin = 205; // about 300 Hz, bin-centred
                const auto in = sine (bin * fs / m, 0.25f, 2 * m);
                const auto out = runFx (settingsFor (FxType::Amp, 1.0f, 80.0f), in, in).left;
                const auto spec = spectrum (out);
                double fundamental = spec[(size_t) bin], harmonics = 0.0, worstAlias = 0.0;
                for (int h = 2; h <= 9; ++h)
                    harmonics += std::pow ((double) spec[(size_t) (h * bin)], 2.0);
                for (int b = 10; b < (int) (20000.0 * m / fs); ++b)
                {
                    bool nearHarmonic = false;
                    for (int h = bin; h < m / 2; h += bin)
                        nearHarmonic = nearHarmonic || std::abs (b - h) <= 6;
                    if (! nearHarmonic)
                        worstAlias = juce::jmax (worstAlias, (double) spec[(size_t) b]);
                }
                const double thd = toDb (std::sqrt (harmonics) / fundamental);
                const double alias300 = toDb (worstAlias / fundamental);
                const double amp10k = bandGain (FxType::Amp, 10000.0), amp1k = bandGain (FxType::Amp, 1000.0);

                // A higher note, where aliasing is the hardest to avoid.
                const int bin2 = 1707; // about 2.5 kHz
                const auto in2 = sine (bin2 * fs / m, 0.25f, 2 * m);
                const auto spec2 = spectrum (runFx (settingsFor (FxType::Amp, 1.0f, 80.0f), in2, in2).left);
                double worst2 = 0.0;
                for (int b = 10; b < (int) (20000.0 * m / fs); ++b)
                {
                    bool nearHarmonic = false;
                    for (int h = bin2; h < m / 2; h += bin2)
                        nearHarmonic = nearHarmonic || std::abs (b - h) <= 6;
                    if (! nearHarmonic)
                        worst2 = juce::jmax (worst2, (double) spec2[(size_t) b]);
                }
                const double alias2500 = toDb (worst2 / spec2[(size_t) bin2]);
                logMessage ("Amp at Amount 80: harmonics " + juce::String (thd, 1) + " dB, worst alias " + juce::String (alias300, 1)
                            + " dB (300 Hz), " + juce::String (alias2500, 1) + " dB (2.5 kHz); 1 kHz " + juce::String (amp1k, 1)
                            + " dB, 10 kHz " + juce::String (amp10k, 1) + " dB");
                expectGreaterThan (thd, -20.0);
                expectLessThan (alias300, -60.0);
                expectLessThan (alias2500, -45.0);
                expectLessThan (amp10k, amp1k - 15.0);
            }

            // Phaser: the notches move (the level in a band changes over time).
            {
                const auto in = noise ((int) (4.0 * fs), 0.2f, 3);
                const auto out = runFx (settingsFor (FxType::Phaser, 1.0f, 70.0f), in, in).left;
                double lowest = 1.0e9, highest = -1.0e9;
                for (int w = 0; w < 30; ++w)
                {
                    using C = juce::dsp::IIR::Coefficients<float>;
                    juce::dsp::IIR::Filter<float> bp (C::makeBandPass (fs, 900.0, 4.0));
                    const int a = (int) (0.5 * fs) + w * (int) (0.1 * fs);
                    double e = 0.0;
                    for (int i = a - 2000; i < a + 4800; ++i)
                    {
                        const float y = bp.processSample (out[(size_t) i]);
                        if (i >= a) e += (double) y * y;
                    }
                    const double db = 10.0 * std::log10 (e);
                    lowest = juce::jmin (lowest, db);
                    highest = juce::jmax (highest, db);
                }
                logMessage ("Phaser: the 900 Hz band moves over " + juce::String (highest - lowest, 1) + " dB");
                expectGreaterThan (highest - lowest, 6.0);
            }

            // Motion: the voice moves between left and right.
            {
                const auto in = voiceLike ((int) (8.0 * fs));
                const auto out = runFx (settingsFor (FxType::Motion, 1.0f, 80.0f), in, in);
                double lowest = 1.0e9, highest = -1.0e9;
                for (int w = 1; w < 79; ++w)
                {
                    const int a = w * (int) (0.1 * fs), b = a + (int) (0.1 * fs);
                    const double balance = toDb (rms (out.left, a, b) / juce::jmax (1.0e-9, rms (out.right, a, b)));
                    lowest = juce::jmin (lowest, balance);
                    highest = juce::jmax (highest, balance);
                }
                logMessage ("Motion: left/right balance moves from " + juce::String (lowest, 1) + " to " + juce::String (highest, 1) + " dB");
                expectGreaterThan (highest - lowest, 6.0);
            }

            // Chorus and Unison: wide from a centred (mono) voice.
            for (auto t : { FxType::Chorus, FxType::Unison })
            {
                const auto in = voiceLike ((int) (2.0 * fs));
                const auto out = runFx (settingsFor (t), in, in);
                const double c = correlation (out.left, out.right, (int) (0.5 * fs), (int) (2.0 * fs));
                logMessage (nameOf (t) + ": left/right correlation " + juce::String (c, 2));
                expectLessThan (c, 0.9, nameOf (t));
            }
        }

        beginTest ("Levels stay close to the dry voice at Mix 100 (no jumps when you blend it in)");
        {
            const int n = (int) (3.0 * fs);
            const auto in = voiceLike (n);
            juce::String text;
            for (int t = 0; t < Params::numFxTypes; ++t)
            {
                const auto out = runFx (settingsFor ((FxType) t), in, in);
                const double db = toDb (std::sqrt (0.5 * (std::pow (rms (out.left, n / 3, n), 2.0) + std::pow (rms (out.right, n / 3, n), 2.0)))
                                        / rms (in, n / 3, n));
                text << nameOf ((FxType) t) << " " << juce::String (db, 1) << " dB; ";
                expectWithinAbsoluteError (db, 0.0, 4.5, nameOf ((FxType) t));
            }
            logMessage ("Level at Mix 100 vs dry: " + text);
        }

        beginTest ("Switching effects while the vocal plays never clicks; loud input stays finite and bounded");
        {
            const int n = (int) (4.0 * fs);
            const auto in = voiceLike (n, 17);
            double steady = maxStep (in);
            for (int t = 0; t < Params::numFxTypes; ++t)
                steady = juce::jmax (steady, maxStep (runFx (settingsFor ((FxType) t), in, in).left, (int) (0.1 * fs)));

            FxModule fx;
            auto s = settingsFor (FxType::Chorus);
            fx.setSettings (s);
            fx.prepare (fs, 256);
            auto l = in, r = in;
            for (int start = 0, block = 0; start < n; start += 128, ++block)
            {
                s.type = (FxType) ((block / 40) % Params::numFxTypes);  // a new effect every 107 ms
                s.amount = (float) ((block * 7) % 100);
                fx.setSettings (s);
                float* ch[2] = { l.data() + start, r.data() + start };
                fx.process (ch, 2, juce::jmin (128, n - start));
            }
            logMessage ("Largest step while switching: " + juce::String (maxStep (l, (int) (0.1 * fs)), 4) + " (steady: " + juce::String (steady, 4) + ")");
            expectLessThan (maxStep (l, (int) (0.1 * fs)), steady * 1.3);

            for (int t = 0; t < Params::numFxTypes; ++t)
            {
                const auto loud = noise ((int) fs, 1.0f, 5);
                const auto out = runFx (settingsFor ((FxType) t, 1.0f, 100.0f), loud, loud);
                bool finite = true;
                double peak = 0.0;
                for (float x : out.left) { finite = finite && std::isfinite (x); peak = juce::jmax (peak, (double) std::abs (x)); }
                expect (finite, nameOf ((FxType) t));
                expectLessThan (peak, 4.0, nameOf ((FxType) t));
            }
        }

        beginTest ("Any host buffer size gives the same sound, for every effect");
        {
            const auto in = voiceLike ((int) fs, 23);
            for (int t = 0; t < Params::numFxTypes; ++t)
            {
                const auto a = runFx (settingsFor ((FxType) t), in, in, 37);
                const auto b = runFx (settingsFor ((FxType) t), in, in, 512);
                double worst = 0.0;
                for (size_t i = 0; i < a.left.size(); ++i)
                    worst = juce::jmax (worst, (double) std::abs (a.left[i] - b.left[i]));
                expectLessThan (worst, 1.0e-6, nameOf ((FxType) t));
            }
        }

        beginTest ("In the plugin: FX never changes the latency; Mix 0 sounds exactly like FX off; it's saved with the project");
        {
            const auto in = voiceLike ((int) fs, 4);
            YoVoxAudioProcessor a, b;
            a.prepareToPlay (fs, 256);
            b.prepareToPlay (fs, 256);
            const int latency = a.getLatencySamples();
            setParam<juce::AudioParameterBool> (b, Params::moduleOnParamId (Params::ModuleSlot::Fx), false);
            const auto outA = runPlugin (a, in), outB = runPlugin (b, in);
            bool same = true;
            for (size_t i = 0; i < in.size(); ++i)
                same = same && juce::exactlyEqual (outA.left[i], outB.left[i]) && juce::exactlyEqual (outA.right[i], outB.right[i]);
            expect (same);

            juce::MemoryBlock saved;
            for (int t = 0; t < Params::numFxTypes; ++t)
            {
                setParam<juce::AudioParameterChoice> (a, Params::fxType, t);
                setParam<juce::AudioParameterFloat> (a, Params::fxMix, 60.0f);
                runPlugin (a, std::vector<float> (2048, 0.0f));
                expectEquals (a.getLatencySamples(), latency);
            }
            setParam<juce::AudioParameterChoice> (a, Params::fxType, (int) FxType::Motion);
            setParam<juce::AudioParameterFloat> (a, Params::fxAmount, 72.0f);
            a.getStateInformation (saved);
            YoVoxAudioProcessor q;
            q.setStateInformation (saved.getData(), (int) saved.getSize());
            expectEquals (dynamic_cast<juce::AudioParameterChoice*> (q.apvts.getParameter (Params::fxType))->getIndex(), (int) FxType::Motion);
            expectWithinAbsoluteError (q.apvts.getRawParameterValue (Params::fxAmount)->load(), 72.0f, 0.01f);
            a.releaseResources();
            b.releaseResources();
        }

        beginTest ("CPU per effect (logged)");
        {
            const int n = (int) (10.0 * fs);
            const auto in = voiceLike (n, 2);
            juce::String text;
            for (int t = 0; t < Params::numFxTypes; ++t)
            {
                const auto start = juce::Time::getMillisecondCounterHiRes();
                runFx (settingsFor ((FxType) t), in, in);
                text << nameOf ((FxType) t) << " " << juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 100.0, 2) << "%; ";
            }
            logMessage ("FX CPU, one core, 48 kHz stereo: " + text);
            expect (true);
        }
    }
};

static FxTestsM11 fxTestsM11;

class FxUiTestsM11 final : public juce::UnitTest
{
public:
    FxUiTestsM11() : juce::UnitTest ("FX module UI - M11c", "YoVox") {}

    void runTest() override
    {
        beginTest ("FX has its own tab between Width and Space; Quick and Studio controls are views of the same parameters");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            p.setStudioMode (true);
            auto* strip = dynamic_cast<ChainStrip*> (findById (*editor, "chainStrip"));
            auto* quick = dynamic_cast<FxQuickView*> (findById (*editor, "fxQuickView"));
            auto* studio = dynamic_cast<FxStudioView*> (findById (*editor, "fxStudioView"));
            expect (strip != nullptr && quick != nullptr && studio != nullptr);
            if (strip == nullptr || quick == nullptr || studio == nullptr)
                return;

            expectEquals (Params::moduleDisplayNames[(size_t) Params::ModuleSlot::Fx], juce::String ("FX"));
            strip->setSelectedModule (Params::ModuleSlot::Fx);
            waitFor ([&] { return studio->isVisible(); });
            expect (studio->isVisible());
            waitFor ([&] { return strip->getSummary (Params::ModuleSlot::Fx) == "No effect"; });
            expectEquals (strip->getSummary (Params::ModuleSlot::Fx), juce::String ("No effect"));

            quick->getTypeBox().setSelectedItemIndex ((int) FxType::Telephone, juce::sendNotificationSync);
            quick->getMixKnob().setValue (40.0, juce::sendNotificationSync);
            waitFor ([&] { return studio->getTypeBox().getSelectedItemIndex() == (int) FxType::Telephone; });
            expectEquals (studio->getTypeBox().getSelectedItemIndex(), (int) FxType::Telephone);
            expectWithinAbsoluteError ((float) studio->getKnob (FxStudioView::mix).getValue(), 40.0f, 0.01f);
            waitFor ([&] { return ! studio->getKnob (FxStudioView::speed).isEnabled(); });
            expect (! studio->getKnob (FxStudioView::speed).isEnabled(), "Telephone doesn't move: Speed greyed out");
            const auto dot = juce::String::fromUTF8 (" \xc2\xb7 ");
            waitFor ([&] { return strip->getSummary (Params::ModuleSlot::Fx) == "Telephone" + dot + "40%"; });
            expectEquals (strip->getSummary (Params::ModuleSlot::Fx), "Telephone" + dot + "40%");

            studio->getTypeBox().setSelectedItemIndex ((int) FxType::Chorus, juce::sendNotificationSync);
            waitFor ([&] { return studio->getKnob (FxStudioView::speed).isEnabled(); });
            expect (studio->getKnob (FxStudioView::speed).isEnabled());
            waitFor ([&] { return studio->getSpeedText().contains ("Hz"); });
            expect (studio->getSpeedText().contains ("0.80 Hz"), studio->getSpeedText());
            waitFor ([&] { return quick->getDescription() == Params::fxTypeDescriptions[(int) FxType::Chorus]; });
            expectEquals (quick->getDescription(), Params::fxTypeDescriptions[(int) FxType::Chorus]);
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the FX Quick and Studio views");
        {
            YoVoxAudioProcessor p;
            setParam<juce::AudioParameterChoice> (p, Params::fxType, (int) FxType::Motion);
            setParam<juce::AudioParameterFloat> (p, Params::fxMix, 35.0f);
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            if (auto* strip = dynamic_cast<ChainStrip*> (findById (*editor, "chainStrip")))
                strip->setSelectedModule (Params::ModuleSlot::Fx);
            for (bool studioMode : { false, true })
            {
                p.setStudioMode (studioMode);
                for (int i = 0; i < 10; ++i)
                {
                    runPlugin (p, voiceLike (4800, i));
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                }
                const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
                juce::File file (snapshotDir + (studioMode ? "/m11-fx-studio.png" : "/m11-fx-quick.png"));
                file.deleteFile();
                if (auto stream = file.createOutputStream())
                    juce::PNGImageFormat().writeImageToStream (image, *stream);
            }
            expect (true);
            editor->removeFromDesktop();
        }
    }
};

static FxUiTestsM11 fxUiTestsM11;

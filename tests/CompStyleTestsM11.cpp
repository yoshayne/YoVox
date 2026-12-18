#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/ChainStrip.h"
#include "dsp/Compressor.h"

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>
#include <cstring>
#include <vector>

// M11a acceptance tests (CLAUDE.md Section 4, Character pack): Clean is the
// old compressor, bit-identical; every style differs in its stated way;
// switching styles never clicks; latency is unchanged.
namespace
{
    constexpr double fs = 48000.0;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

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
            const double env = 0.5 + 0.5 * std::sin (twoPi * 1.7 * t); // phrases
            const double tone = std::sin (phase) + 0.5 * std::sin (2.0 * phase) + 0.25 * std::sin (3.0 * phase);
            v[(size_t) i] = (float) (0.45 * env * tone) + 0.01f * (r.nextFloat() * 2.0f - 1.0f);
        }
        return v;
    }

    std::vector<float> run (Compressor& comp, std::vector<float> left, std::vector<float>& right, int blockSize)
    {
        for (int start = 0; start < (int) left.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) left.size() - start);
            float* ch[2] = { left.data() + start, right.data() + start };
            comp.process (ch, 2, count);
        }
        return left;
    }

    juce::uint64 hashOf (const std::vector<float>& a, const std::vector<float>& b)
    {
        juce::uint64 h = 1469598103934665603ull;
        for (const auto* v : { &a, &b })
            for (float x : *v)
            {
                juce::uint32 bits;
                std::memcpy (&bits, &x, 4);
                h = (h ^ bits) * 1099511628211ull;
            }
        return h;
    }

    // The fingerprint of the compressor's default ("Clean") sound: several
    // settings, signals and block sizes in one hash.
    juce::uint64 cleanFingerprint()
    {
        juce::uint64 h = 0;
        int k = 0;
        for (bool autoRelease : { false, true })
            for (int blockSize : { 37, 256 })
                for (float threshold : { -30.0f, -12.0f })
                {
                    Compressor::Settings s;
                    s.autoRelease = autoRelease;
                    s.thresholdDb = threshold;
                    s.mix = blockSize == 37 ? 0.6f : 1.0f;
                    Compressor comp;
                    comp.setSettings (s);
                    comp.prepare (fs);
                    auto left = voiceLike ((int) fs, 3 + k);
                    auto right = voiceLike ((int) fs, 4 + k);
                    const auto outL = run (comp, left, right, blockSize);
                    h = h * 31 + hashOf (outL, right);
                    ++k;
                }
        return h;
    }
}

namespace
{
    using Style = Params::CompStyle;

    std::vector<float> sine (double hz, float amplitude, int n)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = amplitude * (float) std::sin (twoPi * hz * i / fs);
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

    double component (const std::vector<float>& v, int start, int end, double hz)
    {
        double re = 0.0, im = 0.0;
        for (int i = start; i < end; ++i)
        {
            const double w = twoPi * hz * i / fs;
            re += v[(size_t) i] * std::cos (w);
            im += v[(size_t) i] * std::sin (w);
        }
        return 2.0 * std::sqrt (re * re + im * im) / (end - start);
    }

    double maxSecondDifference (const std::vector<float>& v, int start)
    {
        double worst = 0.0;
        for (size_t i = (size_t) start + 2; i < v.size(); ++i)
            worst = juce::jmax (worst, std::abs ((double) v[i] - 2.0 * v[i - 1] + v[i - 2]));
        return worst;
    }

    // Peak of everything above 3 kHz (two 2nd-order high-passes).
    double highBandPeak (const std::vector<float>& v, int start)
    {
        auto c = juce::dsp::IIR::Coefficients<float>::makeHighPass (fs, 3000.0);
        juce::dsp::IIR::Filter<float> a (c), b (c);
        double peak = 0.0;
        for (size_t i = 0; i < v.size(); ++i)
        {
            const float y = b.processSample (a.processSample (v[i]));
            if ((int) i >= start)
                peak = juce::jmax (peak, (double) std::abs (y));
        }
        return peak;
    }

    Compressor::Settings settingsFor (Style style)
    {
        Compressor::Settings s;
        s.style = style;
        s.makeupDb = 0.0f;
        return s;
    }

    std::vector<float> runStyle (const Compressor::Settings& s, const std::vector<float>& in, int blockSize = 256,
                                 float* reductionAtEnd = nullptr)
    {
        Compressor comp;
        comp.setSettings (s);
        comp.prepare (fs);
        auto right = in;
        auto out = run (comp, in, right, blockSize);
        if (reductionAtEnd != nullptr)
            *reductionAtEnd = comp.getGainReductionDb();
        return out;
    }

    // Gain reduction (dB) on a 1 kHz tone, measured over a 1 ms window that
    // starts `ms` after the tone jumps from -40 to -6 dBFS.
    double reductionAfterStep (Style style, double ms)
    {
        const int n = (int) (0.3 * fs), step = (int) (0.1 * fs);
        auto in = sine (1000.0, 0.5f, n);
        for (int i = 0; i < step; ++i)
            in[(size_t) i] *= 0.02f;
        const auto out = runStyle (settingsFor (style), in);
        const int a = step + (int) (ms * 0.001 * fs), b = a + (int) (0.001 * fs);
        return -toDb (rms (out, a, b) / rms (in, a, b));
    }

    // Reduction still left 150 ms after a loud tone stops (the tone drops
    // to -60 dBFS), after `loudSeconds` of compression.
    double reductionLeftAfter (Style style, double loudSeconds)
    {
        const int loud = (int) (loudSeconds * fs), n = loud + (int) (0.15 * fs);
        auto in = sine (500.0, 0.7f, n);
        for (int i = loud; i < n; ++i)
            in[(size_t) i] *= 0.0015f;
        float left = 0.0f;
        runStyle (settingsFor (style), in, 64, &left);
        return left;
    }

    struct Harmonics { double second, third; }; // dB relative to the fundamental

    Harmonics harmonicsOf (Style style)
    {
        const int n = (int) fs;
        const auto in = sine (200.0, 0.7f, n);
        auto s = settingsFor (style);
        s.thresholdDb = -24.0f;
        const auto out = runStyle (s, in);
        const double f = component (out, n / 2, n, 200.0);
        return { toDb (component (out, n / 2, n, 400.0) / f), toDb (component (out, n / 2, n, 600.0) / f) };
    }

    // Steady reduction (dB) of a 1 kHz tone at -6 dBFS, user ratio 10:1.
    double steadyReduction (Style style, double hz = 1000.0, float ratio = 10.0f)
    {
        const int n = (int) fs;
        const auto in = sine (hz, 0.5f, n);
        auto s = settingsFor (style);
        s.ratio = ratio;
        s.kneeDb = 0.0f;
        const auto out = runStyle (s, in);
        return -toDb (rms (out, n / 2, n) / rms (in, n / 2, n));
    }

    // How far short sharp bursts (consonant-like transients: 1 ms rise,
    // 8 ms fall) stand above the steady tone under them, in the output (dB).
    double burstProminence (Style style)
    {
        const int n = (int) (1.5 * fs), rise = (int) (0.001 * fs), length = (int) (0.009 * fs);
        auto in = sine (300.0, 0.15f, n);
        std::vector<int> starts;
        for (int burst = (int) (0.5 * fs); burst + length < n; burst += (int) (0.125 * fs))
        {
            starts.push_back (burst);
            for (int i = 0; i < length; ++i)
            {
                const float env = i < rise ? (float) i / (float) rise : 1.0f - (float) (i - rise) / (float) (length - rise);
                in[(size_t) (burst + i)] += 0.6f * env * (float) std::sin (twoPi * 2500.0 * i / fs);
            }
        }
        auto s = settingsFor (style);
        s.thresholdDb = -24.0f;
        const auto out = runStyle (s, in);
        double burstEnergy = 0.0, steadyEnergy = 0.0;
        for (int b : starts)
        {
            burstEnergy += rms (out, b, b + length);
            steadyEnergy += rms (out, b - (int) (0.03 * fs), b - (int) (0.01 * fs));
        }
        return toDb (burstEnergy / steadyEnergy);
    }

    juce::String nameOf (Style style) { return Params::compStyleChoices[(int) style]; }
}

class CompStyleTestsM11 final : public juce::UnitTest
{
public:
    CompStyleTestsM11() : juce::UnitTest ("Compressor styles - M11a", "YoVox") {}

    void runTest() override
    {
        beginTest ("The style parameter exists, lists eight styles and starts on Clean");
        {
            YoVoxAudioProcessor p;
            auto* param = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::compStyle));
            expect (param != nullptr);
            if (param != nullptr)
            {
                expectEquals (param->choices.size(), Params::numCompStyles);
                expectEquals (param->getIndex(), (int) Style::Clean);
            }
        }

        beginTest ("Clean is the default compressor (same output as Settings with no style)");
        {
            const auto in = voiceLike ((int) fs);
            Compressor::Settings plain;
            plain.makeupDb = 0.0f;
            const auto a = runStyle (plain, in, 37);
            const auto b = runStyle (settingsFor (Style::Clean), in, 37);
            bool same = true;
            for (size_t i = 0; i < a.size(); ++i)
                same = same && juce::exactlyEqual (a[i], b[i]);
            expect (same);
        }

        juce::String report;
        auto note = [&report] (const juce::String& text) { report << text << "; "; };

        beginTest ("Attack: FET and VCA + FET grab fastest, the opto and bus styles slowest; the + FET styles catch the first milliseconds");
        {
            std::array<double, Params::numCompStyles> at1ms {}, at3ms {};
            for (int st = 0; st < Params::numCompStyles; ++st)
            {
                at1ms[(size_t) st] = reductionAfterStep ((Style) st, 0.0);
                at3ms[(size_t) st] = reductionAfterStep ((Style) st, 2.0);
                note (nameOf ((Style) st) + " " + juce::String (at1ms[(size_t) st], 1) + "/" + juce::String (at3ms[(size_t) st], 1));
            }
            logMessage ("GR in the 1st ms / 3rd ms after a step: " + report); report.clear();

            const auto i = [] (Style s) { return (size_t) s; };
            expectGreaterThan (at3ms[i (Style::Fet)], at3ms[i (Style::Clean)] + 1.0);
            expectGreaterThan (at3ms[i (Style::VcaFet)], at3ms[i (Style::Clean)]);
            expectLessThan (at3ms[i (Style::VocalBus)], at3ms[i (Style::Clean)]);
            expectLessThan (at3ms[i (Style::Dense)], at3ms[i (Style::Clean)]);
            // The fast path: Opto + FET catches the start far better than Dense, which has none.
            expectGreaterThan (at1ms[i (Style::OptoFet)], at1ms[i (Style::Dense)] + 1.0);
            expectGreaterThan (at1ms[i (Style::TubeFet)], at1ms[i (Style::Dense)] + 1.0);
        }

        beginTest ("Release memory: the opto styles hold on longer after long compression than after a short burst");
        {
            for (auto st : { Style::Clean, Style::OptoFet, Style::Dense })
            {
                const double shortBurst = reductionLeftAfter (st, 0.1);
                const double longPhrase = reductionLeftAfter (st, 3.0);
                note (nameOf (st) + " " + juce::String (shortBurst, 2) + " -> " + juce::String (longPhrase, 2));
                if (st == Style::Clean)
                    expectWithinAbsoluteError (longPhrase, shortBurst, 0.3);
                else
                    expectGreaterThan (longPhrase, shortBurst + 0.5);
            }
            logMessage ("GR left 150 ms after short / long compression: " + report); report.clear();
            expectGreaterThan (reductionLeftAfter (Style::OptoFet, 3.0), reductionLeftAfter (Style::Clean, 3.0) + 1.0);
        }

        beginTest ("Vocal Bus is gentle: a 10:1 setting compresses like 4:1");
        {
            const double clean = steadyReduction (Style::Clean);
            const double bus = steadyReduction (Style::VocalBus);
            const double clean4 = steadyReduction (Style::Clean, 1000.0, 4.0f);
            logMessage ("Steady GR at 10:1 - Clean " + juce::String (clean, 1) + " dB, Vocal Bus " + juce::String (bus, 1)
                        + " dB (Clean at 4:1: " + juce::String (clean4, 1) + " dB)");
            expectLessThan (bus, clean - 1.5);
            expectWithinAbsoluteError (bus, clean4, 1.5);
        }

        beginTest ("Dense ignores the lows: an 80 Hz tone is compressed less than in Clean");
        {
            const double clean = steadyReduction (Style::Clean, 80.0, 4.0f);
            const double dense = steadyReduction (Style::Dense, 80.0, 4.0f);
            logMessage ("80 Hz GR - Clean " + juce::String (clean, 1) + " dB, Dense " + juce::String (dense, 1) + " dB");
            expectLessThan (dense, clean - 2.0);
        }

        beginTest ("Colour: FET adds mostly odd harmonics, Tube + FET mostly even, Clean almost none");
        {
            std::array<Harmonics, Params::numCompStyles> h {};
            for (int st = 0; st < Params::numCompStyles; ++st)
            {
                h[(size_t) st] = harmonicsOf ((Style) st);
                note (nameOf ((Style) st) + " 2nd " + juce::String (h[(size_t) st].second, 1) + " / 3rd " + juce::String (h[(size_t) st].third, 1));
            }
            logMessage ("Harmonics (dB below the fundamental): " + report); report.clear();

            const auto& clean = h[(size_t) Style::Clean];
            const auto& fet = h[(size_t) Style::Fet];
            const auto& tube = h[(size_t) Style::TubeFet];
            expectLessThan (juce::jmax (clean.second, clean.third), -55.0);
            expectGreaterThan (fet.third, -40.0);
            expectGreaterThan (fet.third, fet.second + 6.0);
            expectGreaterThan (tube.second, -40.0);
            expectGreaterThan (tube.second, tube.third + 3.0);
            // Colour stays a seasoning, never a distortion effect.
            for (const auto& x : h)
                expectLessThan (juce::jmax (x.second, x.third), -18.0);
        }

        beginTest ("Smooth keeps transients in check: sharp bursts stand out less than in Clean");
        {
            const double clean = burstProminence (Style::Clean);
            const double smooth = burstProminence (Style::Smooth);
            logMessage ("Bursts above the tone - Clean " + juce::String (clean, 1) + " dB, Smooth " + juce::String (smooth, 1) + " dB");
            expectLessThan (smooth, clean - 1.0);
        }

        beginTest ("Every style sounds different from every other one");
        {
            const auto in = voiceLike ((int) fs);
            std::vector<std::vector<float>> outs;
            for (int st = 0; st < Params::numCompStyles; ++st)
            {
                auto s = settingsFor ((Style) st);
                s.thresholdDb = -28.0f;
                outs.push_back (runStyle (s, in));
            }
            double closest = 1000.0;
            for (size_t a = 0; a < outs.size(); ++a)
                for (size_t b = a + 1; b < outs.size(); ++b)
                {
                    std::vector<float> d (outs[a].size());
                    for (size_t i = 0; i < d.size(); ++i)
                        d[i] = outs[a][i] - outs[b][i];
                    closest = juce::jmin (closest, toDb (rms (d, 0, (int) d.size()) / rms (outs[a], 0, (int) d.size())));
                }
            logMessage ("Closest pair of styles differs by " + juce::String (closest, 1) + " dB");
            // Raised from -40 dB after Shayne heard no difference between the
            // styles (2026-12-18): with the stronger timing, colour and each
            // style's voicing the closest pair measures about -18.5 dB (it
            // was -25 dB before).
            expectGreaterThan (closest, -22.0);
        }

        beginTest ("Any host buffer size gives the same sound, for every style");
        {
            const auto in = voiceLike ((int) fs, 21);
            for (int st = 0; st < Params::numCompStyles; ++st)
            {
                auto s = settingsFor ((Style) st);
                s.thresholdDb = -28.0f;
                const auto a = runStyle (s, in, 37);
                const auto b = runStyle (s, in, 512);
                double worst = 0.0;
                for (size_t i = 0; i < a.size(); ++i)
                    worst = juce::jmax (worst, (double) std::abs (a[i] - b[i]));
                expectLessThan (worst, 1.0e-5, nameOf ((Style) st));
            }
        }

        beginTest ("Switching styles while the vocal plays never clicks; no NaN, output bounded");
        {
            const int n = (int) (3.0 * fs);
            const auto in = sine (220.0, 0.6f, n);
            Compressor comp;
            auto s = settingsFor (Style::Clean);
            s.thresholdDb = -28.0f;
            comp.setSettings (s);
            comp.prepare (fs);
            auto out = in, right = in;
            int block = 0;
            for (int start = 0; start < n; start += 128, ++block)
            {
                s.style = (Style) ((block / 20) % Params::numCompStyles); // a new style every 53 ms
                comp.setSettings (s);
                float* ch[2] = { out.data() + start, right.data() + start };
                comp.process (ch, 2, juce::jmin (128, n - start));
            }
            bool finite = true;
            double peak = 0.0;
            for (float x : out) { finite = finite && std::isfinite (x); peak = juce::jmax (peak, (double) std::abs (x)); }
            expect (finite);
            expectLessThan (peak, 1.0);
            // Clicks are broadband: compare what lies above 3 kHz with the
            // most any single style leaves there when it plays on its own.
            double steadyWorst = 0.0;
            for (int st = 0; st < Params::numCompStyles; ++st)
            {
                auto steady = settingsFor ((Style) st);
                steady.thresholdDb = -28.0f;
                steadyWorst = juce::jmax (steadyWorst, highBandPeak (runStyle (steady, in, 128), (int) (0.2 * fs)));
            }
            const double measured = highBandPeak (out, (int) (0.2 * fs));
            logMessage ("Above 3 kHz while switching: " + juce::String (toDb (measured), 1) + " dBFS (styles on their own: "
                        + juce::String (toDb (steadyWorst), 1) + " dBFS)");
            expectLessThan (measured, juce::jmax (steadyWorst * 2.0, 1.0e-3));
        }

        beginTest ("CPU per style (logged)");
        {
            const int n = (int) (10.0 * fs);
            const auto in = voiceLike (n, 5);
            juce::String cpu;
            for (int st = 0; st < Params::numCompStyles; ++st)
            {
                auto s = settingsFor ((Style) st);
                s.thresholdDb = -28.0f;
                const auto start = juce::Time::getMillisecondCounterHiRes();
                runStyle (s, in, 256);
                const double ms = juce::Time::getMillisecondCounterHiRes() - start;
                cpu << nameOf ((Style) st) << " " << juce::String (100.0 * ms / 10000.0, 2) << "%; ";
            }
            logMessage ("Compressor CPU, one core, 48 kHz stereo: " + cpu);
            expect (true);
        }

        beginTest ("The style never changes the plugin's latency");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 256);
            const int before = p.getLatencySamples();
            for (int st = 0; st < Params::numCompStyles; ++st)
            {
                if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::compStyle)))
                    *param = st;
                juce::AudioBuffer<float> buffer (2, 256);
                buffer.clear();
                juce::MidiBuffer midi;
                p.processBlock (buffer, midi);
                expectEquals (p.getLatencySamples(), before);
            }
            p.releaseResources();
        }
    }
};

class CompStyleFingerprint final : public juce::UnitTest
{
public:
    CompStyleFingerprint() : juce::UnitTest ("Compressor styles - fingerprint", "YoVox") {}

    void runTest() override
    {
        beginTest ("Clean fingerprint");
        logMessage ("fingerprint " + juce::String::toHexString ((juce::int64) cleanFingerprint()));
        expect (true);
    }
};

static CompStyleFingerprint compStyleFingerprint;
static CompStyleTestsM11 compStyleTestsM11;

namespace
{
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

    // All components with this ID (the Quick and the Studio view each have one).
    void findAll (juce::Component& root, const juce::String& id, juce::Array<juce::Component*>& found)
    {
        if (root.getComponentID() == id)
            found.add (&root);
        for (auto* child : root.getChildren())
            findAll (*child, id, found);
    }

    void writeSnapshot (juce::Component& editor, const juce::String& dir, const juce::String& name)
    {
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds());
        juce::File file (dir + "/" + name);
        file.deleteFile();
        if (auto stream = file.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (image, *stream);
    }
}

class CompStyleUiTestsM11 final : public juce::UnitTest
{
public:
    CompStyleUiTestsM11() : juce::UnitTest ("Compressor styles UI - M11a", "YoVox") {}

    void runTest() override
    {
        beginTest ("The Quick and Studio Style menus are views of the same parameter; the Comp tab names the style");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            p.setStudioMode (true); // the tabs' summary line is a Studio feature
            auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip"));
            juce::Array<juce::Component*> boxes;
            findAll (*editor, "compStyleBox", boxes);
            expectEquals (boxes.size(), 2);
            expect (strip != nullptr);

            if (boxes.size() == 2 && strip != nullptr)
            {
                strip->setSelectedModule (Params::ModuleSlot::Comp);
                auto* quick = dynamic_cast<juce::ComboBox*> (boxes[0]);
                auto* studio = dynamic_cast<juce::ComboBox*> (boxes[1]);
                expect (quick != nullptr && studio != nullptr);
                if (quick == nullptr || studio == nullptr)
                    return;

                expectEquals (quick->getSelectedItemIndex(), 0);
                expect (! strip->getSummary (Params::ModuleSlot::Comp).contains ("Clean"));

                quick->setSelectedItemIndex ((int) Style::TubeFet, juce::sendNotificationSync);
                auto* param = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::compStyle));
                expectEquals (param->getIndex(), (int) Style::TubeFet);
                waitUntil ([&] { return studio->getSelectedItemIndex() == (int) Style::TubeFet; });
                expectEquals (studio->getSelectedItemIndex(), (int) Style::TubeFet);

                waitUntil ([&] { return strip->getSummary (Params::ModuleSlot::Comp).contains ("Tube+FET"); });
                expect (strip->getSummary (Params::ModuleSlot::Comp).contains ("Tube+FET"), strip->getSummary (Params::ModuleSlot::Comp));

                auto* description = dynamic_cast<juce::Label*> (findDeep (*editor, "compStyleDescription"));
                expect (description != nullptr);
                if (description != nullptr)
                {
                    waitUntil ([&] { return description->getText() == Params::compStyleDescriptions[(int) Style::TubeFet]; });
                    expectEquals (description->getText(), Params::compStyleDescriptions[(int) Style::TubeFet]);
                }

                // Host automation moves both menus.
                *param = (int) Style::Fet;
                waitUntil ([&] { return quick->getSelectedItemIndex() == (int) Style::Fet && studio->getSelectedItemIndex() == (int) Style::Fet; });
                expectEquals (quick->getSelectedItemIndex(), (int) Style::Fet);
                expectEquals (studio->getSelectedItemIndex(), (int) Style::Fet);
            }
        }

        beginTest ("The style is saved with the project");
        {
            juce::MemoryBlock saved;
            {
                YoVoxAudioProcessor p;
                *dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::compStyle)) = (int) Style::VocalBus;
                p.getStateInformation (saved);
            }
            YoVoxAudioProcessor q;
            q.setStateInformation (saved.getData(), (int) saved.getSize());
            expectEquals (dynamic_cast<juce::AudioParameterChoice*> (q.apvts.getParameter (Params::compStyle))->getIndex(), (int) Style::VocalBus);
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the Comp Quick and Studio views with a style");
        {
            YoVoxAudioProcessor p;
            *dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::compStyle)) = (int) Style::OptoFet;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            if (auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip")))
                strip->setSelectedModule (Params::ModuleSlot::Comp);

            const auto vocal = voiceLike (4800);
            auto feed = [&]
            {
                for (int i = 0; i < 15; ++i)
                {
                    juce::AudioBuffer<float> buffer (2, 4800);
                    for (int ch = 0; ch < 2; ++ch)
                        buffer.copyFrom (ch, 0, vocal.data(), 4800);
                    juce::MidiBuffer midi;
                    p.processBlock (buffer, midi);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                }
            };

            p.setStudioMode (false);
            feed();
            writeSnapshot (*editor, snapshotDir, "m11-comp-style-quick.png");
            p.setStudioMode (true);
            feed();
            writeSnapshot (*editor, snapshotDir, "m11-comp-style-studio.png");
            expect (true);
            editor->removeFromDesktop();
        }
    }
};

static CompStyleUiTestsM11 compStyleUiTestsM11;

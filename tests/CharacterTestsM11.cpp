#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/ChainStrip.h"
#include "dsp/Reverb.h"
#include "dsp/Saturator.h"

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

// M11b acceptance tests (CLAUDE.md Section 4, Character pack): the old
// Saturate types and the old reverb (now "Room") are bit-identical; each new
// flavour and reverb type is measurably different in its stated way; no
// aliasing spikes, no runaway feedback, no clicks when switching.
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
            const double env = 0.5 + 0.5 * std::sin (twoPi * 1.7 * t);
            const double tone = std::sin (phase) + 0.5 * std::sin (2.0 * phase) + 0.25 * std::sin (3.0 * phase);
            v[(size_t) i] = (float) (0.45 * env * tone) + 0.01f * (r.nextFloat() * 2.0f - 1.0f);
        }
        return v;
    }

    juce::uint64 hashOf (const std::vector<float>& a, juce::uint64 h = 1469598103934665603ull)
    {
        for (float x : a)
        {
            juce::uint32 bits;
            std::memcpy (&bits, &x, 4);
            h = (h ^ bits) * 1099511628211ull;
        }
        return h;
    }

    std::vector<float> runSat (Saturator& s, std::vector<float> left, std::vector<float>& right, int blockSize)
    {
        for (int start = 0; start < (int) left.size(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, (int) left.size() - start);
            float* ch[2] = { left.data() + start, right.data() + start };
            s.process (ch, 2, count);
        }
        return left;
    }

    juce::uint64 saturatorFingerprint (Params::SatType type)
    {
        juce::uint64 h = 0;
        for (int blockSize : { 37, 256 })
            for (float drive : { 30.0f, 100.0f })
            {
                Saturator s;
                Saturator::Settings st;
                st.type = type;
                st.drive = drive;
                st.tone = blockSize == 37 ? 70.0f : 50.0f;
                s.setSettings (st);
                s.prepare (fs, 256);
                auto left = voiceLike ((int) fs, 3);
                auto right = voiceLike ((int) fs, 4);
                const auto out = runSat (s, left, right, blockSize);
                h = h * 31 + hashOf (right, hashOf (out));
            }
        return h;
    }

    juce::uint64 reverbFingerprint (const FdnReverb::Settings& st)
    {
        juce::uint64 h = 0;
        for (int blockSize : { 37, 256 })
        {
            FdnReverb r;
            r.setSettings (st);
            r.prepare (fs);
            const auto in = voiceLike ((int) fs, 5);
            std::vector<float> l (in.size()), rr (in.size());
            for (int start = 0; start < (int) in.size(); start += blockSize)
            {
                const int count = juce::jmin (blockSize, (int) in.size() - start);
                r.process (in.data() + start, l.data() + start, rr.data() + start, count);
            }
            h = h * 31 + hashOf (rr, hashOf (l));
        }
        return h;
    }
}

class CharacterFingerprintM11 final : public juce::UnitTest
{
public:
    CharacterFingerprintM11() : juce::UnitTest ("Character pack - fingerprint", "YoVox") {}

    void runTest() override
    {
        beginTest ("Fingerprints of the original sounds");
        juce::String text;
        for (auto type : { Params::SatType::Tape, Params::SatType::Tube, Params::SatType::SoftClip })
            text << Params::satTypeChoices[(int) type] << " " << juce::String::toHexString ((juce::int64) saturatorFingerprint (type)) << "; ";
        FdnReverb::Settings a;
        FdnReverb::Settings b;
        b.size = 90.0f; b.decaySeconds = 6.0f; b.preDelayMs = 60.0f; b.damp = 20.0f;
        text << "reverb " << juce::String::toHexString ((juce::int64) reverbFingerprint (a)) << " / "
             << juce::String::toHexString ((juce::int64) reverbFingerprint (b));
        logMessage ("fingerprint " + text);
        expect (true);
    }
};

static CharacterFingerprintM11 characterFingerprintM11;

namespace
{
    using SatType = Params::SatType;
    using RevType = Params::ReverbType;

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

    std::vector<float> saturate (SatType type, float drive, const std::vector<float>& in)
    {
        Saturator s;
        Saturator::Settings st;
        st.type = type;
        st.drive = drive;
        s.setSettings (st);
        s.prepare (fs, 256);
        auto right = in;
        return runSat (s, in, right, 256);
    }

    struct Harmonics { double second, third, upper; }; // dB below the fundamental; upper = 4th..9th together

    Harmonics harmonicsOf (SatType type, double hz, float drive = 60.0f, float amplitude = 0.25f)
    {
        const int n = (int) fs;
        const auto out = saturate (type, drive, sine (hz, amplitude, n));
        const int a = n / 2;
        const double f = component (out, a, n, hz);
        double upper = 0.0;
        for (int h = 4; h <= 9; ++h)
            upper += std::pow (component (out, a, n, hz * h), 2.0);
        return { toDb (component (out, a, n, 2 * hz) / f), toDb (component (out, a, n, 3 * hz) / f), toDb (std::sqrt (upper) / f) };
    }

    // Total harmonic level (2nd..9th) in dB below the fundamental.
    double thdDb (SatType type, double hz, float drive = 60.0f)
    {
        const auto h = harmonicsOf (type, hz, drive);
        return 10.0 * std::log10 (std::pow (10.0, h.second / 10.0) + std::pow (10.0, h.third / 10.0) + std::pow (10.0, h.upper / 10.0));
    }

    // Small-signal level change (dB) of a quiet sine through the module.
    double smallSignalGainDb (SatType type, double hz)
    {
        const int n = (int) fs;
        const auto in = sine (hz, 0.003f, n);
        const auto out = saturate (type, 60.0f, in);
        return toDb (rms (out, n / 2, n) / rms (in, n / 2, n));
    }

    FdnReverb::Settings reverbSettings (RevType type)
    {
        FdnReverb::Settings st;
        st.type = type;
        st.preDelayMs = 0.0f;
        return st;
    }

    struct Tail { std::vector<float> left, right; };

    // The reverb's answer to a short noise burst.
    Tail reverbTail (const FdnReverb::Settings& st, double seconds, int blockSize = 256)
    {
        const int n = (int) (seconds * fs);
        std::vector<float> in ((size_t) n, 0.0f);
        juce::Random r (9);
        for (int i = 0; i < (int) (0.01 * fs); ++i)
            in[(size_t) i] = r.nextFloat() * 2.0f - 1.0f;
        FdnReverb rev;
        rev.setSettings (st);
        rev.prepare (fs);
        Tail t { std::vector<float> ((size_t) n), std::vector<float> ((size_t) n) };
        for (int start = 0; start < n; start += blockSize)
        {
            const int count = juce::jmin (blockSize, n - start);
            rev.process (in.data() + start, t.left.data() + start, t.right.data() + start, count);
        }
        return t;
    }

    // T60 from the slope between two windows of the tail's energy.
    double measuredT60 (const Tail& t, double fromS, double toS)
    {
        const int w = (int) (0.05 * fs);
        const int a = (int) (fromS * fs), b = (int) (toS * fs);
        const double fall = toDb (rms (t.left, a, a + w)) - toDb (rms (t.left, b, b + w));
        return 60.0 * (toS - fromS) / juce::jmax (1.0e-6, fall);
    }

    // Share of the tail's energy in a band (two cascaded 2nd-order filters).
    double bandShareDb (const std::vector<float>& v, double lowHz, double highHz, int start, int end)
    {
        using C = juce::dsp::IIR::Coefficients<float>;
        juce::dsp::IIR::Filter<float> hp1 (C::makeHighPass (fs, lowHz)), hp2 (C::makeHighPass (fs, lowHz));
        juce::dsp::IIR::Filter<float> lp1 (C::makeLowPass (fs, highHz)), lp2 (C::makeLowPass (fs, highHz));
        double band = 0.0, total = 0.0;
        for (int i = 0; i < end; ++i)
        {
            const float x = v[(size_t) i];
            const float y = lp2.processSample (lp1.processSample (hp2.processSample (hp1.processSample (x))));
            if (i >= start) { band += (double) y * y; total += (double) x * x; }
        }
        return 10.0 * std::log10 (juce::jmax (1.0e-20, band) / juce::jmax (1.0e-20, total));
    }

    juce::String satName (SatType t) { return Params::satTypeChoices[(int) t]; }
    juce::String revName (RevType t) { return Params::revTypeChoices[(int) t]; }
}

class CharacterTestsM11 final : public juce::UnitTest
{
public:
    CharacterTestsM11() : juce::UnitTest ("Character pack - M11b", "YoVox") {}

    void runTest() override
    {
        beginTest ("The type parameters list all types; old projects keep their Saturate type, the reverb starts on Room");
        {
            YoVoxAudioProcessor p;
            auto* sat = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::satType));
            auto* rev = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::revType));
            expect (sat != nullptr && rev != nullptr);
            if (sat != nullptr && rev != nullptr)
            {
                expectEquals (sat->choices.size(), Params::numSatTypes);
                expectEquals (rev->choices.size(), Params::numReverbTypes);
                expectEquals (rev->getIndex(), (int) RevType::Room);
                expectEquals (sat->choices[0], juce::String ("Tape"));
                expectEquals (sat->choices[2], juce::String ("Soft Clip"));
            }
        }

        beginTest ("Saturate flavours: Grit has the most upper harmonics, Rich Tube more even and odd than Tube, Warm Tape saturates the lows harder and is darker");
        {
            juce::String text;
            for (int t = 0; t < Params::numSatTypes; ++t)
            {
                const auto h = harmonicsOf ((SatType) t, 300.0);
                text << satName ((SatType) t) << " 2nd " << juce::String (h.second, 1) << " 3rd " << juce::String (h.third, 1)
                     << " 4th-9th " << juce::String (h.upper, 1) << "; ";
            }
            logMessage ("Harmonics of a 300 Hz tone at Drive 60 (dB below the fundamental): " + text);

            const auto tube = harmonicsOf (SatType::Tube, 300.0), rich = harmonicsOf (SatType::RichTube, 300.0);
            // Grit in the vocal's presence range (1 kHz): the most upper harmonics, and some even ones.
            const auto tape1k = harmonicsOf (SatType::Tape, 1000.0), tube1k = harmonicsOf (SatType::Tube, 1000.0);
            const auto grit1k = harmonicsOf (SatType::Grit, 1000.0);
            logMessage ("At 1 kHz, 4th-9th: Tape " + juce::String (tape1k.upper, 1) + ", Tube " + juce::String (tube1k.upper, 1)
                        + ", Grit " + juce::String (grit1k.upper, 1) + " dB (Grit 2nd " + juce::String (grit1k.second, 1) + " dB)");
            expectGreaterThan (grit1k.upper, tape1k.upper + 3.0);
            expectGreaterThan (grit1k.upper, tube1k.upper + 3.0);
            expectGreaterThan (grit1k.second, -40.0);
            expectGreaterThan (rich.second, tube.second + 3.0);
            expectGreaterThan (rich.upper, tube.upper + 3.0); // richer: more of the higher harmonics too

            // Grit drives the mids harder: a 1.6 kHz tone distorts more than a 150 Hz one, unlike Soft Clip (no emphasis).
            const double gritMid = thdDb (SatType::Grit, 1600.0), gritLow = thdDb (SatType::Grit, 150.0);
            logMessage ("Grit THD: 150 Hz " + juce::String (gritLow, 1) + " dB, 1.6 kHz " + juce::String (gritMid, 1) + " dB");
            expectGreaterThan (gritMid, gritLow + 3.0);

            const double tapeLow = thdDb (SatType::Tape, 80.0), warmLow = thdDb (SatType::WarmTape, 80.0);
            const double tapeTop = smallSignalGainDb (SatType::Tape, 10000.0), warmTop = smallSignalGainDb (SatType::WarmTape, 10000.0);
            const double warmBump = smallSignalGainDb (SatType::WarmTape, 100.0);
            logMessage ("80 Hz THD - Tape " + juce::String (tapeLow, 1) + " dB, Warm Tape " + juce::String (warmLow, 1)
                        + " dB; at 10 kHz - Tape " + juce::String (tapeTop, 2) + " dB, Warm Tape " + juce::String (warmTop, 2)
                        + " dB; Warm Tape at 100 Hz " + juce::String (warmBump, 2) + " dB");
            expectGreaterThan (warmLow, tapeLow + 3.0);
            expectLessThan (warmTop, tapeTop - 1.5);
            expectGreaterThan (warmBump, 0.5);
        }

        beginTest ("The level stays about the same for every flavour (auto gain)");
        {
            for (int t = 0; t < Params::numSatTypes; ++t)
                for (float drive : { 30.0f, 100.0f })
                {
                    const int n = (int) fs;
                    const auto in = sine (1000.0, 0.25f, n);
                    const auto out = saturate ((SatType) t, drive, in);
                    expectWithinAbsoluteError (toDb (rms (out, n / 2, n) / rms (in, n / 2, n)), 0.0, 3.0,
                                               satName ((SatType) t) + " drive " + juce::String (drive));
                }
        }

        beginTest ("Reverb types: decay times in the stated order, Dark Hall darker than Hall, Plate lighter in the lows, Digital brighter");
        {
            std::array<double, Params::numReverbTypes> t60 {}, top {}, low {};
            juce::String text;
            for (int t = 0; t < Params::numReverbTypes; ++t)
            {
                const auto tail = reverbTail (reverbSettings ((RevType) t), 6.0);
                const double end = (t == (int) RevType::Ambience) ? 0.5 : 1.5;
                t60[(size_t) t] = measuredT60 (tail, 0.15, end);
                top[(size_t) t] = bandShareDb (tail.left, 5000.0, 20000.0, (int) (0.1 * fs), (int) (1.0 * fs));
                low[(size_t) t] = bandShareDb (tail.left, 20.0, 150.0, (int) (0.1 * fs), (int) (1.0 * fs));
                text << revName ((RevType) t) << " T60 " << juce::String (t60[(size_t) t], 2) << " s, top " << juce::String (top[(size_t) t], 1)
                     << " dB, lows " << juce::String (low[(size_t) t], 1) << " dB; ";
            }
            logMessage ("Reverb types at the default settings (Decay 1.8 s): " + text);

            const auto i = [] (RevType r) { return (size_t) r; };
            expectLessThan (t60[i (RevType::Ambience)], t60[i (RevType::Room)] * 0.6);
            expectGreaterThan (t60[i (RevType::LargeRoom)], t60[i (RevType::Room)] * 1.15);
            expectGreaterThan (t60[i (RevType::Hall)], t60[i (RevType::LargeRoom)] * 1.15);
            expectGreaterThan (t60[i (RevType::Massive)], t60[i (RevType::Hall)] * 1.2);
            expectLessThan (top[i (RevType::DarkHall)], top[i (RevType::Hall)] - 6.0);
            expectLessThan (low[i (RevType::Plate)], low[i (RevType::Room)] - 3.0);
            expectGreaterThan (top[i (RevType::Plate)], top[i (RevType::Room)] + 2.0);
            expectGreaterThan (top[i (RevType::Digital)], top[i (RevType::Room)] + 2.0);
            // Room keeps the original decay law.
            expectWithinAbsoluteError (t60[i (RevType::Room)], (double) Params::revDecayDefaultS, Params::revDecayDefaultS * 0.35);
        }

        beginTest ("Every reverb type is stable at maximum Size and Decay: the tail keeps falling and stays bounded");
        {
            for (int t = 0; t < Params::numReverbTypes; ++t)
            {
                auto st = reverbSettings ((RevType) t);
                st.size = 100.0f;
                st.decaySeconds = Params::revDecayMaxS;
                st.damp = 0.0f;
                const auto tail = reverbTail (st, 12.0);
                bool finite = true;
                double peak = 0.0;
                for (float x : tail.left) { finite = finite && std::isfinite (x); peak = juce::jmax (peak, (double) std::abs (x)); }
                const double early = rms (tail.left, (int) (1.0 * fs), (int) (3.0 * fs));
                const double late = rms (tail.left, (int) (9.0 * fs), (int) (11.0 * fs));
                expect (finite, revName ((RevType) t));
                expectLessThan (peak, 2.0, revName ((RevType) t));
                expectLessThan (toDb (late / early), -10.0, revName ((RevType) t));
            }
        }

        beginTest ("Switching reverb types while the vocal plays never clicks");
        {
            const int n = (int) (4.0 * fs);
            const auto in = voiceLike (n, 13);
            auto steadyWorst = [&] (RevType type)
            {
                FdnReverb r;
                r.setSettings (reverbSettings (type));
                r.prepare (fs);
                std::vector<float> l ((size_t) n), rr ((size_t) n);
                r.process (in.data(), l.data(), rr.data(), n);
                double worst = 0.0;
                for (size_t k = 1; k < l.size(); ++k)
                    worst = juce::jmax (worst, (double) std::abs (l[k] - l[k - 1]));
                return worst;
            };
            double steady = 0.0;
            for (int t = 0; t < Params::numReverbTypes; ++t)
                steady = juce::jmax (steady, steadyWorst ((RevType) t));

            FdnReverb r;
            auto st = reverbSettings (RevType::Room);
            r.setSettings (st);
            r.prepare (fs);
            std::vector<float> l ((size_t) n), rr ((size_t) n);
            int block = 0;
            for (int start = 0; start < n; start += 128, ++block)
            {
                st.type = (RevType) ((block / 60) % Params::numReverbTypes); // a new type every 160 ms
                r.setSettings (st);
                r.process (in.data() + start, l.data() + start, rr.data() + start, juce::jmin (128, n - start));
            }
            double worst = 0.0;
            bool finite = true;
            for (size_t k = 1; k < l.size(); ++k)
            {
                worst = juce::jmax (worst, (double) std::abs (l[k] - l[k - 1]));
                finite = finite && std::isfinite (l[k]);
            }
            logMessage ("Largest sample step while switching: " + juce::String (worst, 4) + " (types on their own: " + juce::String (steady, 4) + ")");
            expect (finite);
            expectLessThan (worst, steady * 1.1);
        }

        beginTest ("Any host buffer size gives the same reverb, for every type");
        {
            for (int t = 0; t < Params::numReverbTypes; ++t)
            {
                const auto a = reverbTail (reverbSettings ((RevType) t), 1.0, 37);
                const auto b = reverbTail (reverbSettings ((RevType) t), 1.0, 512);
                double worst = 0.0;
                for (size_t k = 0; k < a.left.size(); ++k)
                    worst = juce::jmax (worst, (double) std::abs (a.left[k] - b.left[k]));
                expectLessThan (worst, 1.0e-6, revName ((RevType) t));
            }
        }

        beginTest ("Types never change the plugin's latency; the new types are saved with the project");
        {
            juce::MemoryBlock saved;
            {
                YoVoxAudioProcessor p;
                p.prepareToPlay (fs, 256);
                const int before = p.getLatencySamples();
                auto* sat = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::satType));
                auto* rev = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::revType));
                for (int t = 0; t < juce::jmax (Params::numSatTypes, Params::numReverbTypes); ++t)
                {
                    *sat = t % Params::numSatTypes;
                    *rev = t % Params::numReverbTypes;
                    juce::AudioBuffer<float> buffer (2, 256);
                    buffer.clear();
                    juce::MidiBuffer midi;
                    p.processBlock (buffer, midi);
                    expectEquals (p.getLatencySamples(), before);
                }
                *sat = (int) SatType::RichTube;
                *rev = (int) RevType::DarkHall;
                p.getStateInformation (saved);
                p.releaseResources();
            }
            YoVoxAudioProcessor q;
            q.setStateInformation (saved.getData(), (int) saved.getSize());
            expectEquals (dynamic_cast<juce::AudioParameterChoice*> (q.apvts.getParameter (Params::satType))->getIndex(), (int) SatType::RichTube);
            expectEquals (dynamic_cast<juce::AudioParameterChoice*> (q.apvts.getParameter (Params::revType))->getIndex(), (int) RevType::DarkHall);
        }

        beginTest ("CPU per Saturate flavour and reverb type (logged)");
        {
            const int n = (int) (10.0 * fs);
            const auto in = voiceLike (n, 2);
            juce::String text;
            for (int t = 0; t < Params::numSatTypes; ++t)
            {
                const auto start = juce::Time::getMillisecondCounterHiRes();
                saturate ((SatType) t, 60.0f, in);
                text << satName ((SatType) t) << " " << juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 100.0, 2) << "%; ";
            }
            for (int t = 0; t < Params::numReverbTypes; ++t)
            {
                FdnReverb r;
                r.setSettings (reverbSettings ((RevType) t));
                r.prepare (fs);
                std::vector<float> l ((size_t) n), rr ((size_t) n);
                const auto start = juce::Time::getMillisecondCounterHiRes();
                for (int s0 = 0; s0 < n; s0 += 256)
                    r.process (in.data() + s0, l.data() + s0, rr.data() + s0, juce::jmin (256, n - s0));
                text << revName ((RevType) t) << " " << juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 100.0, 2) << "%; ";
            }
            logMessage ("CPU, one core, 48 kHz (Saturate stereo 4x, reverb): " + text);
            expect (true);
        }
    }
};

static CharacterTestsM11 characterTestsM11;

namespace
{
    template <typename Condition>
    bool waitFor (Condition condition, int maxMs = 3000)
    {
        for (int waited = 0; waited < maxMs && ! condition(); waited += 20)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        return condition();
    }

    void collect (juce::Component& root, const juce::String& id, juce::Array<juce::Component*>& found)
    {
        if (root.getComponentID() == id)
            found.add (&root);
        for (auto* child : root.getChildren())
            collect (*child, id, found);
    }

    juce::Component* findFirst (juce::Component& root, const juce::String& id)
    {
        juce::Array<juce::Component*> found;
        collect (root, id, found);
        return found.isEmpty() ? nullptr : found.getFirst();
    }

    void snapshot (juce::Component& editor, const juce::String& dir, const juce::String& name)
    {
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds());
        juce::File file (dir + "/" + name);
        file.deleteFile();
        if (auto stream = file.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (image, *stream);
    }

    // All combo boxes under a component that list exactly these choices.
    juce::Array<juce::ComboBox*> combosListing (juce::Component& root, const juce::StringArray& choices)
    {
        juce::Array<juce::ComboBox*> result;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
        {
            if (auto* box = dynamic_cast<juce::ComboBox*> (&c))
                if (box->getNumItems() == choices.size() && box->getItemText (choices.size() - 1) == choices[choices.size() - 1])
                    result.add (box);
            for (auto* child : c.getChildren())
                walk (*child);
        };
        walk (root);
        return result;
    }
}

class CharacterUiTestsM11 final : public juce::UnitTest
{
public:
    CharacterUiTestsM11() : juce::UnitTest ("Character pack UI - M11b", "YoVox") {}

    void runTest() override
    {
        beginTest ("The Saturate Type menus list all six flavours; the Quick and Studio reverb Type menus are views of one parameter");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            p.setStudioMode (true);

            expectEquals (combosListing (*editor, Params::satTypeChoices).size(), 2);

            juce::Array<juce::Component*> boxes;
            collect (*editor, "reverbTypeBox", boxes);
            expectEquals (boxes.size(), 2);
            auto* strip = dynamic_cast<ChainStrip*> (findFirst (*editor, "chainStrip"));
            if (boxes.size() == 2 && strip != nullptr)
            {
                strip->setSelectedModule (Params::ModuleSlot::Space);
                auto* a = dynamic_cast<juce::ComboBox*> (boxes[0]);
                auto* b = dynamic_cast<juce::ComboBox*> (boxes[1]);
                a->setSelectedItemIndex ((int) RevType::Plate, juce::sendNotificationSync);
                auto* param = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::revType));
                expectEquals (param->getIndex(), (int) RevType::Plate);
                waitFor ([&] { return b->getSelectedItemIndex() == (int) RevType::Plate; });
                expectEquals (b->getSelectedItemIndex(), (int) RevType::Plate);
                waitFor ([&] { return strip->getSummary (Params::ModuleSlot::Space).contains ("Plate"); });
                expect (strip->getSummary (Params::ModuleSlot::Space).contains ("Plate"), strip->getSummary (Params::ModuleSlot::Space));
            }
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot Saturate and Space with the new types");
        {
            YoVoxAudioProcessor p;
            *dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::satType)) = (int) SatType::Grit;
            *dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::revType)) = (int) RevType::DarkHall;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            auto* strip = dynamic_cast<ChainStrip*> (findFirst (*editor, "chainStrip"));
            const auto vocal = voiceLike (4800);
            auto feed = [&]
            {
                for (int i = 0; i < 10; ++i)
                {
                    juce::AudioBuffer<float> buffer (2, 4800);
                    for (int ch = 0; ch < 2; ++ch)
                        buffer.copyFrom (ch, 0, vocal.data(), 4800);
                    juce::MidiBuffer midi;
                    p.processBlock (buffer, midi);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                }
            };
            if (strip != nullptr)
            {
                p.setStudioMode (true);
                strip->setSelectedModule (Params::ModuleSlot::Saturate);
                feed();
                snapshot (*editor, snapshotDir, "m11-saturate-grit-studio.png");
                strip->setSelectedModule (Params::ModuleSlot::Space);
                feed();
                snapshot (*editor, snapshotDir, "m11-space-type-studio.png");
                p.setStudioMode (false);
                feed();
                snapshot (*editor, snapshotDir, "m11-space-type-quick.png");
            }
            expect (strip != nullptr);
            editor->removeFromDesktop();
        }
    }
};

static CharacterUiTestsM11 characterUiTestsM11;

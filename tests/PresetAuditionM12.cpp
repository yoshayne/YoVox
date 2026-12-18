#include "PluginProcessor.h"
#include "FactoryPresets.h"
#include "PresetManager.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <vector>

// Preset audition tool (not part of the normal test run).
// Runs a recording through every factory preset and writes measurements to
// a CSV, so presets that are far off (much louder, more squashed, brighter
// or wetter than the others in their style) show up before listening.
//
//   YOVOX_AUDITION_WAV    the recording to use (any sample rate, mono or stereo)
//   YOVOX_AUDITION_OUT    folder for audition.csv (and renders)
//   YOVOX_AUDITION_RENDER optional, comma-separated preset names to also
//                         render as 24-bit WAV files ("all" renders every one)
//   YOVOX_AUDITION_ONLY   optional, comma-separated preset names to measure
//   YOVOX_AUDITION_SET    optional, "paramID=value;paramID=value" (plain values)
//                         applied after each preset loads, for trying changes
//
// Loudness is integrated loudness (LUFS) in the ITU-R BS.1770 way:
// K-weighting, 400 ms blocks with 75% overlap, -70 LUFS absolute gate and
// -10 LU relative gate.
//
// Measurements are taken where the voice is singing (the louder half of the
// input blocks) and in the gaps (the quietest 15%), with the plugin's
// latency allowed for.
namespace
{
    constexpr int blockSize = 512;

    float toDb (double energy) { return energy > 1.0e-20 ? (float) (10.0 * std::log10 (energy)) : -200.0f; }

    struct Measures
    {
        float activeRmsDb = 0, peakDb = 0, crestDb = 0, gapDb = 0, highDb = 0, lowDb = 0, sideDb = 0;
        float compGrAvg = 0, compGrMax = 0, deEssAvg = 0, limiterMax = 0, gateAvgGap = 0;
        float gateActive = 0, plosiveMax = 0; int plosiveEvents = 0;
        float autoLevelDb = 0, autoMakeupDb = 0, voiceDb = -100, autoLevelAvgDb = 0;
    };

    float integratedLufs (const juce::AudioBuffer<float>& x, double fs)
    {
        auto shelf = juce::dsp::IIR::Coefficients<float>::makeHighShelf (fs, 1681.97, 0.7072, juce::Decibels::decibelsToGain (4.0f));
        auto highPass = juce::dsp::IIR::Coefficients<float>::makeHighPass (fs, 38.135, 0.5003);
        const int n = x.getNumSamples();
        std::vector<std::vector<float>> weighted ((size_t) x.getNumChannels(), std::vector<float> ((size_t) n));
        for (int c = 0; c < x.getNumChannels(); ++c)
        {
            juce::dsp::IIR::Filter<float> a (shelf), b (highPass);
            for (int i = 0; i < n; ++i)
                weighted[(size_t) c][(size_t) i] = b.processSample (a.processSample (x.getSample (c, i)));
        }
        const int block = (int) (0.4 * fs), hop = block / 4;
        std::vector<double> blocks;
        for (int start = 0; start + block <= n; start += hop)
        {
            double sum = 0;
            for (const auto& ch : weighted)
            {
                double e = 0;
                for (int i = start; i < start + block; ++i)
                    e += (double) ch[(size_t) i] * ch[(size_t) i];
                sum += e / block;
            }
            blocks.push_back (sum);
        }
        auto loudness = [] (double ms) { return -0.691 + 10.0 * std::log10 (juce::jmax (ms, 1.0e-20)); };
        auto gatedMean = [&] (double gateLufs)
        {
            double total = 0;
            int count = 0;
            for (auto b : blocks)
                if (loudness (b) > gateLufs) { total += b; ++count; }
            return count > 0 ? total / count : 1.0e-20;
        };
        const double relativeGate = loudness (gatedMean (-70.0)) - 10.0;
        return (float) loudness (gatedMean (relativeGate));
    }

    // Energy above 5 kHz and below 150 Hz, relative to the whole signal (dB).
    void bandRatios (const std::vector<float>& x, double fs, const std::vector<bool>& active, int offset, float& highDb, float& lowDb)
    {
        auto hp = juce::dsp::IIR::Coefficients<float>::makeHighPass (fs, 5000.0f);
        auto lp = juce::dsp::IIR::Coefficients<float>::makeLowPass (fs, 150.0f);
        juce::dsp::IIR::Filter<float> h1 (hp), h2 (hp), l1 (lp), l2 (lp);
        double all = 0, hi = 0, lo = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const float v = x[i];
            const float hv = h2.processSample (h1.processSample (v));
            const float lv = l2.processSample (l1.processSample (v));
            const long b = ((long) i - offset) / blockSize;
            if (b < 0 || b >= (long) active.size() || ! active[(size_t) b])
                continue;
            all += (double) v * v;
            hi += (double) hv * hv;
            lo += (double) lv * lv;
        }
        highDb = toDb (hi) - toDb (all);
        lowDb = toDb (lo) - toDb (all);
    }
}

class PresetAuditionM12 final : public juce::UnitTest
{
public:
    PresetAuditionM12() : juce::UnitTest ("Preset audition (tool)", "YoVoxTools") {}

    void runTest() override
    {
        const auto wavPath = juce::SystemStats::getEnvironmentVariable ("YOVOX_AUDITION_WAV", {});
        const auto outPath = juce::SystemStats::getEnvironmentVariable ("YOVOX_AUDITION_OUT", {});
        beginTest ("Audition every factory preset");
        if (wavPath.isEmpty() || outPath.isEmpty())
        {
            logMessage ("Skipped: set YOVOX_AUDITION_WAV and YOVOX_AUDITION_OUT to run.");
            return;
        }

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (wavPath)));
        expect (reader != nullptr, "can read " + wavPath);
        if (reader == nullptr)
            return;

        const double fs = reader->sampleRate;
        const int length = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> source ((int) reader->numChannels, length);
        reader->read (&source, 0, length, 0, true, true);
        std::vector<float> in ((size_t) length);
        for (int i = 0; i < length; ++i)
        {
            float v = 0;
            for (int c = 0; c < source.getNumChannels(); ++c)
                v += source.getSample (c, i);
            in[(size_t) i] = v / (float) source.getNumChannels();
        }

        // YOVOX_AUDITION_SINE=freq,levelDb replaces the recording with a steady
        // sine (same length), for a harmonic-distortion check per preset.
        const auto sineSpec = juce::SystemStats::getEnvironmentVariable ("YOVOX_AUDITION_SINE", {});
        const float sineHz = sineSpec.upToFirstOccurrenceOf (",", false, false).getFloatValue();
        if (sineHz > 0)
        {
            const float amp = juce::Decibels::decibelsToGain (sineSpec.fromFirstOccurrenceOf (",", false, false).getFloatValue());
            for (int i = 0; i < length; ++i)
                in[(size_t) i] = amp * std::sin (juce::MathConstants<double>::twoPi * sineHz * i / fs);
        }

        // Which input blocks are singing and which are gaps.
        // Thresholds are relative to the recording itself (a phone recording
        // has a noise floor, not digital silence): "singing" is the louder
        // half of the blocks, "gap" the quietest 15%.
        const int numBlocks = length / blockSize;
        std::vector<bool> active ((size_t) numBlocks), gap ((size_t) numBlocks);
        std::vector<float> blockDb ((size_t) numBlocks);
        for (int b = 0; b < numBlocks; ++b)
        {
            double e = 0;
            for (int i = 0; i < blockSize; ++i)
                e += (double) in[(size_t) (b * blockSize + i)] * in[(size_t) (b * blockSize + i)];
            blockDb[(size_t) b] = toDb (e / blockSize);
        }
        auto sorted = blockDb;
        std::sort (sorted.begin(), sorted.end());
        const float activeThreshold = sorted[(size_t) (numBlocks / 2)];
        const float gapThreshold = sorted[(size_t) (numBlocks * 15 / 100)];
        double inActive = 0, inGap = 0;
        int nActive = 0, nGap = 0;
        for (int b = 0; b < numBlocks; ++b)
        {
            const double e = std::pow (10.0, blockDb[(size_t) b] / 10.0);
            active[(size_t) b] = blockDb[(size_t) b] > activeThreshold;
            gap[(size_t) b] = blockDb[(size_t) b] < gapThreshold;
            if (active[(size_t) b]) { inActive += e; ++nActive; }
            if (gap[(size_t) b]) { inGap += e; ++nGap; }
        }

        juce::File outDir (outPath);
        outDir.createDirectory();
        const auto renderList = juce::SystemStats::getEnvironmentVariable ("YOVOX_AUDITION_RENDER", {});
        juce::StringArray toRender;
        toRender.addTokens (renderList, ",", "");
        toRender.trim();

        juce::StringArray only;
        only.addTokens (juce::SystemStats::getEnvironmentVariable ("YOVOX_AUDITION_ONLY", {}), ",", "");
        only.trim();
        only.removeEmptyStrings();
        juce::StringArray overrides;
        overrides.addTokens (juce::SystemStats::getEnvironmentVariable ("YOVOX_AUDITION_SET", {}), ";", "");
        overrides.trim();
        overrides.removeEmptyStrings();

        juce::AudioBuffer<float> inStereo (2, length);
        inStereo.copyFrom (0, 0, in.data(), length);
        inStereo.copyFrom (1, 0, in.data(), length);
        const float inLufs = integratedLufs (inStereo, fs);
        logMessage ("Input loudness " + juce::String (inLufs, 1) + " LUFS");

        juce::String csv = "preset,style,part,lufs,activeRmsDb,peakDb,crestDb,gapVsActiveDb,highVsInputDb,lowVsInputDb,sideVsMidDb,compGrAvgDb,compGrMaxDb,deEssAvgDb,limiterMaxDb,gateGapDb,gateActiveDb,plosiveMaxDb,plosiveEvents,thdDb,drive,compStyle,thresh,ratio,makeup,dsThresh,dsRange,compInt,dsInt,outGain,revMix,dlyMix,gateThresh,gateRange,plosive,retune,amount,autoLevelDb,autoMakeupDb,voiceDb,autoLevelAvgDb\n";

        float inHigh = 0, inLow = 0;
        bandRatios (in, fs, active, 0, inHigh, inLow);
        csv << "INPUT,,," << inLufs << "," << toDb (inActive / juce::jmax (1, nActive)) << ",,," << (toDb (inGap / juce::jmax (1, nGap)) - toDb (inActive / juce::jmax (1, nActive)))
            << "," << inHigh << "," << inLow << ",,,,,,\n";
        logMessage ("Input: " + juce::String (nActive) + " singing blocks, " + juce::String (nGap) + " gap blocks, high " + juce::String (inHigh, 1) + " dB, low " + juce::String (inLow, 1) + " dB");

        const auto& presets = FactoryPresets::all();
        for (const auto& preset : presets)
        {
            if (! only.isEmpty() && ! only.contains (preset.name))
                continue;
            YoVoxAudioProcessor p;
            p.setPlayConfigDetails (2, 2, fs, blockSize);
            p.prepareToPlay (fs, blockSize);
            p.getPresetManager().loadByKey ("factory:" + preset.name);
            for (const auto& o : overrides)
                if (auto* param = p.apvts.getParameter (o.upToFirstOccurrenceOf ("=", false, false).trim()))
                    param->setValueNotifyingHost (param->convertTo0to1 (o.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
            const int latency = p.getLatencySamples();

            std::vector<float> mid ((size_t) length), side ((size_t) length);
            juce::AudioBuffer<float> rendered (2, length);
            Measures m;
            double grSum = 0, dsSum = 0, gateSum = 0, gateActiveSum = 0, autoLevelSum = 0;
            int grCount = 0, gateCount = 0;
            bool inPlosive = false;

            for (int pos = 0; pos < length; pos += blockSize)
            {
                const int n = juce::jmin (blockSize, length - pos);
                juce::AudioBuffer<float> buffer (2, n);
                buffer.copyFrom (0, 0, in.data() + pos, n);
                buffer.copyFrom (1, 0, in.data() + pos, n);
                juce::MidiBuffer midi;
                p.processBlock (buffer, midi);
                for (int c = 0; c < 2; ++c)
                    rendered.copyFrom (c, pos, buffer, c, 0, n);
                for (int i = 0; i < n; ++i)
                {
                    const float l = buffer.getSample (0, i), r = buffer.getSample (1, i);
                    mid[(size_t) (pos + i)] = 0.5f * (l + r);
                    side[(size_t) (pos + i)] = 0.5f * (l - r);
                    m.peakDb = juce::jmax (m.peakDb, std::abs (l), std::abs (r));
                }

                // Meters belong to the input block heard `latency` samples ago.
                const int b = (pos - latency) / blockSize;
                if (pos >= latency && b < numBlocks)
                {
                    if (active[(size_t) b])
                    {
                        grSum += p.getCompGainReductionDb();
                        dsSum += p.getDeEssReductionDb();
                        m.compGrMax = juce::jmax (m.compGrMax, std::abs (p.getCompGainReductionDb()));
                        gateActiveSum += p.getGateReductionDb();
                        autoLevelSum += p.getAutoLevelGainDb();
                        ++grCount;
                    }
                    if (gap[(size_t) b])
                    {
                        gateSum += p.getGateReductionDb();
                        ++gateCount;
                    }
                }
                m.limiterMax = juce::jmax (m.limiterMax, std::abs (p.getLimiterReductionDb()));
                m.autoLevelDb = p.getAutoLevelGainDb();
                m.autoMakeupDb = p.getCompAutoMakeupDb();
                m.voiceDb = p.getAutoLevelVoiceDb();
                const float plosive = std::abs (p.getPlosiveReductionDb());
                m.plosiveMax = juce::jmax (m.plosiveMax, plosive);
                if (plosive > 1.0f && ! inPlosive)
                    ++m.plosiveEvents;
                inPlosive = plosive > 1.0f;
            }

            double outActive = 0, outGap = 0, sideE = 0, midE = 0;
            int na = 0, ng = 0;
            for (int b = 0; b < numBlocks; ++b)
            {
                const int start = b * blockSize + latency;
                if (start + blockSize > length)
                    break;
                double e = 0, s = 0;
                for (int i = 0; i < blockSize; ++i)
                {
                    e += (double) mid[(size_t) (start + i)] * mid[(size_t) (start + i)];
                    s += (double) side[(size_t) (start + i)] * side[(size_t) (start + i)];
                }
                if (active[(size_t) b]) { outActive += e / blockSize; ++na; midE += e; sideE += s; }
                if (gap[(size_t) b]) { outGap += (e + s) / blockSize; ++ng; }
            }
            m.activeRmsDb = toDb (outActive / juce::jmax (1, na));
            m.peakDb = juce::Decibels::gainToDecibels (m.peakDb, -200.0f);
            m.crestDb = m.peakDb - m.activeRmsDb;
            m.gapDb = toDb (outGap / juce::jmax (1, ng)) - m.activeRmsDb;
            m.sideDb = toDb (sideE) - toDb (midE);
            bandRatios (mid, fs, active, latency, m.highDb, m.lowDb);
            m.highDb -= inHigh;
            m.lowDb -= inLow;
            m.compGrAvg = (float) std::abs (grSum / juce::jmax (1, grCount));
            m.deEssAvg = (float) std::abs (dsSum / juce::jmax (1, grCount));
            m.gateAvgGap = (float) std::abs (gateSum / juce::jmax (1, gateCount));
            m.gateActive = (float) std::abs (gateActiveSum / juce::jmax (1, grCount));
            m.autoLevelAvgDb = (float) (autoLevelSum / juce::jmax (1, grCount));

            bool finite = true;
            for (auto v : mid)
                finite = finite && std::isfinite (v);
            expect (finite, preset.name + " output is finite");

            juce::AudioBuffer<float> aligned (2, length - latency);
            for (int c = 0; c < 2; ++c)
                aligned.copyFrom (c, 0, rendered, c, latency, length - latency);
            const float lufs = integratedLufs (aligned, fs);

            auto f = [] (float v) { return juce::String (v, 1); };

            // Harmonic distortion (2nd..10th against the fundamental) over the
            // second half of the render, when a sine was fed in.
            float thdDb = 0;
            if (sineHz > 0)
            {
                auto goertzel = [&] (double hz)
                {
                    const int start = length / 2, n = length / 2 - latency - 1;
                    const double w = juce::MathConstants<double>::twoPi * hz / fs;
                    double re = 0, im = 0;
                    for (int i = 0; i < n; ++i)
                    {
                        const double win = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / n);
                        const double v = win * mid[(size_t) (start + i)];
                        re += v * std::cos (w * i);
                        im -= v * std::sin (w * i);
                    }
                    return re * re + im * im;
                };
                const double fund = goertzel (sineHz);
                double harm = 0;
                for (int k = 2; k <= 10 && sineHz * k < fs * 0.45; ++k)
                    harm += goertzel (sineHz * k);
                thdDb = toDb (harm) - toDb (fund);
            }
            auto v = [&] (const char* id) { auto* prm = p.apvts.getRawParameterValue (id); return prm != nullptr ? prm->load() : -999.0f; };
            csv << "\"" << preset.name << "\"," << preset.genre << "," << preset.part << "," << f (lufs) << "," << f (m.activeRmsDb) << "," << f (m.peakDb) << ","
                << f (m.crestDb) << "," << f (m.gapDb) << "," << f (m.highDb) << "," << f (m.lowDb) << "," << f (m.sideDb) << ","
                << f (m.compGrAvg) << "," << f (m.compGrMax) << "," << f (m.deEssAvg) << "," << f (m.limiterMax) << "," << f (m.gateAvgGap)
                << "," << f (m.gateActive) << "," << f (m.plosiveMax) << "," << m.plosiveEvents
                << "," << f (thdDb) << "," << f (v ("satDrive")) << "," << f (v ("compStyle")) << "," << f (v ("compThresh")) << "," << f (v ("compRatio"))
                << "," << f (v ("compMakeup")) << "," << f (v ("dsThresh")) << "," << f (v ("dsRange")) << "," << f (v ("quickCompIntensity")) << "," << f (v ("quickDeEssIntensity")) << "," << f (v ("outGain")) << "," << f (v ("revMix"))
                << "," << f (v ("dlyMix")) << "," << f (v ("gateThresh")) << "," << f (v ("gateRange")) << "," << f (v ("plosiveAmount"))
                << "," << f (v ("retuneSpeed")) << "," << f (v ("amount"))
                << "," << f (m.autoLevelDb) << "," << f (m.autoMakeupDb) << "," << f (m.voiceDb) << "," << f (m.autoLevelAvgDb) << "\n";

            if (toRender.contains ("all") || toRender.contains (preset.name))
            {
                // The render drops the latency so it lines up with the original.
                auto file = outDir.getChildFile (juce::File::createLegalFileName (preset.name) + ".wav");
                file.deleteFile();
                juce::WavAudioFormat wav;
                if (auto stream = file.createOutputStream())
                {
                    std::unique_ptr<juce::OutputStream> os (stream.release());
                    if (auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions {}.withSampleRate (fs).withNumChannels (2).withBitsPerSample (24)))
                        writer->writeFromAudioSampleBuffer (aligned, 0, aligned.getNumSamples());
                }
            }
        }

        outDir.getChildFile ("audition.csv").replaceWithText (csv);
        logMessage ("Wrote " + outDir.getChildFile ("audition.csv").getFullPathName());
    }
};

static PresetAuditionM12 presetAuditionM12;

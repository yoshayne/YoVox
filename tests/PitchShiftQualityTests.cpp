#include "PluginProcessor.h"
#include "dsp/PitchDetector.h"

#include <juce_dsp/juce_dsp.h>

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <vector>

// M4 audio-quality tests for the pitch shifter. These feed a voice-like
// harmonic signal through the whole processor with Pitch ON (the case the
// first M4 build never tested, which is how its buzz slipped through) and
// measure the result objectively:
//   * output pitch lands on the target note,
//   * every harmonic keeps its level (a buzz or a "different sound" bends
//     the harmonic levels far out of line),
//   * overall level is unchanged,
//   * almost all energy sits on the output's harmonics (no added noise or
//     rattle),
//   * with zero correction the output equals the delayed input exactly.
//
// Set the environment variable YOVOX_RENDER_DIR to a folder and the test
// also writes before/after WAV files of a short sung-like phrase there,
// for listening. CI never sets it.
namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;

    void setFloatParam (YoVoxAudioProcessor& p, const juce::String& id, float value)
    {
        auto* param = dynamic_cast<juce::AudioParameterFloat*> (p.apvts.getParameter (id));
        jassert (param != nullptr);
        *param = value;
    }

    void setChoiceParam (YoVoxAudioProcessor& p, const juce::String& id, int index)
    {
        auto* param = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (id));
        jassert (param != nullptr);
        *param = index;
    }

    // Harmonic amplitude for the measured test signal: a smooth 1/k
    // roll-off, voice-like in brightness, harmonics up to 8 kHz.
    float testHarmonicAmplitude (int k) { return 1.0f / (float) k; }

    // Steady harmonic tone at f0Hz, peak-normalised to about -10 dBFS.
    std::vector<float> makeHarmonicTone (float f0Hz, int numSamples)
    {
        std::vector<float> signal ((size_t) numSamples, 0.0f);
        const int numHarmonics = (int) (8000.0f / f0Hz);
        double phase = 0.0;

        for (int n = 0; n < numSamples; ++n)
        {
            float sample = 0.0f;
            for (int k = 1; k <= numHarmonics; ++k)
                sample += testHarmonicAmplitude (k) * (float) std::sin ((double) k * phase);

            signal[(size_t) n] = 0.12f * sample;
            phase += juce::MathConstants<double>::twoPi * (double) f0Hz / sampleRate;
            if (phase > juce::MathConstants<double>::twoPi)
                phase -= juce::MathConstants<double>::twoPi;
        }

        return signal;
    }

    // Runs a mono signal (copied to both channels) through the processor
    // block by block and returns channel 0 of the output.
    std::vector<float> runThroughProcessor (YoVoxAudioProcessor& processor, const std::vector<float>& input)
    {
        std::vector<float> output (input.size(), 0.0f);
        juce::MidiBuffer midi;

        for (size_t start = 0; start < input.size(); start += (size_t) blockSize)
        {
            const int thisBlock = (int) juce::jmin ((size_t) blockSize, input.size() - start);
            juce::AudioBuffer<float> buffer (2, thisBlock);

            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < thisBlock; ++i)
                    buffer.getWritePointer (ch)[i] = input[start + (size_t) i];

            processor.processBlock (buffer, midi);

            for (int i = 0; i < thisBlock; ++i)
                output[start + (size_t) i] = buffer.getSample (0, i);
        }

        return output;
    }

    std::vector<float> slice (const std::vector<float>& signal, size_t start, size_t length)
    {
        return { signal.begin() + (std::ptrdiff_t) start, signal.begin() + (std::ptrdiff_t) (start + length) };
    }

    // Median voiced f0 reported by a fresh YIN detector over the segment.
    float measureF0 (const std::vector<float>& segment)
    {
        PitchDetector detector;
        detector.prepare (sampleRate, blockSize);
        std::vector<float> estimates;

        for (size_t start = 0; start + (size_t) blockSize <= segment.size(); start += (size_t) blockSize)
        {
            const float* channels[] = { segment.data() + start };
            detector.processBlock (channels, 1, blockSize, 60.0f, 1200.0f);
            const auto snapshot = detector.getSnapshot();
            if (snapshot.voiced && start > 4096)
                estimates.push_back (snapshot.f0Hz);
        }

        if (estimates.empty())
            return 0.0f;

        std::sort (estimates.begin(), estimates.end());
        return estimates[estimates.size() / 2];
    }

    // Amplitude of the strongest sinusoid within +-searchHz of frequencyHz,
    // from a Hann-windowed DFT evaluated directly at fine frequency steps.
    float sinusoidAmplitude (const std::vector<float>& segment, float frequencyHz, float searchHz)
    {
        const size_t length = segment.size();
        float best = 0.0f;

        for (float f = frequencyHz - searchHz; f <= frequencyHz + searchHz + 1.0e-3f; f += 0.25f)
        {
            double re = 0.0, im = 0.0, windowSum = 0.0;
            const double omega = juce::MathConstants<double>::twoPi * (double) f / sampleRate;

            for (size_t n = 0; n < length; ++n)
            {
                const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (double) n / (double) (length - 1));
                re += w * segment[n] * std::cos (omega * (double) n);
                im -= w * segment[n] * std::sin (omega * (double) n);
                windowSum += w;
            }

            best = juce::jmax (best, (float) (2.0 * std::sqrt (re * re + im * im) / windowSum));
        }

        return best;
    }

    float meanSquare (const std::vector<float>& segment)
    {
        double sum = 0.0;
        for (auto s : segment)
            sum += (double) s * (double) s;
        return (float) (sum / (double) segment.size());
    }

    // Energy within +-5 Hz of each harmonic of f0, versus everything else
    // (including any DC or sub-bass the shifter adds), in dB. Uses a
    // Hann-windowed FFT over the segment, zero-padded to 2^16 points.
    float harmonicToResidualDb (const std::vector<float>& segment, float f0)
    {
        constexpr int order = 16;
        constexpr int size = 1 << order;
        jassert ((int) segment.size() <= size);

        juce::dsp::FFT fft (order);
        std::vector<float> data ((size_t) (2 * size), 0.0f);
        const size_t length = segment.size();
        for (size_t n = 0; n < length; ++n)
            data[n] = segment[n] * (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (double) n / (double) (length - 1)));

        fft.performFrequencyOnlyForwardTransform (data.data());

        double harmonic = 0.0, residual = 0.0;
        const double binHz = sampleRate / (double) size;

        for (int bin = 0; bin <= size / 2; ++bin)
        {
            const double frequency = bin * binHz;
            const double power = (double) data[(size_t) bin] * (double) data[(size_t) bin];
            const double nearestHarmonic = std::round (frequency / (double) f0);
            const bool onHarmonic = nearestHarmonic >= 1.0 && std::abs (frequency - nearestHarmonic * (double) f0) <= 5.0;
            (onHarmonic ? harmonic : residual) += power;
        }

        return (float) (10.0 * std::log10 (harmonic / juce::jmax (1.0e-20, residual)));
    }

    float centsBetween (float f, float reference) { return 1200.0f * std::log2 (f / reference); }

    struct QualityResult
    {
        float outputF0 = 0.0f;
        float pitchErrorCents = 0.0f;
        float worstHarmonicDeltaDb = 0.0f;  // over harmonics 1..6, vs the input's own levels
        float levelDeltaDb = 0.0f;
        float harmonicToResidualDb = 0.0f;       // energy on the output harmonics vs everything else
        float inputHarmonicToResidualDb = 0.0f;  // the same measurement on the clean input, for reference
    };

    QualityResult measureCorrection (Params::LatencyMode mode, float inputF0, float expectedF0)
    {
        YoVoxAudioProcessor processor;
        setChoiceParam (processor, Params::latencyMode, static_cast<int> (mode));
        processor.prepareToPlay (sampleRate, blockSize);
        setChoiceParam (processor, Params::scale, static_cast<int> (Params::Scale::Chromatic));
        setFloatParam (processor, Params::amount, 100.0f);
        setFloatParam (processor, Params::retuneSpeed, 0.0f);

        const auto input = makeHarmonicTone (inputF0, (int) (2.5 * sampleRate));
        const auto output = runThroughProcessor (processor, input);

        // Steady-state second: well past the latency fill and detector warm-up.
        const auto steadyOut = slice (output, (size_t) (1.25 * sampleRate), (size_t) sampleRate);
        const auto steadyIn = slice (input, (size_t) (1.25 * sampleRate), (size_t) sampleRate);

        QualityResult result;
        result.outputF0 = measureF0 (steadyOut);
        result.pitchErrorCents = result.outputF0 > 0.0f ? centsBetween (result.outputF0, expectedF0) : 9999.0f;

        const float fundamentalIn = sinusoidAmplitude (steadyIn, inputF0, 1.0f);
        const float fundamentalOut = sinusoidAmplitude (steadyOut, expectedF0, 2.0f);

        for (int k = 2; k <= 6; ++k)
        {
            const float relIn = sinusoidAmplitude (steadyIn, inputF0 * (float) k, 1.0f) / fundamentalIn;
            const float relOut = sinusoidAmplitude (steadyOut, expectedF0 * (float) k, 2.0f) / fundamentalOut;
            const float deltaDb = juce::Decibels::gainToDecibels (relOut / relIn, -200.0f);
            if (std::abs (deltaDb) > std::abs (result.worstHarmonicDeltaDb))
                result.worstHarmonicDeltaDb = deltaDb;
        }

        const float msIn = meanSquare (steadyIn);
        const float msOut = meanSquare (steadyOut);
        result.levelDeltaDb = 10.0f * std::log10 (msOut / msIn);

        result.harmonicToResidualDb = harmonicToResidualDb (steadyOut, expectedF0);
        result.inputHarmonicToResidualDb = harmonicToResidualDb (steadyIn, inputF0);

        return result;
    }

    // --- Listening render (only with YOVOX_RENDER_DIR set) -----------------

    // Rough "ah" vowel: three resonances over a gentle tilt. Original
    // listening material, not copied from anywhere.
    float vowelEnvelope (float frequencyHz)
    {
        auto peak = [frequencyHz] (float centre, float width, float gain)
        {
            const float x = (frequencyHz - centre) / width;
            return gain / (1.0f + x * x);
        };

        return 0.08f + peak (730.0f, 90.0f, 1.0f) + peak (1090.0f, 110.0f, 0.55f) + peak (2440.0f, 160.0f, 0.3f);
    }

    std::vector<float> makeSungPhrase()
    {
        // C4 E4 G4 E4 D4 C4, each deliberately off-key, with a little
        // vibrato after the onset and short silent gaps between notes.
        const float notesMidi[] = { 60.0f, 64.0f, 67.0f, 64.0f, 62.0f, 60.0f };
        const float detuneCents[] = { 35.0f, -30.0f, 40.0f, -25.0f, 30.0f, -40.0f };
        const int noteSamples = (int) (0.6 * sampleRate);
        const int gapSamples = (int) (0.12 * sampleRate);

        std::vector<float> phrase;
        double phase = 0.0;

        for (int note = 0; note < 6; ++note)
        {
            for (int n = 0; n < noteSamples; ++n)
            {
                const float t = (float) n / (float) sampleRate;
                const float vibratoCents = t > 0.25f ? 12.0f * std::sin (juce::MathConstants<float>::twoPi * 5.5f * t) : 0.0f;
                const float f0 = 440.0f * std::pow (2.0f, (notesMidi[note] - 69.0f + (detuneCents[note] + vibratoCents) / 100.0f) / 12.0f);

                float sample = 0.0f;
                for (int k = 1; (float) k * f0 < 7000.0f; ++k)
                    sample += vowelEnvelope ((float) k * f0) / std::sqrt ((float) k) * (float) std::sin ((double) k * phase);

                const float attack = juce::jmin (1.0f, (float) n / (0.03f * (float) sampleRate));
                const float release = juce::jmin (1.0f, (float) (noteSamples - n) / (0.05f * (float) sampleRate));
                phrase.push_back (0.1f * sample * attack * release);

                phase += juce::MathConstants<double>::twoPi * (double) f0 / sampleRate;
                if (phase > juce::MathConstants<double>::twoPi)
                    phase -= juce::MathConstants<double>::twoPi;
            }

            phrase.insert (phrase.end(), (size_t) gapSamples, 0.0f);
        }

        return phrase;
    }

    void writeWav (const juce::File& file, const std::vector<float>& signal)
    {
        file.deleteFile();
        juce::WavAudioFormat wav;
        auto stream = file.createOutputStream();
        if (stream == nullptr)
            return;

        std::unique_ptr<juce::OutputStream> outputStream (stream.release());
        auto writer = wav.createWriterFor (outputStream, juce::AudioFormatWriterOptions()
                                                            .withSampleRate (sampleRate)
                                                            .withNumChannels (1)
                                                            .withBitsPerSample (24));
        if (writer == nullptr)
            return;

        const float* channels[] = { signal.data() };
        writer->writeFromFloatArrays (channels, 1, (int) signal.size());
    }

    void renderListeningFiles (const juce::File& folder)
    {
        folder.createDirectory();
        const auto phrase = makeSungPhrase();
        writeWav (folder.getChildFile ("1-original-off-key.wav"), phrase);

        auto render = [&] (float retuneMs, const juce::String& name)
        {
            YoVoxAudioProcessor processor;
            processor.prepareToPlay (sampleRate, blockSize);
            setChoiceParam (processor, Params::key, 0);
            setChoiceParam (processor, Params::scale, static_cast<int> (Params::Scale::Major));
            setFloatParam (processor, Params::retuneSpeed, retuneMs);

            // Pad with silence for the latency, then drop it so the file
            // lines up with the original.
            auto padded = phrase;
            const int latency = processor.getLatencySamples();
            padded.insert (padded.end(), (size_t) latency, 0.0f);
            auto output = runThroughProcessor (processor, padded);
            output.erase (output.begin(), output.begin() + latency);
            writeWav (folder.getChildFile (name), output);
        };

        render (20.0f, "2-yovox-corrected-retune-20ms.wav");
        render (0.0f, "3-yovox-hard-retune-0ms.wav");
    }
}

class PitchShiftQualityTests final : public juce::UnitTest
{
public:
    PitchShiftQualityTests() : juce::UnitTest ("Pitch shifter audio quality - M4", "YoVox") {}

    void runTest() override
    {
        // minCleanDb: required energy on the harmonics vs everything else.
        // The clean input itself measures about 53 dB with this ruler. Deep
        // voices in Low-latency mode get narrower grains (see DSP_NOTES.md)
        // and are allowed a lower, still inaudible, floor.
        struct Case { const char* name; Params::LatencyMode mode; float inputF0; float expectedF0; float minCleanDb; };

        const float a3 = 220.0f, e4 = 329.6276f, a2 = 110.0f, a4 = 440.0f;
        const Case cases[] = {
            { "A3 +40 cents, Low latency",            Params::LatencyMode::Low,         a3 * std::pow (2.0f, 40.0f / 1200.0f),  a3, 45.0f },
            { "A3 +40 cents, High-Quality",           Params::LatencyMode::HighQuality, a3 * std::pow (2.0f, 40.0f / 1200.0f),  a3, 45.0f },
            { "E4 -35 cents, Low latency",            Params::LatencyMode::Low,         e4 * std::pow (2.0f, -35.0f / 1200.0f), e4, 45.0f },
            { "A4 +45 cents, Low latency",            Params::LatencyMode::Low,         a4 * std::pow (2.0f, 45.0f / 1200.0f),  a4, 45.0f },
            { "A2 (low voice) +30 cents, High-Quality", Params::LatencyMode::HighQuality, a2 * std::pow (2.0f, 30.0f / 1200.0f), a2, 45.0f },
            { "A2 (low voice) +30 cents, Low latency",  Params::LatencyMode::Low,       a2 * std::pow (2.0f, 30.0f / 1200.0f),  a2, 30.0f },
        };

        for (const auto& c : cases)
        {
            beginTest (juce::String ("Off-key tone is pulled in tune cleanly: ") + c.name);

            const auto r = measureCorrection (c.mode, c.inputF0, c.expectedF0);

            logMessage (juce::String::formatted ("  out f0 %.2f Hz (%.2f cents from target), worst harmonic %+.2f dB, level %+.2f dB, harmonic/residual %.1f dB (input %.1f dB)",
                                                  r.outputF0, r.pitchErrorCents, r.worstHarmonicDeltaDb, r.levelDeltaDb, r.harmonicToResidualDb, r.inputHarmonicToResidualDb));

            expect (std::abs (r.pitchErrorCents) < 5.0f, "output pitch is not on the target note");
            expect (std::abs (r.worstHarmonicDeltaDb) < 3.0f, "harmonic levels changed - the tone of the voice is not preserved");
            expect (std::abs (r.levelDeltaDb) < 1.0f, "output level changed");
            expect (r.harmonicToResidualDb > c.minCleanDb, "too much energy off the harmonics (buzz, rattle or noise)");
        }

        beginTest ("With zero correction the shifted output equals the delayed input (Mix cannot comb-filter)");
        {
            YoVoxAudioProcessor processor;
            processor.prepareToPlay (sampleRate, blockSize);
            setFloatParam (processor, Params::amount, 0.0f);

            const auto input = makeHarmonicTone (233.0f, (int) (2.0 * sampleRate));
            const auto output = runThroughProcessor (processor, input);
            const auto latency = (size_t) processor.getLatencySamples();

            float worstError = 0.0f;
            for (size_t i = (size_t) sampleRate; i < output.size(); ++i)
                worstError = juce::jmax (worstError, std::abs (output[i] - input[i - latency]));

            logMessage (juce::String::formatted ("  worst |output - delayed input| = %.2e", worstError));
            expect (worstError < 1.0e-4f, "zero-correction output differs from the delayed input");
        }

        beginTest ("CPU: pitch correction runs far faster than real time (logged for TEST_LOG.md)");
        {
            const auto input = makeHarmonicTone (225.0f, (int) (10.0 * sampleRate));

            auto timeProcessor = [&] (bool pitchOn)
            {
                YoVoxAudioProcessor processor;
                processor.prepareToPlay (sampleRate, blockSize);
                auto* pitchOnParam = dynamic_cast<juce::AudioParameterBool*> (
                    processor.apvts.getParameter (Params::moduleOnParamId (Params::ModuleSlot::Pitch)));
                *pitchOnParam = pitchOn;

                const auto startTicks = juce::Time::getHighResolutionTicks();
                const auto output = runThroughProcessor (processor, input);
                expect (! output.empty());
                return 100.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks) / 10.0;
            };

            auto timeDetectorOnly = [&]
            {
                PitchDetector detector;
                detector.prepare (sampleRate, blockSize);
                const auto startTicks = juce::Time::getHighResolutionTicks();
                for (size_t start = 0; start + (size_t) blockSize <= input.size(); start += (size_t) blockSize)
                {
                    const float* channels[] = { input.data() + start, input.data() + start };
                    detector.processBlock (channels, 2, blockSize, 80.0f, 800.0f);
                }
                return 100.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks) / 10.0;
            };

            const double off = timeProcessor (false);
            const double on = timeProcessor (true);
            const double detectorOnly = timeDetectorOnly();

            logMessage (juce::String::formatted ("  %% of one core in real time, 48 kHz stereo: Pitch off %.2f%%, Pitch on %.2f%% (of which detector %.2f%%, shifter %.2f%%)",
                                                  off, on, detectorOnly, juce::jmax (0.0, on - off - detectorOnly)));
            expect (on < 50.0, "processing is unexpectedly slow");
        }

        const auto renderDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_RENDER_DIR", {});
        if (renderDir.isNotEmpty())
        {
            beginTest ("Render listening files");
            renderListeningFiles (juce::File (renderDir));
            expect (true);
        }
    }
};

static PitchShiftQualityTests pitchShiftQualityTests;

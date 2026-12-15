#include "dsp/PitchDetector.h"

#include <cmath>
#include <vector>

namespace
{
    // Feeds numSamples of a pure sine at freqHz through the detector, in
    // blocks that mimic a real host's block size, and returns the detector's
    // final snapshot once that's all been processed.
    PitchDetector::Snapshot runSine (PitchDetector& detector, double sampleRate, float freqHz,
                                      float voiceRangeMinHz, float voiceRangeMaxHz,
                                      int numSamples, int blockSize = 512)
    {
        std::vector<float> block (static_cast<size_t> (blockSize));
        const float* channelPtrs[1] { block.data() };

        int sampleIndex = 0;
        PitchDetector::Snapshot last;

        while (sampleIndex < numSamples)
        {
            const int thisBlock = juce::jmin (blockSize, numSamples - sampleIndex);

            for (int i = 0; i < thisBlock; ++i)
                block[static_cast<size_t> (i)] = 0.8f * std::sin (juce::MathConstants<float>::twoPi * freqHz
                                                                    * (float) (sampleIndex + i) / (float) sampleRate);

            detector.processBlock (channelPtrs, 1, thisBlock, voiceRangeMinHz, voiceRangeMaxHz);
            last = detector.getSnapshot();
            sampleIndex += thisBlock;
        }

        return last;
    }

    PitchDetector::Snapshot runNoise (PitchDetector& detector, juce::Random& random,
                                       float voiceRangeMinHz, float voiceRangeMaxHz,
                                       int numSamples, int blockSize = 512)
    {
        std::vector<float> block (static_cast<size_t> (blockSize));
        const float* channelPtrs[1] { block.data() };

        int sampleIndex = 0;
        PitchDetector::Snapshot last;

        while (sampleIndex < numSamples)
        {
            const int thisBlock = juce::jmin (blockSize, numSamples - sampleIndex);

            for (int i = 0; i < thisBlock; ++i)
                block[static_cast<size_t> (i)] = random.nextFloat() * 2.0f - 1.0f;

            detector.processBlock (channelPtrs, 1, thisBlock, voiceRangeMinHz, voiceRangeMaxHz);
            last = detector.getSnapshot();
            sampleIndex += thisBlock;
        }

        return last;
    }

    float centsBetween (float detectedHz, float trueHz)
    {
        return 1200.0f * std::log2 (detectedHz / trueHz);
    }
}

// M3 acceptance tests (CLAUDE.md Section 4's M3 row): sines detected within
// +/-5 cents, silence/noise reported UNVOICED with no fabricated pitch, and
// a voiced->unvoiced transition is reflected promptly.
class PitchDetectorTests final : public juce::UnitTest
{
public:
    PitchDetectorTests() : juce::UnitTest ("PitchDetector", "YoVox") {}

    void runTest() override
    {
        constexpr double sampleRate = 48000.0;

        beginTest ("Sine waves across the voice range are detected within +/-5 cents");
        {
            // Enough samples to pass through several YIN hops so the median
            // filter and hysteresis have settled.
            constexpr int numSamples = 48000; // 1 second

            for (float freqHz : { 110.0f, 220.0f, 440.0f, 659.0f })
            {
                PitchDetector detector;
                detector.prepare (sampleRate, 512);

                const auto snapshot = runSine (detector, sampleRate, freqHz, 80.0f, 800.0f, numSamples);

                expect (snapshot.voiced, "expected voiced for a clean " + juce::String (freqHz) + " Hz sine");
                expectWithinAbsoluteError (centsBetween (snapshot.f0Hz, freqHz), 0.0f, 5.0f,
                                            "sine at " + juce::String (freqHz) + " Hz");
            }
        }

        beginTest ("Silence is reported UNVOICED with no fabricated pitch");
        {
            PitchDetector detector;
            detector.prepare (sampleRate, 512);

            std::vector<float> silence (512, 0.0f);
            const float* channelPtrs[1] { silence.data() };

            PitchDetector::Snapshot snapshot;
            for (int block = 0; block < 10; ++block)
            {
                detector.processBlock (channelPtrs, 1, 512, 80.0f, 800.0f);
                snapshot = detector.getSnapshot();
            }

            expect (! snapshot.voiced, "silence must never be reported as voiced");
            expectEquals (snapshot.f0Hz, 0.0f, "silence must not publish a fabricated f0");
        }

        beginTest ("Breath/fricative-like noise is reported UNVOICED with no fabricated pitch");
        {
            PitchDetector detector;
            detector.prepare (sampleRate, 512);

            juce::Random random (42);
            const auto snapshot = runNoise (detector, random, 80.0f, 800.0f, 48000);

            expect (! snapshot.voiced, "noise must never be reported as voiced");
            expectEquals (snapshot.f0Hz, 0.0f, "noise must not publish a fabricated f0");
        }

        beginTest ("Voiced-to-unvoiced transition is reflected promptly");
        {
            PitchDetector detector;
            detector.prepare (sampleRate, 512);

            // First settle on a clean sine...
            auto snapshot = runSine (detector, sampleRate, 220.0f, 80.0f, 800.0f, 24000);
            expect (snapshot.voiced, "expected voiced on the sine portion before the transition");

            // ...then switch to noise and confirm voicing drops within a
            // small number of hops (half a second is generous).
            juce::Random random (7);
            snapshot = runNoise (detector, random, 80.0f, 800.0f, 24000);

            expect (! snapshot.voiced, "expected unvoiced after switching to noise");
            expectEquals (snapshot.f0Hz, 0.0f, "no fabricated pitch after the transition to noise");
        }
    }
};

static PitchDetectorTests pitchDetectorTests;

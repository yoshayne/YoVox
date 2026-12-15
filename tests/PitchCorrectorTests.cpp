#include "dsp/PitchCorrector.h"

#include <cmath>

namespace
{
    float freqForMidi (float midi, float refTuningHz = 440.0f)
    {
        return refTuningHz * std::pow (2.0f, (midi - 69.0f) / 12.0f);
    }
}

// M4 acceptance tests (CLAUDE.md Section 4's M4 row): the quantiser picks the
// nearest allowed note for every scale/key/custom-mask combination, and
// midpoint hysteresis keeps it from flip-flopping (CLAUDE.md Section 6).
class PitchCorrectorTests final : public juce::UnitTest
{
public:
    PitchCorrectorTests() : juce::UnitTest ("PitchCorrector", "YoVox") {}

    void runTest() override
    {
        beginTest ("findNearestAllowedMidiNote respects key and scale");
        {
            std::array<bool, 12> unusedMask {};
            unusedMask.fill (true);

            // Chromatic: every pitch class is allowed, so the nearest is
            // simply the rounded detected note.
            expectEquals (PitchCorrector::findNearestAllowedMidiNote (
                              60.3f, 0, static_cast<int> (Params::Scale::Chromatic), unusedMask),
                          60);

            // C Major (allowed degrees 0,2,4,5,7,9,11): MIDI 61 is C#, which
            // isn't in the scale, so the search must step outward to D (62).
            expectEquals (PitchCorrector::findNearestAllowedMidiNote (
                              61.3f, 0, static_cast<int> (Params::Scale::Major), unusedMask),
                          62);

            // Transposed to D Major (key index 2): the same relative shape
            // now excludes D# (63) instead, landing on E (64) via the same
            // kind of outward search.
            expectEquals (PitchCorrector::findNearestAllowedMidiNote (
                              63.3f, 2, static_cast<int> (Params::Scale::Major), unusedMask),
                          64);
        }

        beginTest ("findNearestAllowedMidiNote picks the closest scale note in every key and scale (below as well as above)");
        {
            std::array<bool, 12> allNotes {};
            allNotes.fill (true);

            // The case Shayne heard after M5: C major, sung 30 cents flat of
            // F# - F is 70 cents away, G is 130 cents away.
            expectEquals (PitchCorrector::findNearestAllowedMidiNote (
                              65.7f, 0, static_cast<int> (Params::Scale::Major), allNotes),
                          65);

            int wrong = 0;
            for (int scale = 0; scale < static_cast<int> (Params::Scale::Custom); ++scale)
            {
                for (int key = 0; key < 12; ++key)
                {
                    for (int step = 0; step <= 720; ++step)
                    {
                        const float midi = 48.0f + (float) step * 0.05f;
                        const int chosen = PitchCorrector::findNearestAllowedMidiNote (midi, key, scale, allNotes);
                        const bool allowed = Params::isPitchClassAllowed (chosen, key, scale, allNotes);

                        bool closerExists = false;
                        for (int other = (int) midi - 12; other <= (int) midi + 12; ++other)
                            if (Params::isPitchClassAllowed (other, key, scale, allNotes)
                                && std::abs (midi - (float) other) < std::abs (midi - (float) chosen) - 1.0e-4f)
                                closerExists = true;

                        if (! allowed || closerExists)
                            ++wrong;
                    }
                }
            }
            expectEquals (wrong, 0, "some pitches were sent to a scale note that isn't the closest one");
        }

        beginTest ("findNearestAllowedMidiNote respects a Custom note mask");
        {
            // Only C (pitch class 0) allowed: MIDI 61 (C#) must step down to
            // the nearest C (60), not forward past it.
            std::array<bool, 12> onlyC {};
            onlyC[0] = true;
            expectEquals (PitchCorrector::findNearestAllowedMidiNote (
                              61.3f, 0, static_cast<int> (Params::Scale::Custom), onlyC),
                          60);

            // C and F# (pitch classes 0 and 6) allowed, detected right at the
            // midpoint (63, D#) between the two - an equidistant tie that the
            // search resolves consistently (sharp side wins ties).
            std::array<bool, 12> cAndFSharp {};
            cAndFSharp[0] = true;
            cAndFSharp[6] = true;
            expectEquals (PitchCorrector::findNearestAllowedMidiNote (
                              63.0f, 0, static_cast<int> (Params::Scale::Custom), cAndFSharp),
                          66);
        }

        beginTest ("Quantiser hysteresis keeps the previous target unless a candidate is clearly closer");
        {
            PitchCorrector corrector;
            corrector.prepare (48000.0);

            std::array<bool, 12> allNotes {};
            allNotes.fill (true);
            corrector.setQuantiserParams (0 /* C */, static_cast<int> (Params::Scale::Major), allNotes,
                                           100.0f /* amount */, 0.0f /* retuneSpeed */, 440.0f);

            // Settle on D (62) - the nearest allowed note to 62.4.
            corrector.setDetectedPitch (freqForMidi (62.4f), true);
            auto afterFirst = corrector.getSnapshot();
            expectWithinAbsoluteError (afterFirst.targetF0Hz, freqForMidi (62.0f), 0.5f,
                                        "first call should settle on D");

            // 62.6 rounds to 63 (not in C Major), so the raw quantiser search
            // would jump to E (64) - but that's farther from 62.6 than the
            // existing D target, so hysteresis should keep D.
            corrector.setDetectedPitch (freqForMidi (62.6f), true);
            auto afterSecond = corrector.getSnapshot();
            expectWithinAbsoluteError (afterSecond.targetF0Hz, freqForMidi (62.0f), 0.5f,
                                        "hysteresis should keep D rather than flip to a farther E");

            // 63.9 is clearly closer to E (64) than to the D target (62), so
            // this time the quantiser should switch.
            corrector.setDetectedPitch (freqForMidi (63.9f), true);
            auto afterThird = corrector.getSnapshot();
            expectWithinAbsoluteError (afterThird.targetF0Hz, freqForMidi (64.0f), 0.5f,
                                        "a clearly closer candidate should win");
        }

        beginTest ("getLatencySamples is constant per mode and High-Quality is not smaller than Low");
        {
            PitchCorrector corrector;
            corrector.prepare (48000.0);

            const int low = corrector.getLatencySamples (Params::LatencyMode::Low);
            const int high = corrector.getLatencySamples (Params::LatencyMode::HighQuality);

            expect (low > 0, "Low latency must be positive");
            expect (high >= low, "High-Quality latency must not be smaller than Low");

            // Calling it again must return exactly the same values (SPEC_DSP.md
            // Section 5: one fixed latency per mode).
            expectEquals (corrector.getLatencySamples (Params::LatencyMode::Low), low);
            expectEquals (corrector.getLatencySamples (Params::LatencyMode::HighQuality), high);
        }
    }
};

static PitchCorrectorTests pitchCorrectorTests;

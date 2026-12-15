#pragma once

#include <array>
#include <atomic>
#include <vector>

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include "../Parameters.h"
#include "DryWetAligner.h"

// Scale quantiser, target-note calculation, retune smoothing, and the
// TD-PSOLA pitch shifter (SPEC_DSP.md Sections 6.2 and 6.3). CLAUDE.md's
// repository layout lists only `PitchCorrector.*` for this area - the PSOLA
// shifter lives here too rather than under a separate file name.
//
// Shifter design (textbook TD-PSOLA, Moulines & Charpentier 1990; see
// docs/DSP_NOTES.md "M4 shifter rewrite"):
//   * Analysis marks are placed one detected period apart on the input
//     timeline and kept in a small ring.
//   * Synthesis marks are placed one *corrected* period apart. Each one
//     takes the analysis mark nearest to it, cuts a complete, symmetric
//     Hann-windowed grain of about two periods around that mark, and
//     overlap-adds it centred on the synthesis mark.
//   * A grain is only placed once all of its input exists (never truncated
//     on one side - the M4 first-pass bug that produced a buzz). If a
//     deadline forces it out early, it is made narrower but stays symmetric.
//   * The output is normalised by the summed window weight, so the level
//     stays even whatever the grain spacing, and it fades naturally to the
//     latency-aligned dry signal where no grains exist (unvoiced audio,
//     module off).
//   * At zero correction the synthesis marks land exactly on the analysis
//     marks, so the wet signal equals the delayed dry signal and the global
//     Mix control cannot comb-filter.
//
// M4 scope: no Flex-Tune/Humanize yet (M5). Runs entirely on the audio
// thread; all buffers are sized once in prepare() for the larger
// (High-Quality) latency mode, so switching latencyMode live never
// reallocates (SPEC_DSP.md Section 7).
class PitchCorrector
{
public:
    PitchCorrector() = default;

    struct Snapshot
    {
        float targetF0Hz = 0.0f;       // frequency of the nearest allowed note
        float centsDeviation = 0.0f;   // detected vs target, signed (SPEC_UI.md 3's "+18 cents")
        float correctionCents = 0.0f;  // actually applied, after amount and retune smoothing
        float correctedF0Hz = 0.0f;    // detected pitch shifted by correctionCents
    };

    void prepare (double sampleRate);

    int getLatencySamples (Params::LatencyMode mode) const noexcept;

    // Called once per block - the quantiser/correction math only needs to
    // run at this rate; per-sample smoothing handles the rest.
    void setQuantiserParams (int keyIndex, int scaleIndex, const std::array<bool, 12>& noteMask,
                              float amountPercent, float retuneSpeedMs, float refTuningHz);

    // Called once per block with the latest PitchDetector result.
    void setDetectedPitch (float f0Hz, bool voiced);

    // One sample at a time, every channel together (SPEC_DSP.md 6.3: "same
    // pitch map applied to both channels" - the analysis/synthesis timing is
    // shared; only the history each channel reads from differs).
    // dryDelayed receives the same latency-aligned pass-through sample this
    // module crossfades against internally, so callers needing that same
    // dry reference (e.g. the global Mix control) don't need a second copy.
    void processSample (const float* inputSample, float* outputSample, float* dryDelayed,
                         int numChannels, Params::LatencyMode mode, bool moduleOn);

    Snapshot getSnapshot() const noexcept;

    // Exposed for unit testing the quantiser in isolation.
    static int findNearestAllowedMidiNote (float detectedMidi, int keyIndex, int scaleIndex,
                                            const std::array<bool, 12>& noteMask);

private:
    static constexpr int maxChannels = 2;
    static constexpr int maxMarks = 128;

    int ringIndex (juce::int64 absolutePosition) const noexcept
    {
        return (int) (((absolutePosition % capacity) + capacity) % capacity);
    }

    // Analysis-mark ring helpers. Index 0 is the oldest stored mark,
    // markCount - 1 the newest.
    double getMark (int index) const noexcept
    {
        return markPositions[(size_t) ((markWriteIndex - markCount + index + maxMarks) % maxMarks)];
    }

    void pushMark (double position) noexcept;
    void clearMarks() noexcept;

    // Places as many pending synthesis grains as are ready at time `now`.
    void runSynthesis (juce::int64 now, int currentLatency, int activeChannels, float ratio);

    double sampleRate = 48000.0;
    int maxPeriodSamples = 800;
    int maxGrainHalfWidth = 1600;
    int lowLatencySamples = 1000;
    int highLatencySamples = 2000;
    int capacity = 4096;

    // Holds the latency-aligned input history: both the grain source for
    // PSOLA and the dry tap handed back through processSample's dryDelayed
    // parameter read from the exact same samples.
    DryWetAligner inputHistory;
    std::array<std::vector<float>, maxChannels> olaAccumulator;
    std::vector<float> weightAccumulator; // summed window weight, shared by all channels
    juce::int64 totalSamplesWritten = 0;

    // Quantiser params, cached from setQuantiserParams().
    int keyIndex = 0;
    int scaleIndex = 0;
    std::array<bool, 12> noteMask {};
    float amountPercent = 100.0f;
    float refTuningHz = 440.0f;
    float lastRetuneSpeedMs = -1.0f; // forces the smoother's ramp time to be set on the first call

    bool hasLastTarget = false;
    int lastTargetMidi = 69;

    // Analysis (input-driven) marking.
    float analysisPhase = 0.0f;
    float analysisPeriod = 800.0f; // current detected period, in samples
    // Fractional sample positions: a voice's period is almost never a
    // whole number of samples, and snapping grains to whole samples jitters
    // the high harmonics (measured in PitchShiftQualityTests).
    std::array<double, maxMarks> markPositions {};
    int markWriteIndex = 0;
    int markCount = 0;

    // Synthesis (output-driven) marking, on the same absolute timeline.
    bool synthesisActive = false;
    double nextSynthesisPosition = 0.0;

    float detectedF0Hz = 0.0f;
    bool detectedVoiced = false;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> correctionCentsSmoother;

    std::atomic<float> publishedTargetF0Hz { 0.0f };
    std::atomic<float> publishedCentsDeviation { 0.0f };
    std::atomic<float> publishedCorrectionCents { 0.0f };
    std::atomic<float> publishedCorrectedF0Hz { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchCorrector)
};

#pragma once

#include <array>
#include <atomic>
#include <vector>

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include "../Parameters.h"
#include "AnalysisFilter.h"
#include "DryWetAligner.h"

// Scale quantiser, target-note calculation, retune smoothing, and the
// TD-PSOLA pitch shifter (SPEC_DSP.md Sections 6.2 and 6.3). CLAUDE.md's
// repository layout lists only `PitchCorrector.*` for this area - the PSOLA
// shifter lives here too rather than under a separate file name.
//
// Shifter design (textbook TD-PSOLA, Moulines & Charpentier 1990; see
// docs/DSP_NOTES.md "M4 shifter rewrite"):
//   * Analysis marks are placed one *local* period apart on the input
//     timeline and kept in a small ring. At every mark the period of the
//     cycle that just ended is measured directly (normalised
//     cross-correlation, searched near the YIN estimate), so the shifter
//     follows the voice cycle by cycle instead of lagging tens of
//     milliseconds behind like the block-rate detector. YIN still decides
//     voicing and which note to aim for.
//   * Each mark stores its own retune-smoothed correction, so a grain is
//     shifted by exactly the correction measured for the cycle it came
//     from. At Retune 0 ms the synthesis period is the target note's period
//     whatever the input does: the flat, robotic hard-tune sound.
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

    // One live pitch reading for the Studio note view, published every
    // ~5 ms through a lock-free single-producer/single-consumer FIFO.
    // Pitches are fractional MIDI notes; detectedMidi < 0 means no pitch.
    struct PitchFrame
    {
        float detectedMidi = -1.0f;   // what the singer sang (per-cycle measurement)
        float correctedMidi = -1.0f;  // what YoVox outputs
        int targetMidi = -1;          // the note being aimed for
        bool voiced = false;
    };

    void prepare (double sampleRate);

    int getLatencySamples (Params::LatencyMode mode) const noexcept;

    // Called once per block - the quantiser/correction math only needs to
    // run at this rate; per-sample smoothing handles the rest.
    void setQuantiserParams (int keyIndex, int scaleIndex, const std::array<bool, 12>& noteMask,
                              float amountPercent, float retuneSpeedMs, float refTuningHz);

    // Called once per block. Flex-Tune keeps that share of the fast pitch
    // movement (vibrato, scoops) while the note centre is still tuned;
    // Humanize lengthens the retune time the longer a note is held
    // (SPEC_DSP.md 6.2). The voice range bounds the per-cycle tracker.
    void setExpressionParams (float flexTunePercent, float humanizePercent, float voiceMinHz, float voiceMaxHz);

    // Message thread (single consumer). Returns the number of frames copied.
    int popFrames (PitchFrame* destination, int maxFrames);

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

    // Retune knob mapping: the one-pole time constant is the knob value
    // divided by this, so the knob reads roughly as the time a correction
    // takes to complete. Larger = heavier/faster correction at any setting.
    static constexpr double retuneTimeConstantDivisor = 5.0;
    static constexpr int maxMarks = 128;

    int ringIndex (juce::int64 absolutePosition) const noexcept
    {
        return (int) (((absolutePosition % capacity) + capacity) % capacity);
    }

    struct Mark
    {
        double position = 0.0;        // fractional sample position on the input timeline
        double period = 0.0;          // local period measured here = spacing to the next mark
        float correctionCents = 0.0f; // retune-smoothed correction for this cycle
        bool finalised = false;       // period/correction measured around this mark (one cycle later)
    };

    // Analysis-mark ring helpers. Index 0 is the oldest stored mark,
    // markCount - 1 the newest.
    const Mark& getMark (int index) const noexcept
    {
        return marks[(size_t) ((markWriteIndex - markCount + index + maxMarks) % maxMarks)];
    }

    // Called when the next mark is due: measures the cycle that just ended,
    // which is centred on the newest mark, finalises that mark with it, and
    // adds the next (provisional) mark one measured period later.
    void advanceMarks (juce::int64 now, int activeChannels);
    void clearMarks() noexcept;

    // Period of the cycle that just ended at `now`, measured directly from
    // the input near coarsePeriod (the YIN estimate). Returns coarsePeriod
    // (and drops the lock) if the best normalised correlation is below
    // minimumScore.
    double measureLocalPeriod (juce::int64 now, int activeChannels, double coarsePeriod, double minimumScore);

    // Quantiser with midpoint hysteresis; updates lastTargetMidi.
    void chooseTargetNote (float detectedMidi);

    // Places as many pending synthesis grains as are ready at time `now`.
    void runSynthesis (juce::int64 now, int currentLatency, int activeChannels);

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

    // Mono, low-passed copy of the input that the per-cycle tracker
    // measures (breath noise removed; see AnalysisFilter). Grains are still
    // cut from inputHistory, the full-bandwidth audio.
    DryWetAligner analysisHistory;
    AnalysisFilter analysisFilter;
    std::array<std::vector<float>, maxChannels> olaAccumulator;
    std::vector<float> weightAccumulator; // summed window weight, shared by all channels
    juce::int64 totalSamplesWritten = 0;

    // Quantiser params, cached from setQuantiserParams().
    int keyIndex = 0;
    int scaleIndex = 0;
    std::array<bool, 12> noteMask {};
    float amountPercent = 100.0f;
    float refTuningHz = 440.0f;
    float retuneSpeedMs = Params::retuneSpeedDefaultMs;
    float flexTunePercent = 0.0f;
    float humanizePercent = 0.0f;
    float voiceMinHz = 60.0f;
    float voiceMaxHz = 1200.0f;

    // Flex-Tune / Humanize state, per cycle: the deviation from the target
    // split into a slow part (the note centre, ~2.5 Hz two-pole low-pass)
    // and the fast remainder (vibrato, scoops); time held on this note.
    bool expressionStateValid = false;
    int expressionTargetMidi = -1;
    double slowDeviationStage1 = 0.0;
    double slowDeviationStage2 = 0.0;
    double sustainedSamples = 0.0;

    // Live pitch frames for the UI.
    static constexpr int frameFifoSize = 1024;
    juce::AbstractFifo frameFifo { frameFifoSize };
    std::array<PitchFrame, frameFifoSize> frameBuffer {};
    int samplesUntilNextFrame = 0;
    int framePeriodSamples = 240;
    float lastFrameDetectedMidi = -1.0f;
    float lastFrameCorrectionCents = 0.0f;
    void pushFrame (bool voiced) noexcept;

    bool hasLastTarget = false;
    int lastTargetMidi = 69;

    // Analysis (input-driven) marking. Positions are fractional: a voice's
    // period is almost never a whole number of samples, and snapping grains
    // to whole samples jitters the high harmonics (PitchShiftQualityTests).
    std::array<Mark, maxMarks> marks {};
    int markWriteIndex = 0;
    int markCount = 0;
    double nextMarkPosition = 0.0;
    double lastLocalPeriod = 0.0;      // 0 = no reliable local measurement yet
    double trackerLevel = 0.0;         // recent mean-square level, slowly decaying
    float lastSmoothedCents = 0.0f;    // carried across gaps so notes glide at slow Retune
    std::vector<float> monoScratch;    // preallocated workspace for measureLocalPeriod
    std::vector<double> lagScores;

    // Synthesis (output-driven) marking, on the same absolute timeline.
    bool synthesisActive = false;
    double nextSynthesisPosition = 0.0;

    float detectedF0Hz = 0.0f;
    bool detectedVoiced = false;

    std::atomic<float> publishedTargetF0Hz { 0.0f };
    std::atomic<float> publishedCentsDeviation { 0.0f };
    std::atomic<float> publishedCorrectionCents { 0.0f };
    std::atomic<float> publishedCorrectedF0Hz { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchCorrector)
};

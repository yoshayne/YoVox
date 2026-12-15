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
// M4 scope: no Flex-Tune/Humanize yet (M5), no formant preservation beyond
// what TD-PSOLA gives for free at correction-sized shifts (SPEC_DSP.md 6.3).
// Runs entirely on the audio thread; all buffers are sized once in
// prepare() for the larger (High-Quality) latency mode, so switching
// latencyMode live never reallocates (SPEC_DSP.md Section 7).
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

    int ringIndex (juce::int64 absolutePosition) const noexcept
    {
        return (int) (((absolutePosition % capacity) + capacity) % capacity);
    }

    double sampleRate = 48000.0;
    int maxPeriodSamples = 800;
    int lowLatencySamples = 1000;
    int highLatencySamples = 2000;
    int capacity = 4096;

    // Holds the latency-aligned input history: both the grain source for
    // PSOLA and the dry tap handed back through processSample's dryDelayed
    // parameter read from the exact same samples.
    DryWetAligner inputHistory;
    std::array<std::vector<float>, maxChannels> olaAccumulator;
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
    juce::int64 lastAnalysisMarkPosition = -1;
    int lastAnalysisMarkPeriod = 800;

    // Synthesis (output-driven) marking.
    float synthesisPhase = 0.0f;

    float detectedF0Hz = 0.0f;
    bool detectedVoiced = false;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> correctionCentsSmoother;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> voicedGainSmoother;

    std::atomic<float> publishedTargetF0Hz { 0.0f };
    std::atomic<float> publishedCentsDeviation { 0.0f };
    std::atomic<float> publishedCorrectionCents { 0.0f };
    std::atomic<float> publishedCorrectedF0Hz { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchCorrector)
};

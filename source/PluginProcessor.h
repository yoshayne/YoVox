#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Parameters.h"
#include "dsp/PitchDetector.h"
#include "dsp/PitchCorrector.h"
#include "dsp/ToneEQ.h"
#include "dsp/Compressor.h"
#include "dsp/DeEsser.h"
#include "dsp/AnalyzerFifo.h"

// Signal chain so far (CLAUDE.md Section 1):
//   Input Trim -> PITCH -> TONE (EQ) -> COMP -> DE-ESS -> global Mix -> Output Gain
// SATURATE, SPACE and the safety limiter arrive in M7. Only the pitch engine
// adds latency; EQ, compressor and de-esser add none, so the reported
// latency is unchanged by M6 (SPEC_DSP.md Section 5).
class YoVoxAudioProcessor final : public juce::AudioProcessor
{
public:
    YoVoxAudioProcessor();
    ~YoVoxAudioProcessor() override = default;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock; // we only ever run as a float processor
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    // Hardcoded rather than JucePlugin_Name: that macro only exists in the
    // plugin-wrapper targets (juce_add_plugin), not in the YoVoxTests console
    // app that also compiles this file against the same JUCE modules.
    const juce::String getName() const override { return "YoVox"; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    //==============================================================================
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // uiMode (Quick/Studio): presentation state only, not an APVTS parameter
    // (see Parameters.h's uiModeProperty comment and SPEC_DSP.md 1.1). It's a
    // plain property on apvts.state, so getStateInformation/setStateInformation
    // already save and restore it as part of the same ValueTree - no extra
    // code needed there. Always read/write through apvts.state directly
    // (never cache the ValueTree elsewhere) so this keeps working correctly
    // across setStateInformation's apvts.replaceState() call.
    bool isStudioMode() const { return (bool) apvts.state.getProperty (Params::uiModeProperty, Params::defaultIsStudioMode); }
    void setStudioMode (bool studioMode) { apvts.state.setProperty (Params::uiModeProperty, studioMode, nullptr); }

    // M3: read-only access to the pitch detector's latest published frame,
    // for the UI (LivePitchDisplay) to poll on a timer. The detector itself
    // runs only on the audio thread; this just forwards its lock-free
    // snapshot (SPEC_DSP.md Section 7).
    PitchDetector::Snapshot getPitchSnapshot() const { return pitchDetector.getSnapshot(); }

    // M4: read-only access to the corrector's latest published frame, for
    // the UI's target/correction readouts (same lock-free pattern as
    // getPitchSnapshot() above).
    PitchCorrector::Snapshot getPitchCorrectorSnapshot() const { return pitchCorrector.getSnapshot(); }

    // Message thread only (single consumer): drains the engine's live pitch
    // frames for the Studio note view. Lock-free; never blocks audio.
    int popPitchFrames (PitchCorrector::PitchFrame* destination, int maxFrames) { return pitchCorrector.popFrames (destination, maxFrames); }

    // M6: lock-free UI data from the Tone/Comp/De-Ess stages.
    float getCompGainReductionDb() const noexcept { return compressor.getGainReductionDb(); }
    float getCompInputLevelDb() const noexcept { return compressor.getInputLevelDb(); }
    float getDeEssReductionDb() const noexcept { return deEsser.getReductionDb(); }
    float getDeEssDetectorLevelDb() const noexcept { return deEsser.getDetectorLevelDb(); }

    // Spectrum feeds (message thread pops; audio thread pushes). The EQ feed
    // carries the signal before or after the EQ (eqAnalyzerSource 0 = Pre,
    // 1 = Post); the de-ess feed carries the de-esser's input.
    AnalyzerFifo& getEqAnalyzerFifo() noexcept { return eqAnalyzerFifo; }
    AnalyzerFifo& getDeEssAnalyzerFifo() noexcept { return deEssAnalyzerFifo; }
    void setEqAnalyzerPostEq (bool post) noexcept { eqAnalyzerPost.store (post, std::memory_order_relaxed); }

    double getCurrentSampleRate() const noexcept { return currentSampleRate.load (std::memory_order_relaxed); }

    // The EQ settings the parameters describe (no macros yet), for the
    // Studio graph's curve: the same values the engine uses (SPEC_DSP.md 6.4).
    ToneEQ::Settings readToneSettings() const noexcept;

    juce::AudioProcessorValueTreeState apvts;

private:
    void updateModuleSettings() noexcept;
    // Cached raw parameter pointers (SPEC_DSP.md Section 7: read APVTS
    // parameters through cached std::atomic<float>* pointers, never by name,
    // inside processBlock).
    std::atomic<float>* inTrimDbParam  = nullptr;
    std::atomic<float>* outGainDbParam = nullptr;
    std::atomic<float>* bypassParam    = nullptr;
    std::atomic<float>* mixParam       = nullptr;
    std::atomic<float>* latencyModeParam = nullptr;
    std::atomic<float>* pitchOnParam   = nullptr;
    std::atomic<float>* voiceRangeParam = nullptr;
    std::atomic<float>* refTuningParam = nullptr;
    std::atomic<float>* keyParam       = nullptr;
    std::atomic<float>* scaleParam     = nullptr;
    std::atomic<float>* retuneSpeedParam = nullptr;
    std::atomic<float>* amountParam    = nullptr;
    std::atomic<float>* flexTuneParam  = nullptr;
    std::atomic<float>* humanizeParam  = nullptr;
    std::array<std::atomic<float>*, Params::numNoteMaskSlots> noteMaskParams {};

    std::atomic<float>* toneOnParam = nullptr;
    std::atomic<float>* compOnParam = nullptr;
    std::atomic<float>* deEssOnParam = nullptr;

    std::atomic<float>* eqHpOnParam = nullptr;
    std::atomic<float>* eqHpFreqParam = nullptr;
    std::atomic<float>* eqHpSlopeParam = nullptr;
    std::atomic<float>* eqLpOnParam = nullptr;
    std::atomic<float>* eqLpFreqParam = nullptr;
    std::atomic<float>* eqLpSlopeParam = nullptr;

    struct EqBandParams
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* type = nullptr;
        std::atomic<float>* freq = nullptr;
        std::atomic<float>* gain = nullptr;
        std::atomic<float>* q = nullptr;
    };
    std::array<EqBandParams, Params::numEqBands> eqBandParams {};

    std::atomic<float>* compThreshParam = nullptr;
    std::atomic<float>* compRatioParam = nullptr;
    std::atomic<float>* compAttackParam = nullptr;
    std::atomic<float>* compReleaseParam = nullptr;
    std::atomic<float>* compAutoReleaseParam = nullptr;
    std::atomic<float>* compKneeParam = nullptr;
    std::atomic<float>* compMakeupParam = nullptr;
    std::atomic<float>* compMixParam = nullptr;
    std::atomic<float>* scHpfParam = nullptr;
    std::atomic<float>* compIntensityParam = nullptr;

    std::atomic<float>* dsThreshParam = nullptr;
    std::atomic<float>* dsFreqParam = nullptr;
    std::atomic<float>* dsRangeParam = nullptr;
    std::atomic<float>* dsModeParam = nullptr;
    std::atomic<float>* deEssIntensityParam = nullptr;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inTrimGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> outGainGain;

    PitchDetector pitchDetector;
    PitchCorrector pitchCorrector;
    ToneEQ toneEq;
    Compressor compressor;
    DeEsser deEsser;

    // The pitch stage runs per sample; the stages after it run on chunks of
    // up to chunkSize samples, so any host block size works with these
    // preallocated buffers (SPEC_DSP.md Section 7).
    static constexpr int chunkSize = 256;
    juce::AudioBuffer<float> dryScratch { 2, chunkSize };
    std::array<float, chunkSize> analyzerScratch {};

    AnalyzerFifo eqAnalyzerFifo;
    AnalyzerFifo deEssAnalyzerFifo;
    std::atomic<bool> eqAnalyzerPost { true };
    std::atomic<double> currentSampleRate { 48000.0 };

    // Tracks the last latencyMode we reported to the host, so a live change
    // (automation) only calls setLatencySamples() - and triggers the host's
    // latency-change notification - when the mode actually changes, never
    // every block (CLAUDE.md ground rule 3).
    int lastReportedLatencyModeIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YoVoxAudioProcessor)
};

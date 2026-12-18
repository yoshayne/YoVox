#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Parameters.h"
#include "dsp/AutoLevel.h"
#include "dsp/VocalCleanup.h"
#include "dsp/PitchDetector.h"
#include "dsp/PitchCorrector.h"
#include "dsp/ToneEQ.h"
#include "dsp/Compressor.h"
#include "dsp/DeEsser.h"
#include "dsp/Saturator.h"
#include "dsp/Exciter.h"
#include "dsp/Width.h"
#include "dsp/FxModule.h"
#include "dsp/Space.h"
#include "dsp/Limiter.h"
#include "dsp/FixedDelay.h"
#include "dsp/MacroEngine.h"
#include "dsp/AnalyzerFifo.h"
#include "PresetManager.h"

// The v1 signal chain as of M8 (CLAUDE.md Section 1):
//   Input Trim -> CLEANUP -> PITCH -> TONE (EQ) -> COMP -> DE-ESS -> SATURATE
//   -> SPACE -> global Mix -> Output Gain -> Safety Limiter -> meters
// (WIDTH joins in M9.) Cleanup has no latency. The Mix control's dry
// signal is taken after Cleanup, so turning Mix down never brings back the
// noise, thumps or breaths Cleanup removed.
//
// Constant latency (CLAUDE.md ground rule 3, SPEC_DSP.md Section 5): the
// reported latency is pitch engine + saturation oversampling + limiter
// lookahead, fixed per latency mode. Saturation and the limiter always
// delay the audio by their share, on or off; the dry signal for Mix is
// delayed to match.
//
// The three Easy macros and the two intensity macros are applied here as
// non-destructive offsets on top of the user's own values (ground rule 2,
// SPEC_DSP.md Sections 2-4); the parameters themselves are never changed.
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

    // Reverb and delay ring on after the input stops (longest decay plus the
    // longest synced delay with feedback is well under this).
    double getTailLengthSeconds() const override { return 12.0; }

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

    // M8: lock-free UI data from Cleanup.
    float getCleanupLevelDb() const noexcept { return cleanup.getInputLevelDb(); }
    // Auto Level (after M12c): the gain it adds right now, and the singing level it hears.
    float getAutoLevelGainDb() const noexcept { return autoLevel.getGainDb(); }
    float getAutoLevelVoiceDb() const noexcept { return autoLevel.getVoiceLevelDb(); }
    // Comp Auto Makeup (after M12c): the makeup it adds right now.
    float getCompAutoMakeupDb() const noexcept { return compAutoMakeupDbPublished.load (std::memory_order_relaxed); }
    float getGateReductionDb() const noexcept { return cleanup.getGateReductionDb(); }
    float getGateThresholdInUseDb() const noexcept { return cleanup.getGateThresholdInUseDb(); }
    bool isGateOpen() const noexcept { return cleanup.isGateOpen(); }
    float getPlosiveReductionDb() const noexcept { return cleanup.getPlosiveReductionDb(); }
    float getBreathReductionDb() const noexcept { return cleanup.getBreathReductionDb(); }
    float getBreathLimitDb() const noexcept { return cleanup.getBreathLimitDb(); }

    // Width (M9): left/right correlation of the Width output (+1 = mono).
    float getWidthCorrelation() const noexcept { return width.getCorrelation(); }
    // M10: a Tone band's live dynamic gain change in dB (0 when static).
    float getEqDynamicGainDb (int band) const noexcept { return toneEq.getDynamicGainDb (band); }

    // M8: the compressor settings the engine is really using after the
    // Easy macro and Quick Compression intensity (for the Quick note and
    // Studio's "effective" readouts; ground rule 6: from the engine).
    float getCompEffectiveThresholdDb() const noexcept { return compEffectiveThresholdDb.load (std::memory_order_relaxed); }
    float getCompEffectiveRatio() const noexcept { return compEffectiveRatio.load (std::memory_order_relaxed); }

    // M7: lock-free UI data from Space, the limiter and the main meters.
    float getReverbDuckDb() const noexcept { return space.getReverbDuckDb(); }
    float getDelayDuckDb() const noexcept { return space.getDelayDuckDb(); }
    float getVocalPresence() const noexcept { return space.getPresence(); }
    float getLimiterReductionDb() const noexcept { return limiter.getGainReductionDb(); }
    float getInputPeakDb() const noexcept { return inputPeakDb.load (std::memory_order_relaxed); }
    float getOutputPeakDb() const noexcept { return outputPeakDb.load (std::memory_order_relaxed); }
    int getSaturatorLatencySamples() const noexcept { return saturator.getLatencySamples(); }
    double getHostBpm() const noexcept { return hostBpm.load (std::memory_order_relaxed); }

    // The delay time the engine uses: dlyTime in ms, or the synced note at
    // the host tempo (SPEC_DSP.md 1.7).
    float resolveDelayTimeMs() const noexcept;

    // Spectrum feeds (message thread pops; audio thread pushes). The EQ feed
    // carries the signal before or after the EQ (eqAnalyzerSource 0 = Pre,
    // 1 = Post); the de-ess feed carries the de-esser's input.
    AnalyzerFifo& getEqAnalyzerFifo() noexcept { return eqAnalyzerFifo; }
    AnalyzerFifo& getDeEssAnalyzerFifo() noexcept { return deEssAnalyzerFifo; }
    // M12b: the Quick orb's circular spectrum - the voice after Cleanup and
    // Pitch (before Tone), its own feed so it never competes with the EQ
    // graph's reader. Off (free) unless the orb is on screen.
    AnalyzerFifo& getOrbAnalyzerFifo() noexcept { return orbAnalyzerFifo; }
    void setEqAnalyzerPostEq (bool post) noexcept { eqAnalyzerPost.store (post, std::memory_order_relaxed); }

    double getCurrentSampleRate() const noexcept { return currentSampleRate.load (std::memory_order_relaxed); }

    // The EQ settings the parameters describe - the user's own values, with
    // no macro offsets - for the Studio graph's curve (CLAUDE.md ground
    // rule 2: Studio always shows the user's values).
    ToneEQ::Settings readToneSettings() const noexcept;
    VocalCleanup::Settings readCleanupSettings() const noexcept;

    // M12b "knobs follow the macros": the offsets the engine is applying
    // right now, and the EQ settings it really uses (the user's values plus
    // the Clean/Hype presence and air offsets). The UI turns user values
    // into displayed values with MacroEngine::apply and these offsets.
    MacroEngine::Offsets getMacroOffsets() const noexcept { return currentOffsets(); }
    ToneEQ::Settings readEffectiveToneSettings() const noexcept { return applyMacrosToTone (readToneSettings(), currentOffsets()); }
    static ToneEQ::Settings applyMacrosToTone (ToneEQ::Settings tone, const MacroEngine::Offsets& offsets) noexcept;

    // The total latency reported for a latency mode (pitch engine +
    // oversampling + limiter lookahead). Valid after prepareToPlay.
    int getTotalLatencySamples (Params::LatencyMode mode) const noexcept;

    // Test hook for the macro-neutral test (CLAUDE.md Section 6): with this
    // off, the engine ignores all five macros. Never used by the plugin.
    void setMacrosEnabledForTesting (bool enabled) noexcept { macrosEnabled.store (enabled, std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState apvts;

    // M12c: factory and user presets, favourites, A/B and Undo/Redo
    // (message thread only; never touches the audio thread).
    PresetManager& getPresetManager() noexcept { return presetManager; }

private:
    PresetManager presetManager { *this, apvts };

    void processSegment (float* const* channels, int numChannels, int numSamples);
    void updateModuleSettings (const MacroEngine::Offsets& offsets) noexcept;
    MacroEngine::Offsets currentOffsets() const noexcept;
    void readHostTempo() noexcept;

    // Cached raw parameter pointers (SPEC_DSP.md Section 7: read APVTS
    // parameters through cached std::atomic<float>* pointers, never by name,
    // inside processBlock).
    std::atomic<float>* inTrimDbParam  = nullptr;
    std::atomic<float>* autoLevelParam = nullptr;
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

    std::atomic<float>* cleanupOnParam = nullptr;
    std::atomic<float>* gateThreshParam = nullptr;
    std::atomic<float>* gateRangeParam = nullptr;
    std::atomic<float>* gateReleaseParam = nullptr;
    std::atomic<float>* plosiveAmountParam = nullptr;
    std::atomic<float>* plosiveFreqParam = nullptr;
    std::atomic<float>* breathAmountParam = nullptr;
    std::atomic<float>* breathSensitivityParam = nullptr;

    std::atomic<float>* toneOnParam = nullptr;
    std::atomic<float>* compOnParam = nullptr;
    std::atomic<float>* deEssOnParam = nullptr;
    std::atomic<float>* saturateOnParam = nullptr;
    std::atomic<float>* spaceOnParam = nullptr;
    std::atomic<float>* widthOnParam = nullptr;
    std::atomic<float>* dblAmountParam = nullptr;
    std::atomic<float>* dblDetuneParam = nullptr;
    std::atomic<float>* dblDelayParam = nullptr;
    std::atomic<float>* stereoSpreadParam = nullptr;

    std::atomic<float>* macroCleanHypeParam = nullptr;
    std::atomic<float>* macroNaturalHardTuneParam = nullptr;
    std::atomic<float>* macroDryWetSpaceParam = nullptr;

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
        std::atomic<float>* dyn = nullptr;        // M10
        std::atomic<float>* dynThresh = nullptr;
        std::atomic<float>* dynRange = nullptr;
        std::atomic<float>* dynAttack = nullptr;
        std::atomic<float>* dynRelease = nullptr;
    };
    std::array<EqBandParams, Params::numEqBands> eqBandParams {};

    std::atomic<float>* compThreshParam = nullptr;
    std::atomic<float>* compRatioParam = nullptr;
    std::atomic<float>* compAttackParam = nullptr;
    std::atomic<float>* compReleaseParam = nullptr;
    std::atomic<float>* compAutoReleaseParam = nullptr;
    std::atomic<float>* compKneeParam = nullptr;
    std::atomic<float>* compMakeupParam = nullptr;
    std::atomic<float>* compAutoMakeupParam = nullptr;
    std::atomic<float>* compMixParam = nullptr;
    std::atomic<float>* scHpfParam = nullptr;
    std::atomic<float>* compStyleParam = nullptr;
    std::atomic<float>* compIntensityParam = nullptr;

    std::atomic<float>* dsThreshParam = nullptr;
    std::atomic<float>* dsFreqParam = nullptr;
    std::atomic<float>* dsRangeParam = nullptr;
    std::atomic<float>* dsModeParam = nullptr;
    std::atomic<float>* deEssIntensityParam = nullptr;

    std::atomic<float>* satDriveParam = nullptr;
    std::atomic<float>* satTypeParam = nullptr;
    std::atomic<float>* satToneParam = nullptr;
    std::atomic<float>* satMixParam = nullptr;
    std::atomic<float>* satExciteParam = nullptr;

    std::atomic<float>* revSizeParam = nullptr;
    std::atomic<float>* revDecayParam = nullptr;
    std::atomic<float>* revPreDelayParam = nullptr;
    std::atomic<float>* revDampParam = nullptr;
    std::atomic<float>* revTypeParam = nullptr;
    std::atomic<float>* fxOnParam = nullptr;
    std::atomic<float>* fxTypeParam = nullptr;
    std::atomic<float>* fxAmountParam = nullptr;
    std::atomic<float>* fxSpeedParam = nullptr;
    std::atomic<float>* fxToneParam = nullptr;
    std::atomic<float>* fxMixParam = nullptr;
    std::atomic<float>* revMixParam = nullptr;
    std::atomic<float>* dlyTimeParam = nullptr;
    std::atomic<float>* dlySyncParam = nullptr;
    std::atomic<float>* dlyNoteParam = nullptr;
    std::atomic<float>* dlyFeedbackParam = nullptr;
    std::atomic<float>* dlyFilterParam = nullptr;
    std::atomic<float>* dlyMixParam = nullptr;
    std::atomic<float>* dlyPingPongParam = nullptr;
    std::atomic<float>* revDuckParam = nullptr;
    std::atomic<float>* dlyDuckParam = nullptr;
    std::atomic<float>* duckReleaseParam = nullptr;
    std::atomic<float>* limiterOnParam = nullptr;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inTrimGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> outGainGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassMix; // 1 = bypassed

    AutoLevel autoLevel;
    float compAutoMakeupDbInUse = 0.0f;                  // audio thread
    std::atomic<float> compAutoMakeupDbPublished { 0.0f }; // for the UI
    VocalCleanup cleanup;
    PitchDetector pitchDetector;
    PitchCorrector pitchCorrector;
    ToneEQ toneEq;
    Compressor compressor;
    DeEsser deEsser;
    Saturator saturator;
    Width width;      // M9: after Saturate, before Space; zero latency
    FxModule fx;      // M11: after Width, before Space; zero latency
    Exciter exciter;  // part of the Saturate stage; same latency as the saturator
    Space space;
    Limiter limiter;

    // The Mix control's dry copy comes out of the pitch stage aligned to
    // the pitch latency; this adds the saturation oversampling latency so
    // it still lines up with the processed signal at the Mix point.
    FixedDelay mixDryDelay;

    // The raw (untrimmed) input, kept so the global Bypass can output it
    // delayed by exactly the reported latency (bypass never shifts timing).
    static constexpr int maxSegmentSize = 65536;
    std::array<std::vector<float>, 2> inputHistory;
    int inputHistorySize = 1;
    int inputHistoryWritePos = 0;

    // The pitch stage runs per sample; the stages after it run on chunks of
    // up to chunkSize samples, so any host block size works with these
    // preallocated buffers (SPEC_DSP.md Section 7).
    static constexpr int chunkSize = 256;
    juce::AudioBuffer<float> dryScratch { 2, chunkSize };
    juce::AudioBuffer<float> preSaturateScratch { 2, chunkSize }; // the Exciter reads the signal going into Saturate
    std::array<float, chunkSize> analyzerScratch {};

    AnalyzerFifo eqAnalyzerFifo;
    AnalyzerFifo deEssAnalyzerFifo;
    AnalyzerFifo orbAnalyzerFifo;
    std::atomic<bool> eqAnalyzerPost { true };
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<double> hostBpm { Params::defaultBpm };
    std::atomic<bool> macrosEnabled { true };
    std::atomic<float> inputPeakDb { -100.0f }, outputPeakDb { -100.0f };
    std::atomic<float> compEffectiveThresholdDb { Params::compThreshDefaultDb };
    std::atomic<float> compEffectiveRatio { Params::compRatioDefault };

    // Tracks the last latencyMode we reported to the host, so a live change
    // (automation) only calls setLatencySamples() - and triggers the host's
    // latency-change notification - when the mode actually changes, never
    // every block (CLAUDE.md ground rule 3).
    int lastReportedLatencyModeIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YoVoxAudioProcessor)
};

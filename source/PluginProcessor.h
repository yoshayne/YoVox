#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Parameters.h"
#include "dsp/PitchDetector.h"
#include "dsp/PitchCorrector.h"

// M1 scope: audio pass-through with input trim, output gain, and a plugin
// bypass. Later milestones add the signal chain described in CLAUDE.md
// Section 1 (PITCH -> TONE -> COMP -> DE-ESS -> SATURATE -> SPACE) between
// the input trim and output gain stages, plus constant-latency reporting
// once a module actually adds latency (SPEC_DSP.md Section 5).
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

    juce::AudioProcessorValueTreeState apvts;

private:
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

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inTrimGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> outGainGain;

    PitchDetector pitchDetector;
    PitchCorrector pitchCorrector;

    // Tracks the last latencyMode we reported to the host, so a live change
    // (automation) only calls setLatencySamples() - and triggers the host's
    // latency-change notification - when the mode actually changes, never
    // every block (CLAUDE.md ground rule 3).
    int lastReportedLatencyModeIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YoVoxAudioProcessor)
};

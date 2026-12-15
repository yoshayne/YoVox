#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

YoVoxAudioProcessor::YoVoxAudioProcessor()
    : AudioProcessor (BusesProperties()
                           .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", Params::createParameterLayout())
{
    inTrimDbParam     = apvts.getRawParameterValue (Params::inTrim);
    outGainDbParam    = apvts.getRawParameterValue (Params::outGain);
    bypassParam       = apvts.getRawParameterValue (Params::bypass);
    mixParam          = apvts.getRawParameterValue (Params::mix);
    latencyModeParam  = apvts.getRawParameterValue (Params::latencyMode);
    pitchOnParam      = apvts.getRawParameterValue (Params::moduleOnParamId (Params::ModuleSlot::Pitch));
    voiceRangeParam   = apvts.getRawParameterValue (Params::voiceRange);
    refTuningParam    = apvts.getRawParameterValue (Params::refTuning);
    keyParam          = apvts.getRawParameterValue (Params::key);
    scaleParam        = apvts.getRawParameterValue (Params::scale);
    retuneSpeedParam  = apvts.getRawParameterValue (Params::retuneSpeed);
    amountParam       = apvts.getRawParameterValue (Params::amount);
    flexTuneParam     = apvts.getRawParameterValue (Params::flexTune);
    humanizeParam     = apvts.getRawParameterValue (Params::humanize);

    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
        noteMaskParams[(size_t) i] = apvts.getRawParameterValue (Params::noteMaskParamIds[(size_t) i]);

    jassert (inTrimDbParam != nullptr);
    jassert (outGainDbParam != nullptr);
    jassert (bypassParam != nullptr);
    jassert (mixParam != nullptr);
    jassert (latencyModeParam != nullptr);
    jassert (pitchOnParam != nullptr);
    jassert (voiceRangeParam != nullptr);
    jassert (refTuningParam != nullptr);
    jassert (keyParam != nullptr);
    jassert (scaleParam != nullptr);
    jassert (retuneSpeedParam != nullptr);
    jassert (amountParam != nullptr);
    jassert (flexTuneParam != nullptr && humanizeParam != nullptr);
}

void YoVoxAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double smoothingSeconds = 0.02; // 20 ms, per SPEC_DSP.md Section 2 smoothing guidance

    inTrimGain.reset (sampleRate, smoothingSeconds);
    outGainGain.reset (sampleRate, smoothingSeconds);

    inTrimGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inTrimDbParam->load()));
    outGainGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGainDbParam->load()));

    pitchDetector.prepare (sampleRate, samplesPerBlock);
    pitchCorrector.prepare (sampleRate);

    // Pitch is the only module that adds latency so far (M6/M7 modules will
    // add their own, delay-matched the same way). Report it now so it's
    // correct from the very first block, not just after processBlock's live
    // mode-change check below has run once (SPEC_DSP.md Section 5).
    lastReportedLatencyModeIndex = (int) std::round (latencyModeParam->load());
    setLatencySamples (pitchCorrector.getLatencySamples (
        static_cast<Params::LatencyMode> (lastReportedLatencyModeIndex)));
}

void YoVoxAudioProcessor::releaseResources()
{
}

bool YoVoxAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainIn  = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    return mainIn == mainOut;
}

void YoVoxAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midiMessages);

    const auto totalNumInputChannels  = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    const bool bypassed = bypassParam->load() > 0.5f;

    if (bypassed)
    {
        // True pass-through: leave the buffer exactly as the host handed it
        // to us, so a bypass null test is bit-exact.
        return;
    }

    inTrimGain.setTargetValue (juce::Decibels::decibelsToGain (inTrimDbParam->load()));
    outGainGain.setTargetValue (juce::Decibels::decibelsToGain (outGainDbParam->load()));

    const auto numSamples = buffer.getNumSamples();

    // Input Trim first (CLAUDE.md Section 1's chain order) - detection and
    // correction, below, see the trimmed signal, not the raw host input.
    for (int i = 0; i < numSamples; ++i)
    {
        const auto trim = inTrimGain.getNextValue();
        for (int ch = 0; ch < totalNumOutputChannels; ++ch)
            buffer.getWritePointer (ch)[i] *= trim;
    }

    const bool pitchOn = pitchOnParam->load() > 0.5f;

    // Detection only runs while pitchOn is on (pitchOn's real, CPU-only
    // effect since M3); the corrector's own moduleOn gate inside
    // processSample() below is what keeps the chain's reported latency
    // constant regardless (CLAUDE.md ground rule 3).
    if (pitchOn)
    {
        const auto bounds = Params::voiceRangeBoundsForIndex ((int) std::round (voiceRangeParam->load()));
        pitchDetector.processBlock (buffer.getArrayOfReadPointers(), totalNumInputChannels,
                                     numSamples, bounds.minHz, bounds.maxHz);

        const auto detected = pitchDetector.getSnapshot();
        pitchCorrector.setDetectedPitch (detected.f0Hz, detected.voiced);
    }

    std::array<bool, Params::numNoteMaskSlots> noteMask {};
    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
        noteMask[(size_t) i] = noteMaskParams[(size_t) i]->load() > 0.5f;

    {
        const auto bounds = Params::voiceRangeBoundsForIndex ((int) std::round (voiceRangeParam->load()));
        pitchCorrector.setExpressionParams (flexTuneParam->load(), humanizeParam->load(), bounds.minHz, bounds.maxHz);
    }

    pitchCorrector.setQuantiserParams ((int) std::round (keyParam->load()),
                                        (int) std::round (scaleParam->load()),
                                        noteMask,
                                        amountParam->load(),
                                        retuneSpeedParam->load(),
                                        refTuningParam->load());

    const int latencyModeIndex = (int) std::round (latencyModeParam->load());
    if (latencyModeIndex != lastReportedLatencyModeIndex)
    {
        lastReportedLatencyModeIndex = latencyModeIndex;
        setLatencySamples (pitchCorrector.getLatencySamples (
            static_cast<Params::LatencyMode> (latencyModeIndex)));
    }

    const auto latencyMode = static_cast<Params::LatencyMode> (lastReportedLatencyModeIndex);
    const float mixAmount = mixParam->load() / 100.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        float inputSample[2] = { 0.0f, 0.0f };
        float outputSample[2] = { 0.0f, 0.0f };
        float dryDelayed[2] = { 0.0f, 0.0f };

        for (int ch = 0; ch < totalNumOutputChannels; ++ch)
            inputSample[ch] = buffer.getWritePointer (ch)[i];

        pitchCorrector.processSample (inputSample, outputSample, dryDelayed,
                                       totalNumOutputChannels, latencyMode, pitchOn);

        const auto out = outGainGain.getNextValue();

        for (int ch = 0; ch < totalNumOutputChannels; ++ch)
        {
            const float mixed = mixAmount * outputSample[ch] + (1.0f - mixAmount) * dryDelayed[ch];
            buffer.getWritePointer (ch)[i] = mixed * out;
        }
    }
}

juce::AudioProcessorEditor* YoVoxAudioProcessor::createEditor()
{
    return new YoVoxAudioProcessorEditor (*this);
}

void YoVoxAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    xml->setAttribute ("stateVersion", Params::currentStateVersion);
    copyXmlToBinary (*xml, destData);
}

void YoVoxAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));

    if (xmlState == nullptr || ! xmlState->hasTagName (apvts.state.getType()))
        return;

    const int savedVersion = xmlState->getIntAttribute ("stateVersion", 1);

    // No migrations exist yet (only stateVersion 1 has ever shipped). When a
    // future milestone bumps Params::currentStateVersion, add migration code
    // here keyed off savedVersion before calling replaceState.
    juce::ignoreUnused (savedVersion);

    apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

//==============================================================================
// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new YoVoxAudioProcessor();
}

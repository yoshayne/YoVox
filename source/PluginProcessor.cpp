#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

YoVoxAudioProcessor::YoVoxAudioProcessor()
    : AudioProcessor (BusesProperties()
                           .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", Params::createParameterLayout())
{
    inTrimDbParam   = apvts.getRawParameterValue (Params::inTrim);
    outGainDbParam  = apvts.getRawParameterValue (Params::outGain);
    bypassParam     = apvts.getRawParameterValue (Params::bypass);
    pitchOnParam    = apvts.getRawParameterValue (Params::moduleOnParamId (Params::ModuleSlot::Pitch));
    voiceRangeParam = apvts.getRawParameterValue (Params::voiceRange);

    jassert (inTrimDbParam != nullptr);
    jassert (outGainDbParam != nullptr);
    jassert (bypassParam != nullptr);
    jassert (pitchOnParam != nullptr);
    jassert (voiceRangeParam != nullptr);
}

void YoVoxAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double smoothingSeconds = 0.02; // 20 ms, per SPEC_DSP.md Section 2 smoothing guidance

    inTrimGain.reset (sampleRate, smoothingSeconds);
    outGainGain.reset (sampleRate, smoothingSeconds);

    inTrimGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inTrimDbParam->load()));
    outGainGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGainDbParam->load()));

    pitchDetector.prepare (sampleRate, samplesPerBlock);

    // M1 adds no latency of its own. Future milestones that add latency
    // (pitch engine, compressor lookahead, oversampling, limiter lookahead)
    // compute the constant per-latencyMode total here (SPEC_DSP.md Section 5).
    setLatencySamples (0);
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

    // M3: analysis only, never changes the buffer. Runs on the raw input
    // (YIN's CMND is scale-invariant, so analyzing before or after the trim
    // gain makes no detection difference) so toggling pitchOn/voiceRange
    // never touches the audio path (ground rule 5's spirit, even though
    // nothing here reads from the Pitch module yet - correction is M4).
    if (pitchOnParam->load() > 0.5f)
    {
        const auto bounds = Params::voiceRangeBoundsForIndex ((int) std::round (voiceRangeParam->load()));
        pitchDetector.processBlock (buffer.getArrayOfReadPointers(), totalNumInputChannels,
                                     buffer.getNumSamples(), bounds.minHz, bounds.maxHz);
    }

    inTrimGain.setTargetValue (juce::Decibels::decibelsToGain (inTrimDbParam->load()));
    outGainGain.setTargetValue (juce::Decibels::decibelsToGain (outGainDbParam->load()));

    const auto numSamples = buffer.getNumSamples();

    for (int i = 0; i < numSamples; ++i)
    {
        const auto trim = inTrimGain.getNextValue();
        const auto out  = outGainGain.getNextValue();
        const auto totalGain = trim * out;

        for (int ch = 0; ch < totalNumOutputChannels; ++ch)
            buffer.getWritePointer (ch)[i] *= totalGain;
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

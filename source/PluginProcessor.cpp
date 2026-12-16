#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

#include "dsp/MacroEngine.h"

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

    auto param = [this] (const juce::String& id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };

    toneOnParam  = param (Params::moduleOnParamId (Params::ModuleSlot::Tone));
    compOnParam  = param (Params::moduleOnParamId (Params::ModuleSlot::Comp));
    deEssOnParam = param (Params::moduleOnParamId (Params::ModuleSlot::DeEss));

    eqHpOnParam    = param (Params::eqHpOn);
    eqHpFreqParam  = param (Params::eqHpFreq);
    eqHpSlopeParam = param (Params::eqHpSlope);
    eqLpOnParam    = param (Params::eqLpOn);
    eqLpFreqParam  = param (Params::eqLpFreq);
    eqLpSlopeParam = param (Params::eqLpSlope);

    for (int b = 0; b < Params::numEqBands; ++b)
    {
        auto& bp = eqBandParams[(size_t) b];
        bp.on   = param (Params::eqBandParamId (b, "On"));
        bp.type = param (Params::eqBandParamId (b, "Type"));
        bp.freq = param (Params::eqBandParamId (b, "Freq"));
        bp.gain = param (Params::eqBandParamId (b, "Gain"));
        bp.q    = param (Params::eqBandParamId (b, "Q"));
    }

    compThreshParam      = param (Params::compThresh);
    compRatioParam       = param (Params::compRatio);
    compAttackParam      = param (Params::compAttack);
    compReleaseParam     = param (Params::compRelease);
    compAutoReleaseParam = param (Params::compAutoRelease);
    compKneeParam        = param (Params::compKnee);
    compMakeupParam      = param (Params::compMakeup);
    compMixParam         = param (Params::compMix);
    scHpfParam           = param (Params::scHPF);
    compIntensityParam   = param (Params::quickCompIntensity);

    dsThreshParam       = param (Params::dsThresh);
    dsFreqParam         = param (Params::dsFreq);
    dsRangeParam        = param (Params::dsRange);
    dsModeParam         = param (Params::dsMode);
    deEssIntensityParam = param (Params::quickDeEssIntensity);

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

    currentSampleRate.store (sampleRate, std::memory_order_relaxed);
    updateModuleSettings();
    toneEq.prepare (sampleRate, 2);
    compressor.prepare (sampleRate);
    deEsser.prepare (sampleRate);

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

    updateModuleSettings();

    const int numChannels = juce::jmin (totalNumOutputChannels, 2);
    const bool postEq = eqAnalyzerPost.load (std::memory_order_relaxed);

    for (int chunkStart = 0; chunkStart < numSamples; chunkStart += chunkSize)
    {
        const int count = juce::jmin (chunkSize, numSamples - chunkStart);
        float* wet[2] = { buffer.getWritePointer (0, chunkStart),
                          numChannels > 1 ? buffer.getWritePointer (1, chunkStart) : nullptr };
        float* dry[2] = { dryScratch.getWritePointer (0), dryScratch.getWritePointer (1) };

        // PITCH: per sample. Writes the processed sample back into the
        // buffer and the latency-aligned dry copy into dryScratch.
        for (int i = 0; i < count; ++i)
        {
            float inputSample[2] = { 0.0f, 0.0f };
            float outputSample[2] = { 0.0f, 0.0f };
            float dryDelayed[2] = { 0.0f, 0.0f };

            for (int ch = 0; ch < numChannels; ++ch)
                inputSample[ch] = wet[ch][i];

            pitchCorrector.processSample (inputSample, outputSample, dryDelayed,
                                           numChannels, latencyMode, pitchOn);

            for (int ch = 0; ch < numChannels; ++ch)
            {
                wet[ch][i] = outputSample[ch];
                dry[ch][i] = dryDelayed[ch];
            }
        }

        auto pushAnalyzer = [this, &wet, numChannels, count] (AnalyzerFifo& fifo)
        {
            if (! fifo.isEnabled())
                return;

            for (int i = 0; i < count; ++i)
                analyzerScratch[(size_t) i] = numChannels > 1 ? 0.5f * (wet[0][i] + wet[1][i]) : wet[0][i];

            fifo.push (analyzerScratch.data(), count);
        };

        // TONE -> COMP -> DE-ESS
        if (! postEq)
            pushAnalyzer (eqAnalyzerFifo);

        toneEq.process (wet, numChannels, count);

        if (postEq)
            pushAnalyzer (eqAnalyzerFifo);

        compressor.process (wet, numChannels, count);

        pushAnalyzer (deEssAnalyzerFifo);
        deEsser.process (wet, numChannels, count);

        // Global Mix against the latency-aligned dry input, then Output Gain.
        for (int i = 0; i < count; ++i)
        {
            const auto out = outGainGain.getNextValue();

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float mixed = mixAmount * wet[ch][i] + (1.0f - mixAmount) * dry[ch][i];
                wet[ch][i] = mixed * out;
            }
        }
    }
}

ToneEQ::Settings YoVoxAudioProcessor::readToneSettings() const noexcept
{
    ToneEQ::Settings t;
    t.toneOn   = toneOnParam->load() > 0.5f;
    t.hpOn     = eqHpOnParam->load() > 0.5f;
    t.hpFreqHz = eqHpFreqParam->load();
    t.hpSlope  = static_cast<Params::EqSlope> ((int) std::round (eqHpSlopeParam->load()));
    t.lpOn     = eqLpOnParam->load() > 0.5f;
    t.lpFreqHz = eqLpFreqParam->load();
    t.lpSlope  = static_cast<Params::EqSlope> ((int) std::round (eqLpSlopeParam->load()));

    for (int b = 0; b < Params::numEqBands; ++b)
    {
        const auto& bp = eqBandParams[(size_t) b];
        auto& band = t.bands[(size_t) b];
        band.on     = bp.on->load() > 0.5f;
        band.type   = static_cast<Params::EqBandType> (juce::jlimit (0, 2, (int) std::round (bp.type->load())));
        band.freqHz = bp.freq->load();
        band.gainDb = bp.gain->load();
        band.q      = bp.q->load();
    }

    return t;
}

void YoVoxAudioProcessor::updateModuleSettings() noexcept
{
    toneEq.setSettings (readToneSettings());

    // Quick Intensity macros (SPEC_DSP.md Section 4): non-destructive scale
    // factors on top of the user's Studio values. The three Easy macros are
    // wired in M7, with the modules they also drive.
    const auto offsets = MacroEngine::computeOffsets (50.0f, 50.0f, 50.0f,
                                                      compIntensityParam->load(),
                                                      deEssIntensityParam->load());

    Compressor::Settings c;
    c.on            = compOnParam->load() > 0.5f;
    c.thresholdDb   = compThreshParam->load();
    c.ratio         = 1.0f + (compRatioParam->load() - 1.0f) * offsets.compRatioIntensityScale;
    c.attackMs      = compAttackParam->load();
    c.releaseMs     = compReleaseParam->load();
    c.autoRelease   = compAutoReleaseParam->load() > 0.5f;
    c.kneeDb        = compKneeParam->load();
    c.makeupDb      = compMakeupParam->load() * offsets.compMakeupIntensityScale;
    c.mix           = compMixParam->load() / 100.0f;
    c.sidechainHpHz = scHpfParam->load();
    compressor.setSettings (c);

    DeEsser::Settings d;
    d.on          = deEssOnParam->load() > 0.5f;
    d.thresholdDb = dsThreshParam->load();
    d.frequencyHz = dsFreqParam->load();
    d.rangeDb     = dsRangeParam->load() * offsets.dsRangeIntensityScale;
    d.mode        = static_cast<Params::DeEssMode> ((int) std::round (dsModeParam->load()));
    deEsser.setSettings (d);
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

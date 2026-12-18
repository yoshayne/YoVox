#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
    float peakToDb (float peak) noexcept
    {
        return peak > 1.0e-5f ? 20.0f * std::log10 (peak) : -100.0f;
    }
}

YoVoxAudioProcessor::YoVoxAudioProcessor()
    : AudioProcessor (BusesProperties()
                           .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", Params::createParameterLayout())
{
    auto param = [this] (const juce::String& id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };

    inTrimDbParam     = param (Params::inTrim);
    autoLevelParam    = param (Params::inputAutoLevel);
    outGainDbParam    = param (Params::outGain);
    bypassParam       = param (Params::bypass);
    mixParam          = param (Params::mix);
    latencyModeParam  = param (Params::latencyMode);
    pitchOnParam      = param (Params::moduleOnParamId (Params::ModuleSlot::Pitch));
    voiceRangeParam   = param (Params::voiceRange);
    refTuningParam    = param (Params::refTuning);
    keyParam          = param (Params::key);
    scaleParam        = param (Params::scale);
    retuneSpeedParam  = param (Params::retuneSpeed);
    amountParam       = param (Params::amount);
    flexTuneParam     = param (Params::flexTune);
    humanizeParam     = param (Params::humanize);

    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
        noteMaskParams[(size_t) i] = param (Params::noteMaskParamIds[(size_t) i]);

    cleanupOnParam         = param (Params::moduleOnParamId (Params::ModuleSlot::Cleanup));
    gateThreshParam        = param (Params::gateThresh);
    gateRangeParam         = param (Params::gateRange);
    gateReleaseParam       = param (Params::gateRelease);
    plosiveAmountParam     = param (Params::plosiveAmount);
    plosiveFreqParam       = param (Params::plosiveFreq);
    breathAmountParam      = param (Params::breathAmount);
    breathSensitivityParam = param (Params::breathSensitivity);

    toneOnParam     = param (Params::moduleOnParamId (Params::ModuleSlot::Tone));
    compOnParam     = param (Params::moduleOnParamId (Params::ModuleSlot::Comp));
    deEssOnParam    = param (Params::moduleOnParamId (Params::ModuleSlot::DeEss));
    saturateOnParam = param (Params::moduleOnParamId (Params::ModuleSlot::Saturate));
    spaceOnParam    = param (Params::moduleOnParamId (Params::ModuleSlot::Space));
    widthOnParam      = param (Params::moduleOnParamId (Params::ModuleSlot::Width));
    dblAmountParam    = param (Params::dblAmount);
    dblDetuneParam    = param (Params::dblDetune);
    dblDelayParam     = param (Params::dblDelay);
    stereoSpreadParam = param (Params::stereoSpread);

    macroCleanHypeParam       = param (Params::macroCleanHype);
    macroNaturalHardTuneParam = param (Params::macroNaturalHardTune);
    macroDryWetSpaceParam     = param (Params::macroDryWetSpace);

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
        bp.dyn        = param (Params::eqBandParamId (b, "Dyn"));
        bp.dynThresh  = param (Params::eqBandParamId (b, "DynThresh"));
        bp.dynRange   = param (Params::eqBandParamId (b, "DynRange"));
        bp.dynAttack  = param (Params::eqBandParamId (b, "DynAttack"));
        bp.dynRelease = param (Params::eqBandParamId (b, "DynRelease"));
    }

    compThreshParam      = param (Params::compThresh);
    compRatioParam       = param (Params::compRatio);
    compAttackParam      = param (Params::compAttack);
    compReleaseParam     = param (Params::compRelease);
    compAutoReleaseParam = param (Params::compAutoRelease);
    compKneeParam        = param (Params::compKnee);
    compMakeupParam      = param (Params::compMakeup);
    compAutoMakeupParam  = param (Params::compAutoMakeup);
    compMixParam         = param (Params::compMix);
    scHpfParam           = param (Params::scHPF);
    compStyleParam       = param (Params::compStyle);
    compIntensityParam   = param (Params::quickCompIntensity);

    dsThreshParam       = param (Params::dsThresh);
    dsFreqParam         = param (Params::dsFreq);
    dsRangeParam        = param (Params::dsRange);
    dsModeParam         = param (Params::dsMode);
    deEssIntensityParam = param (Params::quickDeEssIntensity);

    satDriveParam = param (Params::satDrive);
    satTypeParam  = param (Params::satType);
    satToneParam  = param (Params::satTone);
    satMixParam   = param (Params::satMix);
    satExciteParam = param (Params::satExcite);

    revSizeParam     = param (Params::revSize);
    revDecayParam    = param (Params::revDecay);
    revPreDelayParam = param (Params::revPreDelay);
    revDampParam     = param (Params::revDamp);
    revTypeParam     = param (Params::revType);
    fxOnParam        = param (Params::moduleOnParamId (Params::ModuleSlot::Fx));
    fxTypeParam      = param (Params::fxType);
    fxAmountParam    = param (Params::fxAmount);
    fxSpeedParam     = param (Params::fxSpeed);
    fxToneParam      = param (Params::fxTone);
    fxMixParam       = param (Params::fxMix);
    revMixParam      = param (Params::revMix);
    dlyTimeParam     = param (Params::dlyTime);
    dlySyncParam     = param (Params::dlySync);
    dlyNoteParam     = param (Params::dlyNote);
    dlyFeedbackParam = param (Params::dlyFeedback);
    dlyFilterParam   = param (Params::dlyFilter);
    dlyMixParam      = param (Params::dlyMix);
    dlyPingPongParam = param (Params::dlyPingPong);
    revDuckParam     = param (Params::revDuck);
    dlyDuckParam     = param (Params::dlyDuck);
    duckReleaseParam = param (Params::duckRelease);
    limiterOnParam   = param (Params::limiterOn);
}

void YoVoxAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double smoothingSeconds = 0.02; // 20 ms, per SPEC_DSP.md Section 2 smoothing guidance

    inTrimGain.reset (sampleRate, smoothingSeconds);
    outGainGain.reset (sampleRate, smoothingSeconds);
    bypassMix.reset (sampleRate, smoothingSeconds);

    inTrimGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inTrimDbParam->load()));
    bypassMix.setCurrentAndTargetValue (bypassParam->load() > 0.5f ? 1.0f : 0.0f);

    pitchDetector.prepare (sampleRate, samplesPerBlock);
    pitchCorrector.prepare (sampleRate);

    currentSampleRate.store (sampleRate, std::memory_order_relaxed);
    updateModuleSettings (currentOffsets());
    outGainGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGainDbParam->load() + compAutoMakeupDbInUse));
    autoLevel.setOn (autoLevelParam->load() > 0.5f);
    autoLevel.prepare (sampleRate);
    cleanup.setSettings (readCleanupSettings());
    cleanup.prepare (sampleRate);
    toneEq.prepare (sampleRate, 2);
    compressor.prepare (sampleRate);
    deEsser.prepare (sampleRate);
    saturator.prepare (sampleRate, chunkSize);
    exciter.prepare (sampleRate, chunkSize);
    jassert (exciter.getLatencySamples() == saturator.getLatencySamples());
    width.prepare (sampleRate);
    fx.prepare (sampleRate, chunkSize);
    space.prepare (sampleRate, chunkSize);
    limiter.prepare (sampleRate);
    mixDryDelay.prepare (saturator.getLatencySamples());

    // Room for the longest total latency plus one whole segment (the bypass
    // reads up to that far back).
    inputHistorySize = getTotalLatencySamples (Params::LatencyMode::HighQuality) + maxSegmentSize + 2;
    for (auto& h : inputHistory)
        h.assign ((size_t) inputHistorySize, 0.0f);
    inputHistoryWritePos = 0;

    // Report the latency now so it's correct from the very first block
    // (SPEC_DSP.md Section 5).
    lastReportedLatencyModeIndex = (int) std::round (latencyModeParam->load());
    setLatencySamples (getTotalLatencySamples (static_cast<Params::LatencyMode> (lastReportedLatencyModeIndex)));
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

int YoVoxAudioProcessor::getTotalLatencySamples (Params::LatencyMode mode) const noexcept
{
    return pitchCorrector.getLatencySamples (mode) + saturator.getLatencySamples() + limiter.getLatencySamples();
}

float YoVoxAudioProcessor::resolveDelayTimeMs() const noexcept
{
    if (dlySyncParam->load() > 0.5f)
    {
        const int note = juce::jlimit (0, (int) Params::dlyNoteBeats.size() - 1, (int) std::round (dlyNoteParam->load()));
        const double ms = Params::dlyNoteBeats[(size_t) note] * 60000.0 / hostBpm.load (std::memory_order_relaxed);
        return (float) juce::jlimit ((double) Params::dlyTimeMinMs, (double) Params::dlySyncedMaxMs, ms);
    }

    return dlyTimeParam->load();
}

void YoVoxAudioProcessor::readHostTempo() noexcept
{
    if (auto* host = getPlayHead())
        if (const auto position = host->getPosition())
            if (const auto bpm = position->getBpm())
                if (*bpm > 1.0)
                    hostBpm.store (juce::jlimit (20.0, 999.0, *bpm), std::memory_order_relaxed);
}

void YoVoxAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midiMessages);

    const auto totalNumInputChannels  = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    readHostTempo();

    const int latencyModeIndex = (int) std::round (latencyModeParam->load());
    if (latencyModeIndex != lastReportedLatencyModeIndex)
    {
        lastReportedLatencyModeIndex = latencyModeIndex;
        setLatencySamples (getTotalLatencySamples (static_cast<Params::LatencyMode> (latencyModeIndex)));
    }

    const int numChannels = juce::jmin (totalNumOutputChannels, 2);
    const int numSamples = buffer.getNumSamples();

    if (numChannels <= 0 || numSamples <= 0)
        return;

    inputPeakDb.store (peakToDb (buffer.getMagnitude (0, numSamples)), std::memory_order_relaxed);

    // Very large host blocks are handled in segments, so the preallocated
    // bypass history always covers a whole segment.
    for (int start = 0; start < numSamples; start += maxSegmentSize)
    {
        const int count = juce::jmin (maxSegmentSize, numSamples - start);
        float* channels[2] = { buffer.getWritePointer (0, start),
                               numChannels > 1 ? buffer.getWritePointer (1, start) : nullptr };
        processSegment (channels, numChannels, count);
    }

    outputPeakDb.store (peakToDb (buffer.getMagnitude (0, numSamples)), std::memory_order_relaxed);
}

MacroEngine::Offsets YoVoxAudioProcessor::currentOffsets() const noexcept
{
    if (! macrosEnabled.load (std::memory_order_relaxed))
        return {}; // no offsets, every scale factor 1 (the same as every macro at neutral)

    return MacroEngine::computeOffsets (macroCleanHypeParam->load(),
                                        macroNaturalHardTuneParam->load(),
                                        macroDryWetSpaceParam->load(),
                                        compIntensityParam->load(),
                                        deEssIntensityParam->load());
}

void YoVoxAudioProcessor::processSegment (float* const* channels, int numChannels, int numSamples)
{
    // Keep the raw input for the delay-matched global Bypass.
    for (int i = 0; i < numSamples; ++i)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            inputHistory[(size_t) ch][(size_t) inputHistoryWritePos] = channels[ch][i];

        if (++inputHistoryWritePos >= inputHistorySize)
            inputHistoryWritePos = 0;
    }

    bypassMix.setTargetValue (bypassParam->load() > 0.5f ? 1.0f : 0.0f);
    inTrimGain.setTargetValue (juce::Decibels::decibelsToGain (inTrimDbParam->load()));

    // Input Trim first (CLAUDE.md Section 1's chain order) - detection and
    // correction, below, see the trimmed signal, not the raw host input.
    for (int i = 0; i < numSamples; ++i)
    {
        const auto trim = inTrimGain.getNextValue();
        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] *= trim;
    }

    // AUTO LEVEL: lifts a quiet take to the level the presets were tuned on
    // (boost only, holds still in the gaps; zero latency).
    autoLevel.setOn (autoLevelParam->load() > 0.5f);
    autoLevel.process (channels, numChannels, numSamples);

    // CLEANUP: gate, plosives, breaths (zero latency). Before the pitch
    // stage, so the detector also hears the cleaned voice.
    cleanup.setSettings (readCleanupSettings());
    cleanup.process (channels, numChannels, numSamples);

    const bool pitchOn = pitchOnParam->load() > 0.5f;
    const auto bounds = Params::voiceRangeBoundsForIndex ((int) std::round (voiceRangeParam->load()));

    // Detection only runs while pitchOn is on; the corrector's own moduleOn
    // gate inside processSample() keeps the latency constant regardless
    // (CLAUDE.md ground rule 3).
    if (pitchOn)
    {
        pitchDetector.processBlock (channels, numChannels, numSamples, bounds.minHz, bounds.maxHz);
        const auto detected = pitchDetector.getSnapshot();
        pitchCorrector.setDetectedPitch (detected.f0Hz, detected.voiced);
    }

    // Macros: offsets on top of the user's values, clamped to each
    // parameter's range (SPEC_DSP.md Section 2's application order).
    const auto offsets = currentOffsets();

    std::array<bool, Params::numNoteMaskSlots> noteMask {};
    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
        noteMask[(size_t) i] = noteMaskParams[(size_t) i]->load() > 0.5f;

    using T = MacroEngine::Target;
    pitchCorrector.setExpressionParams (MacroEngine::apply (T::flexTune, flexTuneParam->load(), offsets),
                                        MacroEngine::apply (T::humanize, humanizeParam->load(), offsets),
                                        bounds.minHz, bounds.maxHz);

    pitchCorrector.setQuantiserParams ((int) std::round (keyParam->load()),
                                        (int) std::round (scaleParam->load()),
                                        noteMask,
                                        MacroEngine::apply (T::amount, amountParam->load(), offsets),
                                        MacroEngine::apply (T::retuneSpeed, retuneSpeedParam->load(), offsets),
                                        refTuningParam->load());

    updateModuleSettings (offsets);
    // Output Gain plus the compressor's Auto Makeup (0 when it is off).
    outGainGain.setTargetValue (juce::Decibels::decibelsToGain (outGainDbParam->load() + compAutoMakeupDbInUse));

    const auto latencyMode = static_cast<Params::LatencyMode> (lastReportedLatencyModeIndex);
    const int totalLatency = getTotalLatencySamples (latencyMode);
    const float mixAmount = mixParam->load() / 100.0f;
    const bool postEq = eqAnalyzerPost.load (std::memory_order_relaxed);
    const int satLatency = saturator.getLatencySamples();

    for (int chunkStart = 0; chunkStart < numSamples; chunkStart += chunkSize)
    {
        const int count = juce::jmin (chunkSize, numSamples - chunkStart);
        float* wet[2] = { channels[0] + chunkStart, numChannels > 1 ? channels[1] + chunkStart : nullptr };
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

        // The orb's spectrum: the voice as it comes out of Cleanup and Pitch.
        pushAnalyzer (orbAnalyzerFifo);

        // TONE -> COMP -> DE-ESS -> SATURATE -> SPACE
        if (! postEq)
            pushAnalyzer (eqAnalyzerFifo);

        toneEq.process (wet, numChannels, count);

        if (postEq)
            pushAnalyzer (eqAnalyzerFifo);

        compressor.process (wet, numChannels, count);

        pushAnalyzer (deEssAnalyzerFifo);
        deEsser.process (wet, numChannels, count);

        // SATURATE, with the Exciter adding its harmonics, made from the
        // signal going into Saturate, onto the Saturate output.
        float* pre[2] = { preSaturateScratch.getWritePointer (0), preSaturateScratch.getWritePointer (1) };
        for (int ch = 0; ch < numChannels; ++ch)
            juce::FloatVectorOperations::copy (pre[ch], wet[ch], count);
        saturator.process (wet, numChannels, count);
        exciter.process (pre, wet, numChannels, count);

        // WIDTH (M9): doubled copies spread left and right; zero latency.
        width.process (wet, numChannels, count);

        // FX (M11): one character effect; zero latency.
        fx.process (wet, numChannels, count);
        mixDryDelay.process (dry, dry, numChannels, count, satLatency);

        space.process (wet, numChannels, count);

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

        // Safety limiter (always delays by its lookahead, on or off).
        limiter.process (wet, numChannels, count);

        // Global Bypass: the raw input, delayed by exactly the reported
        // latency, faded in over 20 ms (bit-exact once fully bypassed).
        for (int i = 0; i < count; ++i)
        {
            const float b = bypassMix.getNextValue();

            if (juce::exactlyEqual (b, 0.0f))
                continue;

            const int samplesBack = (numSamples - 1 - (chunkStart + i)) + totalLatency;
            int readPos = inputHistoryWritePos - 1 - samplesBack;
            while (readPos < 0)
                readPos += inputHistorySize;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float raw = inputHistory[(size_t) ch][(size_t) readPos];
                wet[ch][i] = juce::exactlyEqual (b, 1.0f) ? raw : wet[ch][i] + b * (raw - wet[ch][i]);
            }
        }
    }
}

VocalCleanup::Settings YoVoxAudioProcessor::readCleanupSettings() const noexcept
{
    VocalCleanup::Settings cs;
    cs.on                = cleanupOnParam->load() > 0.5f;
    cs.gateThresholdDb   = gateThreshParam->load();
    cs.gateRangeDb       = gateRangeParam->load();
    cs.gateReleaseMs     = gateReleaseParam->load();
    cs.plosiveAmount     = plosiveAmountParam->load() / 100.0f;
    cs.plosiveFreqHz     = plosiveFreqParam->load();
    cs.breathReductionDb = breathAmountParam->load();
    cs.breathSensitivity = breathSensitivityParam->load() / 100.0f;
    return cs;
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
        band.dynamic        = bp.dyn->load() > 0.5f;
        band.dynThresholdDb = bp.dynThresh->load();
        band.dynRangeDb     = bp.dynRange->load();
        band.dynAttackMs    = bp.dynAttack->load();
        band.dynReleaseMs   = bp.dynRelease->load();
    }

    return t;
}

void YoVoxAudioProcessor::updateModuleSettings (const MacroEngine::Offsets& o) noexcept
{
    // Every offset below is exactly 0 (and every multiplier exactly 1) at a
    // macro's neutral position, so the engine then uses the user's values
    // unchanged (CLAUDE.md ground rule 2, Section 6's macro neutral test).

    // TONE: Clean/Hype moves presence (band 4) and air (band 5).
    // Every value a macro moves goes through MacroEngine::apply, the same
    // function the UI uses to show where each knob really is (M12b).
    using T = MacroEngine::Target;
    toneEq.setSettings (applyMacrosToTone (readToneSettings(), o));

    // COMP: Clean/Hype offsets, then Quick Compression intensity
    // (SPEC_DSP.md Section 4: ratio_eff = 1 + (ratio - 1) * I).
    Compressor::Settings c;
    c.on          = compOnParam->load() > 0.5f;
    c.thresholdDb = MacroEngine::apply (T::compThresh, compThreshParam->load(), o);
    c.ratio       = MacroEngine::apply (T::compRatio, compRatioParam->load(), o);
    c.attackMs    = compAttackParam->load();
    c.releaseMs   = compReleaseParam->load();
    c.autoRelease = compAutoReleaseParam->load() > 0.5f;
    c.kneeDb      = compKneeParam->load();
    c.makeupDb    = MacroEngine::apply (T::compMakeup, compMakeupParam->load(), o);
    c.mix         = compMixParam->load() / 100.0f;
    c.sidechainHpHz = scHpfParam->load();
    c.style = (Params::CompStyle) juce::jlimit (0, Params::numCompStyles - 1, (int) compStyleParam->load());
    compressor.setSettings (c);
    // Auto Makeup: worked out from these settings, added at the Output stage.
    compAutoMakeupDbInUse = compAutoMakeupParam->load() > 0.5f ? Compressor::autoMakeupDbFor (c) : 0.0f;
    compAutoMakeupDbPublished.store (compAutoMakeupDbInUse, std::memory_order_relaxed);
    compEffectiveThresholdDb.store (c.thresholdDb, std::memory_order_relaxed);
    compEffectiveRatio.store (c.ratio, std::memory_order_relaxed);

    // DE-ESS: Clean/Hype moves the threshold; Quick Sibilance scales the range.
    DeEsser::Settings d;
    d.on          = deEssOnParam->load() > 0.5f;
    d.thresholdDb = MacroEngine::apply (T::dsThresh, dsThreshParam->load(), o);
    d.frequencyHz = dsFreqParam->load();
    d.rangeDb     = MacroEngine::apply (T::dsRange, dsRangeParam->load(), o);
    d.mode        = static_cast<Params::DeEssMode> ((int) std::round (dsModeParam->load()));
    deEsser.setSettings (d);

    // SATURATE: Clean/Hype moves the drive.
    Saturator::Settings s;
    s.on    = saturateOnParam->load() > 0.5f;
    s.drive = MacroEngine::apply (T::satDrive, satDriveParam->load(), o);
    s.type  = static_cast<Params::SatType> (juce::jlimit (0, Params::numSatTypes - 1, (int) std::round (satTypeParam->load())));
    s.tone  = satToneParam->load();
    s.mix   = satMixParam->load() / 100.0f;
    saturator.setSettings (s);

    Exciter::Settings ex;
    ex.on     = s.on;  // Saturate's power button turns the Exciter off too
    ex.amount = satExciteParam->load();
    exciter.setSettings (ex);

    // SPACE: Dry/Wet Space scales or boosts both mixes and lengthens decay.
    // WIDTH (M9): no macro touches it.
    Width::Settings w;
    w.on          = widthOnParam->load() > 0.5f;
    w.amount      = dblAmountParam->load();
    w.detuneCents = dblDetuneParam->load();
    w.delayMs     = dblDelayParam->load();
    w.spread      = stereoSpreadParam->load();
    width.setSettings (w);

    // FX (M11): no macro touches it.
    FxModule::Settings f;
    f.on     = fxOnParam->load() > 0.5f;
    f.type   = (Params::FxType) juce::jlimit (0, Params::numFxTypes - 1, (int) std::round (fxTypeParam->load()));
    f.amount = fxAmountParam->load();
    f.speed  = fxSpeedParam->load();
    f.tone   = fxToneParam->load();
    f.mix    = fxMixParam->load() * 0.01f;
    fx.setSettings (f);

    Space::Settings sp;
    sp.on = spaceOnParam->load() > 0.5f;
    sp.reverb.size = revSizeParam->load();
    sp.reverb.decaySeconds = MacroEngine::apply (T::revDecay, revDecayParam->load(), o);
    sp.reverb.preDelayMs = revPreDelayParam->load();
    sp.reverb.damp = revDampParam->load();
    sp.reverb.type = (Params::ReverbType) juce::jlimit (0, Params::numReverbTypes - 1, (int) std::round (revTypeParam->load()));
    sp.delay.timeMs = resolveDelayTimeMs();
    sp.delay.feedback = dlyFeedbackParam->load() / 100.0f;
    sp.delay.filterHz = dlyFilterParam->load();
    sp.delay.pingPong = dlyPingPongParam->load() > 0.5f;
    sp.reverbMix = MacroEngine::apply (T::revMix, revMixParam->load(), o) / 100.0f;
    sp.delayMix = MacroEngine::apply (T::dlyMix, dlyMixParam->load(), o) / 100.0f;
    sp.reverbDuck = revDuckParam->load() / 100.0f;
    sp.delayDuck = dlyDuckParam->load() / 100.0f;
    sp.duckReleaseMs = duckReleaseParam->load();
    space.setSettings (sp);

    limiter.setEnabled (limiterOnParam->load() > 0.5f);
}

ToneEQ::Settings YoVoxAudioProcessor::applyMacrosToTone (ToneEQ::Settings tone, const MacroEngine::Offsets& o) noexcept
{
    // Clean/Hype moves presence (band 4) and air (band 5).
    tone.bands[3].gainDb = MacroEngine::apply (MacroEngine::Target::eqB4Gain, tone.bands[3].gainDb, o);
    tone.bands[4].gainDb = MacroEngine::apply (MacroEngine::Target::eqB5Gain, tone.bands[4].gainDb, o);
    return tone;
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

    // No migrations exist yet (only stateVersion 1 has ever shipped). M7
    // only added new parameter IDs, which APVTS fills with their defaults
    // when an older project doesn't have them. When a future milestone
    // bumps Params::currentStateVersion, add migration code here keyed off
    // savedVersion before calling replaceState.
    juce::ignoreUnused (savedVersion);

    apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

//==============================================================================
// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new YoVoxAudioProcessor();
}

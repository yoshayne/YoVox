#include "PluginProcessor.h"

#include <cmath>
#include <vector>

namespace
{
    // Fills every sample in every channel with a fixed value, for tests that
    // check an exact numeric relationship between input and output.
    void fillConstant (juce::AudioBuffer<float>& buffer, float value)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                buffer.getWritePointer (ch)[i] = value;
    }

    bool allFinite (const juce::AudioBuffer<float>& buffer)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            const auto* data = buffer.getReadPointer (ch);

            for (int i = 0; i < buffer.getNumSamples(); ++i)
                if (! std::isfinite (data[i]))
                    return false;
        }

        return true;
    }

    void setFloatParam (YoVoxAudioProcessor& p, const juce::String& id, float value)
    {
        auto* param = dynamic_cast<juce::AudioParameterFloat*> (p.apvts.getParameter (id));
        jassert (param != nullptr);
        *param = value;
    }

    void setBoolParam (YoVoxAudioProcessor& p, const juce::String& id, bool value)
    {
        auto* param = dynamic_cast<juce::AudioParameterBool*> (p.apvts.getParameter (id));
        jassert (param != nullptr);
        *param = value;
    }

    // Tests of plain gain staging / pitch alignment switch the later stages
    // (Tone, Comp, De-Ess, Saturate, Space) off before prepareToPlay; off
    // modules are skipped or become plain delays, so this leaves the pitch
    // engine alone (plus the fixed oversampling/limiter delay).
    void isolatePitchStage (YoVoxAudioProcessor& p)
    {
        for (auto slot : { Params::ModuleSlot::Tone, Params::ModuleSlot::Comp, Params::ModuleSlot::DeEss,
                           Params::ModuleSlot::Saturate, Params::ModuleSlot::Space })
            setBoolParam (p, Params::moduleOnParamId (slot), false);

        // The safety limiter would catch these tests' near-full-scale
        // signals; off, it is a plain delay (still counted in the latency).
        setBoolParam (p, Params::limiterOn, false);
    }
}

// M1 acceptance tests (CLAUDE.md Section 4, Section 6): plain pass-through,
// input/output gain, bypass, no NaN/Inf, any block size including 1 and very
// large. Pitch/EQ/dynamics tests are added as those milestones land.
class ProcessorTests final : public juce::UnitTest
{
public:
    ProcessorTests() : juce::UnitTest ("YoVoxAudioProcessor - M1", "YoVox") {}

    void runTest() override
    {
        beginTest ("Default parameters are a unity pass-through once the Pitch module's fixed latency has filled");
        {
            // Pitch (M4) is on by default but always runs its fixed delay
            // line regardless, per CLAUDE.md ground rule 3 - so a single
            // block no longer settles instantly the way it did before M4.
            // pitchOn is turned off here so this test keeps checking plain
            // gain-staging, not pitch behaviour on a non-periodic DC signal.
            YoVoxAudioProcessor processor;
            isolatePitchStage (processor);
            processor.prepareToPlay (48000.0, 512);
            setBoolParam (processor, Params::moduleOnParamId (Params::ModuleSlot::Pitch), false);

            juce::MidiBuffer midi;
            juce::AudioBuffer<float> buffer (2, 512);

            // 6 blocks comfortably clears the Low-latency-mode delay (~1000
            // samples at 48kHz) before the final block is checked.
            for (int block = 0; block < 6; ++block)
            {
                fillConstant (buffer, 0.5f);
                processor.processBlock (buffer, midi);
            }

            expect (allFinite (buffer));

            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    expectWithinAbsoluteError (buffer.getSample (ch, i), 0.5f, 1.0e-6f);
        }

        beginTest ("Bypass is a bit-exact pass-through, delayed by exactly the reported latency, regardless of gain settings");
        {
            YoVoxAudioProcessor processor;
            setFloatParam (processor, Params::inTrim, 12.0f);
            setFloatParam (processor, Params::outGain, -8.0f);
            setBoolParam (processor, Params::bypass, true);
            processor.prepareToPlay (48000.0, 512);

            const auto latency = (size_t) processor.getLatencySamples();
            juce::Random random (7);
            juce::MidiBuffer midi;
            std::vector<float> in, out;

            for (int block = 0; block < 8; ++block)
            {
                juce::AudioBuffer<float> buffer (2, 512);
                for (int i = 0; i < 512; ++i)
                {
                    const float x = random.nextFloat() - 0.5f;
                    buffer.setSample (0, i, x);
                    buffer.setSample (1, i, x);
                    in.push_back (x);
                }

                processor.processBlock (buffer, midi);

                for (int i = 0; i < 512; ++i)
                {
                    expectEquals (buffer.getSample (1, i), buffer.getSample (0, i));
                    out.push_back (buffer.getSample (0, i));
                }
            }

            bool exact = true;
            for (size_t i = 0; i < out.size(); ++i)
                exact = exact && juce::exactlyEqual (out[i], i < latency ? 0.0f : in[i - latency]);

            expect (exact, "bypassed output was not exactly the input delayed by the reported latency");
        }

        beginTest ("Output gain parameter applies the expected linear gain once smoothing settles");
        {
            YoVoxAudioProcessor processor;
            isolatePitchStage (processor);
            processor.prepareToPlay (48000.0, 512);

            setFloatParam (processor, Params::outGain, 6.0f);
            setBoolParam (processor, Params::moduleOnParamId (Params::ModuleSlot::Pitch), false);

            juce::MidiBuffer midi;

            // 20 ms smoothing time (PluginProcessor::prepareToPlay); run enough
            // 512-sample blocks at 48 kHz (~10.6 ms each) to be well past that.
            for (int block = 0; block < 6; ++block)
            {
                juce::AudioBuffer<float> buffer (2, 512);
                fillConstant (buffer, 0.5f);
                processor.processBlock (buffer, midi);

                if (block == 5)
                {
                    const float expectedGain = juce::Decibels::decibelsToGain (6.0f);

                    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                        for (int i = 0; i < buffer.getNumSamples(); ++i)
                            expectWithinAbsoluteError (buffer.getSample (ch, i), 0.5f * expectedGain, 1.0e-4f);
                }
            }
        }

        beginTest ("No NaN/Inf for block sizes including 1 and a large block");
        {
            YoVoxAudioProcessor processor;
            processor.prepareToPlay (48000.0, 1);

            juce::Random random (1234);
            juce::MidiBuffer midi;

            for (int blockSize : { 1, 3, 7, 512, 8192 })
            {
                juce::AudioBuffer<float> buffer (2, blockSize);

                for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                    for (int i = 0; i < blockSize; ++i)
                        buffer.getWritePointer (ch)[i] = random.nextFloat() * 2.0f - 1.0f;

                processor.processBlock (buffer, midi);
                expect (allFinite (buffer), "block size " + juce::String (blockSize) + " produced non-finite output");
            }
        }

        beginTest ("Mono bus layout is supported and produces finite output");
        {
            YoVoxAudioProcessor processor;

            juce::AudioProcessor::BusesLayout monoLayout;
            monoLayout.inputBuses.add (juce::AudioChannelSet::mono());
            monoLayout.outputBuses.add (juce::AudioChannelSet::mono());

            expect (processor.isBusesLayoutSupported (monoLayout));
            expect (processor.setBusesLayout (monoLayout));

            processor.prepareToPlay (48000.0, 256);

            juce::AudioBuffer<float> buffer (1, 256);
            fillConstant (buffer, 0.3f);

            juce::MidiBuffer midi;
            processor.processBlock (buffer, midi);

            expect (allFinite (buffer));
        }
    }
};

// M2 acceptance tests (CLAUDE.md Section 4's M2 row): state save/restore
// round-trips every parameter plus the uiMode presentation property, and
// toggling uiMode leaves processBlock's audio output bit-identical (ground
// rule 5: "UI mode is presentation only").
class ProcessorTestsM2 final : public juce::UnitTest
{
public:
    ProcessorTestsM2() : juce::UnitTest ("YoVoxAudioProcessor - M2", "YoVox") {}

    void runTest() override
    {
        beginTest ("State save/restore round-trips all parameters and uiMode");
        {
            YoVoxAudioProcessor processor;
            processor.prepareToPlay (48000.0, 512);

            setFloatParam (processor, Params::inTrim, 7.5f);
            setFloatParam (processor, Params::outGain, -3.25f);
            setBoolParam (processor, Params::bypass, true);
            setFloatParam (processor, Params::macroCleanHype, 80.0f);
            setFloatParam (processor, Params::macroNaturalHardTune, 20.0f);
            setFloatParam (processor, Params::macroDryWetSpace, 65.0f);
            setFloatParam (processor, Params::quickCompIntensity, 90.0f);
            setFloatParam (processor, Params::quickDeEssIntensity, 10.0f);
            setFloatParam (processor, Params::mix, 72.0f);

            for (int i = 0; i < Params::numModuleSlots; ++i)
                setBoolParam (processor, Params::moduleOnParamIds[static_cast<size_t> (i)], i % 2 == 0);

            // M4 parameters.
            auto* latencyModeChoice = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (Params::latencyMode));
            jassert (latencyModeChoice != nullptr);
            *latencyModeChoice = static_cast<int> (Params::LatencyMode::HighQuality);

            auto* keyChoice = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (Params::key));
            jassert (keyChoice != nullptr);
            *keyChoice = 7; // G

            auto* scaleChoice = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (Params::scale));
            jassert (scaleChoice != nullptr);
            *scaleChoice = static_cast<int> (Params::Scale::PentatonicMinor);

            for (int i = 0; i < Params::numNoteMaskSlots; ++i)
                setBoolParam (processor, Params::noteMaskParamIds[static_cast<size_t> (i)], i % 3 == 0);

            setFloatParam (processor, Params::retuneSpeed, 150.0f);
            setFloatParam (processor, Params::flexTune, 35.0f);
            setFloatParam (processor, Params::humanize, 65.0f);
            setFloatParam (processor, Params::amount, 55.0f);
            setFloatParam (processor, Params::refTuning, 442.0f);

            auto* voiceRangeChoice = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (Params::voiceRange));
            jassert (voiceRangeChoice != nullptr);
            *voiceRangeChoice = static_cast<int> (Params::VoiceRange::High);

            processor.setStudioMode (true);

            juce::MemoryBlock savedState;
            processor.getStateInformation (savedState);

            YoVoxAudioProcessor restored;
            restored.prepareToPlay (48000.0, 512);
            restored.setStateInformation (savedState.getData(), (int) savedState.getSize());

            auto expectFloatMatches = [this, &processor, &restored] (const juce::String& id)
            {
                auto* original = dynamic_cast<juce::AudioParameterFloat*> (processor.apvts.getParameter (id));
                auto* copy     = dynamic_cast<juce::AudioParameterFloat*> (restored.apvts.getParameter (id));
                jassert (original != nullptr && copy != nullptr);
                expectWithinAbsoluteError (copy->get(), original->get(), 1.0e-6f, id);
            };

            auto expectBoolMatches = [this, &processor, &restored] (const juce::String& id)
            {
                auto* original = dynamic_cast<juce::AudioParameterBool*> (processor.apvts.getParameter (id));
                auto* copy     = dynamic_cast<juce::AudioParameterBool*> (restored.apvts.getParameter (id));
                jassert (original != nullptr && copy != nullptr);
                expectEquals ((int) copy->get(), (int) original->get(), id);
            };

            auto expectChoiceMatches = [this, &processor, &restored] (const juce::String& id)
            {
                auto* original = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (id));
                auto* copy     = dynamic_cast<juce::AudioParameterChoice*> (restored.apvts.getParameter (id));
                jassert (original != nullptr && copy != nullptr);
                expectEquals (copy->getIndex(), original->getIndex(), id);
            };

            expectFloatMatches (Params::inTrim);
            expectFloatMatches (Params::outGain);
            expectBoolMatches (Params::bypass);
            expectFloatMatches (Params::macroCleanHype);
            expectFloatMatches (Params::macroNaturalHardTune);
            expectFloatMatches (Params::macroDryWetSpace);
            expectFloatMatches (Params::quickCompIntensity);
            expectFloatMatches (Params::quickDeEssIntensity);
            expectFloatMatches (Params::mix);

            for (int i = 0; i < Params::numModuleSlots; ++i)
                expectBoolMatches (Params::moduleOnParamIds[static_cast<size_t> (i)]);

            // M4 parameters.
            expectChoiceMatches (Params::latencyMode);
            expectChoiceMatches (Params::key);
            expectChoiceMatches (Params::scale);
            expectChoiceMatches (Params::voiceRange);

            for (int i = 0; i < Params::numNoteMaskSlots; ++i)
                expectBoolMatches (Params::noteMaskParamIds[static_cast<size_t> (i)]);

            expectFloatMatches (Params::retuneSpeed);
            expectFloatMatches (Params::flexTune);
            expectFloatMatches (Params::humanize);
            expectFloatMatches (Params::amount);
            expectFloatMatches (Params::refTuning);

            expect (restored.isStudioMode(), "uiMode did not round-trip through save/restore");
        }

        beginTest ("Toggling uiMode leaves processBlock output bit-identical");
        {
            // Two identical processors with the full default chain running
            // (Pitch, Tone, Comp, De-Ess all on) get the same input; one of
            // them flips Quick/Studio every block. Ground rule 5: the audio
            // must not change at all.
            YoVoxAudioProcessor steady, toggled;

            for (auto* p : { &steady, &toggled })
            {
                setFloatParam (*p, Params::inTrim, 4.0f);
                setFloatParam (*p, Params::outGain, -2.0f);
                p->prepareToPlay (48000.0, 512);
            }

            juce::MidiBuffer midi;
            juce::Random random (1234);
            double phase = 0.0;
            bool identical = true;

            for (int block = 0; block < 40; ++block)
            {
                juce::AudioBuffer<float> a (2, 512), b (2, 512);

                for (int i = 0; i < 512; ++i)
                {
                    phase += juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
                    const float sample = 0.4f * (float) std::sin (phase) + 0.05f * (random.nextFloat() * 2.0f - 1.0f);
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        a.setSample (ch, i, sample);
                        b.setSample (ch, i, sample);
                    }
                }

                toggled.setStudioMode (block % 2 == 0);
                steady.processBlock (a, midi);
                toggled.processBlock (b, midi);

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 512; ++i)
                        identical = identical && juce::exactlyEqual (a.getSample (ch, i), b.getSample (ch, i));
            }

            expect (identical, "Quick/Studio toggling changed the audio");
        }
    }
};

// M4 acceptance tests (CLAUDE.md Section 4's M4 row): reported latency
// equals measured latency in both latencyMode settings, and the global Mix
// control never comb-filters because the "processed" and "dry" taps the
// chain blends are always read from the exact same delayed position
// (SPEC_DSP.md 6.3/7).
class ProcessorTestsM4 final : public juce::UnitTest
{
public:
    ProcessorTestsM4() : juce::UnitTest ("YoVoxAudioProcessor - M4", "YoVox") {}

    void runTest() override
    {
        beginTest ("Reported latency matches a measured impulse delay in both latency modes");
        {
            for (auto mode : { Params::LatencyMode::Low, Params::LatencyMode::HighQuality })
            {
                YoVoxAudioProcessor processor;

                auto* latencyChoice = dynamic_cast<juce::AudioParameterChoice*> (
                    processor.apvts.getParameter (Params::latencyMode));
                jassert (latencyChoice != nullptr);
                *latencyChoice = static_cast<int> (mode);

                processor.prepareToPlay (48000.0, 512);
                setBoolParam (processor, Params::moduleOnParamId (Params::ModuleSlot::Pitch), false);

                const int reportedLatency = processor.getLatencySamples();

                constexpr int totalSamples = 4096;
                std::vector<float> output (static_cast<size_t> (totalSamples), 0.0f);

                juce::MidiBuffer midi;
                int produced = 0;
                bool firstBlock = true;

                while (produced < totalSamples)
                {
                    const int thisBlock = juce::jmin (512, totalSamples - produced);
                    juce::AudioBuffer<float> buffer (2, thisBlock);
                    buffer.clear();

                    if (firstBlock)
                    {
                        buffer.setSample (0, 0, 1.0f);
                        buffer.setSample (1, 0, 1.0f);
                        firstBlock = false;
                    }

                    processor.processBlock (buffer, midi);

                    for (int i = 0; i < thisBlock; ++i)
                        output[static_cast<size_t> (produced + i)] = buffer.getSample (0, i);

                    produced += thisBlock;
                }

                // The loudest output sample is where the impulse came out.
                // (Not "the first sample above a threshold": the
                // oversampling filters are linear-phase, so they ring a
                // little just before the main peak.)
                int impulsePosition = -1;
                float loudest = 0.1f;
                for (int i = 0; i < totalSamples; ++i)
                {
                    if (std::abs (output[static_cast<size_t> (i)]) > loudest)
                    {
                        loudest = std::abs (output[static_cast<size_t> (i)]);
                        impulsePosition = i;
                    }
                }

                expect (impulsePosition >= 0, "no impulse found in the output");
                expectEquals (impulsePosition, reportedLatency,
                              "measured delay did not match getLatencySamples()");
            }
        }

        beginTest ("Mix blend does not comb-filter: output equals the input delayed by exactly the reported latency");
        {
            YoVoxAudioProcessor processor;
            isolatePitchStage (processor);
            processor.prepareToPlay (48000.0, 512);
            setBoolParam (processor, Params::moduleOnParamId (Params::ModuleSlot::Pitch), false);
            setFloatParam (processor, Params::mix, 50.0f);

            juce::Random random (99);
            juce::MidiBuffer midi;

            std::vector<float> inputHistoryCh0;
            std::vector<float> outputHistoryCh0;

            for (int block = 0; block < 6; ++block)
            {
                juce::AudioBuffer<float> buffer (2, 512);

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 512; ++i)
                    {
                        const float sample = random.nextFloat() * 2.0f - 1.0f;
                        buffer.getWritePointer (ch)[i] = sample;
                        if (ch == 0)
                            inputHistoryCh0.push_back (sample);
                    }

                processor.processBlock (buffer, midi);

                for (int i = 0; i < 512; ++i)
                    outputHistoryCh0.push_back (buffer.getSample (0, i));
            }

            const auto latency = static_cast<size_t> (processor.getLatencySamples());

            // Past the initial latency fill, output must equal the input
            // delayed by exactly `latency` samples at this (or any) Mix
            // value - with Pitch off, the "processed" and "dry" taps the
            // chain blends are the identical signal, so any comb-filtering
            // from misalignment would show up as a mismatch here.
            for (size_t i = latency + 64; i < outputHistoryCh0.size(); ++i)
                expectWithinAbsoluteError (outputHistoryCh0[i], inputHistoryCh0[i - latency], 1.0e-4f);
        }
    }
};

static ProcessorTests processorTests;
static ProcessorTestsM2 processorTestsM2;
static ProcessorTestsM4 processorTestsM4;

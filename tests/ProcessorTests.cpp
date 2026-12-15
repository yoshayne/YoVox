#include "PluginProcessor.h"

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
        beginTest ("Default parameters are a unity pass-through");
        {
            YoVoxAudioProcessor processor;
            processor.prepareToPlay (48000.0, 512);

            juce::AudioBuffer<float> buffer (2, 512);
            fillConstant (buffer, 0.5f);

            juce::MidiBuffer midi;
            processor.processBlock (buffer, midi);

            expect (allFinite (buffer));

            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    expectWithinAbsoluteError (buffer.getSample (ch, i), 0.5f, 1.0e-6f);
        }

        beginTest ("Bypass is a bit-exact pass-through regardless of gain settings");
        {
            YoVoxAudioProcessor processor;
            processor.prepareToPlay (48000.0, 512);

            setFloatParam (processor, Params::inTrim, 12.0f);
            setFloatParam (processor, Params::outGain, -8.0f);
            setBoolParam (processor, Params::bypass, true);

            juce::AudioBuffer<float> buffer (2, 512);
            fillConstant (buffer, 0.25f);

            juce::MidiBuffer midi;
            processor.processBlock (buffer, midi);

            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    expectEquals (buffer.getSample (ch, i), 0.25f);
        }

        beginTest ("Output gain parameter applies the expected linear gain once smoothing settles");
        {
            YoVoxAudioProcessor processor;
            processor.prepareToPlay (48000.0, 512);

            setFloatParam (processor, Params::outGain, 6.0f);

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

            for (int i = 0; i < Params::numModuleSlots; ++i)
                setBoolParam (processor, Params::moduleOnParamIds[static_cast<size_t> (i)], i % 2 == 0);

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

            expectFloatMatches (Params::inTrim);
            expectFloatMatches (Params::outGain);
            expectBoolMatches (Params::bypass);
            expectFloatMatches (Params::macroCleanHype);
            expectFloatMatches (Params::macroNaturalHardTune);
            expectFloatMatches (Params::macroDryWetSpace);
            expectFloatMatches (Params::quickCompIntensity);
            expectFloatMatches (Params::quickDeEssIntensity);

            for (int i = 0; i < Params::numModuleSlots; ++i)
                expectBoolMatches (Params::moduleOnParamIds[static_cast<size_t> (i)]);

            expect (restored.isStudioMode(), "uiMode did not round-trip through save/restore");
        }

        beginTest ("Toggling uiMode leaves processBlock output bit-identical");
        {
            YoVoxAudioProcessor processor;
            processor.prepareToPlay (48000.0, 512);

            setFloatParam (processor, Params::inTrim, 4.0f);
            setFloatParam (processor, Params::outGain, -2.0f);

            juce::MidiBuffer midi;

            // Run a few blocks so the gain smoothing settles before comparing.
            for (int block = 0; block < 4; ++block)
            {
                juce::AudioBuffer<float> warmup (2, 512);
                fillConstant (warmup, 0.4f);
                processor.processBlock (warmup, midi);
            }

            processor.setStudioMode (false);
            juce::AudioBuffer<float> quickBuffer (2, 512);
            fillConstant (quickBuffer, 0.4f);
            processor.processBlock (quickBuffer, midi);

            processor.setStudioMode (true);
            juce::AudioBuffer<float> studioBuffer (2, 512);
            fillConstant (studioBuffer, 0.4f);
            processor.processBlock (studioBuffer, midi);

            for (int ch = 0; ch < quickBuffer.getNumChannels(); ++ch)
                for (int i = 0; i < quickBuffer.getNumSamples(); ++i)
                    expectEquals (studioBuffer.getSample (ch, i), quickBuffer.getSample (ch, i));
        }
    }
};

static ProcessorTests processorTests;
static ProcessorTestsM2 processorTestsM2;

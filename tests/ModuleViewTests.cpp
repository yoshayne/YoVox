#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/ChainStrip.h"
#include "ui/EqGraph.h"
#include "ui/ModuleQuickViews.h"
#include "ui/ModuleStudioViews.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <vector>

// M6 UI acceptance tests (CLAUDE.md Section 4, M6a/M6b): Quick sliders and
// Studio band controls are the same parameter values, node drags change the
// same parameters as Quick, and switching mode keeps the curve. With
// YOVOX_SNAPSHOT_DIR set, also writes PNGs of every new view.
namespace
{
    constexpr double fs = 48000.0;

    float plainValue (YoVoxAudioProcessor& p, const juce::String& id)
    {
        return p.apvts.getRawParameterValue (id)->load();
    }

    void setPlain (YoVoxAudioProcessor& p, const juce::String& id, float v)
    {
        auto* param = p.apvts.getParameter (id);
        jassert (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (v));
    }

    template <typename T>
    T* findById (juce::Component& root, const juce::String& id)
    {
        return dynamic_cast<T*> (root.findChildWithID (id));
    }

    // Voice-like test audio: a 170 Hz harmonic tone with an 's'-like burst
    // of high noise every half second.
    void runAudio (YoVoxAudioProcessor& p, double seconds, bool pumpMessages)
    {
        juce::Random r (9);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> buffer (2, 512);
        const int blocks = (int) (seconds * fs / 512.0);
        int n = 0;

        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < 512; ++i, ++n)
            {
                double s = 0.0;
                for (int k = 1; k <= 25; ++k)
                    s += std::sin (juce::MathConstants<double>::twoPi * 170.0 * k * n / fs) / k;
                const bool hiss = (n % 24000) > 18000;
                const float noise = r.nextFloat() * 2.0f - 1.0f;
                const float sample = (float) (0.25 * s) + (hiss ? 0.25f * noise : 0.0f);
                buffer.setSample (0, i, sample);
                buffer.setSample (1, i, sample);
            }

            p.processBlock (buffer, midi);

            if (pumpMessages && b % 4 == 0)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        }
    }
}

class ModuleViewTestsM6 final : public juce::UnitTest
{
public:
    ModuleViewTestsM6() : juce::UnitTest ("Module views - M6", "YoVox") {}

    void runTest() override
    {
        juce::ScopedJuceInitialiser_GUI gui;

        beginTest ("Quick Tone sliders and the Studio band panel edit the very same parameters");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* quick = findById<ToneQuickView> (*editor, "toneQuickView");
            auto* studio = findById<ToneStudioView> (*editor, "toneStudioView");
            expect (quick != nullptr && studio != nullptr);

            if (quick != nullptr && studio != nullptr)
            {
                for (int q = 0; q < 4; ++q)
                {
                    const int band = Params::quickToneBands[(size_t) q];
                    const float value = -7.0f + 4.5f * (float) q;
                    quick->getSlider (q).setValue (value, juce::sendNotificationSync);
                    expectWithinAbsoluteError (plainValue (p, Params::eqBandParamId (band, "Gain")), value, 0.01f,
                                               "Quick slider " + juce::String (q));
                    expectWithinAbsoluteError (p.readToneSettings().bands[(size_t) band].gainDb, value, 0.01f);
                }

                // And the other way: a Studio-side change shows on the Quick slider.
                setPlain (p, Params::eqBandParamId (4, "Gain"), 3.5f);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50); // attachments update asynchronously
                expectWithinAbsoluteError ((float) quick->getSlider (3).getValue(), 3.5f, 0.01f);
            }
        }

        beginTest ("Dragging an EQ graph node changes the same frequency/gain parameters Quick uses");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            p.setStudioMode (true);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (960, 760);
            auto* studio = findById<ToneStudioView> (*editor, "toneStudioView");
            expect (studio != nullptr);

            if (studio != nullptr)
            {
                auto& graph = studio->getGraph();
                juce::MessageManager::getInstance()->runDispatchLoopUntil (80);

                const auto start = graph.getBandNodePosition (2);
                const juce::Point<float> end { graph.frequencyToX (4000.0f), graph.gainToY (6.0f) };
                auto source = juce::Desktop::getInstance().getMainMouseSource();
                const auto now = juce::Time::getCurrentTime();

                auto event = [&] (juce::Point<float> at, bool dragged)
                {
                    return juce::MouseEvent (source, at, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                             &graph, &graph, now, start, now, 1, dragged);
                };

                graph.mouseDown (event (start, false));
                graph.mouseDrag (event (end, true));
                graph.mouseUp (event (end, true));

                expectEquals (studio->getSelectedBand(), 2);
                expectWithinAbsoluteError (plainValue (p, Params::eqBandParamId (2, "Freq")), 4000.0f, 60.0f);
                expectWithinAbsoluteError (plainValue (p, Params::eqBandParamId (2, "Gain")), 6.0f, 0.2f);

                // Quick's High Mid slider is band 3 (index 2): it now reads the dragged gain.
                if (auto* quick = findById<ToneQuickView> (*editor, "toneQuickView"))
                {
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                    expectWithinAbsoluteError ((float) quick->getSlider (2).getValue(), plainValue (p, Params::eqBandParamId (2, "Gain")), 0.01f);
                }

                // Switching modes keeps the curve: the same settings in both.
                const auto before = p.readToneSettings();
                p.setStudioMode (false);
                p.setStudioMode (true);
                const auto after = p.readToneSettings();
                expectWithinAbsoluteError (ToneEQ::responseDb (after, 4000.0, fs), ToneEQ::responseDb (before, 4000.0, fs), 1.0e-9);
            }
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the M6 module views");
        {
            YoVoxAudioProcessor p;
            setPlain (p, Params::eqHpOn, 1.0f);
            setPlain (p, Params::eqBandParamId (1, "Gain"), -3.0f);
            setPlain (p, Params::eqBandParamId (2, "Gain"), 4.0f);
            setPlain (p, Params::eqBandParamId (4, "Gain"), 5.0f);
            setPlain (p, Params::quickCompIntensity, 100.0f);
            setPlain (p, Params::quickDeEssIntensity, 100.0f);
            setPlain (p, Params::dsThresh, -40.0f);
            p.prepareToPlay (fs, 512);

            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (960, 760);
            editor->addToDesktop (0);
            editor->setVisible (true);
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");
            expect (strip != nullptr);

            struct Shot { Params::ModuleSlot slot; bool studio; const char* name; };
            for (const auto& shot : { Shot { Params::ModuleSlot::Tone, false, "m6-tone-quick" },
                                      Shot { Params::ModuleSlot::Tone, true, "m6-tone-studio" },
                                      Shot { Params::ModuleSlot::Comp, false, "m6-comp-quick" },
                                      Shot { Params::ModuleSlot::Comp, true, "m6-comp-studio" },
                                      Shot { Params::ModuleSlot::DeEss, false, "m6-deess-quick" },
                                      Shot { Params::ModuleSlot::DeEss, true, "m6-deess-studio" } })
            {
                p.setStudioMode (shot.studio);
                if (strip != nullptr)
                    strip->setSelectedModule (shot.slot);

                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                runAudio (p, 1.6, true); // ends inside an 's' burst

                const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
                juce::File file (snapshotDir + "/" + shot.name + ".png");
                file.deleteFile();
                if (auto stream = file.createOutputStream())
                    juce::PNGImageFormat().writeImageToStream (image, *stream);
                expect (file.existsAsFile());
            }

            editor->removeFromDesktop();
        }
    }
};

static ModuleViewTestsM6 moduleViewTestsM6;

//==============================================================================
// M7 UI checks: every module has a view in both modes, Easy Controls are
// Quick-only views of the three macro parameters, the latency readout shows
// the engine's reported latency, and the Space Reverb/Delay selector is
// presentation-only. With YOVOX_SNAPSHOT_DIR set, also writes PNGs.
class ModuleViewTestsM7 final : public juce::UnitTest
{
public:
    ModuleViewTestsM7() : juce::UnitTest ("Module views - M7", "YoVox") {}

    void runTest() override
    {
        juce::ScopedJuceInitialiser_GUI gui;

        beginTest ("Saturate and Space have a view in each mode, and only the right one is visible");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");
            expect (strip != nullptr);

            struct Case { Params::ModuleSlot slot; const char* quickId; const char* studioId; };
            for (const auto& c : { Case { Params::ModuleSlot::Saturate, "saturateQuickView", "saturateStudioView" },
                                   Case { Params::ModuleSlot::Space, "spaceQuickView", "spaceStudioView" } })
            {
                auto* quick = editor->findChildWithID (c.quickId);
                auto* studio = editor->findChildWithID (c.studioId);
                expect (quick != nullptr && studio != nullptr, c.quickId);
                if (strip == nullptr || quick == nullptr || studio == nullptr)
                    continue;

                strip->setSelectedModule (c.slot);
                for (const bool studioMode : { false, true, false })
                {
                    p.setStudioMode (studioMode);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    expect (quick->isVisible() == ! studioMode, c.quickId);
                    expect (studio->isVisible() == studioMode, c.studioId);
                    expect (! quick->getBounds().isEmpty() || studioMode);
                    expect (! studio->getBounds().isEmpty() || ! studioMode);
                }
            }
        }

        beginTest ("Easy Controls: shown in Quick only, and the knobs are the three macro parameters");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* easy = findById<EasyControls> (*editor, "easyControls");
            expect (easy != nullptr);

            if (easy != nullptr)
            {
                p.setStudioMode (false);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                expect (easy->isVisible());
                p.setStudioMode (true);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                expect (! easy->isVisible());

                const juce::String ids[] = { Params::macroCleanHype, Params::macroNaturalHardTune, Params::macroDryWetSpace };
                for (int k = 0; k < 3; ++k)
                {
                    const float value = 20.0f + 25.0f * (float) k;
                    easy->getKnob (k).setValue (value, juce::sendNotificationSync);
                    expectWithinAbsoluteError (plainValue (p, ids[k]), value, 0.05f, ids[k]);
                }

                // Moving a macro never touches the user's own values (ground rule 2).
                expectWithinAbsoluteError (plainValue (p, Params::revMix), Params::revMixDefault, 1.0e-4f);
                expectWithinAbsoluteError (plainValue (p, Params::satDrive), Params::satDriveDefault, 1.0e-4f);
            }
        }

        beginTest ("Latency readout shows the engine's reported latency, and the Space selector is presentation-only");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (120); // timer at 30 Hz

            auto* label = findById<juce::Label> (*editor, "latencyLabel");
            expect (label != nullptr);
            if (label != nullptr)
            {
                const auto expected = "Latency " + juce::String (1000.0 * p.getLatencySamples() / fs, 1) + " ms";
                expectEquals (label->getText(), expected);
            }

            std::vector<float> before;
            for (auto* param : p.getParameters())
                before.push_back (param->getValue());

            p.apvts.state.setProperty (Params::spaceQuickSideProperty, 1, nullptr);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
            p.apvts.state.setProperty (Params::spaceQuickSideProperty, 0, nullptr);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (40);

            size_t i = 0;
            for (auto* param : p.getParameters())
                expectEquals (param->getValue(), before[i++], param->getName (40));
            expectEquals (p.getLatencySamples(), p.getTotalLatencySamples (Params::LatencyMode::Low));
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the M7 module views");
        {
            YoVoxAudioProcessor p;
            setPlain (p, Params::satDrive, 45.0f);
            p.prepareToPlay (fs, 512);

            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");
            expect (strip != nullptr);

            struct Shot { Params::ModuleSlot slot; bool studio; int spaceSide; const char* name; };
            for (const auto& shot : { Shot { Params::ModuleSlot::Saturate, false, 0, "m7-saturate-quick" },
                                      Shot { Params::ModuleSlot::Saturate, true, 0, "m7-saturate-studio" },
                                      Shot { Params::ModuleSlot::Space, false, 0, "m7-space-quick-reverb" },
                                      Shot { Params::ModuleSlot::Space, false, 1, "m7-space-quick-delay" },
                                      Shot { Params::ModuleSlot::Space, true, 0, "m7-space-studio" },
                                      Shot { Params::ModuleSlot::Pitch, false, 0, "m7-pitch-quick" } })
            {
                p.setStudioMode (shot.studio);
                p.apvts.state.setProperty (Params::spaceQuickSideProperty, shot.spaceSide, nullptr);
                if (strip != nullptr)
                    strip->setSelectedModule (shot.slot);

                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                runAudio (p, 1.0, true); // voice-like tone: ducking and meters move

                const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
                juce::File file (snapshotDir + "/" + shot.name + ".png");
                file.deleteFile();
                if (auto stream = file.createOutputStream())
                    juce::PNGImageFormat().writeImageToStream (image, *stream);
                expect (file.existsAsFile());
            }

            editor->removeFromDesktop();
        }
    }
};

static ModuleViewTestsM7 moduleViewTestsM7;

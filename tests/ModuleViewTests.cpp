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

    // Runs the message loop until the condition is true, or up to maxMs.
    // Shared cloud machines can deliver UI timer ticks late, so a test that
    // waits for a timer-driven display must not rely on a fixed short wait.
    template <typename Condition>
    bool waitUntil (Condition condition, int maxMs = 3000)
    {
        for (int waited = 0; waited < maxMs && ! condition(); waited += 20)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        return condition();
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
                for (int q = 0; q < Params::numQuickToneSliders; ++q)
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
                expectWithinAbsoluteError ((float) quick->getSlider (4).getValue(), 3.5f, 0.01f); // Air = band 5 = the fifth slider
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
            auto* label = findById<juce::Label> (*editor, "latencyLabel");
            expect (label != nullptr);
            if (label != nullptr)
            {
                const auto expected = "Latency " + juce::String (1000.0 * p.getLatencySamples() / fs, 1) + " ms";
                waitUntil ([&] { return label->getText() == expected; });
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

//==============================================================================
// M8: the Cleanup views, EQ hard borders, the visible compressor link, the
// one-knob de-esser and the Studio strip summaries (SPEC_UI.md 2.1-2.3).
class ModuleViewTestsM8 final : public juce::UnitTest
{
public:
    ModuleViewTestsM8() : juce::UnitTest ("Module views - M8", "YoVox") {}

    void runTest() override
    {
        juce::ScopedJuceInitialiser_GUI gui;

        beginTest ("Cleanup has a view in each mode; the Quick knobs are Noise = Gate Range, Plosives, Breaths");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");
            auto* quick = findById<CleanupQuickView> (*editor, "cleanupQuickView");
            auto* studio = editor->findChildWithID ("cleanupStudioView");
            expect (strip != nullptr && quick != nullptr && studio != nullptr);

            if (strip != nullptr && quick != nullptr && studio != nullptr)
            {
                strip->setSelectedModule (Params::ModuleSlot::Cleanup);
                for (const bool studioMode : { false, true, false })
                {
                    p.setStudioMode (studioMode);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    expect (quick->isVisible() == ! studioMode);
                    expect (studio->isVisible() == studioMode);
                }

                const juce::String ids[] = { Params::gateRange, Params::plosiveAmount, Params::breathAmount };
                const float values[] = { 12.0f, 40.0f, 6.0f };
                for (int k = 0; k < 3; ++k)
                {
                    quick->getKnob (k).setValue (values[k], juce::sendNotificationSync);
                    expectWithinAbsoluteError (plainValue (p, ids[k]), values[k], 0.05f, ids[k]);
                }
            }
        }

        beginTest ("EQ hard borders: a band can never leave its zone - by parameter, by graph drag, or from an old project");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);

            for (int b = 0; b < Params::numEqBands; ++b)
            {
                const auto& zone = Params::eqBandZones[(size_t) b];
                const auto id = Params::eqBandParamId (b, "Freq");
                setPlain (p, id, 20000.0f);
                expectWithinAbsoluteError (plainValue (p, id), zone.maxHz, 0.5f, id + " top");
                setPlain (p, id, 20.0f);
                expectWithinAbsoluteError (plainValue (p, id), zone.minHz, 0.5f, id + " bottom");
                setPlain (p, id, Params::eqBandDefaults[(size_t) b].freqHz);
            }

            // Drag band 2 (Low Mid) far into band 3's area: it stops at its 2 kHz border.
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            if (auto* toneStudio = findById<ToneStudioView> (*editor, "toneStudioView"))
            {
                p.setStudioMode (true);
                if (auto* strip = findById<ChainStrip> (*editor, "chainStrip"))
                    strip->setSelectedModule (Params::ModuleSlot::Tone);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (80);

                auto& graph = toneStudio->getGraph();
                const auto start = graph.getBandNodePosition (1);
                const juce::Point<float> end { graph.frequencyToX (6000.0f), graph.gainToY (4.0f) };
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

                expectWithinAbsoluteError (plainValue (p, Params::eqBandParamId (1, "Freq")), 2000.0f, 1.0f);
                expectWithinAbsoluteError (plainValue (p, Params::eqBandParamId (1, "Gain")), 4.0f, 0.2f);
            }

            // An older project with Low Mid at 4 kHz loads with it clamped to 2 kHz.
            juce::MemoryBlock saved;
            p.getStateInformation (saved);
            auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
            expect (xml != nullptr);
            if (xml != nullptr)
            {
                for (auto* child : xml->getChildIterator())
                    if (child->getStringAttribute ("id") == Params::eqBandParamId (1, "Freq"))
                        child->setAttribute ("value", 4000.0);

                juce::MemoryBlock edited;
                juce::AudioProcessor::copyXmlToBinary (*xml, edited);
                YoVoxAudioProcessor reopened;
                reopened.setStateInformation (edited.getData(), (int) edited.getSize());
                expectWithinAbsoluteError (plainValue (reopened, Params::eqBandParamId (1, "Freq")), 2000.0f, 1.0f);
            }
        }

        beginTest ("Compressor link: Quick shows Studio values next to what the engine uses now; 'Use fully' sets 100%");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* quick = findById<CompQuickView> (*editor, "compQuickView");
            expect (quick != nullptr);

            runAudio (p, 0.1, false);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (80);

            // Default intensity 65%: ratio 4:1 scales to 1 + 3 x 0.65 = 2.95:1.
            expectWithinAbsoluteError (p.getCompEffectiveRatio(), 2.95f, 0.01f);
            expectWithinAbsoluteError (p.getCompEffectiveThresholdDb(), Params::compThreshDefaultDb, 0.01f);
            if (quick != nullptr)
                expectEquals (quick->getLinkText(), CompQuickView::makeLinkText (4.0f, -18.0f, p.getCompEffectiveRatio(),
                                                                                  p.getCompEffectiveThresholdDb()));

            // The Studio button.
            p.setStudioMode (true);
            if (auto* strip = findById<ChainStrip> (*editor, "chainStrip"))
                strip->setSelectedModule (Params::ModuleSlot::Comp);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (80);

            juce::TextButton* useFully = nullptr;
            if (auto* studio = editor->findChildWithID ("compStudioView"))
                for (auto* child : studio->getChildren())
                    if (auto* b = dynamic_cast<juce::TextButton*> (child))
                        if (b->getButtonText().startsWith ("Use these"))
                            useFully = b;

            expect (useFully != nullptr && useFully->isEnabled());
            if (useFully != nullptr)
            {
                useFully->triggerClick();
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                expectWithinAbsoluteError (plainValue (p, Params::quickCompIntensity), 100.0f, 0.01f);
                runAudio (p, 0.05, false);
                expectWithinAbsoluteError (p.getCompEffectiveRatio(), 4.0f, 0.001f);
                expectWithinAbsoluteError (plainValue (p, Params::compRatio), 4.0f, 1.0e-4f); // the user's value is untouched
            }
        }

        beginTest ("De-esser: one knob in both modes - Studio's only control is the same Sibilance parameter");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* studio = findById<DeEssStudioView> (*editor, "deEssStudioView");
            expect (studio != nullptr);

            if (studio != nullptr)
            {
                int sliders = 0, combos = 0;
                for (auto* child : studio->getChildren())
                {
                    sliders += dynamic_cast<juce::Slider*> (child) != nullptr ? 1 : 0;
                    combos += dynamic_cast<juce::ComboBox*> (child) != nullptr ? 1 : 0;
                }
                expectEquals (sliders, 1);
                expectEquals (combos, 0);

                studio->getSibilanceKnob().setValue (72.0, juce::sendNotificationSync);
                expectWithinAbsoluteError (plainValue (p, Params::quickDeEssIntensity), 72.0f, 0.05f);
            }
        }

        beginTest ("Studio strip: every tab shows a live summary in Studio only");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");
            expect (strip != nullptr);

            if (strip != nullptr)
            {
                p.setStudioMode (false);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                expect (! strip->isShowingSummaries());

                setPlain (p, Params::gateRange, 12.0f);
                setPlain (p, Params::moduleOnParamId (Params::ModuleSlot::Space), 0.0f);
                p.setStudioMode (true);
                waitUntil ([&] { return strip->isShowingSummaries()
                                     && strip->getSummary (Params::ModuleSlot::Cleanup) == "Gate 12 dB"
                                     && strip->getSummary (Params::ModuleSlot::Space) == "Off"; });
                expect (strip->isShowingSummaries());

                const auto dot = juce::String::fromUTF8 (" \xc2\xb7 ");
                expectEquals (strip->getSummary (Params::ModuleSlot::Cleanup), juce::String ("Gate 12 dB"));
                expectEquals (strip->getSummary (Params::ModuleSlot::Pitch), "Chrom" + dot + "20 ms");
                expectEquals (strip->getSummary (Params::ModuleSlot::Tone), juce::String ("Flat"));
                expectEquals (strip->getSummary (Params::ModuleSlot::Saturate), juce::String ("Tape 20"));
                expectEquals (strip->getSummary (Params::ModuleSlot::Space), juce::String ("Off"));
                expect (strip->getSummary (Params::ModuleSlot::Comp).startsWith ("65%"));
            }
        }

        beginTest ("Exciter: an Excite knob in Saturate Quick and Studio, both views of the same satExcite parameter");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* quick = findById<SaturateQuickView> (*editor, "saturateQuickView");
            auto* studio = findById<SaturateStudioView> (*editor, "saturateStudioView");
            expect (quick != nullptr && studio != nullptr);

            if (quick != nullptr && studio != nullptr)
            {
                expectWithinAbsoluteError ((float) quick->getExciteKnob().getValue(), Params::satExciteDefault, 1.0e-4f);
                quick->getExciteKnob().setValue (35.0, juce::sendNotificationSync);
                expectWithinAbsoluteError (plainValue (p, Params::satExcite), 35.0f, 0.05f);

                juce::MessageManager::getInstance()->runDispatchLoopUntil (50); // attachments update asynchronously
                expectWithinAbsoluteError ((float) studio->getExciteKnob().getValue(), 35.0f, 0.05f);
                studio->getExciteKnob().setValue (60.0, juce::sendNotificationSync);
                expectWithinAbsoluteError (plainValue (p, Params::satExcite), 60.0f, 0.05f);

                // The exciter is its own knob, not a Type (the types are Tape, Tube,
                // Soft Clip, and from M11 Grit, Rich Tube and Warm Tape).
                expectEquals (Params::satTypeChoices.size(), Params::numSatTypes);
                expect (! Params::satTypeChoices.joinIntoString (" ").containsIgnoreCase ("excit"));
                expectEquals (Params::satTypeChoices[0] + "/" + Params::satTypeChoices[1] + "/" + Params::satTypeChoices[2],
                              juce::String ("Tape/Tube/Soft Clip"));
            }
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the M8 views");
        {
            YoVoxAudioProcessor p;
            setPlain (p, Params::gateRange, 12.0f);
            setPlain (p, Params::plosiveAmount, 50.0f);
            setPlain (p, Params::breathAmount, 8.0f);
            setPlain (p, Params::satExcite, 40.0f);
            p.prepareToPlay (fs, 512);

            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");
            auto* toneStudio = findById<ToneStudioView> (*editor, "toneStudioView");

            struct Shot { Params::ModuleSlot slot; bool studio; const char* name; };
            for (const auto& shot : { Shot { Params::ModuleSlot::Cleanup, false, "m8-cleanup-quick" },
                                      Shot { Params::ModuleSlot::Cleanup, true, "m8-cleanup-studio" },
                                      Shot { Params::ModuleSlot::Comp, false, "m8-comp-quick" },
                                      Shot { Params::ModuleSlot::Comp, true, "m8-comp-studio" },
                                      Shot { Params::ModuleSlot::DeEss, true, "m8-deess-studio" },
                                      Shot { Params::ModuleSlot::Tone, true, "m8-tone-studio-zone" },
                                      Shot { Params::ModuleSlot::Saturate, false, "exciter-saturate-quick" },
                                      Shot { Params::ModuleSlot::Saturate, true, "exciter-saturate-studio" } })
            {
                p.setStudioMode (shot.studio);
                if (strip != nullptr)
                    strip->setSelectedModule (shot.slot);
                if (toneStudio != nullptr && shot.slot == Params::ModuleSlot::Tone)
                    toneStudio->selectBand (1);

                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                runAudio (p, 1.0, true);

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

static ModuleViewTestsM8 moduleViewTestsM8;

//==============================================================================
class ModuleViewTestsM9 final : public juce::UnitTest
{
public:
    ModuleViewTestsM9() : juce::UnitTest ("Module views - M9", "YoVox") {}

    void runTest() override
    {
        beginTest ("Width has a view in each mode, between Saturate and Space in the strip");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");
            auto* quick = findById<WidthQuickView> (*editor, "widthQuickView");
            auto* studio = findById<WidthStudioView> (*editor, "widthStudioView");
            expect (strip != nullptr && quick != nullptr && studio != nullptr);

            expect (static_cast<int> (Params::ModuleSlot::Width) == static_cast<int> (Params::ModuleSlot::Saturate) + 1);
            // From M11 the FX module sits between Width and Space.
            expect (static_cast<int> (Params::ModuleSlot::Fx) == static_cast<int> (Params::ModuleSlot::Width) + 1);
            expect (static_cast<int> (Params::ModuleSlot::Space) == static_cast<int> (Params::ModuleSlot::Fx) + 1);
            expectEquals (Params::moduleDisplayNames[(size_t) Params::ModuleSlot::Width], juce::String ("Width"));

            if (strip != nullptr && quick != nullptr && studio != nullptr)
            {
                strip->setSelectedModule (Params::ModuleSlot::Width);
                for (const bool studioMode : { false, true, false })
                {
                    p.setStudioMode (studioMode);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    expect (quick->isVisible() == ! studioMode);
                    expect (studio->isVisible() == studioMode);
                }
            }
        }

        beginTest ("Quick Double / Width and the Studio knobs are views of the same parameters");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* quick = findById<WidthQuickView> (*editor, "widthQuickView");
            auto* studio = findById<WidthStudioView> (*editor, "widthStudioView");
            expect (quick != nullptr && studio != nullptr);

            if (quick != nullptr && studio != nullptr)
            {
                quick->getKnob (0).setValue (45.0, juce::sendNotificationSync);
                quick->getKnob (1).setValue (70.0, juce::sendNotificationSync);
                expectWithinAbsoluteError (plainValue (p, Params::dblAmount), 45.0f, 0.05f);
                expectWithinAbsoluteError (plainValue (p, Params::stereoSpread), 70.0f, 0.05f);

                waitUntil ([&] { return std::abs (studio->getKnob (WidthStudioView::amount).getValue() - 45.0) < 0.05; });
                expectWithinAbsoluteError ((float) studio->getKnob (WidthStudioView::amount).getValue(), 45.0f, 0.05f);
                expectWithinAbsoluteError ((float) studio->getKnob (WidthStudioView::spread).getValue(), 70.0f, 0.05f);

                studio->getKnob (WidthStudioView::detune).setValue (12.0, juce::sendNotificationSync);
                studio->getKnob (WidthStudioView::delay).setValue (30.0, juce::sendNotificationSync);
                expectWithinAbsoluteError (plainValue (p, Params::dblDetune), 12.0f, 0.05f);
                expectWithinAbsoluteError (plainValue (p, Params::dblDelay), 30.0f, 0.05f);
            }
        }

        beginTest ("The mono-safety meter shows the engine's correlation; the strip summary is live");
        {
            YoVoxAudioProcessor p;
            setPlain (p, Params::dblAmount, 60.0f);
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* studio = findById<WidthStudioView> (*editor, "widthStudioView");
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");
            expect (studio != nullptr && strip != nullptr);

            if (studio != nullptr && strip != nullptr)
            {
                p.setStudioMode (true);
                strip->setSelectedModule (Params::ModuleSlot::Width);
                runAudio (p, 1.5, true);
                const float engine = p.getWidthCorrelation();
                waitUntil ([&] { return std::abs (studio->getShownCorrelation() - engine) < 0.01f; });
                logMessage ("  engine correlation " + juce::String (engine, 3) + ", meter shows "
                            + juce::String (studio->getShownCorrelation(), 3));
                expectLessThan (engine, 0.95f, "the doubles make the output wider than mono");
                expectWithinAbsoluteError (studio->getShownCorrelation(), engine, 0.01f);

                const auto dot = juce::String::fromUTF8 (" \xc2\xb7 ");
                waitUntil ([&] { return strip->getSummary (Params::ModuleSlot::Width) == "Dbl 60%" + dot + "W 100"; });
                expectEquals (strip->getSummary (Params::ModuleSlot::Width), "Dbl 60%" + dot + "W 100");
            }
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the M9 views");
        {
            YoVoxAudioProcessor p;
            setPlain (p, Params::dblAmount, 55.0f);
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            auto* strip = findById<ChainStrip> (*editor, "chainStrip");

            for (const bool studioMode : { false, true })
            {
                p.setStudioMode (studioMode);
                if (strip != nullptr)
                    strip->setSelectedModule (Params::ModuleSlot::Width);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                runAudio (p, 1.5, true);

                const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
                juce::File file (snapshotDir + (studioMode ? "/m9-width-studio.png" : "/m9-width-quick.png"));
                file.deleteFile();
                if (auto stream = file.createOutputStream())
                    juce::PNGImageFormat().writeImageToStream (image, *stream);
                expect (file.existsAsFile());
            }

            editor->removeFromDesktop();
        }
    }
};

static ModuleViewTestsM9 moduleViewTestsM9;

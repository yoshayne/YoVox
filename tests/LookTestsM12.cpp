#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ModulePresets.h"
#include "ui/ChainStrip.h"
#include "ui/EditorWidgets.h"
#include "ui/PitchOrb.h"
#include "ui/Theme.h"

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <functional>
#include <vector>

// M12a acceptance tests: the new look (Silver default, Black in Settings),
// the scaled fixed-aspect window, Quick's all-modules layout and the
// Settings page. The look and the window size are presentation only: they
// never touch a parameter, the saved state or a sample of audio
// (CLAUDE.md ground rules 5 and 6).
namespace
{
    constexpr double fs = 48000.0;
    constexpr int blockSize = 256;

    std::vector<float> voiceLike (int n)
    {
        juce::Random r (11);
        std::vector<float> v ((size_t) n);
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            phase += juce::MathConstants<double>::twoPi * 196.0 * (1.0 + 0.008 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * t)) / fs;
            const double env = 0.55 + 0.45 * std::sin (juce::MathConstants<double>::twoPi * 1.3 * t);
            v[(size_t) i] = (float) (0.4 * env * (std::sin (phase) + 0.4 * std::sin (2.0 * phase)))
                          + 0.01f * (r.nextFloat() * 2.0f - 1.0f);
        }
        return v;
    }

    // Renders [start, start + count) of the input and appends the left channel.
    void renderPart (YoVoxAudioProcessor& p, const std::vector<float>& in, int start, int count, std::vector<float>& out)
    {
        for (int pos = start; pos < start + count; pos += blockSize)
        {
            const int n = juce::jmin (blockSize, start + count - pos);
            juce::AudioBuffer<float> buffer (2, n);
            buffer.copyFrom (0, 0, in.data() + pos, n);
            buffer.copyFrom (1, 0, in.data() + pos, n);
            juce::MidiBuffer midi;
            p.processBlock (buffer, midi);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + n);
        }
    }

    std::vector<float> parameterValues (YoVoxAudioProcessor& p)
    {
        std::vector<float> values;
        for (auto* param : p.getParameters())
            values.push_back (param->getValue());
        return values;
    }

    template <typename Condition>
    bool waitFor (Condition condition, int maxMs = 3000)
    {
        for (int waited = 0; waited < maxMs && ! condition(); waited += 20)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        return condition();
    }

    juce::Component* findDeep (juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            return &root;
        for (auto* child : root.getChildren())
            if (auto* found = findDeep (*child, id))
                return found;
        return nullptr;
    }

    void writeSnapshot (juce::Component& c, const juce::String& dir, const juce::String& name)
    {
        const auto image = c.createComponentSnapshot (c.getLocalBounds());
        juce::File file (dir + "/" + name + ".png");
        file.deleteFile();
        if (auto stream = file.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (image, *stream);
    }

    const char* quickViewIds[] = { "cleanupQuickView", "toneQuickView", "compQuickView", "deEssQuickView",
                                   "saturateQuickView", "widthQuickView", "fxQuickView", "spaceQuickView" };
    const char* studioViewIds[] = { "cleanupStudioView", "toneStudioView", "compStudioView", "deEssStudioView",
                                    "saturateStudioView", "widthStudioView", "fxStudioView", "spaceStudioView" };
}

class LookTestsM12 final : public juce::UnitTest
{
public:
    LookTestsM12() : juce::UnitTest ("Look and layout - M12a", "YoVox") {}

    void runTest() override
    {
        juce::ScopedJuceInitialiser_GUI gui;
        const auto lookBefore = YoVoxTheme::getLook();


        beginTest ("Knob and slider values use the look's text colour, in both looks");
        {
            YoVoxAudioProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            for (auto look : { YoVoxTheme::Look::silver, YoVoxTheme::Look::black, YoVoxTheme::Look::silver })
            {
                YoVoxTheme::setLook (look, false);
                int checked = 0, wrong = 0;
                std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
                {
                    if (auto* s = dynamic_cast<juce::Slider*> (&c))
                        for (auto* child : s->getChildren())
                            if (auto* label = dynamic_cast<juce::Label*> (child))
                            {
                                ++checked;
                                if (label->findColour (juce::Label::textColourId) != YoVoxTheme::palette().text)
                                    ++wrong;
                            }
                    for (auto* child : c.getChildren())
                        visit (*child);
                };
                visit (*editor);
                expectGreaterThan (checked, 40, "value boxes found");
                expectEquals (wrong, 0, "value boxes not in the look's text colour");
            }
        }

        beginTest ("Silver and Black are two palettes; text stays readable on panels and screens in both");
        {
            for (auto look : { YoVoxTheme::Look::silver, YoVoxTheme::Look::black })
            {
                const auto& p = YoVoxTheme::paletteFor (look);
                expect (p.light == (look == YoVoxTheme::Look::silver));
                auto contrast = [] (juce::Colour a, juce::Colour b)
                {
                    return std::abs (a.getPerceivedBrightness() - b.getPerceivedBrightness());
                };
                expectGreaterThan (contrast (p.text, p.panel), 0.6f, "text on panels");
                expectGreaterThan (contrast (p.textDim, p.panel), 0.35f, "labels on panels");
                expectGreaterThan (contrast (p.screenText, p.screen), 0.6f, "text on screens");
                expectGreaterThan (contrast (p.accentText, p.panel), 0.25f, "gold text on panels");
                expectGreaterThan (contrast (p.buttonText, p.button), 0.5f, "button text");
                expectGreaterThan (contrast (p.fieldText, p.field), 0.5f, "menu text");
            }

            // Value glow: brighter/hotter as the value rises.
            using G = YoVoxTheme::Glow;
            expect (YoVoxTheme::glowColour (G::heat, 1.0f).getRed() > YoVoxTheme::glowColour (G::heat, 1.0f).getGreen() * 2,
                    "full Drive glows red-orange");
            expect (YoVoxTheme::glowColour (G::air, 1.0f).getBlue() > YoVoxTheme::glowColour (G::air, 0.0f).getBlue(),
                    "Excite glows towards icy white");
            expect (YoVoxTheme::glowColour (G::tone, 1.0f).getPerceivedBrightness()
                        > YoVoxTheme::glowColour (G::tone, 0.0f).getPerceivedBrightness(), "Tone glows brighter");
            expect (YoVoxTheme::glowColour (G::bipolar, -1.0f).getBlue() > YoVoxTheme::glowColour (G::bipolar, 1.0f).getBlue(),
                    "an EQ cut glows cool, a boost warm");
        }

        beginTest ("Switching the look changes no parameter, no saved state and no sample of audio");
        {
            YoVoxAudioProcessor a, b;
            for (auto* p : { &a, &b })
            {
                p->setPlayConfigDetails (2, 2, fs, blockSize);
                p->prepareToPlay (fs, blockSize);
            }

            std::unique_ptr<juce::AudioProcessorEditor> editor (b.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            expect (ed != nullptr);
            if (ed == nullptr)
                return;
            ed->getSettingsView().persistLook = false;
            ed->showPage (YoVoxAudioProcessorEditor::Page::settings);

            const auto in = voiceLike ((int) (fs * 1.2));
            const int half = (int) in.size() / 2;
            std::vector<float> outA, outB;
            renderPart (a, in, 0, half, outA);
            renderPart (b, in, 0, half, outB);

            const auto paramsBefore = parameterValues (b);
            const auto stateBefore = b.apvts.copyState().toXmlString();

            ed->getSettingsView().getBlackButton().triggerClick();
            waitFor ([] { return YoVoxTheme::getLook() == YoVoxTheme::Look::black; });
            expect (YoVoxTheme::getLook() == YoVoxTheme::Look::black, "Black look is on");
            ed->getSettingsView().getSilverButton().triggerClick();
            waitFor ([] { return YoVoxTheme::getLook() == YoVoxTheme::Look::silver; });
            ed->getSettingsView().getBlackButton().triggerClick();
            waitFor ([] { return YoVoxTheme::getLook() == YoVoxTheme::Look::black; });

            renderPart (a, in, half, (int) in.size() - half, outA);
            renderPart (b, in, half, (int) in.size() - half, outB);

            expect (parameterValues (b) == paramsBefore, "no parameter moved");
            expectEquals (b.apvts.copyState().toXmlString(), stateBefore, "the saved state is the same");

            bool identical = outA.size() == outB.size();
            for (size_t i = 0; identical && i < outA.size(); ++i)
                identical = outA[i] == outB[i];
            expect (identical, "audio is bit-identical with and without the look switch");

            YoVoxTheme::setLook (YoVoxTheme::Look::silver, false);
        }

        beginTest ("Quick shows every module at once; Studio shows one; Settings hides the chain");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, blockSize);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip"));
            expect (ed != nullptr && strip != nullptr);
            if (ed == nullptr || strip == nullptr)
                return;

            p.setStudioMode (false);
            waitFor ([&] { return ! strip->isVisible(); });
            for (auto* id : quickViewIds)
                expect (findDeep (*editor, id) != nullptr && findDeep (*editor, id)->isVisible(), id);
            for (auto* id : studioViewIds)
                expect (! findDeep (*editor, id)->isVisible(), id);
            expect (findDeep (*editor, "pitchOrb")->isVisible(), "the orb");
            expect (findDeep (*editor, "keyScalePicker")->isShowing() || findDeep (*editor, "keyScalePicker")->isVisible(), "key picker");
            expect (findDeep (*editor, "easyControls")->isVisible(), "Easy Macros");
            for (int g = 0; g < ModulePresets::numGroups; ++g)
                expect (findDeep (*editor, "presetButton" + ModulePresets::groupName ((ModulePresets::Group) g))->isVisible());

            // No two Quick module views overlap.
            for (size_t i = 0; i < std::size (quickViewIds); ++i)
                for (size_t j = i + 1; j < std::size (quickViewIds); ++j)
                    expect (! findDeep (*editor, quickViewIds[i])->getBounds().intersects (findDeep (*editor, quickViewIds[j])->getBounds()),
                            juce::String (quickViewIds[i]) + " overlaps " + quickViewIds[j]);

            p.setStudioMode (true);
            waitFor ([&] { return strip->isVisible(); });
            strip->setSelectedModule (Params::ModuleSlot::Space);
            int visibleStudio = 0;
            for (auto* id : studioViewIds)
                visibleStudio += findDeep (*editor, id)->isVisible() ? 1 : 0;
            expectEquals (visibleStudio, 1, "Studio shows one module");
            expect (findDeep (*editor, "spaceStudioView")->isVisible());
            for (auto* id : quickViewIds)
                expect (! findDeep (*editor, id)->isVisible(), id);
            expect (! findDeep (*editor, "easyControls")->isVisible(), "Easy Macros are Quick only");

            ed->showPage (YoVoxAudioProcessorEditor::Page::settings);
            expect (findDeep (*editor, "settingsView")->isVisible());
            expect (! strip->isVisible());
            for (auto* id : studioViewIds)
                expect (! findDeep (*editor, id)->isVisible(), id);
            ed->showPage (YoVoxAudioProcessorEditor::Page::vocal);
            expect (findDeep (*editor, "spaceStudioView")->isVisible(), "back on the Vocal page, Studio Space again");
            expect (! findDeep (*editor, "settingsView")->isVisible());
        }

        beginTest ("Every window size keeps the layout inside the design canvas and the shape fixed");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, blockSize);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            expect (ed != nullptr);
            if (ed == nullptr)
                return;

            const juce::Rectangle<int> canvas (0, 0, YoVoxAudioProcessorEditor::designWidth, YoVoxAudioProcessorEditor::designHeight);
            for (double scale : SettingsView::windowScales())
            {
                editor->setSize (juce::roundToInt (canvas.getWidth() * scale), juce::roundToInt (canvas.getHeight() * scale));
                for (bool studio : { false, true })
                {
                    p.setStudioMode (studio);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
                    for (auto* child : editor->getChildren())
                    {
                        if (! child->isVisible() || dynamic_cast<juce::TooltipWindow*> (child) != nullptr
                            || dynamic_cast<juce::ResizableCornerComponent*> (child) != nullptr)
                            continue;
                        expect (canvas.contains (child->getBounds()), child->getComponentID() + " inside the canvas at "
                                                                       + juce::String (scale));
                        // Drawn at the window's scale.
                        const auto onScreen = editor->getLocalArea (child, child->getLocalBounds());
                        expect (juce::Rectangle<int> (0, 0, editor->getWidth() + 1, editor->getHeight() + 1).contains (onScreen),
                                child->getComponentID() + " inside the window");
                    }
                }
                expectWithinAbsoluteError (ed->getWindowScale(), scale, 0.002);
            }

            if (auto* constrainer = editor->getConstrainer())
                expectWithinAbsoluteError (constrainer->getFixedAspectRatio(), 1480.0 / 840.0, 1.0e-9, "fixed aspect ratio");
        }

        beginTest ("Settings: Latency mode is the latencyMode parameter; Note names are the shared display property");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, blockSize);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            if (ed == nullptr)
                return;

            ed->showPage (YoVoxAudioProcessorEditor::Page::settings);
            auto& latency = ed->getSettingsView().getLatencyBox();
            latency.setSelectedItemIndex ((int) Params::LatencyMode::HighQuality, juce::sendNotificationSync);
            expectEquals (juce::roundToInt (p.apvts.getRawParameterValue (Params::latencyMode)->load()), (int) Params::LatencyMode::HighQuality);
            latency.setSelectedItemIndex ((int) Params::LatencyMode::Low, juce::sendNotificationSync);
            expectEquals (juce::roundToInt (p.apvts.getRawParameterValue (Params::latencyMode)->load()), (int) Params::LatencyMode::Low);

            const auto paramsBefore = parameterValues (p);
            p.apvts.state.setProperty (Params::noteNamesFlatsProperty, true, nullptr);
            expect (Params::prefersFlats (p.apvts.state));
            expect (parameterValues (p) == paramsBefore, "note names are display only");
        }

        beginTest ("A Quick panel preset button applies the same module preset as the Studio menu");
        {
            YoVoxAudioProcessor a, b;
            a.prepareToPlay (fs, blockSize);
            b.prepareToPlay (fs, blockSize);
            std::unique_ptr<juce::AudioProcessorEditor> editor (a.createEditor());
            auto* button = dynamic_cast<ModulePresetButton*> (findDeep (*editor, "presetButtonSpace"));
            expect (button != nullptr);
            if (button == nullptr)
                return;

            const int index = 2;
            button->choose (index);
            ModulePresets::apply (b.apvts, ModulePresets::Group::Space, index);
            expect (parameterValues (a) == parameterValues (b), "same parameters as applying the preset directly");
            expectEquals (ModulePresets::findMatch (a.apvts, ModulePresets::Group::Space), index);

            const auto menu = button->buildMenu();
            int ticked = -1, items = 0;
            for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            {
                const auto& item = it.getItem();
                if (item.itemID > 0)
                {
                    ++items;
                    if (item.isTicked)
                        ticked = item.itemID - 1;
                }
            }
            expectEquals (items, (int) ModulePresets::presets (ModulePresets::Group::Space).size());
            expectEquals (ticked, index, "the menu ticks the matching preset");
        }

        beginTest ("The pitch orb shows the engine's note and voicing");
        {
            YoVoxAudioProcessor p;
            p.setPlayConfigDetails (2, 2, fs, blockSize);
            p.prepareToPlay (fs, blockSize);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* orb = dynamic_cast<PitchOrb*> (findDeep (*editor, "pitchOrb"));
            expect (orb != nullptr);
            if (orb == nullptr)
                return;

            // A steady 220 Hz tone: A3.
            std::vector<float> in ((size_t) fs);
            for (size_t i = 0; i < in.size(); ++i)
                in[i] = 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * (double) i / fs);
            std::vector<float> out;
            renderPart (p, in, 0, (int) in.size(), out);
            waitFor ([&] { return orb->getNoteText() == "A3"; });
            expectEquals (orb->getNoteText(), juce::String ("A3"));
            expect (orb->isShowingVoiced());

            // Silence: no fabricated note.
            std::fill (in.begin(), in.end(), 0.0f);
            renderPart (p, in, 0, (int) in.size(), out);
            waitFor ([&] { return ! orb->isShowingVoiced(); });
            expect (! orb->isShowingVoiced());
            expectEquals (orb->getNoteText(), juce::String ("--"));
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isNotEmpty())
        {
            beginTest ("Snapshot the M12a windows in both looks");
            YoVoxAudioProcessor p;
            p.setPlayConfigDetails (2, 2, fs, blockSize);
            p.apvts.getParameter (Params::satDrive)->setValueNotifyingHost (p.apvts.getParameter (Params::satDrive)->convertTo0to1 (55.0f));
            p.apvts.getParameter (Params::satExcite)->setValueNotifyingHost (p.apvts.getParameter (Params::satExcite)->convertTo0to1 (35.0f));
            p.apvts.getParameter (Params::eqBandParamId (1, "Gain"))->setValueNotifyingHost (
                p.apvts.getParameter (Params::eqBandParamId (1, "Gain"))->convertTo0to1 (-4.0f));
            p.apvts.getParameter (Params::eqBandParamId (4, "Gain"))->setValueNotifyingHost (
                p.apvts.getParameter (Params::eqBandParamId (4, "Gain"))->convertTo0to1 (5.0f));
            p.prepareToPlay (fs, blockSize);

            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip"));
            if (ed == nullptr || strip == nullptr)
                return;
            editor->setSize (YoVoxAudioProcessorEditor::designWidth, YoVoxAudioProcessorEditor::designHeight);
            editor->addToDesktop (0);
            editor->setVisible (true);

            const auto in = voiceLike ((int) fs);
            for (auto look : { YoVoxTheme::Look::silver, YoVoxTheme::Look::black })
            {
                YoVoxTheme::setLook (look, false);
                const juce::String suffix = look == YoVoxTheme::Look::silver ? "silver" : "black";

                struct Shot { bool studio; Params::ModuleSlot slot; bool settings; const char* name; };
                for (const auto& shot : { Shot { false, Params::ModuleSlot::Pitch, false, "m12a-quick" },
                                          Shot { true, Params::ModuleSlot::Pitch, false, "m12a-studio-pitch" },
                                          Shot { true, Params::ModuleSlot::Tone, false, "m12a-studio-tone" },
                                          Shot { true, Params::ModuleSlot::Space, false, "m12a-studio-space" },
                                          Shot { false, Params::ModuleSlot::Pitch, true, "m12a-settings" } })
                {
                    p.setStudioMode (shot.studio);
                    strip->setSelectedModule (shot.slot);
                    ed->showPage (shot.settings ? YoVoxAudioProcessorEditor::Page::settings : YoVoxAudioProcessorEditor::Page::vocal);
                    std::vector<float> out;
                    for (int k = 0; k < 4; ++k)
                    {
                        renderPart (p, in, k * (int) in.size() / 4, (int) in.size() / 4, out);
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                    }
                    writeSnapshot (*editor, snapshotDir, juce::String (shot.name) + "-" + suffix);
                }
            }

            ed->showPage (YoVoxAudioProcessorEditor::Page::vocal);
            editor->removeFromDesktop();
        }

        YoVoxTheme::setLook (lookBefore, false);
    }
};

static LookTestsM12 lookTestsM12;

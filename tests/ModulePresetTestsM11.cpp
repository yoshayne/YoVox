#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ModulePresets.h"
#include "ui/ChainStrip.h"
#include "ui/ModulePresetBar.h"
#include "ui/EditorWidgets.h"
#include "ui/ModuleQuickViews.h"
#include "ui/ModuleStudioViews.h"

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <map>
#include <set>
#include <vector>

// M11d acceptance tests (CLAUDE.md Section 4, Character pack): module presets
// change only their own module, recall exactly, are saved with the project,
// switch without clicks, and never change the latency.
namespace
{
    constexpr double fs = 48000.0;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    using ModulePresets::Group;

    std::vector<float> voiceLike (int n, int seed = 7)
    {
        juce::Random r (seed);
        std::vector<float> v ((size_t) n);
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            const double f0 = 220.0 * (1.0 + 0.01 * std::sin (twoPi * 5.5 * t));
            phase += twoPi * f0 / fs;
            const double env = 0.5 + 0.5 * std::sin (twoPi * 1.7 * t);
            const double tone = std::sin (phase) + 0.5 * std::sin (2.0 * phase) + 0.25 * std::sin (3.0 * phase);
            v[(size_t) i] = (float) (0.45 * env * tone) + 0.01f * (r.nextFloat() * 2.0f - 1.0f);
        }
        return v;
    }

    struct Stereo { std::vector<float> left, right; };

    Stereo runPlugin (YoVoxAudioProcessor& p, const std::vector<float>& in, int start, int count, Stereo& out, int blockSize = 256)
    {
        for (int pos = start; pos < start + count; pos += blockSize)
        {
            const int n = juce::jmin (blockSize, start + count - pos);
            juce::AudioBuffer<float> buffer (2, n);
            buffer.copyFrom (0, 0, in.data() + pos, n);
            buffer.copyFrom (1, 0, in.data() + pos, n);
            juce::MidiBuffer midi;
            p.processBlock (buffer, midi);
            std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + n, out.left.begin() + pos);
            std::copy (buffer.getReadPointer (1), buffer.getReadPointer (1) + n, out.right.begin() + pos);
        }
        return out;
    }

    Stereo render (YoVoxAudioProcessor& p, const std::vector<float>& in)
    {
        Stereo out { in, in };
        return runPlugin (p, in, 0, (int) in.size(), out);
    }

    double maxStep (const std::vector<float>& v, int start = 1)
    {
        double worst = 0.0;
        for (size_t i = (size_t) juce::jmax (1, start); i < v.size(); ++i)
            worst = juce::jmax (worst, (double) std::abs (v[i] - v[i - 1]));
        return worst;
    }

    std::map<juce::String, float> snapshot (YoVoxAudioProcessor& p)
    {
        std::map<juce::String, float> values;
        for (auto* param : p.getParameters())
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (param))
                values[withId->paramID] = param->getValue();
        return values;
    }

    void randomise (YoVoxAudioProcessor& p, int seed)
    {
        juce::Random r (seed);
        for (auto* param : p.getParameters())
            param->setValueNotifyingHost (r.nextFloat());
    }

    float plainValue (YoVoxAudioProcessor& p, const juce::String& id)
    {
        return p.apvts.getRawParameterValue (id)->load();
    }

    template <typename Condition>
    bool waitFor (Condition condition, int maxMs = 3000)
    {
        for (int waited = 0; waited < maxMs && ! condition(); waited += 20)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        return condition();
    }

    juce::Component* findById (juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            return &root;
        for (auto* child : root.getChildren())
            if (auto* found = findById (*child, id))
                return found;
        return nullptr;
    }

    std::vector<Group> allGroups() { return { Group::Dynamics, Group::Tone, Group::Saturate, Group::Space, Group::Fx }; }
}

class ModulePresetTestsM11 final : public juce::UnitTest
{
public:
    ModulePresetTestsM11() : juce::UnitTest ("Module presets - M11d", "YoVox") {}

    void runTest() override
    {
        beginTest ("Every preset is valid: own parameters only, values in range, unique original names");
        {
            YoVoxAudioProcessor p;
            int total = 0;
            for (auto g : allGroups())
            {
                const auto& ids = ModulePresets::parameterIds (g);
                const auto& list = ModulePresets::presets (g);
                expectGreaterOrEqual ((int) list.size(), 8, ModulePresets::groupName (g));
                expectEquals (list.front().name, juce::String ("Start Fresh"));
                expect (list.front().values.empty());

                for (const auto& id : ids)
                    expect (p.apvts.getParameter (id) != nullptr, "unknown parameter " + id);

                std::set<juce::String> names;
                for (const auto& preset : list)
                {
                    expect (preset.name.isNotEmpty());
                    expect (names.insert (preset.name.toLowerCase()).second, "duplicate name " + preset.name);
                    std::set<juce::String> seen;
                    for (const auto& [id, value] : preset.values)
                    {
                        expect (ids.contains (id), preset.name + " sets " + id + ", which isn't in " + ModulePresets::groupName (g));
                        expect (seen.insert (id).second, preset.name + " sets " + id + " twice");
                        if (auto* param = p.apvts.getParameter (id))
                        {
                            const auto& range = param->getNormalisableRange();
                            expect (value >= range.start && value <= range.end,
                                    preset.name + ": " + id + " = " + juce::String (value) + " is out of range");
                        }
                    }
                }
                total += (int) list.size();
            }
            logMessage ("Module presets: " + juce::String (total) + " across five menus");
        }

        beginTest ("The groups don't overlap and leave the global, macro, pitch, cleanup and width controls alone");
        {
            std::set<juce::String> all;
            for (auto g : allGroups())
                for (const auto& id : ModulePresets::parameterIds (g))
                    expect (all.insert (id).second, id + " is in two groups");

            for (const auto& id : { Params::inTrim, Params::outGain, Params::mix, Params::bypass, Params::limiterOn, Params::latencyMode,
                                    Params::macroCleanHype, Params::macroNaturalHardTune, Params::macroDryWetSpace,
                                    Params::key, Params::scale,
                                    Params::retuneSpeed, Params::amount, Params::gateThresh, Params::breathAmount,
                                    Params::dblAmount, Params::stereoSpread })
                expect (all.count (id) == 0, id + " must not be in a module preset");

            // The Comp and De-Ess Quick knobs belong to Dynamics.
            const auto& dyn = ModulePresets::parameterIds (Group::Dynamics);
            expect (dyn.contains (Params::quickCompIntensity) && dyn.contains (Params::quickDeEssIntensity));
        }

        beginTest ("Dynamics presets set the Compression knob to 100%, so they sound exactly as set; Start Fresh puts it back");
        {
            YoVoxAudioProcessor p;
            const auto& list = ModulePresets::presets (Group::Dynamics);
            for (int i = 1; i < (int) list.size(); ++i)
            {
                ModulePresets::apply (p.apvts, Group::Dynamics, i);
                if (list[(size_t) i].name != "S Tamer")
                    expectWithinAbsoluteError (plainValue (p, Params::quickCompIntensity), 100.0f, 0.01f, list[(size_t) i].name);
            }
            ModulePresets::apply (p.apvts, Group::Dynamics, 0);
            expectWithinAbsoluteError (plainValue (p, Params::quickCompIntensity), Params::quickCompIntensityDefault, 0.01f);
            expectWithinAbsoluteError (plainValue (p, Params::quickDeEssIntensity), Params::quickDeEssIntensityDefault, 0.01f);
        }

        beginTest ("A preset changes only its own module, sets every one of its parameters, and is recognised afterwards");
        {
            YoVoxAudioProcessor p;
            int seed = 1;
            for (auto g : allGroups())
            {
                const auto& ids = ModulePresets::parameterIds (g);
                const auto onIds = ModulePresets::onParameterIds (g);
                for (int i = 0; i < (int) ModulePresets::presets (g).size(); ++i)
                {
                    randomise (p, seed++);
                    const auto before = snapshot (p);
                    ModulePresets::apply (p.apvts, g, i);
                    const auto after = snapshot (p);
                    const auto& preset = ModulePresets::presets (g)[(size_t) i];

                    for (const auto& [id, value] : before)
                    {
                        if (ids.contains (id))
                        {
                            auto* param = p.apvts.getParameter (id);
                            float target = param->getDefaultValue();
                            for (const auto& [presetId, presetValue] : preset.values)
                                if (presetId == id)
                                    target = param->convertTo0to1 (presetValue);
                            expectWithinAbsoluteError (after.at (id), target, 1.0e-3f, preset.name + ": " + id);
                        }
                        else if (onIds.contains (id))
                        {
                            expectEquals (after.at (id), 1.0f, preset.name + " turns its module on");
                        }
                        else
                        {
                            expectEquals (after.at (id), value, preset.name + " must not change " + id);
                        }
                    }
                    expectEquals (ModulePresets::findMatch (p.apvts, g), i, preset.name + " is recognised");
                }
            }
        }

        beginTest ("A new instance shows Start Fresh in every menu; a moved control shows Custom");
        {
            YoVoxAudioProcessor p;
            for (auto g : allGroups())
                expectEquals (ModulePresets::findMatch (p.apvts, g), 0, ModulePresets::groupName (g));

            ModulePresets::apply (p.apvts, Group::Fx, 3);
            expectEquals (ModulePresets::findMatch (p.apvts, Group::Fx), 3);
            *dynamic_cast<juce::AudioParameterFloat*> (p.apvts.getParameter (Params::fxAmount)) = 77.0f;
            expectEquals (ModulePresets::findMatch (p.apvts, Group::Fx), -1);
            expectEquals (ModulePresets::findMatch (p.apvts, Group::Space), 0, "other menus unaffected");
        }

        beginTest ("Recall is exact: the same preset gives the same audio whatever was set before");
        {
            const auto in = voiceLike ((int) (1.5 * fs), 3);
            for (auto g : allGroups())
            {
                const int last = (int) ModulePresets::presets (g).size() - 1;
                for (int i : { 1, last })
                {
                    YoVoxAudioProcessor a, b;
                    ModulePresets::apply (a.apvts, g, i);
                    ModulePresets::apply (b.apvts, g, i == 1 ? last : 1);   // something else first...
                    ModulePresets::apply (b.apvts, g, i);                   // ...then the same preset
                    a.prepareToPlay (fs, 256);
                    b.prepareToPlay (fs, 256);
                    const auto outA = render (a, in);
                    const auto outB = render (b, in);
                    expect (outA.left == outB.left && outA.right == outB.right,
                            ModulePresets::groupName (g) + " / " + ModulePresets::presets (g)[(size_t) i].name);
                }
            }
        }

        beginTest ("Every preset leaves the latency unchanged and is saved with the project");
        {
            for (int mode : { 0, 1 })
            {
                YoVoxAudioProcessor p;
                *dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (Params::latencyMode)) = mode;
                p.prepareToPlay (fs, 512);
                const int latency = p.getLatencySamples();
                const auto in = voiceLike (2048, mode);
                for (auto g : allGroups())
                    for (int i = 0; i < (int) ModulePresets::presets (g).size(); ++i)
                    {
                        ModulePresets::apply (p.apvts, g, i);
                        render (p, in);
                        expectEquals (p.getLatencySamples(), latency);
                    }
                logMessage ("Latency mode " + juce::String (mode) + ": " + juce::String (latency) + " samples with every preset");
            }

            YoVoxAudioProcessor p;
            ModulePresets::apply (p.apvts, Group::Dynamics, 2);
            ModulePresets::apply (p.apvts, Group::Tone, 5);
            ModulePresets::apply (p.apvts, Group::Saturate, 4);
            ModulePresets::apply (p.apvts, Group::Space, 3);
            ModulePresets::apply (p.apvts, Group::Fx, 6);
            juce::MemoryBlock saved;
            p.getStateInformation (saved);
            YoVoxAudioProcessor q;
            q.setStateInformation (saved.getData(), (int) saved.getSize());
            expectEquals (ModulePresets::findMatch (q.apvts, Group::Dynamics), 2);
            expectEquals (ModulePresets::findMatch (q.apvts, Group::Tone), 5);
            expectEquals (ModulePresets::findMatch (q.apvts, Group::Saturate), 4);
            expectEquals (ModulePresets::findMatch (q.apvts, Group::Space), 3);
            expectEquals (ModulePresets::findMatch (q.apvts, Group::Fx), 6);
        }

        beginTest ("Switching presets while the vocal plays never clicks");
        {
            const int n = (int) (6.0 * fs);
            const auto in = voiceLike (n, 11);
            for (auto g : allGroups())
            {
                const int count = (int) ModulePresets::presets (g).size();

                // The steadiest any single preset is on this input.
                double steady = 0.0;
                for (int i = 0; i < count; ++i)
                {
                    YoVoxAudioProcessor s;
                    ModulePresets::apply (s.apvts, g, i);
                    s.prepareToPlay (fs, 256);
                    const auto out = render (s, std::vector<float> (in.begin(), in.begin() + (int) fs));
                    steady = juce::jmax (steady, maxStep (out.left, (int) (0.2 * fs)), maxStep (out.right, (int) (0.2 * fs)));
                }

                YoVoxAudioProcessor p;
                p.prepareToPlay (fs, 256);
                Stereo out { in, in };
                const int segment = (int) (0.25 * fs);
                for (int start = 0, k = 0; start < n; start += segment, ++k)
                {
                    ModulePresets::apply (p.apvts, g, (k * 3 + 1) % count);
                    runPlugin (p, in, start, juce::jmin (segment, n - start), out);
                }
                const double switching = juce::jmax (maxStep (out.left, (int) (0.2 * fs)), maxStep (out.right, (int) (0.2 * fs)));
                logMessage (ModulePresets::groupName (g) + ": largest step while switching " + juce::String (switching, 4)
                            + " (single presets: " + juce::String (steady, 4) + ")");
                expect (switching <= steady * 1.5 + 0.01, ModulePresets::groupName (g));
                bool finite = true;
                for (auto v : out.left) finite = finite && std::isfinite (v) && std::abs (v) <= 1.0f;
                expect (finite, "bounded under the limiter");
            }
        }
    }
};

static ModulePresetTestsM11 modulePresetTestsM11;

//==============================================================================
class ModulePresetUiTestsM11 final : public juce::UnitTest
{
public:
    ModulePresetUiTestsM11() : juce::UnitTest ("Module presets UI - M11d", "YoVox") {}

    void runTest() override
    {
        beginTest ("The preset menu shows on Tone, Comp, De-Ess, Saturate, FX and Space, in Quick and Studio");
        // Since M12a, Quick shows every module at once and each group has
        // its own preset button in its panel header; the single preset bar
        // belongs to Studio's one-module view.
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* strip = dynamic_cast<ChainStrip*> (findById (*editor, "chainStrip"));
            auto* bar = dynamic_cast<ModulePresetBar*> (findById (*editor, "modulePresetBar"));
            expect (strip != nullptr && bar != nullptr);
            if (strip == nullptr || bar == nullptr)
                return;

            using S = Params::ModuleSlot;
            for (bool studio : { false, true })
            {
                p.setStudioMode (studio);
                for (int i = 0; i < Params::numModuleSlots; ++i)
                {
                    const auto slot = (S) i;
                    strip->setSelectedModule (slot);
                    waitFor ([&] { return strip->getSelectedModule() == slot; });
                    const auto group = ModulePresets::groupForSlot (slot);
                    expect (bar->isVisible() == (studio && group.has_value()), Params::moduleDisplayNames[(size_t) i]);
                    if (group.has_value() && ! studio)
                    {
                        auto* button = dynamic_cast<ModulePresetButton*> (findById (*editor, "presetButton" + ModulePresets::groupName (*group)));
                        expect (button != nullptr && button->isVisible(), "Quick panel preset button");
                    }
                    if (group.has_value())
                    {
                        expect (bar->getGroup() == group);
                        expectEquals (bar->getBox().getNumItems(), (int) ModulePresets::presets (*group).size());
                        if (studio)
                            expect (bar->getBounds().getBottom() <= YoVoxAudioProcessorEditor::designHeight && ! bar->getBounds().isEmpty());
                    }
                }
            }

            // Picking a Dynamics preset moves the knobs you can see, in both modes.
            auto* compQuick = dynamic_cast<CompQuickView*> (findById (*editor, "compQuickView"));
            auto* compStudio = dynamic_cast<CompStudioView*> (findById (*editor, "compStudioView"));
            expect (compQuick != nullptr && compStudio != nullptr);
            if (compQuick != nullptr && compStudio != nullptr)
            {
                const int punch = ModulePresets::presetNames (Group::Dynamics).indexOf ("Punch Lane");
                strip->setSelectedModule (S::Comp);
                p.setStudioMode (false);
                bar->getBox().setSelectedId (punch + 1, juce::sendNotificationSync);
                waitFor ([&] { return std::abs (compQuick->getIntensityKnob().getValue() - 100.0) < 0.01; });
                expectWithinAbsoluteError (compQuick->getIntensityKnob().getValue(), 100.0, 0.01, "Quick Compression knob");
                expectEquals (compQuick->getStyleBox().getSelectedItemIndex(), (int) Params::CompStyle::VcaFet);

                p.setStudioMode (true);
                waitFor ([&] { return compStudio->isVisible(); });
                expectWithinAbsoluteError (compStudio->getKnob (CompStudioView::threshold).getValue(), -18.0, 0.01, "Studio Threshold");
                expectWithinAbsoluteError (compStudio->getKnob (CompStudioView::ratio).getValue(), 5.0, 0.05, "Studio Ratio");
                expectWithinAbsoluteError (compStudio->getKnob (CompStudioView::attack).getValue(), 1.5, 0.05, "Studio Attack");
                expectWithinAbsoluteError (compStudio->getKnob (CompStudioView::makeup).getValue(), 4.0, 0.01, "Studio Makeup");
                render (p, voiceLike (9600));
                expectWithinAbsoluteError ((double) p.getCompEffectiveRatio(), 5.0, 0.05, "the engine uses the full ratio");
            }

            strip->setSelectedModule (S::DeEss);
            waitFor ([&] { return bar->getGroup() == Group::Dynamics; });
            expect (bar->getGroup() == Group::Dynamics, "De-Ess shares the Dynamics menu");
            strip->setSelectedModule (S::Comp);
            expect (bar->getGroup() == Group::Dynamics, "Comp shares the Dynamics menu");
        }

        beginTest ("Picking from the menu sets the module; a tweak shows Custom; next and previous step through");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* strip = dynamic_cast<ChainStrip*> (findById (*editor, "chainStrip"));
            auto* bar = dynamic_cast<ModulePresetBar*> (findById (*editor, "modulePresetBar"));
            auto* quick = dynamic_cast<FxQuickView*> (findById (*editor, "fxQuickView"));
            expect (strip != nullptr && bar != nullptr && quick != nullptr);
            if (strip == nullptr || bar == nullptr || quick == nullptr)
                return;

            strip->setSelectedModule (Params::ModuleSlot::Fx);
            waitFor ([&] { return bar->getBox().getSelectedId() == 1; });
            expectEquals (bar->getBox().getText(), juce::String ("Start Fresh"));

            const int phone = ModulePresets::presetNames (Group::Fx).indexOf ("Phone Call");
            bar->getBox().setSelectedId (phone + 1, juce::sendNotificationSync);
            expectEquals ((int) plainValue (p, Params::fxType), (int) Params::FxType::Telephone);
            expectWithinAbsoluteError (plainValue (p, Params::fxMix), 100.0f, 0.01f);
            waitFor ([&] { return quick->getTypeBox().getSelectedItemIndex() == (int) Params::FxType::Telephone; });
            expectEquals (quick->getTypeBox().getSelectedItemIndex(), (int) Params::FxType::Telephone, "the Quick view follows");

            quick->getAmountKnob().setValue (12.0, juce::sendNotificationSync);
            waitFor ([&] { return bar->getBox().getSelectedId() == 0; });
            expectEquals (bar->getBox().getSelectedId(), 0);
            expectEquals (bar->getBox().getTextWhenNothingSelected(), juce::String ("Custom"));

            auto* next = dynamic_cast<juce::Button*> (findById (*bar, "modulePresetNext"));
            auto* prev = dynamic_cast<juce::Button*> (findById (*bar, "modulePresetPrev"));
            expect (next != nullptr && prev != nullptr);
            if (next == nullptr || prev == nullptr)
                return;
            next->triggerClick();
            waitFor ([&] { return bar->getBox().getSelectedId() == 1; });
            expectEquals (bar->getBox().getSelectedId(), 1, "from Custom, next is the first preset");
            prev->triggerClick();
            const int count = (int) ModulePresets::presets (Group::Fx).size();
            waitFor ([&] { return bar->getBox().getSelectedId() == count; });
            expectEquals (bar->getBox().getSelectedId(), count, "previous wraps round to the last");
            expectEquals (ModulePresets::findMatch (p.apvts, Group::Fx), count - 1);
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the preset menus");
        {
            YoVoxAudioProcessor p;
            ModulePresets::apply (p.apvts, Group::Dynamics, 2);
            ModulePresets::apply (p.apvts, Group::Space, 3);
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            auto* strip = dynamic_cast<ChainStrip*> (findById (*editor, "chainStrip"));
            struct Shot { Params::ModuleSlot slot; bool studio; const char* file; };
            for (auto shot : { Shot { Params::ModuleSlot::Comp, false, "/m11-presets-comp-quick.png" },
                               Shot { Params::ModuleSlot::Tone, false, "/m11-presets-tone-quick.png" },
                               Shot { Params::ModuleSlot::Tone, true, "/m11-presets-tone-studio.png" },
                               Shot { Params::ModuleSlot::Space, true, "/m11-presets-space-studio.png" } })
            {
                p.setStudioMode (shot.studio);
                if (strip != nullptr)
                    strip->setSelectedModule (shot.slot);
                Stereo scratch { voiceLike (4800), voiceLike (4800) };
                const auto in = voiceLike (4800);
                for (int i = 0; i < 10; ++i)
                {
                    runPlugin (p, in, 0, 4800, scratch);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                }
                const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
                juce::File file (snapshotDir + shot.file);
                file.deleteFile();
                if (auto stream = file.createOutputStream())
                    juce::PNGImageFormat().writeImageToStream (image, *stream);
            }
            expect (true);
            editor->removeFromDesktop();
        }
    }
};

static ModulePresetUiTestsM11 modulePresetUiTestsM11;

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FactoryPresets.h"
#include "PresetManager.h"
#include "ui/ChainStrip.h"
#include "ui/ChainView.h"
#include "ui/ControlStyle.h"
#include "ui/EqGraph.h"
#include "ui/MacroFollower.h"
#include "ui/PitchOrb.h"
#include "ui/PresetBrowser.h"
#include "ui/Theme.h"

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <functional>
#include <set>
#include <vector>

// M12b and M12c acceptance tests.
// M12b: knobs follow the macros (display only, the same maths as the
// engine), the orb's circular spectrum from the engine, grouped Studio tabs
// and the Chain page. M12c: the factory library, exact preset recall, your
// own presets, favourites, Undo/Redo, A/B and the preset drop-down.
namespace
{
    constexpr double fs = 48000.0;
    constexpr int blockSize = 256;

    void setPlain (YoVoxAudioProcessor& p, const juce::String& id, float value)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    float plain (YoVoxAudioProcessor& p, const juce::String& id)
    {
        return p.apvts.getRawParameterValue (id)->load();
    }

    std::vector<float> sine (float hz, int n, float amplitude = 0.4f)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = amplitude * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / fs);
        return v;
    }

    std::vector<float> render (YoVoxAudioProcessor& p, const std::vector<float>& in)
    {
        std::vector<float> out;
        for (int pos = 0; pos < (int) in.size(); pos += blockSize)
        {
            const int n = juce::jmin (blockSize, (int) in.size() - pos);
            juce::AudioBuffer<float> buffer (2, n);
            buffer.copyFrom (0, 0, in.data() + pos, n);
            buffer.copyFrom (1, 0, in.data() + pos, n);
            juce::MidiBuffer midi;
            p.processBlock (buffer, midi);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + n);
        }
        return out;
    }

    std::vector<float> parameterValues (YoVoxAudioProcessor& p)
    {
        std::vector<float> values;
        for (auto* param : p.getParameters())
            values.push_back (param->getValue());
        return values;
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

    template <typename T>
    void findAll (juce::Component& root, std::vector<T*>& found)
    {
        if (auto* t = dynamic_cast<T*> (&root))
            found.push_back (t);
        for (auto* child : root.getChildren())
            findAll (*child, found);
    }

    std::vector<juce::Slider*> slidersFor (juce::Component& root, const juce::String& id)
    {
        std::vector<juce::Slider*> all, matching;
        findAll (root, all);
        for (auto* s : all)
            if (s->getProperties()[ControlStyle::paramIdProperty].toString() == id)
                matching.push_back (s);
        return matching;
    }

    void writeSnapshot (juce::Component& c, const juce::String& dir, const juce::String& name)
    {
        const auto image = c.createComponentSnapshot (c.getLocalBounds());
        juce::File file (dir + "/" + name + ".png");
        file.deleteFile();
        if (auto stream = file.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (image, *stream);
    }

    struct TempFolder
    {
        TempFolder() { folder.createDirectory(); }
        ~TempFolder() { folder.deleteRecursively(); }
        juce::File folder { juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getNonexistentChildFile ("yovox-presets-test", {}, false) };
    };
}

class PresetAndChainTestsM12 final : public juce::UnitTest
{
public:
    PresetAndChainTestsM12() : juce::UnitTest ("Presets and chain - M12b/M12c", "YoVox") {}

    void runTest() override
    {
        juce::ScopedJuceInitialiser_GUI gui;
        const auto lookBefore = YoVoxTheme::getLook();

        //======================================================================
        beginTest ("MacroEngine::apply is the identity at every macro's neutral");
        {
            using T = MacroEngine::Target;
            const auto neutral = MacroEngine::computeOffsets (50.0f, 50.0f, 50.0f, 100.0f, 100.0f);
            juce::Random r (3);
            for (auto t : { T::compThresh, T::compRatio, T::compMakeup, T::eqB4Gain, T::eqB5Gain, T::satDrive, T::dsThresh,
                            T::dsRange, T::retuneSpeed, T::amount, T::flexTune, T::humanize, T::revMix, T::dlyMix, T::revDecay })
            {
                for (int k = 0; k < 20; ++k)
                {
                    // Values inside each parameter's range (the narrowest is retune 0..400, comp thresh -60..0).
                    float u = r.nextFloat() * 10.0f;
                    if (t == T::compThresh || t == T::dsThresh) u = -u - 20.0f;
                    if (t == T::compRatio) u = 1.0f + u;
                    if (t == T::revDecay) u = 0.5f + u * 0.3f;
                    expect (juce::exactlyEqual (MacroEngine::apply (t, u, neutral), u));
                }
            }
        }

        beginTest ("The engine's compressor settings equal MacroEngine::apply (the knobs show what is heard)");
        {
            YoVoxAudioProcessor p;
            p.setPlayConfigDetails (2, 2, fs, blockSize);
            p.prepareToPlay (fs, blockSize);
            setPlain (p, Params::compThresh, -20.0f);
            setPlain (p, Params::compRatio, 4.0f);
            setPlain (p, Params::macroCleanHype, 85.0f);
            setPlain (p, Params::quickCompIntensity, 70.0f);
            render (p, sine (220.0f, 4096));
            const auto o = p.getMacroOffsets();
            expectWithinAbsoluteError (p.getCompEffectiveThresholdDb(), MacroEngine::apply (MacroEngine::Target::compThresh, -20.0f, o), 1.0e-5f);
            expectWithinAbsoluteError (p.getCompEffectiveRatio(), MacroEngine::apply (MacroEngine::Target::compRatio, 4.0f, o), 1.0e-5f);
            expect (p.getCompEffectiveRatio() < 4.0f + 1.5f);
        }

        beginTest ("Knobs follow the macros: drawn at the engine's value, the parameter is never written");
        {
            YoVoxAudioProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            expect (ed != nullptr);
            if (ed == nullptr)
                return;

            setPlain (p, Params::satDrive, 30.0f);
            setPlain (p, Params::quickCompIntensity, 100.0f);
            const auto before = parameterValues (p);
            ed->getMacroFollower().update();

            // At neutral nothing follows.
            int following = 0;
            std::vector<juce::Slider*> all;
            findAll (*editor, all);
            for (auto* s : all)
                following += MacroFollower::isFollowingMacro (*s) ? 1 : 0;
            expectEquals (following, 0);

            setPlain (p, Params::macroCleanHype, 100.0f);
            ed->getMacroFollower().update();
            const auto o = p.getMacroOffsets();

            const auto drive = slidersFor (*editor, Params::satDrive);
            expect (drive.size() >= 2, "Quick and Studio both show Drive");
            for (auto* s : drive)
            {
                expect (MacroFollower::isFollowingMacro (*s));
                expectWithinAbsoluteError ((float) MacroFollower::shownValue (*s), MacroEngine::apply (MacroEngine::Target::satDrive, 30.0f, o), 1.0e-4f);
                expectWithinAbsoluteError ((float) s->getValue(), 30.0f, 1.0e-4f);   // the slider keeps the user's value
            }

            for (const auto& id : { Params::compThresh, Params::compRatio, Params::dsThresh, Params::eqBandParamId (3, "Gain"), Params::eqBandParamId (4, "Gain") })
                for (auto* s : slidersFor (*editor, id))
                    expect (MacroFollower::isFollowingMacro (*s), "follows: " + id);

            // A control no macro moves never follows.
            for (auto* s : slidersFor (*editor, Params::satExcite))
                expect (! MacroFollower::isFollowingMacro (*s));

            // Hard-Tune moves the pitch knobs; Wet moves the space mixes.
            setPlain (p, Params::macroNaturalHardTune, 100.0f);
            setPlain (p, Params::revMix, 20.0f);
            setPlain (p, Params::flexTune, 30.0f);      // Hard-Tune lowers these, so start above 0
            setPlain (p, Params::humanize, 30.0f);
            setPlain (p, Params::macroDryWetSpace, 0.0f);
            ed->getMacroFollower().update();
            for (const auto& id : { Params::retuneSpeed, Params::flexTune, Params::humanize, Params::revMix })
            {
                const auto sliders = slidersFor (*editor, id);
                expect (! sliders.empty(), "slider exists: " + id);
                for (auto* s : sliders)
                    expect (MacroFollower::isFollowingMacro (*s), "follows: " + id);
            }
            for (auto* s : slidersFor (*editor, Params::revMix))
                expectWithinAbsoluteError ((float) MacroFollower::shownValue (*s), 0.0f, 1.0e-4f);   // fully dry

            // The macros changed only themselves: every other parameter is untouched.
            const auto after = parameterValues (p);
            int index = 0;
            for (auto* param : p.getParameters())
            {
                const auto id = dynamic_cast<juce::RangedAudioParameter*> (param)->getParameterID();
                if (id != Params::macroCleanHype && id != Params::macroNaturalHardTune && id != Params::macroDryWetSpace
                    && id != Params::revMix && id != Params::flexTune && id != Params::humanize)
                    expectWithinAbsoluteError (after[(size_t) index], before[(size_t) index], 1.0e-7f, "unchanged: " + id);
                ++index;
            }

            // Back to neutral: nothing follows.
            setPlain (p, Params::macroCleanHype, 50.0f);
            setPlain (p, Params::macroNaturalHardTune, 50.0f);
            setPlain (p, Params::macroDryWetSpace, 50.0f);
            ed->getMacroFollower().update();
            following = 0;
            for (auto* s : all)
                following += MacroFollower::isFollowingMacro (*s) ? 1 : 0;
            expectEquals (following, 0);
        }

        beginTest ("The Studio EQ graph shows the engine's Presence and Air with the user's gain marked");
        {
            YoVoxAudioProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            std::vector<EqGraph*> graphs;
            findAll (*editor, graphs);
            expect (! graphs.empty());
            setPlain (p, Params::macroCleanHype, 100.0f);
            const auto shown = p.readEffectiveToneSettings();
            const auto user = p.readToneSettings();
            expect (shown.bands[4].gainDb > user.bands[4].gainDb + 1.0f, "Hype lifts the air band in the engine");
            expect (std::abs (user.bands[4].gainDb) < 1.0e-6f, "the user's air gain is still 0");
        }

        beginTest ("The orb's circular spectrum comes from the engine's own feed");
        {
            YoVoxAudioProcessor p;
            p.setPlayConfigDetails (2, 2, fs, blockSize);
            p.prepareToPlay (fs, blockSize);
            PitchOrb orb (p);
            orb.updateSpectrum (true);   // switches the feed on
            expect (p.getOrbAnalyzerFifo().isEnabled());

            const auto tone = sine (1000.0f, 8192);
            for (int k = 0; k < 6; ++k)
            {
                render (p, tone);
                orb.updateSpectrum (true);
            }
            const int band = PitchOrb::bandForFrequency (1000.0f);
            int loudest = 0;
            for (int b = 0; b < PitchOrb::numBands; ++b)
                if (orb.getBandLevel (b) > orb.getBandLevel (loudest))
                    loudest = b;
            expect (std::abs (loudest - band) <= 1, "loudest band is around 1 kHz");
            expect (orb.getBandLevel (band) > 0.4f);
            expect (orb.getBandLevel (PitchOrb::bandForFrequency (150.0f)) < 0.3f);

            const std::vector<float> silence (8192, 0.0f);
            for (int k = 0; k < 40; ++k)
            {
                render (p, silence);
                orb.updateSpectrum (true);
            }
            float maxLevel = 0.0f;
            for (int b = 0; b < PitchOrb::numBands; ++b)
                maxLevel = juce::jmax (maxLevel, orb.getBandLevel (b));
            expect (maxLevel < 0.05f, "silence empties the spectrum");

            orb.updateSpectrum (false);   // off screen: the feed goes off again
            expect (! p.getOrbAnalyzerFifo().isEnabled());
        }

        beginTest ("Studio tabs are grouped in signal order, with gaps between groups");
        {
            const auto& groups = ChainStrip::groups();
            int next = 0;
            for (const auto& g : groups)
            {
                expectEquals ((int) g.first, next);
                next += g.count;
            }
            expectEquals (next, Params::numModuleSlots);

            YoVoxAudioProcessor p;
            ChainStrip strip (p.apvts);
            strip.setBounds (0, 0, 1368, 72);
            std::vector<juce::Component*> tabs;
            for (auto* c : strip.getChildren())
                tabs.push_back (c);
            expectEquals ((int) tabs.size(), Params::numModuleSlots);
            for (int i = 1; i < (int) tabs.size(); ++i)
            {
                const int gap = tabs[(size_t) i]->getX() - tabs[(size_t) i - 1]->getRight();
                const bool newGroup = ChainStrip::groupIndexFor ((Params::ModuleSlot) i) != ChainStrip::groupIndexFor ((Params::ModuleSlot) (i - 1));
                expect (newGroup ? gap >= 12 : gap <= 6, "gap before tab " + juce::String (i));
                expect (tabs[(size_t) i]->getY() >= ChainStrip::captionHeight);
            }
        }

        beginTest ("The Chain page shows the whole chain and opens a module in Studio");
        {
            YoVoxAudioProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            if (ed == nullptr)
                return;
            p.setStudioMode (false);
            ed->showPage (YoVoxAudioProcessorEditor::Page::chain);
            expect (ed->getChainView().isVisible());
            for (const char* id : { "settingsView", "presetBrowser", "chainStrip", "toneQuickView", "toneStudioView" })
                expect (! findDeep (*editor, id)->isVisible(), juce::String ("hidden on the Chain page: ") + id);

            // Cards are in signal order, left to right, inside the page.
            auto& view = ed->getChainView();
            for (int i = 1; i < Params::numModuleSlots; ++i)
                expect (view.getCardBounds ((Params::ModuleSlot) i).getX() > view.getCardBounds ((Params::ModuleSlot) (i - 1)).getRight());
            expect (view.getLocalBounds().contains (view.getCardBounds (Params::ModuleSlot::Space)));
            expect (view.getSummary (Params::ModuleSlot::Pitch).isNotEmpty(), "summaries filled");

            // Its power button is the module's On switch.
            auto* power = dynamic_cast<juce::ToggleButton*> (findDeep (view, "chainPower" + juce::String ((int) Params::ModuleSlot::Fx)));
            expect (power != nullptr);
            if (power != nullptr)
            {
                power->setToggleState (false, juce::sendNotificationSync);
                expect (plain (p, Params::moduleOnParamId (Params::ModuleSlot::Fx)) < 0.5f);
                power->setToggleState (true, juce::sendNotificationSync);
            }

            view.openModule (Params::ModuleSlot::DeEss);
            expect (p.isStudioMode());
            expect (ed->getPage() == YoVoxAudioProcessorEditor::Page::vocal);
            expect (findDeep (*editor, "deEssStudioView")->isVisible());
            expect (! view.isVisible());
        }

        //======================================================================
        beginTest ("The factory library: well beyond 30 presets, every genre and part, valid settings");
        {
            const auto& all = FactoryPresets::all();
            expect (all.size() >= 60, "size " + juce::String ((int) all.size()));

            YoVoxAudioProcessor p;
            std::set<juce::String> names;
            for (const auto& preset : all)
            {
                expect (names.insert (preset.name).second, "unique name: " + preset.name);
                expect (FactoryPresets::genres().contains (preset.genre), "genre: " + preset.genre);
                expect (FactoryPresets::parts().contains (preset.part), "part: " + preset.part);
                expect (preset.description.isNotEmpty());

                for (int g = 0; g < ModulePresets::numGroups; ++g)
                {
                    const auto& wanted = preset.modules[(size_t) g];
                    if (wanted.isNotEmpty())
                        expect (ModulePresets::presetNames ((ModulePresets::Group) g).contains (wanted), preset.name + ": module preset " + wanted);
                }

                for (const auto& [id, value] : FactoryPresets::explicitValues (preset))
                {
                    auto* param = p.apvts.getParameter (id);
                    expect (param != nullptr, preset.name + ": parameter " + id);
                    expect (! PresetManager::isKeptParameter (id), preset.name + " must not set " + id);
                    if (param != nullptr)
                    {
                        const auto range = param->getNormalisableRange();
                        expect (value >= range.start - 1.0e-4f && value <= range.end + 1.0e-4f, preset.name + ": " + id + " in range");
                    }
                }
            }

            for (const auto& genre : FactoryPresets::genres())
            {
                int count = 0;
                for (const auto& preset : all)
                    count += preset.genre == genre ? 1 : 0;
                expect (count >= 8, genre + " has " + juce::String (count));
            }
            for (const auto& part : FactoryPresets::parts())
            {
                int count = 0;
                for (const auto& preset : all)
                    count += preset.part == part ? 1 : 0;
                expect (count >= 5, part + " has " + juce::String (count));
            }
        }

        beginTest ("A factory preset recalls exactly, whatever was set before, and keeps the song key");
        {
            YoVoxAudioProcessor a, b;
            for (auto* p : { &a, &b })
            {
                p->setPlayConfigDetails (2, 2, fs, blockSize);
                p->prepareToPlay (fs, blockSize);
            }

            // Make the two processors very different first, with different keys.
            setPlain (a, Params::satDrive, 90.0f);
            setPlain (a, Params::compRatio, 12.0f);
            setPlain (a, Params::macroCleanHype, 0.0f);
            setPlain (a, Params::key, 2.0f);
            setPlain (b, Params::key, 2.0f);
            setPlain (a, Params::scale, 2.0f);
            setPlain (b, Params::scale, 2.0f);

            auto& pa = a.getPresetManager();
            auto& pb = b.getPresetManager();
            const int index = pa.indexOfKey ("factory:Trap Lead");
            expect (index >= 0);
            expect (pa.load (index));
            expect (pb.loadByKey ("factory:Trap Lead"));

            const auto target = pa.targetFor (pa.getEntries()[(size_t) index]);
            const auto& params = pa.getParameters();
            for (int i = 0; i < params.size(); ++i)
                expectWithinAbsoluteError (params[i]->getValue(), target[(size_t) i], 1.0e-6f, params[i]->getParameterID());

            expect (parameterValues (a) == parameterValues (b), "same settings");
            expectWithinAbsoluteError (plain (a, Params::key), 2.0f, 1.0e-6f);
            expectWithinAbsoluteError (plain (a, Params::scale), 2.0f, 1.0e-6f);
            expectEquals (pa.getCurrentName(), juce::String ("Trap Lead"));
            expect (! pa.isModified());

            // Same preset, same sound (bit-identical renders).
            const auto in = sine (196.0f, 24000);
            const auto outA = render (a, in);
            const auto outB = render (b, in);
            expect (outA == outB, "bit-identical");

            // A change marks it modified; changing back clears the mark.
            const float before = plain (a, Params::satDrive);
            setPlain (a, Params::satDrive, before + 10.0f);
            expect (pa.isModified());
            setPlain (a, Params::satDrive, before);
            expect (! pa.isModified());

            // The current preset is saved with the project.
            juce::MemoryBlock state;
            a.getStateInformation (state);
            YoVoxAudioProcessor c;
            c.setStateInformation (state.getData(), (int) state.getSize());
            expectEquals (c.getPresetManager().getCurrentName(), juce::String ("Trap Lead"));
            expect (! c.getPresetManager().isModified());
        }

        beginTest ("Every factory preset loads, recalls and renders without NaN");
        {
            YoVoxAudioProcessor p;
            p.setPlayConfigDetails (2, 2, fs, blockSize);
            p.prepareToPlay (fs, blockSize);
            auto& pm = p.getPresetManager();
            const auto in = sine (220.0f, 4096);
            int checked = 0;
            for (int i = 0; i < (int) pm.getEntries().size(); ++i)
            {
                if (! pm.getEntries()[(size_t) i].factory)
                    continue;
                pm.load (i);
                expect (! pm.isModified(), pm.getEntries()[(size_t) i].name);
                const auto out = render (p, in);
                bool finite = true;
                float peak = 0.0f;
                for (auto v : out)
                {
                    finite = finite && std::isfinite (v);
                    peak = juce::jmax (peak, std::abs (v));
                }
                expect (finite && peak < 2.0f, pm.getEntries()[(size_t) i].name + " output bounded");
                ++checked;
            }
            expectEquals (checked, (int) FactoryPresets::all().size() + 1);   // + Default

            // Next/previous step through the list in order.
            pm.load (0);
            pm.step (1);
            expectEquals (pm.indexOfKey (pm.getCurrentKey()), 1);
            pm.step (-1);
            pm.step (-1);
            expectEquals (pm.indexOfKey (pm.getCurrentKey()), (int) pm.getEntries().size() - 1);
        }

        beginTest ("Default preset: first in the list, what a new YoVox starts on, every setting at its start value");
        {
            YoVoxAudioProcessor fresh;
            auto& pm = fresh.getPresetManager();
            expect (PresetManager::isDefaultEntry (pm.getEntries().front()));
            expectEquals (pm.getEntries().front().name, juce::String ("Default"));
            expectEquals (pm.getCurrentKey(), PresetManager::defaultPresetKey());
            expect (! pm.isModified(), "a new YoVox is exactly Default");

            YoVoxAudioProcessor p;
            setPlain (p, Params::key, 4.0f);   // a song setting: Default keeps it
            p.getPresetManager().loadByKey ("factory:Pluto Mode");
            setPlain (p, Params::satDrive, 80.0f);
            expect (p.getPresetManager().loadByKey (PresetManager::defaultPresetKey()));
            for (auto* param : p.getParameters())
            {
                auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param);
                if (PresetManager::isKeptParameter (ranged->getParameterID()))
                    continue;
                expectWithinAbsoluteError (ranged->getValue(), ranged->getDefaultValue(), 1.0e-6f, ranged->getParameterID());
            }
            expectWithinAbsoluteError (plain (p, Params::key), 4.0f, 1.0e-6f);
            expectEquals (p.getPresetManager().getCurrentName(), juce::String ("Default"));
        }

        beginTest ("Factory presets load with the macros centred, and sound the same as with their macro positions");
        {
            YoVoxAudioProcessor p;
            auto& pm = p.getPresetManager();
            const auto in = [] {
                std::vector<float> v ((size_t) fs);
                double phase = 0.0;
                for (size_t i = 0; i < v.size(); ++i)
                {
                    const double t = (double) i / fs;
                    phase += juce::MathConstants<double>::twoPi * 196.0 * std::pow (2.0, 0.08 * std::sin (juce::MathConstants<double>::twoPi * 1.5 * t)) / fs;
                    v[i] = (float) (0.3 * (std::sin (phase) + 0.4 * std::sin (2.0 * phase) + 0.2 * std::sin (3.0 * phase)));
                }
                return v;
            }();

            float worstDb = -400.0f;
            juce::String worstName;
            for (const auto& preset : FactoryPresets::all())
            {
                // Moving the macros first must not carry over.
                setPlain (p, Params::macroCleanHype, 90.0f);
                setPlain (p, Params::macroDryWetSpace, 10.0f);
                setPlain (p, Params::quickCompIntensity, 30.0f);
                pm.loadByKey ("factory:" + preset.name);
                for (const auto& id : { Params::macroCleanHype, Params::macroNaturalHardTune, Params::macroDryWetSpace })
                    expectWithinAbsoluteError (plain (p, id), 50.0f, 1.0e-4f, preset.name + " " + id);
                // Compression and De-Ess start where the preset says (50 for most).
                expectWithinAbsoluteError (plain (p, Params::quickCompIntensity), preset.loadCompIntensity, 1.0e-4f, preset.name);
                expectWithinAbsoluteError (plain (p, Params::quickDeEssIntensity), preset.loadDeEssIntensity, 1.0e-4f, preset.name);
                expect (! pm.isModified(), preset.name);

                // The same preset the unbaked way: defaults, its values and its macro positions.
                YoVoxAudioProcessor baked, raw;
                for (auto* proc : { &baked, &raw })
                {
                    proc->setPlayConfigDetails (2, 2, fs, blockSize);
                    proc->prepareToPlay (fs, blockSize);
                }
                baked.getPresetManager().loadByKey ("factory:" + preset.name);
                for (auto* param : raw.getParameters())
                    param->setValueNotifyingHost (param->getDefaultValue());
                for (const auto& [id, v] : FactoryPresets::explicitValues (preset))
                    setPlain (raw, id, v);
                setPlain (raw, Params::quickCompIntensity, preset.loadCompIntensity);
                setPlain (raw, Params::quickDeEssIntensity, preset.loadDeEssIntensity);

                const auto a = render (baked, in);
                const auto b = render (raw, in);
                double signal = 0, diff = 0;
                for (size_t i = 0; i < a.size(); ++i)
                {
                    signal += (double) b[i] * b[i];
                    diff += (double) (a[i] - b[i]) * (a[i] - b[i]);
                }
                const float residualDb = (float) (10.0 * std::log10 ((diff + 1.0e-30) / (signal + 1.0e-30)));
                if (residualDb > worstDb) { worstDb = residualDb; worstName = preset.name; }
                expect (residualDb < -60.0f, preset.name + " sounds the same (difference " + juce::String (residualDb, 1) + " dB)");
            }
            logMessage ("Largest difference between centred-macro and original presets: " + juce::String (worstDb, 1) + " dB (" + worstName + ")");
        }

        beginTest ("Your own presets save, recall exactly (with Quick/Studio mode) and delete");
        {
            TempFolder temp;
            YoVoxAudioProcessor p;
            auto& pm = p.getPresetManager();
            pm.setRootFolder (temp.folder);

            pm.loadByKey ("factory:Silk Pop");
            setPlain (p, Params::satDrive, 42.0f);
            setPlain (p, Params::revMix, 33.0f);
            setPlain (p, Params::macroDryWetSpace, 70.0f);
            p.setStudioMode (true);
            const auto saved = parameterValues (p);

            expect (pm.saveUserPreset ("My Lead", "Pop", "Lead"));
            expect (pm.getUserPresetFolder().getChildFile ("My Lead.yovoxpreset").existsAsFile());
            expectEquals (pm.getCurrentName(), juce::String ("My Lead"));
            expect (! pm.isModified());

            pm.loadByKey ("factory:Hard Tune");
            p.setStudioMode (false);
            expect (pm.loadByKey ("user:My Lead"));
            expect (parameterValues (p) == saved, "recalled exactly");
            expect (p.isStudioMode());

            const int index = pm.indexOfKey ("user:My Lead");
            expect (index >= 0 && ! pm.getEntries()[(size_t) index].factory);
            expect (pm.deleteUserPreset (index));
            expect (pm.indexOfKey ("user:My Lead") < 0);
            expect (! pm.deleteUserPreset (0), "factory presets can't be deleted");
        }

        beginTest ("Favourites are kept on the computer");
        {
            TempFolder temp;
            {
                YoVoxAudioProcessor p;
                auto& pm = p.getPresetManager();
                pm.setRootFolder (temp.folder);
                pm.setFavourite ("factory:Dark Melody", true);
                pm.setFavourite ("factory:Radio Ready", true);
                pm.setFavourite ("factory:Radio Ready", false);
            }
            YoVoxAudioProcessor q;
            q.getPresetManager().setRootFolder (temp.folder);
            expect (q.getPresetManager().isFavourite ("factory:Dark Melody"));
            expect (! q.getPresetManager().isFavourite ("factory:Radio Ready"));
        }

        beginTest ("Undo and Redo step back and forward through changes and preset loads");
        {
            YoVoxAudioProcessor p;
            auto& pm = p.getPresetManager();
            pm.commitNow();
            expect (! pm.canUndo());

            setPlain (p, Params::satDrive, 35.0f);
            for (int k = 0; k < 3; ++k) pm.tick();      // settles: one step
            setPlain (p, Params::satDrive, 40.0f);
            setPlain (p, Params::satDrive, 60.0f);      // a quick burst
            for (int k = 0; k < 3; ++k) pm.tick();
            expect (pm.canUndo());

            expect (pm.undo());
            expectWithinAbsoluteError (plain (p, Params::satDrive), 35.0f, 0.01f);
            expect (pm.undo());
            expectWithinAbsoluteError (plain (p, Params::satDrive), Params::satDriveDefault, 0.01f);
            expect (pm.canRedo());
            expect (pm.redo());
            expectWithinAbsoluteError (plain (p, Params::satDrive), 35.0f, 0.01f);

            // A preset load is one step.
            const auto beforeLoad = parameterValues (p);
            pm.loadByKey ("factory:Pluto Mode");
            expect (pm.undo());
            expect (parameterValues (p) == beforeLoad, "recalled exactly");
        }

        beginTest ("A/B compare keeps two complete settings");
        {
            YoVoxAudioProcessor p;
            auto& pm = p.getPresetManager();
            setPlain (p, Params::satDrive, 25.0f);
            expectEquals (pm.getActiveSlot(), 0);

            pm.selectSlot (1);                            // B starts as a copy of A
            expectWithinAbsoluteError (plain (p, Params::satDrive), 25.0f, 0.01f);
            setPlain (p, Params::satDrive, 70.0f);
            pm.selectSlot (0);
            expectWithinAbsoluteError (plain (p, Params::satDrive), 25.0f, 0.01f);
            pm.selectSlot (1);
            expectWithinAbsoluteError (plain (p, Params::satDrive), 70.0f, 0.01f);

            pm.copyActiveToOther();                       // B -> A
            pm.selectSlot (0);
            expectWithinAbsoluteError (plain (p, Params::satDrive), 70.0f, 0.01f);
        }

        beginTest ("The preset drop-down lists by genre, searches, loads, and sets favourites");
        {
            TempFolder temp;
            YoVoxAudioProcessor p;
            p.getPresetManager().setRootFolder (temp.folder);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            if (ed == nullptr)
                return;
            editor->setSize (YoVoxAudioProcessorEditor::designWidth, YoVoxAudioProcessorEditor::designHeight);

            auto& drop = ed->getPresetDropDown();
            expect (! drop.isOpen());
            ed->togglePresetDropDown();
            expect (drop.isOpen());

            auto& list = drop.getList();
            juce::StringArray headers;
            for (const auto& row : list.getRows())
                if (row.header)
                    headers.add (row.title);
            for (const auto& genre : FactoryPresets::genres())
                expect (headers.contains (genre), "header " + genre);
            expect (! headers.contains ("Favourites"), "no favourites yet");

            // The text box reports changes asynchronously: wait (up to 3 s, for slow machines) until the list follows.
            const auto waitForRows = [&list] (auto&& done)
            {
                for (int i = 0; i < 60 && ! done(); ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            };
            const auto fullCount = list.getRows().size();
            drop.getSearchBox().setText ("hard tune", true);
            waitForRows ([&] { return list.getRows().size() != fullCount; });
            expect (list.getRows().size() > 1 && list.getRows().size() < 30, "search narrows the list");
            for (const auto& row : list.getRows())
                if (! row.header)
                {
                    const auto& e = p.getPresetManager().getEntries()[(size_t) row.entry];
                    expect ((e.name + " " + e.genre + " " + e.part + " " + e.description).toLowerCase().contains ("hard"), e.name);
                }

            // A click on the heart sets a favourite; the list then starts with Favourites.
            int firstPresetRow = -1;
            for (int r = 0; r < (int) list.getRows().size(); ++r)
                if (! list.getRows()[(size_t) r].header) { firstPresetRow = r; break; }
            expect (firstPresetRow >= 0);
            if (firstPresetRow < 0)
                return;
            const int entry = list.getRows()[(size_t) firstPresetRow].entry;
            const auto key = p.getPresetManager().getEntries()[(size_t) entry].key();
            list.clickRow (firstPresetRow, 5);
            expect (p.getPresetManager().isFavourite (key));
            drop.getSearchBox().setText ({}, true);
            waitForRows ([&] { return ! list.getRows().empty() && list.getRows().front().title == "Favourites"; });
            expectEquals (list.getRows().front().title, juce::String ("Favourites"));

            // A click on the name loads it and closes the list.
            int rowForEntry = -1;
            for (int r = 0; r < (int) list.getRows().size(); ++r)
                if (! list.getRows()[(size_t) r].header && list.getRows()[(size_t) r].entry == entry) { rowForEntry = r; break; }
            expect (rowForEntry >= 0);
            if (rowForEntry < 0)
                return;
            list.clickRow (rowForEntry, 200);
            expect (! drop.isOpen());
            expectEquals (p.getPresetManager().getCurrentKey(), key);

            ed->updatePresetBar();
            expectEquals (ed->getPresetNameButton().getShownText(), p.getPresetManager().getEntries()[(size_t) entry].name);
            setPlain (p, Params::satDrive, 77.0f);
            ed->updatePresetBar();
            expect (ed->getPresetNameButton().getShownText().endsWith ("*"));
        }

        beginTest ("The Presets page saves the current settings as your own preset");
        {
            TempFolder temp;
            YoVoxAudioProcessor p;
            p.getPresetManager().setRootFolder (temp.folder);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            if (ed == nullptr)
                return;
            ed->showPage (YoVoxAudioProcessorEditor::Page::presets);
            auto& browser = ed->getPresetBrowser();
            expect (browser.isVisible());
            browser.getSaveNameBox().setText ("Page Save", false);
            browser.getSaveButton().triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            expect (p.getPresetManager().indexOfKey ("user:Page Save") >= 0);
            expectEquals (p.getPresetManager().getCurrentName(), juce::String ("Page Save"));
        }

        //======================================================================
        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isNotEmpty())
        {
            beginTest ("Snapshot the M12b/M12c screens in both looks");
            TempFolder temp;
            YoVoxAudioProcessor p;
            p.getPresetManager().setRootFolder (temp.folder);
            p.setPlayConfigDetails (2, 2, fs, blockSize);
            p.prepareToPlay (fs, blockSize);
            p.getPresetManager().loadByKey ("factory:Silk Pop");
            p.getPresetManager().setFavourite ("factory:Dark Melody", true);
            p.getPresetManager().setFavourite ("factory:Trap Lead", true);
            setPlain (p, Params::macroCleanHype, 92.0f);
            setPlain (p, Params::macroNaturalHardTune, 80.0f);

            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* ed = dynamic_cast<YoVoxAudioProcessorEditor*> (editor.get());
            auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip"));
            if (ed == nullptr || strip == nullptr)
                return;
            editor->setSize (YoVoxAudioProcessorEditor::designWidth, YoVoxAudioProcessorEditor::designHeight);
            editor->addToDesktop (0);
            editor->setVisible (true);

            // A voice-like input: a gliding, vibrato-ish tone with harmonics.
            std::vector<float> in ((size_t) fs);
            double phase = 0.0;
            for (size_t i = 0; i < in.size(); ++i)
            {
                const double t = (double) i / fs;
                const double hz = 196.0 * std::pow (2.0, (t < 0.5 ? 0.0 : 0.18) + 0.01 * std::sin (juce::MathConstants<double>::twoPi * 5.5 * t));
                phase += juce::MathConstants<double>::twoPi * hz / fs;
                in[i] = (float) (0.35 * (std::sin (phase) + 0.5 * std::sin (2.0 * phase) + 0.25 * std::sin (3.0 * phase) + 0.12 * std::sin (5.0 * phase)));
            }

            for (auto look : { YoVoxTheme::Look::silver, YoVoxTheme::Look::black })
            {
                YoVoxTheme::setLook (look, false);
                const juce::String suffix = look == YoVoxTheme::Look::silver ? "silver" : "black";

                struct Shot { bool studio; Params::ModuleSlot slot; YoVoxAudioProcessorEditor::Page page; bool dropDown; const char* name; };
                using Pg = YoVoxAudioProcessorEditor::Page;
                for (const auto& shot : { Shot { false, Params::ModuleSlot::Pitch, Pg::vocal, false, "m12b-quick-macros" },
                                          Shot { true, Params::ModuleSlot::Pitch, Pg::vocal, false, "m12b-studio-pitch" },
                                          Shot { true, Params::ModuleSlot::Comp, Pg::vocal, false, "m12b-studio-comp" },
                                          Shot { true, Params::ModuleSlot::Tone, Pg::vocal, false, "m12b-studio-tone" },
                                          Shot { false, Params::ModuleSlot::Pitch, Pg::chain, false, "m12b-chain" },
                                          Shot { false, Params::ModuleSlot::Pitch, Pg::presets, false, "m12c-presets" },
                                          Shot { false, Params::ModuleSlot::Pitch, Pg::vocal, true, "m12c-dropdown" } })
                {
                    p.setStudioMode (shot.studio);
                    strip->setSelectedModule (shot.slot);
                    ed->showPage (shot.page);
                    for (int k = 0; k < 4; ++k)
                    {
                        const std::vector<float> part (in.begin() + (long) (k * in.size() / 4), in.begin() + (long) ((k + 1) * in.size() / 4));
                        render (p, part);
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                    }
                    if (shot.dropDown)
                        ed->togglePresetDropDown();
                    ed->getMacroFollower().update();
                    ed->updatePresetBar();
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                    writeSnapshot (*editor, snapshotDir, juce::String (shot.name) + "-" + suffix);
                    if (shot.dropDown)
                        ed->togglePresetDropDown();
                }
            }

            ed->showPage (YoVoxAudioProcessorEditor::Page::vocal);
            editor->removeFromDesktop();
        }

        YoVoxTheme::setLook (lookBefore, false);
    }
};

static PresetAndChainTestsM12 presetAndChainTestsM12;

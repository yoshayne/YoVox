#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "dsp/PitchCorrector.h"
#include "ui/ChainStrip.h"
#include "ui/KeyScalePicker.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>

// Tests for the key/scale picker added after M9 (Flats/Sharps, 12 keys,
// scale buttons, Custom notes edited in the key grid) and the two Harmonic
// scales appended to the scale list.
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

    template <typename Condition>
    bool waitUntil (Condition condition, int maxMs = 3000)
    {
        for (int waited = 0; waited < maxMs && ! condition(); waited += 20)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        return condition();
    }

    // A slightly off-key sung-like tone (G#3 + 30 cents) so the pitch
    // engine has real correction work to do.
    juce::AudioBuffer<float> render (YoVoxAudioProcessor& p, int blocks, int startSample)
    {
        juce::AudioBuffer<float> out (2, blocks * 512);
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        const double f0 = 207.65 * std::pow (2.0, 30.0 / 1200.0);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double n = (double) (startSample + b * 512 + i);
                double s = 0.0;
                for (int k = 1; k <= 12; ++k)
                    s += std::sin (juce::MathConstants<double>::twoPi * f0 * k * n / fs) / k;
                buffer.setSample (0, i, (float) (0.2 * s));
                buffer.setSample (1, i, (float) (0.2 * s));
            }
            p.processBlock (buffer, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, b * 512, buffer, ch, 0, 512);
        }
        return out;
    }
}

class KeyScalePickerTests final : public juce::UnitTest
{
public:
    KeyScalePickerTests() : juce::UnitTest ("Key and scale picker", "YoVox") {}

    void runTest() override
    {
        beginTest ("Old scale numbers are unchanged; the Harmonic scales are added after Custom");
        {
            // Saved projects store the scale's number, so these must never move.
            expectEquals ((int) Params::Scale::Chromatic, 0);
            expectEquals ((int) Params::Scale::Major, 1);
            expectEquals ((int) Params::Scale::Minor, 2);
            expectEquals ((int) Params::Scale::Dorian, 3);
            expectEquals ((int) Params::Scale::PentatonicMajor, 4);
            expectEquals ((int) Params::Scale::PentatonicMinor, 5);
            expectEquals ((int) Params::Scale::Blues, 6);
            expectEquals ((int) Params::Scale::Custom, 7);
            expectEquals ((int) Params::Scale::HarmonicMajor, 8);
            expectEquals ((int) Params::Scale::HarmonicMinor, 9);
            expectEquals (Params::scaleChoices.size(), Params::numScales);
            expectEquals (Params::scaleChoices[8], juce::String ("Harmonic Major"));
            expectEquals (Params::scaleChoices[9], juce::String ("Harmonic Minor"));
        }

        beginTest ("Harmonic Minor and Harmonic Major allow exactly the right notes");
        {
            std::array<bool, 12> unused {};
            auto allowedSet = [&] (int key, Params::Scale s)
            {
                juce::StringArray names;
                for (int pc = 0; pc < 12; ++pc)
                    if (Params::isPitchClassAllowed (pc, key, (int) s, unused))
                        names.add (Params::noteName (pc, false));
                return names.joinIntoString (" ");
            };

            expectEquals (allowedSet (9, Params::Scale::HarmonicMinor), juce::String ("C D E F G# A B"));  // A harmonic minor
            expectEquals (allowedSet (0, Params::Scale::HarmonicMajor), juce::String ("C D E F G G# B"));  // C harmonic major

            // A sung G (67) in A harmonic minor goes to G# (68), not to G.
            expectEquals (PitchCorrector::findNearestAllowedMidiNote (67.4f, 9, (int) Params::Scale::HarmonicMinor, unused), 68);
        }

        beginTest ("Clicking a key sets the Key; clicking a scale sets the Scale");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* picker = dynamic_cast<KeyScalePicker*> (findDeep (*editor, "keyScalePicker"));
            expect (picker != nullptr, "the Pitch panel has the picker");

            if (picker != nullptr)
            {
                picker->getKeyButton (7).triggerClick();              // G
                picker->getScaleButton (Params::Scale::HarmonicMinor).triggerClick();
                waitUntil ([&] { return juce::roundToInt (plainValue (p, Params::scale)) == (int) Params::Scale::HarmonicMinor; });
                expectEquals (juce::roundToInt (plainValue (p, Params::key)), 7);
                expectEquals (juce::roundToInt (plainValue (p, Params::scale)), (int) Params::Scale::HarmonicMinor);
                expectEquals (picker->getNotesText(), juce::String ("Notes: G A A# C D D# F#"));

                // Automation / presets move the picker too.
                setPlain (p, Params::key, 2.0f);
                setPlain (p, Params::scale, (float) (int) Params::Scale::Major);
                waitUntil ([&] { return picker->getNotesText() == "Notes: D E F# G A B C#"; });
                expectEquals (picker->getNotesText(), juce::String ("Notes: D E F# G A B C#"));
            }
        }

        beginTest ("With Scale = Custom the key grid turns notes on and off");
        {
            YoVoxAudioProcessor p;
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            auto* picker = dynamic_cast<KeyScalePicker*> (findDeep (*editor, "keyScalePicker"));
            expect (picker != nullptr);

            if (picker != nullptr)
            {
                const int keyBefore = juce::roundToInt (plainValue (p, Params::key));
                picker->getScaleButton (Params::Scale::Custom).triggerClick();
                waitUntil ([&] { return juce::roundToInt (plainValue (p, Params::scale)) == (int) Params::Scale::Custom; });

                const bool before = plainValue (p, Params::noteMaskParamIds[1]) > 0.5f;   // C#
                picker->getKeyButton (1).triggerClick();
                waitUntil ([&] { return (plainValue (p, Params::noteMaskParamIds[1]) > 0.5f) != before; });
                expect ((plainValue (p, Params::noteMaskParamIds[1]) > 0.5f) != before, "clicking C# toggled its custom note");
                expectEquals (juce::roundToInt (plainValue (p, Params::key)), keyBefore, "in Custom, clicks do not change the key");

                picker->getKeyButton (1).triggerClick();
                waitUntil ([&] { return (plainValue (p, Params::noteMaskParamIds[1]) > 0.5f) == before; });
                expect ((plainValue (p, Params::noteMaskParamIds[1]) > 0.5f) == before, "a second click turns it back");
            }
        }

        beginTest ("Flats only changes the note names: no parameter and no sample of audio changes");
        {
            YoVoxAudioProcessor a, b;
            for (auto* p : { &a, &b })
            {
                setPlain (*p, Params::key, 8.0f);   // G# / Ab
                setPlain (*p, Params::scale, (float) (int) Params::Scale::Minor);
                p->prepareToPlay (fs, 512);
            }

            std::unique_ptr<juce::AudioProcessorEditor> editor (b.createEditor());
            editor->setSize (1040, 820);
            auto* picker = dynamic_cast<KeyScalePicker*> (findDeep (*editor, "keyScalePicker"));
            auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip"));
            expect (picker != nullptr && strip != nullptr);

            std::vector<float> paramsBefore;
            for (auto* param : b.getParameters())
                paramsBefore.push_back (param->getValue());

            auto outA1 = render (a, 40, 0);
            auto outB1 = render (b, 40, 0);

            if (picker != nullptr)
            {
                expectEquals (picker->getKeyButton (8).getButtonText(), juce::String ("G#"));
                picker->getFlatsButton().triggerClick();   // delivered on the message loop
                waitUntil ([&] { return Params::prefersFlats (b.apvts.state); });
                expect (Params::prefersFlats (b.apvts.state));
                expectEquals (picker->getKeyButton (8).getButtonText(), juce::String ("Ab"));
                expectEquals (picker->getKeyButton (10).getButtonText(), juce::String ("Bb"));
                expectEquals (picker->getNotesText(), juce::String ("Notes: Ab Bb B Db Eb E Gb"));
            }

            if (strip != nullptr)
            {
                b.setStudioMode (true);
                waitUntil ([&] { return strip->getSummary (Params::ModuleSlot::Pitch).startsWith ("Ab Min"); });
                expect (strip->getSummary (Params::ModuleSlot::Pitch).startsWith ("Ab Min"),
                        "the strip spells the key with flats: " + strip->getSummary (Params::ModuleSlot::Pitch));
                b.setStudioMode (false);
            }

            int changedParams = 0;
            auto params = b.getParameters();
            for (size_t i = 0; i < paramsBefore.size(); ++i)
                if (! juce::exactlyEqual (params[(int) i]->getValue(), paramsBefore[i]))
                    ++changedParams;
            expectEquals (changedParams, 0);

            auto outA2 = render (a, 40, 40 * 512);
            auto outB2 = render (b, 40, 40 * 512);
            int differing = 0;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < outA1.getNumSamples(); ++i)
                {
                    if (! juce::exactlyEqual (outA1.getSample (ch, i), outB1.getSample (ch, i))) ++differing;
                    if (! juce::exactlyEqual (outA2.getSample (ch, i), outB2.getSample (ch, i))) ++differing;
                }
            expectEquals (differing, 0, "Flats/Sharps must never change the sound");
        }

        beginTest ("Flats is saved with the project and restored on reload");
        {
            juce::MemoryBlock saved;
            {
                YoVoxAudioProcessor p;
                p.apvts.state.setProperty (Params::noteNamesFlatsProperty, true, nullptr);
                p.getStateInformation (saved);
            }

            YoVoxAudioProcessor restored;
            restored.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (restored.createEditor());
            editor->setSize (1040, 820);
            auto* picker = dynamic_cast<KeyScalePicker*> (findDeep (*editor, "keyScalePicker"));
            expect (! Params::prefersFlats (restored.apvts.state), "a new instance spells with sharps");

            restored.setStateInformation (saved.getData(), (int) saved.getSize());
            expect (Params::prefersFlats (restored.apvts.state));
            if (picker != nullptr)
            {
                waitUntil ([&] { return picker->getKeyButton (1).getButtonText() == "Db"; });
                expectEquals (picker->getKeyButton (1).getButtonText(), juce::String ("Db"), "the open picker follows the reload");
            }
        }

        const auto snapshotDir = juce::SystemStats::getEnvironmentVariable ("YOVOX_SNAPSHOT_DIR", {});
        if (snapshotDir.isEmpty())
            return;

        beginTest ("Snapshot the Pitch panel with the picker");
        {
            YoVoxAudioProcessor p;
            setPlain (p, Params::key, 9.0f);
            setPlain (p, Params::scale, (float) (int) Params::Scale::HarmonicMinor);
            p.apvts.state.setProperty (Params::noteNamesFlatsProperty, true, nullptr);
            p.prepareToPlay (fs, 512);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            editor->setSize (1040, 820);
            editor->addToDesktop (0);
            editor->setVisible (true);
            auto* strip = dynamic_cast<ChainStrip*> (findDeep (*editor, "chainStrip"));

            for (const bool studioMode : { false, true })
            {
                p.setStudioMode (studioMode);
                if (strip != nullptr)
                    strip->setSelectedModule (Params::ModuleSlot::Pitch);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                render (p, 120, 0);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (200);

                const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
                juce::File file (snapshotDir + (studioMode ? "/picker-pitch-studio.png" : "/picker-pitch-quick.png"));
                file.deleteFile();
                if (auto stream = file.createOutputStream())
                    juce::PNGImageFormat().writeImageToStream (image, *stream);
                expect (file.existsAsFile());
            }

            // The Custom view of the grid.
            setPlain (p, Params::scale, (float) (int) Params::Scale::Custom);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
            juce::File file (snapshotDir + "/picker-pitch-custom.png");
            file.deleteFile();
            if (auto stream = file.createOutputStream())
                juce::PNGImageFormat().writeImageToStream (image, *stream);

            editor->removeFromDesktop();
        }
    }

private:
    static juce::Component* findDeep (juce::Component& root, const juce::String& id)
    {
        if (root.getComponentID() == id)
            return &root;
        for (auto* child : root.getChildren())
            if (auto* found = findDeep (*child, id))
                return found;
        return nullptr;
    }
};

static KeyScalePickerTests keyScalePickerTests;

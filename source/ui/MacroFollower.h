#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"

// "Knobs follow the macros" (M12b, Shayne's decision 2026-12-17, CLAUDE.md
// ground rule 2). While an Easy macro or a Quick intensity knob moves a
// setting, every slider showing that setting draws at the value the engine
// really uses, with a small gold mark at the user's own value, and its value
// box shows the engine's value. The macro never writes the parameter: this
// is display only, worked out with MacroEngine::apply - the same function
// the audio engine uses - and the engine's own current offsets.
//
// The follower walks the component tree it watches (the editor) on a timer
// and handles every slider that ControlStyle::attach tagged with a parameter
// ID, so new views need no extra code.
class MacroFollower final : private juce::Timer
{
public:
    MacroFollower (YoVoxAudioProcessor&, juce::Component& root);
    ~MacroFollower() override;

    // Bring every slider up to date now (tests call this; the timer does
    // it 30 times a second).
    void update();

    // The value a slider is drawn at right now (its own value when no
    // macro moves it).
    static double shownValue (const juce::Slider&);
    static bool isFollowingMacro (const juce::Slider&);

private:
    void timerCallback() override { update(); }
    void visit (juce::Component&, const MacroEngine::Offsets&);
    void follow (juce::Slider&, const juce::String& parameterID, const MacroEngine::Offsets&);

    YoVoxAudioProcessor& processor;
    juce::Component& root;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MacroFollower)
};

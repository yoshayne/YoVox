#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <utility>
#include <vector>

#include "Parameters.h"

// Per-module preset menus (M11d; SPEC_UI.md 6.1).
//
// Five groups: Dynamics (Comp + De-Ess together), Tone, Saturate, Space and
// FX. A module preset sets EVERY parameter of its own group: values it
// names are set to those values, and everything else in the group goes back
// to its default. So a preset always sounds the same, whatever was set
// before. It never touches a parameter outside its group (other modules,
// the Easy macros, Mix, gains, pitch), and it turns its own module(s) on.
// Dynamics also sets the Comp and De-Ess Quick knobs (the intensity
// macros): every Dynamics preset puts Compression at 100%, so you hear the
// preset's settings exactly, and Start Fresh puts it back to 65%.
//
// Names are YoVox's own vibe words (CLAUDE.md 1.1 and the preset-naming note).
// Values are first-pass starting points, to be tuned by ear.
namespace ModulePresets
{
    enum class Group { Dynamics = 0, Tone, Saturate, Space, Fx, count };
    constexpr int numGroups = static_cast<int> (Group::count);

    struct Preset
    {
        juce::String name;
        std::vector<std::pair<juce::String, float>> values;   // plain parameter values; choices and bools as 0, 1, 2...
    };

    // "Dynamics", "Tone", "Saturate", "Space", "FX".
    juce::String groupName (Group);

    // Every parameter a preset in this group sets (the module's own On
    // switch is not in this list; applying a preset turns it on separately).
    const juce::StringArray& parameterIds (Group);

    // The module On switches a preset in this group turns on.
    juce::StringArray onParameterIds (Group);

    const std::vector<Preset>& presets (Group);
    juce::StringArray presetNames (Group);

    // Which group's menu a chain-strip tab shows (Comp and De-Ess share
    // Dynamics); none for Cleanup, Pitch and Width.
    std::optional<Group> groupForSlot (Params::ModuleSlot);

    // Set every parameter in the group from the preset (message thread).
    // Each change is a single host gesture, so automation records it cleanly.
    void apply (juce::AudioProcessorValueTreeState&, Group, int presetIndex);

    // The preset whose values the group's parameters currently match, or -1.
    int findMatch (juce::AudioProcessorValueTreeState&, Group);
}

#pragma once

#include <array>
#include <utility>
#include <vector>

#include <juce_core/juce_core.h>

#include "ModulePresets.h"

// The factory preset library (M12c; SPEC_UI.md 6).
//
// Seventy whole-plugin presets, ten per genre (Pop, R&B, Hip-Hop, Trap,
// Hard Tune, Dream, Natural), each tagged with the vocal part it suits
// (Lead, Hook, Doubles, Ad-libs, Background). A preset is built from the
// module presets (M11d) - one per group, by name, empty = that group's
// defaults - plus the pitch, cleanup and width settings, any extra values,
// and the three Easy macro positions. Everything a preset doesn't name goes
// back to its default, so a preset always sounds the same whatever was set
// before (PresetManager applies it).
//
// Presets never change the song settings (Key, Scale, custom notes,
// reference tuning), the latency mode or Bypass.
//
// Names are YoVox's own (CLAUDE.md 1.1 and the open question on preset
// names; three working names wait for the lawyer's review, see
// docs/PRESETS.md). Values are first-pass starting points to tune by ear.
namespace FactoryPresets
{
    struct Preset
    {
        juce::String name, genre, part, description;
        std::array<juce::String, ModulePresets::numGroups> modules;   // Dynamics, Tone, Saturate, Space, FX
        std::vector<std::pair<juce::String, float>> values;           // plain values, set after the module presets
        float cleanHype = 50.0f, naturalHardTune = 50.0f, dryWetSpace = 50.0f;
        // Where the Compression and De-Ess knobs sit when the preset loads
        // (after its macros are built in, PresetManager::bakeMacros). 50 =
        // half of the preset's designed compression / de-essing, so there is
        // room to turn up; character presets start higher.
        float loadCompIntensity = 50.0f, loadDeEssIntensity = 50.0f;
    };

    const juce::StringArray& genres();   // in menu order
    const juce::StringArray& parts();
    const std::vector<Preset>& all();

    // Every parameter value the preset sets explicitly, in plain units
    // (module presets resolved, then the preset's own values, then the
    // macros). Anything absent goes to its default when the preset loads.
    std::vector<std::pair<juce::String, float>> explicitValues (const Preset&);
}

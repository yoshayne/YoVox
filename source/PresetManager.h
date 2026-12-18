#pragma once

#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "FactoryPresets.h"

// Whole-plugin presets (M12c; SPEC_UI.md 6): the factory library, your own
// saved presets, favourites, A/B compare and Undo/Redo. Message thread only.
//
// - Loading a preset sets every parameter: values the preset names, and
//   the default for everything else, so it always sounds the same. It never
//   touches the song settings (Key, Scale, custom notes, reference tuning),
//   the latency mode or Bypass (isKeptParameter). Your own presets also
//   bring back Quick/Studio mode; factory presets leave the mode as it is.
// - The current preset's name and key are saved in the project (presentation
//   properties on apvts.state), and the top bar shows a * once you change it.
// - Your presets are files in Documents/YoVox/Presets (*.yovoxpreset, plain
//   XML); favourites are listed in Documents/YoVox/Favourites.txt. They are
//   per computer, like the look and window size.
// - Undo/Redo keeps the last 100 changes. Changes are grouped: anything
//   that settles within half a second is one step, and a preset load, an A/B
//   switch or an Undo is always its own step. The editor runs the tracking
//   (startTracking) while it is open.
// - A/B: two complete settings slots for comparing; switching stores the
//   current settings in the active slot and loads the other one.
class PresetManager final : public juce::ChangeBroadcaster,
                            private juce::Timer
{
public:
    PresetManager (juce::AudioProcessor&, juce::AudioProcessorValueTreeState&);
    ~PresetManager() override;

    struct Entry
    {
        juce::String name, genre, part, description;
        bool factory = true;
        int factoryIndex = -1;
        juce::File file;
        juce::String key() const { return (factory ? "factory:" : "user:") + (factory ? name : file.getFileNameWithoutExtension()); }
    };

    static constexpr const char* userGroupName = "My Presets";

    // The Default preset: every setting at its starting value (a new
    // YoVox), first in the list under its own "Start" heading.
    static constexpr const char* defaultPresetName = "Default";
    static constexpr const char* startGroupName = "Start";
    static juce::String defaultPresetKey() { return juce::String ("factory:") + defaultPresetName; }
    static bool isDefaultEntry (const Entry& e) { return e.factory && e.factoryIndex < 0; }

    // Default, then the factory presets (in genre order), then your own (by name).
    const std::vector<Entry>& getEntries() const noexcept { return entries; }
    int indexOfKey (const juce::String& key) const;
    void refreshUserPresets();

    bool load (int entryIndex);
    bool loadByKey (const juce::String& key);
    void step (int delta);          // the < > buttons: previous / next preset

    juce::String getCurrentKey() const;
    juce::String getCurrentName() const;    // "" when nothing has been loaded
    bool isModified();                      // the settings differ from the current preset's

    // Your own presets.
    bool saveUserPreset (const juce::String& name, const juce::String& genre, const juce::String& part);
    bool deleteUserPreset (int entryIndex);
    void setRootFolder (const juce::File&);  // tests use a temporary folder
    juce::File getUserPresetFolder() const { return rootFolder.getChildFile ("Presets"); }
    static juce::String sanitiseName (const juce::String&);

    // Favourites (by preset key).
    bool isFavourite (const juce::String& key) const { return favourites.contains (key); }
    void setFavourite (const juce::String& key, bool shouldBeFavourite);
    const juce::StringArray& getFavourites() const noexcept { return favourites; }

    // A/B compare.
    int getActiveSlot() const noexcept { return activeSlot; }
    void selectSlot (int slot);          // 0 = A, 1 = B
    void copyActiveToOther();

    // Undo / Redo.
    bool canUndo() const noexcept { return ! undoStack.empty() || pendingDiffers(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
    bool undo();
    bool redo();
    void tick();                         // the tracking timer (tests call it directly)
    void commitNow();                    // record the current settings as an undo step now
    void startTracking() { commitNow(); startTimerHz (4); }
    void stopTracking() { stopTimer(); }

    // Parameters presets never change.
    static bool isKeptParameter (const juce::String& parameterID);

    // The normalised target of every parameter for an entry (kept
    // parameters: their current values). For tests and the * check.
    std::vector<float> targetFor (const Entry&) const;
    void bakeMacros (std::vector<float>& normalisedTarget, float loadCompIntensity, float loadDeEssIntensity) const;
    const juce::Array<juce::RangedAudioParameter*>& getParameters() const noexcept { return parameters; }

private:
    using Snapshot = std::vector<float>;

    void timerCallback() override { tick(); }
    Snapshot capture() const;
    void restore (const Snapshot&);
    bool pendingDiffers() const;
    bool differs (const Snapshot&, const Snapshot&) const;
    void setCurrent (const Entry*);
    void loadFavourites();
    void saveFavourites() const;
    void rebuildEntries();

    juce::AudioProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;
    juce::Array<juce::RangedAudioParameter*> parameters;
    std::vector<bool> kept;

    juce::File rootFolder;
    std::vector<Entry> entries;
    juce::StringArray favourites;

    // The current preset's targets, for the * check (rebuilt when the key changes).
    juce::String cachedTargetKey;
    Snapshot cachedTarget;

    // Undo history.
    std::vector<Snapshot> undoStack, redoStack;
    Snapshot committed, pending;
    int stableTicks = 0;
    static constexpr size_t maxUndo = 100;

    // A/B slots.
    struct Slot { Snapshot values; bool filled = false; juce::String key, name; };
    std::array<Slot, 2> slots;
    int activeSlot = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetManager)
};

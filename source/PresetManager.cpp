#include "PresetManager.h"
#include "dsp/MacroEngine.h"

namespace
{
    const juce::Identifier presetKeyProperty  { "presetKey" };
    const juce::Identifier presetNameProperty { "presetName" };
    constexpr float tolerance = 0.002f;   // normalised; well below one step of any control
    const char* const fileSuffix = ".yovoxpreset";
}

PresetManager::PresetManager (juce::AudioProcessor& p, juce::AudioProcessorValueTreeState& state)
    : processor (p), apvts (state)
{
    for (auto* param : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            parameters.add (ranged);
            kept.push_back (isKeptParameter (ranged->getParameterID()));
        }

    rootFolder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("YoVox");
    loadFavourites();
    rebuildEntries();

    // A new YoVox starts on the Default preset (a project being opened
    // replaces this with its own saved preset name).
    if (getCurrentKey().isEmpty())
        setCurrent (&entries.front());
    committed = capture();
    pending = committed;
}

PresetManager::~PresetManager()
{
    stopTimer();
}

bool PresetManager::isKeptParameter (const juce::String& id)
{
    using namespace Params;
    if (id == key || id == scale || id == refTuning || id == latencyMode || id == bypass)
        return true;
    for (const auto& mask : noteMaskParamIds)
        if (id == mask)
            return true;
    return false;
}

//==============================================================================
void PresetManager::setRootFolder (const juce::File& folder)
{
    rootFolder = folder;
    loadFavourites();
    rebuildEntries();
}

void PresetManager::rebuildEntries()
{
    entries.clear();

    Entry start;
    start.name = defaultPresetName;
    start.genre = startGroupName;
    start.description = "Every setting at its starting value, the same as a new YoVox: a clean slate to build your own sound.";
    start.factory = true;
    start.factoryIndex = -1;
    entries.push_back (start);

    // Factory presets in genre order.
    const auto& factory = FactoryPresets::all();
    for (const auto& genre : FactoryPresets::genres())
        for (int i = 0; i < (int) factory.size(); ++i)
            if (factory[(size_t) i].genre == genre)
            {
                Entry e;
                e.name = factory[(size_t) i].name;
                e.genre = genre;
                e.part = factory[(size_t) i].part;
                e.description = factory[(size_t) i].description;
                e.factory = true;
                e.factoryIndex = i;
                entries.push_back (e);
            }

    // Your own presets, by name.
    std::vector<Entry> user;
    for (const auto& file : getUserPresetFolder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + fileSuffix))
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("YoVoxPreset"))
            continue;
        Entry e;
        e.name = xml->getStringAttribute ("name", file.getFileNameWithoutExtension());
        e.genre = xml->getStringAttribute ("genre", userGroupName);
        e.part = xml->getStringAttribute ("part");
        e.description = xml->getStringAttribute ("description");
        e.factory = false;
        e.file = file;
        user.push_back (e);
    }
    std::sort (user.begin(), user.end(), [] (const Entry& a, const Entry& b) { return a.name.compareNatural (b.name) < 0; });
    entries.insert (entries.end(), user.begin(), user.end());
}

void PresetManager::refreshUserPresets()
{
    rebuildEntries();
    sendChangeMessage();
}

int PresetManager::indexOfKey (const juce::String& k) const
{
    for (int i = 0; i < (int) entries.size(); ++i)
        if (entries[(size_t) i].key() == k)
            return i;
    return -1;
}

//==============================================================================
std::vector<float> PresetManager::targetFor (const Entry& entry) const
{
    Snapshot target ((size_t) parameters.size());
    for (int i = 0; i < parameters.size(); ++i)
        target[(size_t) i] = kept[(size_t) i] ? parameters[i]->getValue() : parameters[i]->getDefaultValue();

    auto setPlain = [&] (const juce::String& id, float plain)
    {
        for (int i = 0; i < parameters.size(); ++i)
            if (! kept[(size_t) i] && parameters[i]->getParameterID() == id)
            {
                target[(size_t) i] = parameters[i]->convertTo0to1 (plain);
                return;
            }
    };

    if (entry.factory)
    {
        if (juce::isPositiveAndBelow (entry.factoryIndex, (int) FactoryPresets::all().size()))
        {
            const auto& preset = FactoryPresets::all()[(size_t) entry.factoryIndex];
            for (const auto& [id, v] : FactoryPresets::explicitValues (preset))
                setPlain (id, v);
            bakeMacros (target, preset.loadCompIntensity, preset.loadDeEssIntensity);
        }
    }
    else if (auto xml = juce::XmlDocument::parse (entry.file))
    {
        for (auto* param : xml->getChildWithTagNameIterator ("PARAM"))
            setPlain (param->getStringAttribute ("id"), (float) param->getDoubleAttribute ("value"));
    }

    return target;
}

void PresetManager::bakeMacros (Snapshot& target, float loadCompIntensity, float loadDeEssIntensity) const
{
    // A factory preset loads with the macros back in the middle. The
    // preset's own macro positions are built into the knobs they move
    // instead, with the same MacroEngine::apply the engine uses, so you
    // always start turning the macros from neutral (Shayne, 2026-12-18).
    // The Compression and De-Ess knobs then start where the preset says
    // (usually 50: half the designed amount, room to turn up).
    auto indexOf = [this] (const juce::String& id)
    {
        for (int i = 0; i < parameters.size(); ++i)
            if (parameters[i]->getParameterID() == id)
                return i;
        return -1;
    };
    auto plainAt = [&] (int i) { return parameters[i]->convertFrom0to1 (target[(size_t) i]); };

    const int hype = indexOf (Params::macroCleanHype), hard = indexOf (Params::macroNaturalHardTune),
              wet = indexOf (Params::macroDryWetSpace), compInt = indexOf (Params::quickCompIntensity),
              dsInt = indexOf (Params::quickDeEssIntensity);
    if (hype < 0 || hard < 0 || wet < 0 || compInt < 0 || dsInt < 0)
        return;

    // Only the three Easy macros are built in. The Compression and De-Ess
    // knobs are not: they are set to the preset's own starting point below
    // (building them in as well would apply them twice).
    const auto offsets = MacroEngine::computeOffsets (plainAt (hype), plainAt (hard), plainAt (wet), Params::macroIntensityNeutral,
                                                      Params::macroIntensityNeutral);
    for (int i = 0; i < parameters.size(); ++i)
    {
        const auto t = MacroEngine::targetForParameter (parameters[i]->getParameterID());
        if (t != MacroEngine::Target::none && ! kept[(size_t) i])
            target[(size_t) i] = parameters[i]->convertTo0to1 (MacroEngine::apply (t, plainAt (i), offsets));
    }

    target[(size_t) hype] = parameters[hype]->convertTo0to1 (50.0f);
    target[(size_t) hard] = parameters[hard]->convertTo0to1 (50.0f);
    target[(size_t) wet] = parameters[wet]->convertTo0to1 (50.0f);
    target[(size_t) compInt] = parameters[compInt]->convertTo0to1 (loadCompIntensity);
    target[(size_t) dsInt] = parameters[dsInt]->convertTo0to1 (loadDeEssIntensity);
}

bool PresetManager::load (int entryIndex)
{
    if (! juce::isPositiveAndBelow (entryIndex, (int) entries.size()))
        return false;

    const auto entry = entries[(size_t) entryIndex];
    commitNow();
    restore (targetFor (entry));

    if (! entry.factory)
        if (auto xml = juce::XmlDocument::parse (entry.file))
            if (xml->hasAttribute ("studio"))
                apvts.state.setProperty (Params::uiModeProperty, xml->getBoolAttribute ("studio"), nullptr);

    setCurrent (&entry);
    commitNow();
    sendChangeMessage();
    return true;
}

bool PresetManager::loadByKey (const juce::String& k)
{
    return load (indexOfKey (k));
}

void PresetManager::step (int delta)
{
    if (entries.empty())
        return;
    const int current = indexOfKey (getCurrentKey());
    const int count = (int) entries.size();
    const int next = current < 0 ? (delta > 0 ? 0 : count - 1) : ((current + delta) % count + count) % count;
    load (next);
}

juce::String PresetManager::getCurrentKey() const  { return apvts.state.getProperty (presetKeyProperty).toString(); }
juce::String PresetManager::getCurrentName() const { return apvts.state.getProperty (presetNameProperty).toString(); }

void PresetManager::setCurrent (const Entry* entry)
{
    apvts.state.setProperty (presetKeyProperty, entry != nullptr ? entry->key() : juce::String(), nullptr);
    apvts.state.setProperty (presetNameProperty, entry != nullptr ? entry->name : juce::String(), nullptr);
    cachedTargetKey.clear();
}

bool PresetManager::isModified()
{
    const auto k = getCurrentKey();
    if (k.isEmpty())
        return false;

    if (k != cachedTargetKey)
    {
        const int index = indexOfKey (k);
        if (index < 0)
            return false;   // the preset's file is gone: nothing to compare with
        cachedTarget = targetFor (entries[(size_t) index]);
        cachedTargetKey = k;
    }

    for (int i = 0; i < parameters.size(); ++i)
        if (! kept[(size_t) i] && std::abs (parameters[i]->getValue() - cachedTarget[(size_t) i]) > tolerance)
            return true;
    return false;
}

//==============================================================================
juce::String PresetManager::sanitiseName (const juce::String& name)
{
    return juce::File::createLegalFileName (name.trim()).substring (0, 64).trim();
}

bool PresetManager::saveUserPreset (const juce::String& name, const juce::String& genre, const juce::String& part)
{
    const auto fileName = sanitiseName (name);
    if (fileName.isEmpty())
        return false;

    auto folder = getUserPresetFolder();
    if (! folder.createDirectory())
        return false;

    juce::XmlElement xml ("YoVoxPreset");
    xml.setAttribute ("name", name.trim());
    xml.setAttribute ("genre", genre.isNotEmpty() ? genre : juce::String (userGroupName));
    xml.setAttribute ("part", part);
    xml.setAttribute ("stateVersion", Params::currentStateVersion);
    xml.setAttribute ("studio", (bool) apvts.state.getProperty (Params::uiModeProperty, Params::defaultIsStudioMode));

    for (int i = 0; i < parameters.size(); ++i)
    {
        if (kept[(size_t) i])
            continue;
        auto* param = parameters[i];
        auto* child = xml.createNewChildElement ("PARAM");
        child->setAttribute ("id", param->getParameterID());
        child->setAttribute ("value", (double) param->convertFrom0to1 (param->getValue()));
    }

    const auto file = folder.getChildFile (fileName + fileSuffix);
    if (! xml.writeTo (file))
        return false;

    rebuildEntries();
    Entry saved;
    saved.factory = false;
    saved.file = file;
    if (const int index = indexOfKey (saved.key()); index >= 0)
        setCurrent (&entries[(size_t) index]);
    sendChangeMessage();
    return true;
}

bool PresetManager::deleteUserPreset (int entryIndex)
{
    if (! juce::isPositiveAndBelow (entryIndex, (int) entries.size()) || entries[(size_t) entryIndex].factory)
        return false;

    const auto key = entries[(size_t) entryIndex].key();
    if (! entries[(size_t) entryIndex].file.deleteFile())
        return false;

    setFavourite (key, false);
    if (getCurrentKey() == key)
        setCurrent (nullptr);
    rebuildEntries();
    sendChangeMessage();
    return true;
}

//==============================================================================
void PresetManager::loadFavourites()
{
    favourites.clear();
    const auto file = rootFolder.getChildFile ("Favourites.txt");
    if (file.existsAsFile())
    {
        favourites.addLines (file.loadFileAsString());
        favourites.trim();
        favourites.removeEmptyStrings();
        favourites.removeDuplicates (false);
    }
}

void PresetManager::saveFavourites() const
{
    if (rootFolder.createDirectory())
        rootFolder.getChildFile ("Favourites.txt").replaceWithText (favourites.joinIntoString ("\n"));
}

void PresetManager::setFavourite (const juce::String& k, bool shouldBeFavourite)
{
    if (shouldBeFavourite == favourites.contains (k))
        return;
    if (shouldBeFavourite)
        favourites.add (k);
    else
        favourites.removeString (k);
    saveFavourites();
    sendChangeMessage();
}

//==============================================================================
PresetManager::Snapshot PresetManager::capture() const
{
    Snapshot s ((size_t) parameters.size());
    for (int i = 0; i < parameters.size(); ++i)
        s[(size_t) i] = parameters[i]->getValue();
    return s;
}

void PresetManager::restore (const Snapshot& s)
{
    if ((int) s.size() != parameters.size())
        return;

    for (int i = 0; i < parameters.size(); ++i)
    {
        auto* param = parameters[i];
        if (std::abs (param->getValue() - s[(size_t) i]) < 1.0e-7f)
            continue;
        param->beginChangeGesture();
        param->setValueNotifyingHost (s[(size_t) i]);
        param->endChangeGesture();
    }
}

bool PresetManager::differs (const Snapshot& a, const Snapshot& b) const
{
    if (a.size() != b.size())
        return true;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::abs (a[i] - b[i]) > 1.0e-6f)
            return true;
    return false;
}

bool PresetManager::pendingDiffers() const
{
    return differs (capture(), committed);
}

void PresetManager::commitNow()
{
    const auto now = capture();
    if (differs (now, committed))
    {
        undoStack.push_back (committed);
        if (undoStack.size() > maxUndo)
            undoStack.erase (undoStack.begin());
        redoStack.clear();
        committed = now;
    }
    pending = now;
    stableTicks = 0;
}

void PresetManager::tick()
{
    // Group a burst of changes: commit once the settings have been still
    // for two ticks (about half a second).
    const auto now = capture();
    if (differs (now, pending))
    {
        pending = now;
        stableTicks = 0;
        return;
    }

    if (++stableTicks >= 2 && differs (now, committed))
    {
        commitNow();
        sendChangeMessage();
    }
}

bool PresetManager::undo()
{
    commitNow();   // a change still settling counts as the last step
    if (undoStack.empty())
        return false;

    redoStack.push_back (committed);
    committed = undoStack.back();
    undoStack.pop_back();
    restore (committed);
    pending = committed;
    stableTicks = 0;
    sendChangeMessage();
    return true;
}

bool PresetManager::redo()
{
    commitNow();
    if (redoStack.empty())
        return false;

    undoStack.push_back (committed);
    committed = redoStack.back();
    redoStack.pop_back();
    restore (committed);
    pending = committed;
    stableTicks = 0;
    sendChangeMessage();
    return true;
}

//==============================================================================
void PresetManager::selectSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeSlot)
        return;

    commitNow();
    auto& from = slots[(size_t) activeSlot];
    from.values = capture();
    from.filled = true;
    from.key = getCurrentKey();
    from.name = getCurrentName();

    auto& to = slots[(size_t) slot];
    if (! to.filled)
        to = from;   // the first visit copies the current settings

    restore (to.values);
    apvts.state.setProperty (presetKeyProperty, to.key, nullptr);
    apvts.state.setProperty (presetNameProperty, to.name, nullptr);
    cachedTargetKey.clear();
    activeSlot = slot;
    commitNow();
    sendChangeMessage();
}

void PresetManager::copyActiveToOther()
{
    auto& other = slots[(size_t) (1 - activeSlot)];
    other.values = capture();
    other.filled = true;
    other.key = getCurrentKey();
    other.name = getCurrentName();
    sendChangeMessage();
}

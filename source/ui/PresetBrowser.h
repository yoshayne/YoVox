#pragma once

#include <functional>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../PresetManager.h"

// The preset screens (M12c; SPEC_UI.md 6, Shayne's drop-down decision of
// 2026-12-17). Both list the same presets through PresetList:
// - PresetDropDown: opens under the preset name in the top bar. A search
//   box, Favourites first, then every preset grouped by genre, then your own
//   presets; a tick on the current one and a heart on every row. Picking a
//   preset loads it and closes the list; clicking outside or Escape closes it.
// - PresetBrowserView: the Presets page on the left rail. Filters by genre,
//   vocal part and favourites, a search box, the details of the selected
//   preset (load, favourite, delete your own) and "Save current settings".

//==============================================================================
class PresetList final : public juce::Component,
                         private juce::ListBoxModel
{
public:
    explicit PresetList (PresetManager&);

    struct Row
    {
        bool header = false;
        juce::String title;     // header text
        int entry = -1;         // index into PresetManager::getEntries()
    };

    // What to show. group: "" = everything grouped (with Favourites first),
    // "Favourites", a genre, or PresetManager::userGroupName.
    void setFilter (const juce::String& search, const juce::String& group, const juce::String& part);
    void refresh();
    const std::vector<Row>& getRows() const noexcept { return rows; }

    int getSelectedEntry() const;
    void selectEntry (int entry);
    void scrollToCurrent();

    std::function<void (int entry)> onPick;        // a click on a row (not on its heart)
    std::function<void (int entry)> onSelect;      // the selection moved
    bool showGenreColumn = false;

    void resized() override { list.setBounds (getLocalBounds()); }

    // For tests: what a click at x on a row does.
    void clickRow (int row, int x);

private:
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRowSelected) override;
    bool matches (const PresetManager::Entry&) const;

    PresetManager& manager;
    juce::ListBox list;
    std::vector<Row> rows;
    juce::String searchText, groupFilter, partFilter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetList)
};

//==============================================================================
class PresetDropDown final : public juce::Component
{
public:
    PresetDropDown (PresetManager&, std::function<void()> openBrowser);

    void open (juce::Rectangle<int> under);   // design-canvas area of the preset name
    void close();
    bool isOpen() const noexcept { return isVisible(); }

    PresetList& getList() { return list; }
    juce::TextEditor& getSearchBox() { return search; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    PresetManager& manager;
    PresetList list;
    juce::TextEditor search;
    juce::TextButton browseButton { "Open the preset browser" };
    juce::Rectangle<int> panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetDropDown)
};

//==============================================================================
class PresetBrowserView final : public juce::Component,
                                private juce::ChangeListener
{
public:
    explicit PresetBrowserView (PresetManager&);
    ~PresetBrowserView() override;

    PresetList& getList() { return list; }
    juce::TextEditor& getSaveNameBox() { return saveName; }
    juce::TextButton& getSaveButton() { return saveButton; }
    void showGroup (const juce::String& group);
    void focusSave();

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void updateDetails();
    void applyFilter();
    void save();

    PresetManager& manager;
    PresetList list;
    juce::TextEditor search;
    juce::OwnedArray<juce::TextButton> groupButtons, partButtons;
    juce::String group, part;

    juce::Label detailName, detailInfo, detailText;
    juce::TextButton loadButton { "Load" }, favouriteButton { "Favourite" }, deleteButton { "Delete" };

    juce::TextEditor saveName;
    juce::ComboBox saveGenre, savePart;
    juce::TextButton saveButton { "Save" };
    juce::Label saveStatus;

    juce::Rectangle<int> filterArea, detailArea, saveArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBrowserView)
};

//==============================================================================
// The preset name in the top bar: the current preset (with * once changed)
// and its genre and part; a click opens the drop-down.
class PresetNameButton final : public juce::Button
{
public:
    PresetNameButton() : juce::Button ("presetName") { setComponentID ("presetNameButton"); }

    void setPreset (const juce::String& name, const juce::String& info, bool modified);
    juce::String getShownText() const { return name + (modified ? " *" : ""); }

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String name, info;
    bool modified = false;
};

#include "PresetBrowser.h"
#include "YoVoxLookAndFeel.h"

namespace
{
    constexpr int heartWidth = 30;

    juce::Path heartPath (juce::Rectangle<float> r)
    {
        juce::Path p;
        const float w = r.getWidth(), h = r.getHeight();
        const float x = r.getX(), y = r.getY();
        p.startNewSubPath (x + w * 0.5f, y + h * 0.95f);
        p.cubicTo (x - w * 0.15f, y + h * 0.45f, x + w * 0.15f, y - h * 0.15f, x + w * 0.5f, y + h * 0.25f);
        p.cubicTo (x + w * 0.85f, y - h * 0.15f, x + w * 1.15f, y + h * 0.45f, x + w * 0.5f, y + h * 0.95f);
        p.closeSubPath();
        return p;
    }

    void drawTick (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        juce::Path t;
        t.startNewSubPath (r.getX(), r.getCentreY());
        t.lineTo (r.getX() + r.getWidth() * 0.38f, r.getBottom());
        t.lineTo (r.getRight(), r.getY());
        g.setColour (c);
        g.strokePath (t, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void styleSearch (juce::TextEditor& box, const juce::String& hint)
    {
        box.setTextToShowWhenEmpty (hint, YoVoxTheme::palette().textFaint);
        box.setFont (juce::Font (juce::FontOptions (15.0f)));
        box.setIndents (10, 8);
        box.setSelectAllWhenFocused (true);
    }
}

//==============================================================================
PresetList::PresetList (PresetManager& m) : manager (m)
{
    list.setModel (this);
    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (list);
    refresh();
}

void PresetList::setFilter (const juce::String& search, const juce::String& group, const juce::String& part)
{
    searchText = search.trim();
    groupFilter = group;
    partFilter = part;
    refresh();
}

bool PresetList::matches (const PresetManager::Entry& e) const
{
    if (partFilter.isNotEmpty() && e.part != partFilter)
        return false;
    if (searchText.isEmpty())
        return true;

    juce::StringArray words;
    words.addTokens (searchText, " ", "");
    words.removeEmptyStrings();
    const auto haystack = (e.name + " " + e.genre + " " + e.part + " " + e.description).toLowerCase();
    for (const auto& w : words)
        if (! haystack.contains (w.toLowerCase()))
            return false;
    return true;
}

void PresetList::refresh()
{
    const int selectedEntry = getSelectedEntry();
    rows.clear();
    const auto& entries = manager.getEntries();

    auto addGroup = [&] (const juce::String& title, std::function<bool (const PresetManager::Entry&)> include)
    {
        bool headerAdded = false;
        for (int i = 0; i < (int) entries.size(); ++i)
        {
            const auto& e = entries[(size_t) i];
            if (! include (e) || ! matches (e))
                continue;
            if (! headerAdded)
            {
                rows.push_back ({ true, title, -1 });
                headerAdded = true;
            }
            rows.push_back ({ false, {}, i });
        }
    };

    const auto userGroup = juce::String (PresetManager::userGroupName);
    auto isFavourite = [this] (const PresetManager::Entry& e) { return manager.isFavourite (e.key()); };

    if (groupFilter.isEmpty() || groupFilter == "Favourites")
        addGroup ("Favourites", isFavourite);

    if (groupFilter.isEmpty())
    {
        addGroup (PresetManager::startGroupName, [] (const PresetManager::Entry& e) { return PresetManager::isDefaultEntry (e); });
        for (const auto& genre : FactoryPresets::genres())
            addGroup (genre, [genre] (const PresetManager::Entry& e) { return e.factory && e.genre == genre; });
        addGroup (userGroup, [] (const PresetManager::Entry& e) { return ! e.factory; });
    }
    else if (groupFilter == userGroup)
    {
        addGroup (userGroup, [] (const PresetManager::Entry& e) { return ! e.factory; });
    }
    else if (groupFilter != "Favourites")
    {
        addGroup (groupFilter, [this] (const PresetManager::Entry& e) { return e.factory && e.genre == groupFilter; });
    }

    list.updateContent();
    list.repaint();
    if (selectedEntry >= 0)
        selectEntry (selectedEntry);
}

int PresetList::getSelectedEntry() const
{
    const int row = list.getSelectedRow();
    return juce::isPositiveAndBelow (row, (int) rows.size()) ? rows[(size_t) row].entry : -1;
}

void PresetList::selectEntry (int entry)
{
    for (int r = 0; r < (int) rows.size(); ++r)
        if (! rows[(size_t) r].header && rows[(size_t) r].entry == entry)
        {
            list.selectRow (r, true, true);
            return;
        }
    list.deselectAllRows();
}

void PresetList::scrollToCurrent()
{
    const int current = manager.indexOfKey (manager.getCurrentKey());
    for (int r = 0; r < (int) rows.size(); ++r)
        if (! rows[(size_t) r].header && rows[(size_t) r].entry == current)
        {
            list.scrollToEnsureRowIsOnscreen (juce::jmin ((int) rows.size() - 1, r + 4));
            list.scrollToEnsureRowIsOnscreen (juce::jmax (0, r - 1));
            return;
        }
    list.scrollToEnsureRowIsOnscreen (0);
}

void PresetList::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()))
        return;

    const auto& p = YoVoxTheme::palette();
    const auto& r = rows[(size_t) row];
    auto area = juce::Rectangle<int> (0, 0, width, height);

    if (r.header)
    {
        g.setColour (p.accentText);
        g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)).withExtraKerningFactor (0.12f));
        g.drawText (r.title.toUpperCase(), area.reduced (12, 0).withTrimmedTop (8), juce::Justification::centredLeft);
        g.setColour (p.accent.withAlpha (0.4f));
        g.fillRect (12, height - 2, width - 24, 1);
        return;
    }

    const auto& entries = manager.getEntries();
    if (! juce::isPositiveAndBelow (r.entry, (int) entries.size()))
        return;
    const auto& e = entries[(size_t) r.entry];
    const bool current = e.key() == manager.getCurrentKey();

    if (selected)
    {
        g.setColour (p.accent.withAlpha (p.light ? 0.30f : 0.22f));
        g.fillRoundedRectangle (area.reduced (4, 1).toFloat(), 4.0f);
    }

    // Heart (click toggles favourite).
    auto heart = area.removeFromLeft (heartWidth).toFloat().withSizeKeepingCentre (14.0f, 13.0f).translated (4.0f, 0.0f);
    const bool favourite = manager.isFavourite (e.key());
    const auto heartShape = heartPath (heart);
    if (favourite)
    {
        g.setColour (p.warn);
        g.fillPath (heartShape);
    }
    else
    {
        g.setColour (p.textFaint);
        g.strokePath (heartShape, juce::PathStrokeType (1.3f));
    }

    // Tick for the current preset.
    auto tickArea = area.removeFromRight (28).toFloat().withSizeKeepingCentre (12.0f, 9.0f);
    if (current)
        drawTick (g, tickArea, p.accentText);

    // Part (and genre) tags on the right.
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.setColour (p.textFaint);
    auto tags = area.removeFromRight (showGenreColumn ? 170 : 90);
    const auto tagText = showGenreColumn && e.part.isNotEmpty() ? e.genre + juce::String::fromUTF8 (" \xc2\xb7 ") + e.part
                       : showGenreColumn ? e.genre : e.part;
    g.drawText (tagText, tags, juce::Justification::centredRight);

    g.setColour (current ? p.accentText : p.text);
    g.setFont (juce::Font (juce::FontOptions (15.0f, current ? juce::Font::bold : juce::Font::plain)));
    g.drawText (e.name, area.withTrimmedLeft (4).withTrimmedRight (8), juce::Justification::centredLeft);
}

void PresetList::clickRow (int row, int x)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || rows[(size_t) row].header)
        return;

    const int entry = rows[(size_t) row].entry;
    if (x < heartWidth + 6)
    {
        const auto k = manager.getEntries()[(size_t) entry].key();
        manager.setFavourite (k, ! manager.isFavourite (k));
        refresh();
        return;
    }

    if (onPick)
        onPick (entry);
}

void PresetList::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    clickRow (row, e.x);
}

void PresetList::selectedRowsChanged (int lastRowSelected)
{
    if (juce::isPositiveAndBelow (lastRowSelected, (int) rows.size()) && rows[(size_t) lastRowSelected].header)
    {
        // Headers can't be selected: move to the row below.
        if (lastRowSelected + 1 < (int) rows.size())
            list.selectRow (lastRowSelected + 1);
        return;
    }

    if (onSelect)
        onSelect (getSelectedEntry());
}

//==============================================================================
PresetDropDown::PresetDropDown (PresetManager& m, std::function<void()> openBrowser)
    : manager (m), list (m)
{
    setComponentID ("presetDropDown");
    setWantsKeyboardFocus (true);
    styleSearch (search, "Search presets (name, genre, part)");
    search.setComponentID ("presetSearch");
    search.onTextChange = [this] { list.setFilter (search.getText(), {}, {}); };
    search.onEscapeKey = [this] { close(); };
    search.onReturnKey = [this]
    {
        for (const auto& row : list.getRows())
            if (! row.header)
            {
                manager.load (row.entry);
                close();
                return;
            }
    };
    addAndMakeVisible (search);
    addAndMakeVisible (list);

    browseButton.onClick = [this, openBrowser] { close(); if (openBrowser) openBrowser(); };
    addAndMakeVisible (browseButton);

    list.onPick = [this] (int entry) { manager.load (entry); close(); };
}

void PresetDropDown::open (juce::Rectangle<int> under)
{
    panel = juce::Rectangle<int> (under.getX(), under.getBottom() + 4, juce::jmax (420, under.getWidth() + 120), 560);
    search.setText ({}, false);
    list.setFilter ({}, {}, {});
    setVisible (true);
    toFront (true);
    resized();
    list.scrollToCurrent();
    search.grabKeyboardFocus();
}

void PresetDropDown::close()
{
    setVisible (false);
}

void PresetDropDown::resized()
{
    auto r = panel.reduced (10);
    search.setBounds (r.removeFromTop (34));
    r.removeFromTop (6);
    browseButton.setBounds (r.removeFromBottom (30));
    r.removeFromBottom (6);
    list.setBounds (r);
}

void PresetDropDown::paint (juce::Graphics& g)
{
    const auto& p = YoVoxTheme::palette();
    auto b = panel.toFloat();
    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.25f : 0.6f));
    g.fillRoundedRectangle (b.translated (0.0f, 6.0f).expanded (2.0f), 10.0f);
    g.setColour (p.light ? juce::Colour (0xfff2f3f5) : juce::Colour (0xff1b1d22));
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (p.accent.withAlpha (0.7f));
    g.drawRoundedRectangle (b.reduced (0.5f), 10.0f, 1.2f);
}

void PresetDropDown::mouseDown (const juce::MouseEvent& e)
{
    if (! panel.contains (e.getPosition()))
        close();   // a click outside the list closes it
}

bool PresetDropDown::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return false;
}

//==============================================================================
PresetBrowserView::PresetBrowserView (PresetManager& m) : manager (m), list (m)
{
    setComponentID ("presetBrowser");
    list.showGenreColumn = true;

    juce::StringArray groups { "All presets", "Favourites" };
    groups.addArray (FactoryPresets::genres());
    groups.add (PresetManager::userGroupName);
    for (const auto& name : groups)
    {
        auto* b = groupButtons.add (new juce::TextButton (name));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (0x9e01);
        b->onClick = [this, name] { showGroup (name == "All presets" ? juce::String() : name); };
        addAndMakeVisible (b);
    }

    juce::StringArray parts { "All parts" };
    parts.addArray (FactoryPresets::parts());
    for (const auto& name : parts)
    {
        auto* b = partButtons.add (new juce::TextButton (name));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (0x9e02);
        b->onClick = [this, name] { part = name == "All parts" ? juce::String() : name; applyFilter(); };
        addAndMakeVisible (b);
    }
    groupButtons[0]->setToggleState (true, juce::dontSendNotification);
    partButtons[0]->setToggleState (true, juce::dontSendNotification);

    styleSearch (search, "Search presets");
    search.onTextChange = [this] { applyFilter(); };
    addAndMakeVisible (search);
    addAndMakeVisible (list);

    list.onSelect = [this] (int) { updateDetails(); };
    list.onPick = [this] (int entry) { list.selectEntry (entry); updateDetails(); };

    detailName.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
    YoVoxTheme::setRole (detailName, YoVoxTheme::Role::accent);
    detailInfo.setFont (juce::Font (juce::FontOptions (14.0f)));
    YoVoxTheme::setRole (detailInfo, YoVoxTheme::Role::dim);
    detailText.setFont (juce::Font (juce::FontOptions (15.0f)));
    detailText.setJustificationType (juce::Justification::topLeft);
    detailText.setMinimumHorizontalScale (1.0f);
    for (auto* l : { &detailName, &detailInfo, &detailText })
        addAndMakeVisible (l);

    loadButton.setComponentID ("presetLoadButton");
    loadButton.onClick = [this] { manager.load (list.getSelectedEntry()); };
    favouriteButton.setClickingTogglesState (false);
    favouriteButton.onClick = [this]
    {
        const int entry = list.getSelectedEntry();
        if (entry < 0) return;
        const auto k = manager.getEntries()[(size_t) entry].key();
        manager.setFavourite (k, ! manager.isFavourite (k));
    };
    deleteButton.onClick = [this]
    {
        const int entry = list.getSelectedEntry();
        if (entry < 0 || manager.getEntries()[(size_t) entry].factory) return;
        const auto name = manager.getEntries()[(size_t) entry].name;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Delete preset",
                                            "Delete your preset \"" + name + "\"? This removes its file.", "Delete", "Cancel", this,
                                            juce::ModalCallbackFunction::create ([this, entry] (int result)
                                            {
                                                if (result == 1)
                                                    manager.deleteUserPreset (entry);
                                            }));
    };
    for (auto* b : { &loadButton, &favouriteButton, &deleteButton })
        addAndMakeVisible (b);

    styleSearch (saveName, "Name your preset");
    saveName.setSelectAllWhenFocused (false);
    saveName.setComponentID ("presetSaveName");
    saveName.onReturnKey = [this] { save(); };
    addAndMakeVisible (saveName);
    saveGenre.addItem (PresetManager::userGroupName, 1);
    saveGenre.addItemList (FactoryPresets::genres(), 2);
    saveGenre.setSelectedId (1, juce::dontSendNotification);
    savePart.addItem ("Any part", 1);
    savePart.addItemList (FactoryPresets::parts(), 2);
    savePart.setSelectedId (1, juce::dontSendNotification);
    addAndMakeVisible (saveGenre);
    addAndMakeVisible (savePart);
    saveButton.setComponentID ("presetSaveButton");
    saveButton.onClick = [this] { save(); };
    addAndMakeVisible (saveButton);
    saveStatus.setFont (juce::Font (juce::FontOptions (13.0f)));
    YoVoxTheme::setRole (saveStatus, YoVoxTheme::Role::dim);
    addAndMakeVisible (saveStatus);

    manager.addChangeListener (this);
    applyFilter();
}

PresetBrowserView::~PresetBrowserView()
{
    manager.removeChangeListener (this);
}

void PresetBrowserView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    list.refresh();
    updateDetails();
}

void PresetBrowserView::visibilityChanged()
{
    if (isVisible())
    {
        manager.refreshUserPresets();   // pick up presets saved by other projects
        list.refresh();
        if (list.getSelectedEntry() < 0)
            list.selectEntry (manager.indexOfKey (manager.getCurrentKey()));
        list.scrollToCurrent();
        updateDetails();
    }
}

void PresetBrowserView::showGroup (const juce::String& g)
{
    group = g;
    for (auto* b : groupButtons)
        b->setToggleState (b->getButtonText() == (g.isEmpty() ? juce::String ("All presets") : g), juce::dontSendNotification);
    applyFilter();
}

void PresetBrowserView::applyFilter()
{
    list.setFilter (search.getText(), group, part);
    updateDetails();
}

void PresetBrowserView::focusSave()
{
    const auto current = manager.getCurrentName();
    saveName.setText (current.isNotEmpty() ? current + " (mine)" : juce::String ("My preset"), false);
    saveName.grabKeyboardFocus();
    saveName.selectAll();
    saveStatus.setText ("Type a name and press Save. Your presets go to Documents/YoVox/Presets.", juce::dontSendNotification);
}

void PresetBrowserView::save()
{
    const auto name = saveName.getText().trim();
    if (PresetManager::sanitiseName (name).isEmpty())
    {
        saveStatus.setText ("Please type a name first.", juce::dontSendNotification);
        return;
    }

    const auto genre = saveGenre.getText();
    const auto savedPart = savePart.getSelectedId() <= 1 ? juce::String() : savePart.getText();
    auto doSave = [this, name, genre, savedPart]
    {
        if (manager.saveUserPreset (name, genre, savedPart))
        {
            saveStatus.setText ("Saved \"" + name + "\" to " + PresetManager::userGroupName + ".", juce::dontSendNotification);
            list.refresh();
            list.selectEntry (manager.indexOfKey (manager.getCurrentKey()));
        }
        else
        {
            saveStatus.setText ("Could not save to " + manager.getUserPresetFolder().getFullPathName(), juce::dontSendNotification);
        }
    };

    const auto file = manager.getUserPresetFolder().getChildFile (PresetManager::sanitiseName (name) + ".yovoxpreset");
    if (file.existsAsFile())
    {
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Replace preset",
                                            "You already have a preset called \"" + name + "\". Replace it?", "Replace", "Cancel", this,
                                            juce::ModalCallbackFunction::create ([doSave] (int result) { if (result == 1) doSave(); }));
        return;
    }
    doSave();
}

void PresetBrowserView::updateDetails()
{
    const int entry = list.getSelectedEntry();
    const auto& entries = manager.getEntries();
    const bool valid = juce::isPositiveAndBelow (entry, (int) entries.size());

    loadButton.setEnabled (valid);
    favouriteButton.setEnabled (valid);
    deleteButton.setVisible (valid && ! entries[(size_t) entry].factory);

    if (! valid)
    {
        detailName.setText ("Pick a preset", juce::dontSendNotification);
        detailInfo.setText ({}, juce::dontSendNotification);
        detailText.setText ("Click a preset in the list to see what it does, then Load it. "
                            "Presets never change your song's key or scale.", juce::dontSendNotification);
        return;
    }

    const auto& e = entries[(size_t) entry];
    detailName.setText (e.name, juce::dontSendNotification);
    const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
    juce::String info = e.factory ? "Factory" + dot + e.genre
                                  : juce::String (PresetManager::userGroupName) + (e.genre != PresetManager::userGroupName ? dot + e.genre : juce::String());
    if (e.part.isNotEmpty())
        info << dot << e.part;
    detailInfo.setText (info, juce::dontSendNotification);
    detailText.setText (e.description.isNotEmpty() ? e.description : juce::String ("Your own preset."), juce::dontSendNotification);
    favouriteButton.setButtonText (manager.isFavourite (e.key()) ? "Remove favourite" : "Add to favourites");
}

void PresetBrowserView::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    r.removeFromTop (36);   // page title (drawn by the editor)

    filterArea = r.removeFromLeft (220);
    r.removeFromLeft (16);
    detailArea = r.removeFromRight (380);
    r.removeFromRight (16);

    // Filters.
    auto f = filterArea.reduced (10);
    f.removeFromTop (22);
    for (auto* b : groupButtons)
    {
        b->setBounds (f.removeFromTop (32).reduced (0, 2));
    }
    f.removeFromTop (14);
    f.removeFromTop (22);
    for (int i = 0; i < partButtons.size(); i += 2)
    {
        auto row = f.removeFromTop (32);
        partButtons[i]->setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2));
        if (i + 1 < partButtons.size())
            partButtons[i + 1]->setBounds (row.reduced (2));
    }

    // List.
    search.setBounds (r.removeFromTop (36));
    r.removeFromTop (8);
    list.setBounds (r);

    // Details and Save.
    auto d = detailArea;
    saveArea = d.removeFromBottom (210);
    d.removeFromBottom (16);
    auto inner = d.reduced (16);
    detailName.setBounds (inner.removeFromTop (34));
    detailInfo.setBounds (inner.removeFromTop (24));
    inner.removeFromTop (6);
    auto buttons = inner.removeFromBottom (34);
    loadButton.setBounds (buttons.removeFromLeft (100));
    buttons.removeFromLeft (8);
    favouriteButton.setBounds (buttons.removeFromLeft (150));
    buttons.removeFromLeft (8);
    deleteButton.setBounds (buttons);
    detailText.setBounds (inner.reduced (0, 4));

    auto s = saveArea.reduced (16);
    s.removeFromTop (26);
    saveName.setBounds (s.removeFromTop (34));
    s.removeFromTop (8);
    auto combos = s.removeFromTop (30);
    saveGenre.setBounds (combos.removeFromLeft (combos.getWidth() / 2 - 4));
    combos.removeFromLeft (8);
    savePart.setBounds (combos);
    s.removeFromTop (8);
    saveButton.setBounds (s.removeFromTop (32).removeFromLeft (120));
    saveStatus.setBounds (s);
}

void PresetBrowserView::paint (juce::Graphics& g)
{
    const auto& p = YoVoxTheme::palette();
    YoVoxLookAndFeel::drawWell (g, filterArea.toFloat(), 8.0f);
    for (auto area : { detailArea.withTrimmedBottom (saveArea.getHeight() + 16), saveArea })
    {
        g.setColour (p.light ? juce::Colours::white.withAlpha (0.45f) : juce::Colours::black.withAlpha (0.25f));
        g.fillRoundedRectangle (area.toFloat(), 8.0f);
        g.setColour (juce::Colours::black.withAlpha (p.light ? 0.15f : 0.5f));
        g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 8.0f, 1.0f);
    }

    g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)).withExtraKerningFactor (0.15f));
    g.setColour (p.screenTextDim);
    g.drawText ("BROWSE", filterArea.reduced (12, 8).removeFromTop (18), juce::Justification::centredLeft);
    const auto partsTop = partButtons.isEmpty() ? 0 : partButtons[0]->getY() - 22;
    g.drawText ("VOCAL PART", juce::Rectangle<int> (filterArea.getX() + 12, partsTop, filterArea.getWidth() - 24, 18), juce::Justification::centredLeft);
    g.setColour (p.textDim);
    g.drawText ("SAVE CURRENT SETTINGS", saveArea.reduced (16, 10).removeFromTop (18), juce::Justification::centredLeft);
}

//==============================================================================
void PresetNameButton::setPreset (const juce::String& n, const juce::String& i, bool m)
{
    if (n == name && i == info && m == modified)
        return;
    name = n;
    info = i;
    modified = m;
    repaint();
}

void PresetNameButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& p = YoVoxTheme::palette();
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (p.field.brighter (highlighted ? 0.05f : 0.0f).darker (down ? 0.05f : 0.0f));
    g.fillRoundedRectangle (b, 5.0f);
    g.setColour (getToggleState() ? p.accent : p.panelEdge);
    g.drawRoundedRectangle (b, 5.0f, getToggleState() ? 1.5f : 1.0f);

    auto r = getLocalBounds().reduced (12, 0);
    auto arrow = r.removeFromRight (14).toFloat().withSizeKeepingCentre (10.0f, 6.0f);
    juce::Path a;
    a.addTriangle (arrow.getX(), arrow.getY(), arrow.getRight(), arrow.getY(), arrow.getCentreX(), arrow.getBottom());
    g.setColour (p.accentText);
    g.fillPath (a);

    g.setColour (p.textFaint);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    const int infoWidth = info.isEmpty() ? 0 : juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), info)) + 12;
    g.drawText (info, r.removeFromRight (infoWidth), juce::Justification::centredRight);

    g.setColour (name.isEmpty() ? p.textDim : p.fieldText);
    g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
    g.drawFittedText (name.isEmpty() ? juce::String ("Choose a preset") : getShownText(), r, juce::Justification::centredLeft, 1, 0.8f);
}

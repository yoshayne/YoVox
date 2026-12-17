#include "EditorWidgets.h"
#include "YoVoxLookAndFeel.h"

//==============================================================================
ModulePresetButton::ModulePresetButton (juce::AudioProcessorValueTreeState& state, ModulePresets::Group g)
    : juce::Button (ModulePresets::groupName (g) + " presets"), apvts (state), group (g)
{
    setComponentID ("presetButton" + ModulePresets::groupName (g));
    setTooltip (ModulePresets::groupName (g) + " presets: set this module's controls only. The rest of the chain stays as it is.");
}

juce::PopupMenu ModulePresetButton::buildMenu() const
{
    juce::PopupMenu menu;
    menu.addSectionHeader (ModulePresets::groupName (group) + " presets");
    const int match = ModulePresets::findMatch (apvts, group);
    const auto names = ModulePresets::presetNames (group);
    for (int i = 0; i < names.size(); ++i)
        menu.addItem (i + 1, names[i], true, i == match);
    return menu;
}

void ModulePresetButton::choose (int presetIndex)
{
    if (presetIndex >= 0 && presetIndex < (int) ModulePresets::presets (group).size())
        ModulePresets::apply (apvts, group, presetIndex);
    repaint();
}

void ModulePresetButton::clicked()
{
    juce::Component::SafePointer<ModulePresetButton> safe (this);
    buildMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                               [safe] (int result)
                               {
                                   if (safe != nullptr && result > 0)
                                       safe->choose (result - 1);
                               });
}

void ModulePresetButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& p = YoVoxTheme::palette();
    getLookAndFeel().drawButtonBackground (g, *this, p.button, highlighted, down);

    // A list icon: three lines, the first with a gold dot.
    auto r = getLocalBounds().toFloat().withSizeKeepingCentre (14.0f, 10.0f);
    for (int i = 0; i < 3; ++i)
    {
        const float y = r.getY() + (float) i * 4.5f;
        g.setColour (i == 0 ? p.accentText : p.buttonText.withAlpha (0.8f));
        g.fillEllipse (r.getX(), y - 1.0f, 2.5f, 2.5f);
        g.fillRect (r.getX() + 4.5f, y - 0.5f, r.getWidth() - 4.5f, 1.5f);
    }
}

//==============================================================================
RailButton::RailButton (const juce::String& name, Icon i) : juce::Button (name), icon (i)
{
    setClickingTogglesState (true);
}

void RailButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& p = YoVoxTheme::palette();
    const bool on = getToggleState();
    auto bounds = getLocalBounds().toFloat().reduced (2.0f);

    if (on || highlighted)
    {
        g.setColour (on ? p.accent.withAlpha (p.light ? 0.28f : 0.18f) : p.button.withAlpha (0.6f));
        g.fillRoundedRectangle (bounds, 8.0f);
    }
    if (on)
    {
        g.setColour (p.accent);
        g.fillRoundedRectangle (bounds.getX(), bounds.getY() + 10.0f, 3.0f, bounds.getHeight() - 20.0f, 1.5f);
    }

    const auto colour = on ? p.accentText : (down ? p.text : p.textDim);
    auto iconArea = bounds.removeFromTop (bounds.getHeight() * 0.62f).withSizeKeepingCentre (24.0f, 24.0f);
    g.setColour (colour);

    if (icon == Icon::vocal)
    {
        // A microphone.
        auto capsule = iconArea.withSizeKeepingCentre (10.0f, 15.0f).translated (0.0f, -3.0f);
        g.fillRoundedRectangle (capsule, 5.0f);
        juce::Path cradle;
        cradle.addCentredArc (capsule.getCentreX(), capsule.getCentreY() + 1.0f, 8.0f, 8.0f, 0.0f,
                              juce::MathConstants<float>::pi * 0.5f, juce::MathConstants<float>::pi * 1.5f, true);
        g.strokePath (cradle, juce::PathStrokeType (1.6f));
        g.drawLine (capsule.getCentreX(), capsule.getCentreY() + 9.0f, capsule.getCentreX(), capsule.getCentreY() + 13.0f, 1.6f);
    }
    else if (icon == Icon::chain)
    {
        // Three linked blocks: the signal chain.
        const auto c = iconArea.getCentre();
        for (int i = -1; i <= 1; ++i)
            g.drawRoundedRectangle (juce::Rectangle<float> (6.0f, 10.0f).withCentre ({ c.x + (float) i * 9.0f, c.y }), 1.5f, 1.6f);
        g.drawLine (c.x - 6.0f, c.y, c.x - 3.0f, c.y, 1.6f);
        g.drawLine (c.x + 3.0f, c.y, c.x + 6.0f, c.y, 1.6f);
    }
    else if (icon == Icon::presets)
    {
        // A stack of preset cards.
        const auto c = iconArea.getCentre();
        for (int i = 0; i < 3; ++i)
            g.drawRoundedRectangle (juce::Rectangle<float> (18.0f - (float) i * 3.0f, 5.0f).withCentre ({ c.x, c.y + 6.0f - (float) i * 6.5f }), 1.5f, 1.6f);
    }
    else
    {
        // A gear.
        const auto c = iconArea.getCentre();
        juce::Path gear;
        for (int i = 0; i < 8; ++i)
        {
            gear.addRectangle (-2.0f, -11.0f, 4.0f, 5.0f);   // one tooth, then turn the path by 45 degrees
            gear.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi / 8.0f));
        }
        gear.addEllipse (-7.5f, -7.5f, 15.0f, 15.0f);
        gear.applyTransform (juce::AffineTransform::translation (c.x, c.y));
        g.fillPath (gear);
        g.setColour (p.background);
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (c));
    }

    g.setColour (colour);
    g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
    g.drawText (getName(), bounds, juce::Justification::centredTop);
}

//==============================================================================
const juce::Array<double>& SettingsView::windowScales()
{
    static const juce::Array<double> scales { 0.75, 0.9, 1.0, 1.25, 1.5 };
    return scales;
}

SettingsView::SettingsView (juce::AudioProcessorValueTreeState& state, std::function<void (double)> setWindowScale,
                            std::function<double()> getWindowScale)
    : apvts (state), setScale (std::move (setWindowScale)), getScale (std::move (getWindowScale))
{
    setComponentID ("settingsView");

    rows[0] = { "Look", "How YoVox looks on this computer. Only the colours change: the sound, your settings and your presets stay the same." };
    rows[1] = { "Latency mode", "Low (23 ms at 48 kHz) for tracking and live use. High-Quality (44 ms) gives the pitch engine more time for "
                                "a cleaner sound. Your DAW compensates for either one automatically." };
    rows[2] = { "Note names", "Spell notes with sharps or flats everywhere in YoVox. Display only: the sound is the same." };
    rows[3] = { "Window size", "The size of the YoVox window. You can also drag the corner. Saved on this computer." };

    silverButton.setComponentID ("lookSilverButton");
    blackButton.setComponentID ("lookBlackButton");
    for (auto* b : { &silverButton, &blackButton, &sharpsButton, &flatsButton })
    {
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }
    silverButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    blackButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    sharpsButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    flatsButton.setConnectedEdges (juce::Button::ConnectedOnLeft);

    silverButton.onClick = [this] { YoVoxTheme::setLook (YoVoxTheme::Look::silver, persistLook); refresh(); };
    blackButton.onClick  = [this] { YoVoxTheme::setLook (YoVoxTheme::Look::black, persistLook); refresh(); };
    sharpsButton.onClick = [this] { apvts.state.setProperty (Params::noteNamesFlatsProperty, false, nullptr); };
    flatsButton.onClick  = [this] { apvts.state.setProperty (Params::noteNamesFlatsProperty, true, nullptr); };

    latencyBox.setComponentID ("settingsLatencyBox");
    latencyBox.addItemList (Params::latencyModeChoices, 1);
    addAndMakeVisible (latencyBox);
    latencyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, Params::latencyMode, latencyBox);

    sizeBox.setComponentID ("windowSizeBox");
    for (int i = 0; i < windowScales().size(); ++i)
        sizeBox.addItem (juce::String (juce::roundToInt (windowScales()[i] * 100.0)) + "%", i + 1);
    sizeBox.onChange = [this]
    {
        const int index = sizeBox.getSelectedId() - 1;
        if (index >= 0 && setScale != nullptr)
            setScale (windowScales()[index]);
    };
    addAndMakeVisible (sizeBox);

    apvts.state.addListener (this);
    YoVoxTheme::addListener (this);
    refresh();
}

SettingsView::~SettingsView()
{
    YoVoxTheme::removeListener (this);
    apvts.state.removeListener (this);
}

void SettingsView::refresh()
{
    const bool black = YoVoxTheme::getLook() == YoVoxTheme::Look::black;
    silverButton.setToggleState (! black, juce::dontSendNotification);
    blackButton.setToggleState (black, juce::dontSendNotification);

    const bool flats = Params::prefersFlats (apvts.state);
    sharpsButton.setToggleState (! flats, juce::dontSendNotification);
    flatsButton.setToggleState (flats, juce::dontSendNotification);

    if (getScale != nullptr)
    {
        const double now = getScale();
        int best = 0;
        for (int i = 1; i < windowScales().size(); ++i)
            if (std::abs (windowScales()[i] - now) < std::abs (windowScales()[best] - now))
                best = i;
        sizeBox.setSelectedId (best + 1, juce::dontSendNotification);
    }
}

void SettingsView::paint (juce::Graphics& g)
{
    const auto& p = YoVoxTheme::palette();
    YoVoxLookAndFeel::drawPanelTitle (g, getLocalBounds().removeFromTop (30).reduced (20, 0).toFloat(), "Settings");

    for (const auto& row : rows)
    {
        auto r = row.area;
        g.setColour (p.panelEdge);
        g.drawHorizontalLine (r.getBottom(), (float) r.getX(), (float) r.getRight());

        auto left = r.removeFromLeft (220);
        g.setColour (p.text);
        g.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
        g.drawText (row.title, left.removeFromTop (r.getHeight() / 2 + 6), juce::Justification::bottomLeft);

        auto noteArea = r.withTrimmedLeft (340);
        g.setColour (p.textDim);
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText (row.note, noteArea.reduced (0, 8), juce::Justification::centredLeft, 3, 1.0f);
    }
}

void SettingsView::resized()
{
    auto area = getLocalBounds().reduced (24, 0);
    area.removeFromTop (40);

    for (auto& row : rows)
        row.area = area.removeFromTop (88);

    auto controlArea = [this] (int index) { return rows[(size_t) index].area.withTrimmedLeft (220).withWidth (300).withSizeKeepingCentre (300, 32); };

    auto look = controlArea (0);
    silverButton.setBounds (look.removeFromLeft (120));
    blackButton.setBounds (look.removeFromLeft (120));

    latencyBox.setBounds (controlArea (1).withWidth (240));

    auto names = controlArea (2);
    sharpsButton.setBounds (names.removeFromLeft (120));
    flatsButton.setBounds (names.removeFromLeft (120));

    sizeBox.setBounds (controlArea (3).withWidth (140));
}

#include "ChainStrip.h"
#include "Theme.h"

ChainStrip::Tab::Tab (Params::ModuleSlot slotIn, juce::AudioProcessorValueTreeState& apvts, ChainStrip& ownerIn)
    : slot (slotIn), owner (ownerIn)
{
    const auto index = static_cast<size_t> (slot);

    powerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, Params::moduleOnParamIds[index], powerButton);
    addAndMakeVisible (powerButton);

    selectButton.setButtonText (Params::moduleDisplayNames[index]);
    selectButton.setClickingTogglesState (false);
    selectButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    selectButton.setColour (juce::TextButton::buttonOnColourId, juce::Colours::transparentBlack);
    selectButton.onClick = [this] { owner.setSelectedModule (slot); };
    addAndMakeVisible (selectButton);

    summary.setFont (juce::Font (juce::FontOptions (12.0f)));
    YoVoxTheme::setRole (summary, YoVoxTheme::Role::dim);
    summary.setJustificationType (juce::Justification::centred);
    summary.setMinimumHorizontalScale (0.8f);
    summary.setInterceptsMouseClicks (false, false); // a click on the summary selects the tab (mouseUp below)
    addChildComponent (summary);
}

void ChainStrip::Tab::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        owner.setSelectedModule (slot);
}

void ChainStrip::Tab::paint (juce::Graphics& g)
{
    // Raised metal tabs; the selected one is lit gold (M12a).
    const auto& p = YoVoxTheme::palette();
    auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    const auto face = isSelected ? (p.light ? juce::Colour (0xfff1dfb6) : juce::Colour (0xff3a3324)) : p.button;
    juce::ColourGradient fill (face.brighter (0.06f), 0.0f, bounds.getY(), face.darker (p.light ? 0.08f : 0.15f), 0.0f, bounds.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (isSelected ? p.accent : juce::Colours::black.withAlpha (p.light ? 0.2f : 0.5f));
    g.drawRoundedRectangle (bounds, 6.0f, isSelected ? 1.5f : 1.0f);
    if (isSelected)
    {
        g.setColour (p.accent);
        g.fillRoundedRectangle (bounds.getX() + 10.0f, bounds.getBottom() - 3.0f, bounds.getWidth() - 20.0f, 2.5f, 1.0f);
    }
}

void ChainStrip::Tab::lookAndFeelChanged()
{
    const auto& p = YoVoxTheme::palette();
    selectButton.setColour (juce::TextButton::textColourOffId, isSelected ? p.accentText : p.text);
    selectButton.setColour (juce::TextButton::textColourOnId, isSelected ? p.accentText : p.text);
    repaint();
}

void ChainStrip::Tab::resized()
{
    auto bounds = getLocalBounds().reduced (2);
    powerButton.setBounds (bounds.removeFromTop (18));

    if (summary.isVisible())
        summary.setBounds (bounds.removeFromBottom (16));

    selectButton.setBounds (bounds);
}

void ChainStrip::Tab::setSelected (bool shouldBeSelected)
{
    isSelected = shouldBeSelected;
    lookAndFeelChanged();
}

ChainStrip::ChainStrip (juce::AudioProcessorValueTreeState& apvts)
{
    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        const auto slot = static_cast<Params::ModuleSlot> (i);
        tabs[static_cast<size_t> (i)] = std::make_unique<Tab> (slot, apvts, *this);
        addAndMakeVisible (*tabs[static_cast<size_t> (i)]);
    }

    tabs[static_cast<size_t> (selected)]->setSelected (true);
}

void ChainStrip::setSelectedModule (Params::ModuleSlot slot)
{
    if (slot == selected)
        return;

    tabs[static_cast<size_t> (selected)]->setSelected (false);
    selected = slot;
    tabs[static_cast<size_t> (selected)]->setSelected (true);

    if (onModuleSelected != nullptr)
        onModuleSelected (selected);
}

void ChainStrip::setShowSummaries (bool shouldShow)
{
    if (showSummaries == shouldShow)
        return;

    showSummaries = shouldShow;
    for (auto& tab : tabs)
    {
        tab->summary.setVisible (shouldShow);
        tab->resized();
    }
}

void ChainStrip::setSummary (Params::ModuleSlot slot, const juce::String& text)
{
    auto& label = tabs[static_cast<size_t> (slot)]->summary;
    if (label.getText() != text)
        label.setText (text, juce::dontSendNotification);
}

juce::String ChainStrip::getSummary (Params::ModuleSlot slot) const
{
    return tabs[static_cast<size_t> (slot)]->summary.getText();
}

void ChainStrip::resized()
{
    auto bounds = getLocalBounds();
    const auto tabWidth = bounds.getWidth() / Params::numModuleSlots;

    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        auto tabBounds = bounds.removeFromLeft (i == Params::numModuleSlots - 1 ? bounds.getWidth() : tabWidth);
        tabs[static_cast<size_t> (i)]->setBounds (tabBounds.reduced (2));
    }
}

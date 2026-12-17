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

const std::array<ChainStrip::Group, 5>& ChainStrip::groups()
{
    using S = Params::ModuleSlot;
    static const std::array<Group, 5> g { {
        { "CLEAN", S::Cleanup, 1 },
        { "TUNE",  S::Pitch, 1 },
        { "SHAPE", S::Tone, 3 },        // Tone, Comp, De-Ess
        { "COLOR", S::Saturate, 3 },    // Saturate, Width, FX
        { "SPACE", S::Space, 1 },
    } };
    return g;
}

int ChainStrip::groupIndexFor (Params::ModuleSlot slot)
{
    const auto& g = groups();
    for (int i = 0; i < (int) g.size(); ++i)
    {
        const int first = static_cast<int> (g[(size_t) i].first);
        if ((int) slot >= first && (int) slot < first + g[(size_t) i].count)
            return i;
    }
    return 0;
}

void ChainStrip::resized()
{
    // Tabs in signal order, a gap between groups, captions above.
    constexpr int groupGap = 14;
    auto bounds = getLocalBounds();
    bounds.removeFromTop (captionHeight);
    const int numGaps = (int) groups().size() - 1;
    const float tabWidth = (float) (bounds.getWidth() - numGaps * groupGap) / (float) Params::numModuleSlots;

    float x = (float) bounds.getX();
    int previousGroup = 0;
    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        const int group = groupIndexFor (static_cast<Params::ModuleSlot> (i));
        if (group != previousGroup)
            x += (float) groupGap;
        previousGroup = group;

        const int left = juce::roundToInt (x);
        const int right = i == Params::numModuleSlots - 1 ? bounds.getRight() : juce::roundToInt (x + tabWidth);
        tabs[static_cast<size_t> (i)]->setBounds (juce::Rectangle<int> (left, bounds.getY(), right - left, bounds.getHeight()).reduced (2));
        x += tabWidth;
    }
}

void ChainStrip::paint (juce::Graphics& g)
{
    const auto& p = YoVoxTheme::palette();
    g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)).withExtraKerningFactor (0.18f));

    for (const auto& group : groups())
    {
        const auto& first = *tabs[static_cast<size_t> (group.first)];
        const auto& last = *tabs[static_cast<size_t> (static_cast<int> (group.first) + group.count - 1)];
        const auto span = juce::Rectangle<int>::leftTopRightBottom (first.getX(), 0, last.getRight(), captionHeight - 2).toFloat();

        const float textWidth = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), group.name) + 12.0f;
        g.setColour (p.textFaint.withAlpha (0.6f));
        const float lineY = span.getCentreY();
        g.drawHorizontalLine (juce::roundToInt (lineY), span.getX() + 4.0f, span.getCentreX() - textWidth * 0.5f);
        g.drawHorizontalLine (juce::roundToInt (lineY), span.getCentreX() + textWidth * 0.5f, span.getRight() - 4.0f);
        g.setColour (p.textDim);
        g.drawText (group.name, span, juce::Justification::centred);
    }
}

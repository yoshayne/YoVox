#include "MacroFollower.h"
#include "ControlStyle.h"
#include "Theme.h"

namespace
{
    const juce::Identifier baseTooltipProperty { "yovoxBaseTooltip" };

    juce::Label* findValueBox (juce::Slider& s)
    {
        for (auto* child : s.getChildren())
            if (auto* label = dynamic_cast<juce::Label*> (child))
                return label;
        return nullptr;
    }
}

MacroFollower::MacroFollower (YoVoxAudioProcessor& p, juce::Component& r)
    : processor (p), root (r)
{
    startTimerHz (30);
}

MacroFollower::~MacroFollower()
{
    stopTimer();
}

double MacroFollower::shownValue (const juce::Slider& s)          { return YoVoxTheme::displayedValue (s); }
bool MacroFollower::isFollowingMacro (const juce::Slider& s)      { return YoVoxTheme::hasEffectiveValue (s); }

void MacroFollower::update()
{
    const auto offsets = processor.getMacroOffsets();
    visit (root, offsets);
}

void MacroFollower::visit (juce::Component& c, const MacroEngine::Offsets& offsets)
{
    if (auto* slider = dynamic_cast<juce::Slider*> (&c))
    {
        const auto& id = slider->getProperties()[ControlStyle::paramIdProperty];
        if (! id.isVoid())
            follow (*slider, id.toString(), offsets);
        return; // a slider's own children are its text box
    }

    for (auto* child : c.getChildren())
        visit (*child, offsets);
}

void MacroFollower::follow (juce::Slider& s, const juce::String& parameterID, const MacroEngine::Offsets& offsets)
{
    const auto target = MacroEngine::targetForParameter (parameterID);
    auto& props = s.getProperties();
    const bool wasFollowing = props.contains (YoVoxTheme::effectiveValueProperty);

    const double user = s.getValue();
    const double shown = target == MacroEngine::Target::none ? user
                                                             : (double) MacroEngine::apply (target, (float) user, offsets);

    // Ignore differences far below what the slider can show.
    const double tolerance = juce::jmax (1.0e-6, s.getRange().getLength() * 1.0e-4);
    const bool follows = std::abs (shown - user) > tolerance;

    if (! props.contains (baseTooltipProperty))
        props.set (baseTooltipProperty, s.getTooltip());

    if (follows)
    {
        const bool changed = ! wasFollowing || std::abs ((double) props[YoVoxTheme::effectiveValueProperty] - shown) > tolerance * 0.5;
        props.set (YoVoxTheme::effectiveValueProperty, shown);

        if (auto* box = findValueBox (s))
            if (! box->isBeingEdited())
                box->setText (s.getTextFromValue (shown), juce::dontSendNotification);

        if (changed)
        {
            const auto base = props[baseTooltipProperty].toString();
            s.setTooltip ((base.isEmpty() ? juce::String() : base + "\n")
                          + "A macro moves this now: " + s.getTextFromValue (shown)
                          + " (your setting: " + s.getTextFromValue (user) + ", the gold mark).");
            s.repaint();
        }
    }
    else if (wasFollowing)
    {
        props.remove (YoVoxTheme::effectiveValueProperty);
        s.setTooltip (props[baseTooltipProperty].toString());
        s.updateText();
        s.repaint();
    }
}

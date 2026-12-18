#include "YoVoxLookAndFeel.h"

namespace
{
    using YoVoxTheme::palette;

    // How far a slider is from its "nothing" position, 0..1 (for bipolar
    // sliders -1..+1 around zero). Drives the glow.
    float glowAmount (juce::Slider& s, YoVoxTheme::Glow glow)
    {
        const auto range = s.getRange();
        if (range.getLength() <= 0.0)
            return 0.0f;

        if (glow == YoVoxTheme::Glow::bipolar && range.getStart() < 0.0 && range.getEnd() > 0.0)
        {
            const double v = YoVoxTheme::displayedValue (s);
            return (float) (v >= 0.0 ? v / range.getEnd() : -v / range.getStart());
        }

        return (float) s.valueToProportionOfLength (YoVoxTheme::displayedValue (s));
    }

    // The gold of the "your own setting" mark (M12b), readable on both looks.
    juce::Colour macroMarkColour() { return palette().light ? juce::Colour (0xffb7791f) : juce::Colour (0xffe8b04a); }

    // A small gold wedge just outside the knob's ring at the user's value.
    void drawUserMark (juce::Graphics& g, juce::Point<float> centre, float arcRadius, float arcThickness, float angle)
    {
        const float inner = arcRadius - arcThickness * 0.9f;
        const float outer = arcRadius + arcThickness * 1.6f;
        const auto a = centre.getPointOnCircumference (inner, angle);
        const auto b = centre.getPointOnCircumference (outer, angle - 0.09f);
        const auto c = centre.getPointOnCircumference (outer, angle + 0.09f);
        juce::Path mark;
        mark.addTriangle (a, b, c);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.strokePath (mark, juce::PathStrokeType (1.2f));
        g.setColour (macroMarkColour());
        g.fillPath (mark);
    }

    juce::Colour metalTop()    { return palette().light ? juce::Colour (0xfff7f8fa) : juce::Colour (0xff5a5e67); }
    juce::Colour metalBottom() { return palette().light ? juce::Colour (0xff9aa0a8) : juce::Colour (0xff18191d); }
}

YoVoxLookAndFeel::YoVoxLookAndFeel()
{
    applyPalette();
}

void YoVoxLookAndFeel::applyPalette()
{
    const auto& p = palette();

    setColourScheme ({ p.background, p.panel, p.field, p.panelEdge, p.text, p.button, p.text,
                       p.accent, p.onAccentText });

    setColour (juce::ResizableWindow::backgroundColourId, p.background);
    setColour (juce::Label::textColourId, p.text);
    setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);

    setColour (juce::Slider::rotarySliderFillColourId, p.accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, p.well);
    setColour (juce::Slider::trackColourId, p.accent);
    setColour (juce::Slider::backgroundColourId, p.well);
    setColour (juce::Slider::thumbColourId, p.accent);
    setColour (juce::Slider::textBoxTextColourId, p.text);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, p.accent.withAlpha (0.4f));

    setColour (juce::TextButton::buttonColourId, p.button);
    setColour (juce::TextButton::buttonOnColourId, p.accent);
    setColour (juce::TextButton::textColourOffId, p.buttonText);
    setColour (juce::TextButton::textColourOnId, p.onAccentText);
    setColour (juce::ToggleButton::textColourId, p.text);
    setColour (juce::ToggleButton::tickColourId, p.accent);
    setColour (juce::ToggleButton::tickDisabledColourId, p.textFaint);

    setColour (juce::ComboBox::backgroundColourId, p.field);
    setColour (juce::ComboBox::textColourId, p.fieldText);
    setColour (juce::ComboBox::outlineColourId, p.panelEdge);
    setColour (juce::ComboBox::arrowColourId, p.accentText);
    setColour (juce::ComboBox::buttonColourId, p.button);
    setColour (juce::ComboBox::focusedOutlineColourId, p.accent);

    setColour (juce::PopupMenu::backgroundColourId, p.light ? juce::Colour (0xfff2f3f5) : juce::Colour (0xff1b1d22));
    setColour (juce::PopupMenu::textColourId, p.text);
    setColour (juce::PopupMenu::headerTextColourId, p.accentText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, p.accent);
    setColour (juce::PopupMenu::highlightedTextColourId, p.onAccentText);

    setColour (juce::TooltipWindow::backgroundColourId, p.light ? juce::Colour (0xfff7f7f8) : juce::Colour (0xff23252b));
    setColour (juce::TooltipWindow::textColourId, p.text);
    setColour (juce::TooltipWindow::outlineColourId, p.panelEdge);

    setColour (juce::TextEditor::backgroundColourId, p.field);
    setColour (juce::TextEditor::textColourId, p.fieldText);
    setColour (juce::TextEditor::outlineColourId, p.panelEdge);
    setColour (juce::TextEditor::focusedOutlineColourId, p.accent);
    setColour (juce::TextEditor::highlightColourId, p.accent.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, p.text);

    setColour (juce::ScrollBar::thumbColourId, p.textFaint);
}

//==============================================================================
void YoVoxLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                         float startAngle, float endAngle, juce::Slider& slider)
{
    const auto& p = palette();
    const auto glow = YoVoxTheme::getGlow (slider);
    const bool enabled = slider.isEnabled();

    const float size = (float) juce::jmin (width, height);
    const auto centre = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).getCentre();
    const float arcRadius = size * 0.5f - juce::jmax (2.0f, size * 0.05f);
    const float arcThickness = juce::jmax (2.0f, size * 0.055f);
    const float knobRadius = arcRadius - arcThickness - juce::jmax (2.0f, size * 0.05f);
    if (knobRadius <= 2.0f)
        return;

    const float amount = glowAmount (slider, glow);
    const float t = std::abs (amount);
    const auto glowCol = YoVoxTheme::glowColour (glow, glow == YoVoxTheme::Glow::bipolar ? amount : t);
    // M12b: with a macro offset the pointer shows the engine's value, and
    // a gold mark on the ring keeps the user's own setting visible.
    const bool followsMacro = YoVoxTheme::hasEffectiveValue (slider);
    const float userAngle = startAngle + sliderPos * (endAngle - startAngle);
    const float shownPos = followsMacro ? (float) juce::jlimit (0.0, 1.0, slider.valueToProportionOfLength (YoVoxTheme::displayedValue (slider)))
                                        : sliderPos;
    const float angle = startAngle + shownPos * (endAngle - startAngle);

    // Halo behind the knob: grows and brightens with the value.
    if (enabled && glow != YoVoxTheme::Glow::none && t > 0.01f)
    {
        const float haloRadius = arcRadius * (1.0f + 0.12f * t);
        const float strength = (glow == YoVoxTheme::Glow::gold ? 0.22f : 0.42f) * t;
        juce::ColourGradient halo (glowCol.withAlpha (strength), centre.x, centre.y,
                                   glowCol.withAlpha (0.0f), centre.x + haloRadius, centre.y, true);
        halo.addColour (0.55, glowCol.withAlpha (strength * 0.6f));
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> (haloRadius * 2.0f, haloRadius * 2.0f).withCentre (centre));
    }

    // Track and value arc.
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (p.well.withAlpha (p.light ? 0.55f : 0.9f));
    g.strokePath (track, juce::PathStrokeType (arcThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const bool bipolarArc = glow == YoVoxTheme::Glow::bipolar;
    const float arcFrom = bipolarArc ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - arcFrom) > 0.01f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, juce::jmin (arcFrom, angle), juce::jmax (arcFrom, angle), true);
        const auto arcColour = enabled ? glowCol : p.textFaint;
        g.setColour (arcColour.withAlpha (0.28f + 0.3f * t));
        g.strokePath (value, juce::PathStrokeType (arcThickness * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (arcColour);
        g.strokePath (value, juce::PathStrokeType (arcThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    if (followsMacro)
        drawUserMark (g, centre, arcRadius, arcThickness, userAngle);

    // Machined body: drop shadow, knurled rim, brushed cap.
    const auto body = juce::Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre);
    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.28f : 0.55f));
    g.fillEllipse (body.translated (0.0f, knobRadius * 0.08f).expanded (knobRadius * 0.04f));

    juce::ColourGradient rim (metalTop(), body.getX(), body.getY(), metalBottom(), body.getRight(), body.getBottom(), false);
    g.setGradientFill (rim);
    g.fillEllipse (body);

    const int teeth = 40;
    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.16f : 0.35f));
    for (int i = 0; i < teeth; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / (float) teeth;
        const auto outer = centre.getPointOnCircumference (knobRadius - 0.5f, a);
        const auto inner = centre.getPointOnCircumference (knobRadius * 0.86f, a);
        g.drawLine ({ inner, outer }, juce::jmax (0.8f, knobRadius * 0.035f));
    }

    const float capRadius = knobRadius * 0.78f;
    const auto cap = juce::Rectangle<float> (capRadius * 2.0f, capRadius * 2.0f).withCentre (centre);
    juce::ColourGradient capFill (metalTop().brighter (0.05f), cap.getX(), cap.getY(),
                                  metalBottom().brighter (p.light ? 0.25f : 0.35f), cap.getRight(), cap.getBottom(), false);
    g.setGradientFill (capFill);
    g.fillEllipse (cap);

    // Concentric "turned" rings on the cap.
    for (float r = capRadius * 0.25f; r < capRadius; r += juce::jmax (1.5f, capRadius * 0.09f))
    {
        g.setColour ((p.light ? juce::Colours::white : juce::Colours::white).withAlpha (p.light ? 0.10f : 0.035f));
        g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (centre), 0.6f);
    }

    g.setColour (juce::Colours::white.withAlpha (p.light ? 0.7f : 0.12f));
    g.drawEllipse (cap.reduced (0.5f), 0.8f);
    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.25f : 0.6f));
    g.drawEllipse (body, 1.0f);

    // Indicator: a glowing line in the value colour.
    const auto from = centre.getPointOnCircumference (capRadius * 0.28f, angle);
    const auto to = centre.getPointOnCircumference (capRadius * 0.92f, angle);
    const auto lineColour = enabled ? (glow == YoVoxTheme::Glow::none ? p.accent : glowCol) : p.textFaint;
    g.setColour (lineColour.withAlpha (0.35f));
    g.drawLine ({ from, to }, juce::jmax (3.0f, knobRadius * 0.16f));
    g.setColour (lineColour.brighter (0.15f));
    g.drawLine ({ from, to }, juce::jmax (1.6f, knobRadius * 0.07f));
}

//==============================================================================
void YoVoxLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                         float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle style,
                                         juce::Slider& slider)
{
    if (style == juce::Slider::LinearBar || style == juce::Slider::LinearBarVertical)
    {
        const auto& p = palette();
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        g.setColour (p.field);
        g.fillRoundedRectangle (bounds, 3.0f);
        const bool followsMacro = YoVoxTheme::hasEffectiveValue (slider);
        const float shownPos = followsMacro ? (float) slider.getPositionOfValue (YoVoxTheme::displayedValue (slider)) : sliderPos;
        auto fill = style == juce::Slider::LinearBar ? bounds.withRight (shownPos) : bounds.withTop (shownPos);
        g.setColour (p.accent.withAlpha (slider.isEnabled() ? 0.5f : 0.2f));
        g.fillRoundedRectangle (fill, 3.0f);
        if (followsMacro)
        {
            g.setColour (macroMarkColour());
            if (style == juce::Slider::LinearBar)
                g.fillRect (juce::Rectangle<float> (sliderPos - 1.0f, bounds.getY(), 2.0f, bounds.getHeight()));
            else
                g.fillRect (juce::Rectangle<float> (bounds.getX(), sliderPos - 1.0f, bounds.getWidth(), 2.0f));
        }
        g.setColour (p.panelEdge);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.0f);
        return;
    }

    if (style != juce::Slider::LinearVertical && style != juce::Slider::LinearHorizontal)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }

    const auto& p = palette();
    const bool vertical = style == juce::Slider::LinearVertical;
    const bool followsMacro = YoVoxTheme::hasEffectiveValue (slider);
    const float userPos = sliderPos;
    if (followsMacro)
        sliderPos = (float) slider.getPositionOfValue (YoVoxTheme::displayedValue (slider));
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    const auto glow = YoVoxTheme::getGlow (slider);
    const float amount = glowAmount (slider, glow);
    const auto glowCol = YoVoxTheme::glowColour (glow, glow == YoVoxTheme::Glow::bipolar ? amount : std::abs (amount));

    const float trackWidth = 6.0f;
    const auto track = vertical ? juce::Rectangle<float> (trackWidth, bounds.getHeight()).withCentre (bounds.getCentre())
                                : juce::Rectangle<float> (bounds.getWidth(), trackWidth).withCentre (bounds.getCentre());
    drawWell (g, track, trackWidth * 0.5f);

    // Fill from zero (bipolar ranges) or from the start.
    const auto range = slider.getRange();
    float zeroPos = vertical ? track.getBottom() : track.getX();
    if (range.getStart() < 0.0 && range.getEnd() > 0.0)
    {
        const float zp = (float) slider.valueToProportionOfLength (0.0);
        zeroPos = vertical ? track.getBottom() - zp * track.getHeight() : track.getX() + zp * track.getWidth();
    }

    juce::Rectangle<float> fill = vertical
        ? juce::Rectangle<float>::leftTopRightBottom (track.getX() + 1.0f, juce::jmin (zeroPos, sliderPos), track.getRight() - 1.0f, juce::jmax (zeroPos, sliderPos))
        : juce::Rectangle<float>::leftTopRightBottom (juce::jmin (zeroPos, sliderPos), track.getY() + 1.0f, juce::jmax (zeroPos, sliderPos), track.getBottom() - 1.0f);

    if (! fill.isEmpty() && slider.isEnabled())
    {
        g.setColour (glowCol.withAlpha (0.35f));
        g.fillRoundedRectangle (fill.expanded (2.5f), 3.0f);
        g.setColour (glowCol);
        g.fillRoundedRectangle (fill, 2.0f);
    }

    // Zero notch.
    if (range.getStart() < 0.0 && range.getEnd() > 0.0)
    {
        g.setColour (p.textFaint);
        if (vertical)
            g.drawHorizontalLine (juce::roundToInt (zeroPos), track.getX() - 6.0f, track.getRight() + 6.0f);
        else
            g.drawVerticalLine (juce::roundToInt (zeroPos), track.getY() - 6.0f, track.getBottom() + 6.0f);
    }

    // M12b: the user's own value, while a macro moves the thumb.
    if (followsMacro)
    {
        g.setColour (macroMarkColour());
        if (vertical)
            g.fillRect (juce::Rectangle<float> (track.getX() - 7.0f, userPos - 1.0f, trackWidth + 14.0f, 2.0f));
        else
            g.fillRect (juce::Rectangle<float> (userPos - 1.0f, track.getY() - 7.0f, 2.0f, trackWidth + 14.0f));
    }

    // Thumb: a small machined cap with a value-coloured line.
    const auto thumb = vertical ? juce::Rectangle<float> (juce::jmin (30.0f, bounds.getWidth() - 4.0f), 14.0f).withCentre ({ track.getCentreX(), sliderPos })
                                : juce::Rectangle<float> (14.0f, juce::jmin (30.0f, bounds.getHeight() - 4.0f)).withCentre ({ sliderPos, track.getCentreY() });
    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.3f : 0.6f));
    g.fillRoundedRectangle (thumb.translated (0.0f, 1.5f), 3.5f);
    juce::ColourGradient metal (metalTop(), thumb.getX(), thumb.getY(), metalBottom(), thumb.getX(), thumb.getBottom(), false);
    g.setGradientFill (metal);
    g.fillRoundedRectangle (thumb, 3.5f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (thumb, 3.5f, 0.8f);
    g.setColour (slider.isEnabled() ? glowCol : p.textFaint);
    if (vertical)
        g.fillRect (thumb.withSizeKeepingCentre (thumb.getWidth() - 8.0f, 2.0f));
    else
        g.fillRect (thumb.withSizeKeepingCentre (2.0f, thumb.getHeight() - 8.0f));
}

//==============================================================================
void YoVoxLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                                             bool highlighted, bool down)
{
    const auto& p = palette();
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f, 0.5f);
    const float corner = juce::jmin (6.0f, bounds.getHeight() * 0.3f);

    if (backgroundColour.getAlpha() == 0)
        return; // transparent buttons (chain-strip tabs draw their own face)

    auto base = backgroundColour.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f);
    if (down)
        base = base.darker (0.15f);
    else if (highlighted)
        base = base.brighter (p.light ? 0.04f : 0.12f);

    const bool lit = base.getPerceivedBrightness() > 0.55f && base.getSaturation() > 0.3f;

    const bool flatLeft = button.isConnectedOnLeft(), flatRight = button.isConnectedOnRight();
    juce::Path shape;
    shape.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(), corner, corner,
                               ! flatLeft, ! flatRight, ! flatLeft, ! flatRight);

    if (lit && button.isEnabled())
    {
        g.setColour (base.withAlpha (0.35f));
        g.strokePath (shape, juce::PathStrokeType (4.0f));
    }

    juce::ColourGradient fill (base.brighter (down ? 0.0f : 0.10f), 0.0f, bounds.getY(),
                               base.darker (p.light ? 0.10f : 0.18f), 0.0f, bounds.getBottom(), false);
    g.setGradientFill (fill);
    g.fillPath (shape);

    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.22f : 0.55f));
    g.strokePath (shape, juce::PathStrokeType (1.0f));

    if (! down)
    {
        g.setColour (juce::Colours::white.withAlpha (p.light || lit ? 0.55f : 0.08f));
        g.drawHorizontalLine (juce::roundToInt (bounds.getY() + 1.0f), bounds.getX() + corner, bounds.getRight() - corner);
    }
}

juce::Font YoVoxLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::Font (juce::FontOptions (juce::jlimit (11.0f, 15.0f, (float) buttonHeight * 0.5f), juce::Font::bold));
}

//==============================================================================
void YoVoxLookAndFeel::drawPowerGlyph (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
{
    const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.36f;
    const auto c = area.getCentre();
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, r, r, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
    g.setColour (colour);
    g.strokePath (arc, juce::PathStrokeType (juce::jmax (1.4f, r * 0.24f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine (c.x, c.y - r * 1.2f, c.x, c.y - r * 0.15f, juce::jmax (1.4f, r * 0.24f));
}

void YoVoxLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool down)
{
    const auto& p = palette();
    const bool on = button.getToggleState();
    auto bounds = button.getLocalBounds().toFloat();

    // A round machined power button, lit gold when on.
    const float d = juce::jmin (bounds.getHeight(), 24.0f);
    const auto text = button.getButtonText();
    auto iconArea = text.isEmpty() ? juce::Rectangle<float> (d, d).withCentre (bounds.getCentre())
                                   : bounds.removeFromLeft (d + 4.0f).withSizeKeepingCentre (d, d);
    // The cap leaves room inside the button for the glow, so the glow is
    // a round halo and never cut off at the button's edge.
    const float glowRoom = juce::jmax (1.0f, iconArea.getWidth() * 0.14f);
    auto disc = iconArea.reduced (glowRoom);

    const bool lit = on && button.isEnabled();
    if (lit)
    {
        // On: a lit gold cap with a glow around it (Shayne, 2026-12-18: the
        // On state must be obvious at a glance). The glow fades to nothing
        // at the edge of the button.
        const auto glow = p.accent.brighter (0.45f);
        const auto c = disc.getCentre();
        const float outer = iconArea.getWidth() * 0.5f;
        juce::ColourGradient halo (glow.withAlpha (p.light ? 0.85f : 0.95f), c.x, c.y,
                                   glow.withAlpha (0.0f), c.x + outer, c.y, true);
        halo.addColour (juce::jlimit (0.0, 1.0, (double) (disc.getWidth() * 0.5f / outer)), glow.withAlpha (p.light ? 0.75f : 0.85f));
        g.setGradientFill (halo);
        g.fillEllipse (iconArea);

        juce::ColourGradient cap (p.accent.brighter (1.1f), disc.getCentreX(), disc.getY(),
                                  p.accent.brighter (0.05f), disc.getCentreX(), disc.getBottom(), false);
        g.setGradientFill (cap);
        g.fillEllipse (disc);
        // A small bright highlight, like light on a lit lens.
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.fillEllipse (disc.withSizeKeepingCentre (disc.getWidth() * 0.55f, disc.getHeight() * 0.28f)
                           .translated (0.0f, -disc.getHeight() * 0.24f));
        g.setColour (p.accent.darker (0.7f));
        g.drawEllipse (disc, 1.0f);
    }
    else
    {
        juce::ColourGradient fill (metalTop(), disc.getX(), disc.getY(), metalBottom(), disc.getRight(), disc.getBottom(), false);
        g.setGradientFill (fill);
        g.fillEllipse (disc);
        g.setColour (juce::Colours::black.withAlpha (p.light ? 0.3f : 0.6f));
        g.drawEllipse (disc, 1.0f);
    }

    // The glyph: dark on the lit cap, grey on the plain metal one.
    auto glyph = lit ? juce::Colour (0xff3b2706) : (p.light ? juce::Colour (0xff60656d) : juce::Colour (0xff8a8e96));
    if (highlighted || down)
        glyph = lit ? glyph.brighter (0.3f) : glyph.brighter (0.2f);
    drawPowerGlyph (g, disc.reduced (disc.getWidth() * 0.12f), button.isEnabled() ? glyph : p.textFaint);

    if (text.isNotEmpty())
    {
        g.setColour (button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
        g.setFont (juce::Font (juce::FontOptions (juce::jmin (15.0f, bounds.getHeight() * 0.62f), juce::Font::bold)));
        g.drawFittedText (text, bounds.toNearestInt().withTrimmedLeft (2), juce::Justification::centredLeft, 1);
    }
}

//==============================================================================
void YoVoxLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown, int, int, int, int,
                                     juce::ComboBox& box)
{
    const auto& p = palette();
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
    const float corner = juce::jmin (6.0f, bounds.getHeight() * 0.3f);

    auto face = box.findColour (juce::ComboBox::backgroundColourId);
    if (isButtonDown)
        face = face.darker (0.05f);

    g.setColour (face);
    g.fillRoundedRectangle (bounds, corner);

    // Inset: a dark line on top, light on the bottom.
    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.12f : 0.4f));
    g.drawHorizontalLine (1, bounds.getX() + corner, bounds.getRight() - corner);
    g.setColour (box.hasKeyboardFocus (true) ? p.accent : box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (bounds, corner, 1.0f);

    const float arrowSize = juce::jmin (8.0f, bounds.getHeight() * 0.3f);
    const auto arrowCentre = juce::Point<float> (bounds.getRight() - arrowSize - 6.0f, bounds.getCentreY());
    juce::Path arrow;
    arrow.startNewSubPath (arrowCentre.x - arrowSize * 0.6f, arrowCentre.y - arrowSize * 0.3f);
    arrow.lineTo (arrowCentre.x, arrowCentre.y + arrowSize * 0.3f);
    arrow.lineTo (arrowCentre.x + arrowSize * 0.6f, arrowCentre.y - arrowSize * 0.3f);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.4f));
    g.strokePath (arrow, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void YoVoxLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    const int arrowSpace = juce::jmin (22, box.getHeight());
    label.setBounds (4, 1, box.getWidth() - arrowSpace - 4, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font YoVoxLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return juce::Font (juce::FontOptions (juce::jlimit (11.0f, 15.0f, (float) box.getHeight() * 0.52f)));
}

//==============================================================================
void YoVoxLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    g.fillAll (label.findColour (juce::Label::backgroundColourId));

    if (label.isBeingEdited())
        return;

    const auto role = YoVoxTheme::getRole (label);
    auto colour = role == YoVoxTheme::Role::normal ? label.findColour (juce::Label::textColourId)
                                                   : YoVoxTheme::colourFor (role);
    const float alpha = label.isEnabled() ? 1.0f : 0.5f;

    auto font = getLabelFont (label);
    if (role == YoVoxTheme::Role::title)
        font = font.boldened();

    g.setColour (colour.withMultipliedAlpha (alpha));
    g.setFont (font);

    const auto textArea = getLabelBorderSize (label).subtractedFrom (label.getLocalBounds());
    g.drawFittedText (label.getText(), textArea, label.getJustificationType(),
                      juce::jmax (1, (int) ((float) textArea.getHeight() / font.getHeight())),
                      label.getMinimumHorizontalScale());
}

void YoVoxLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto& p = palette();
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (p.panelEdge);
    g.drawRect (0, 0, width, height);
}

//==============================================================================
const juce::Image& YoVoxLookAndFeel::grainImage()
{
    static const juce::Image image = []
    {
        juce::Image img (juce::Image::ARGB, 128, 128, true);
        juce::Random r (0x5eed);
        for (int yy = 0; yy < img.getHeight(); ++yy)
            for (int xx = 0; xx < img.getWidth(); ++xx)
            {
                const auto v = (juce::uint8) r.nextInt (256);
                img.setPixelAt (xx, yy, juce::Colour (v, v, v, (juce::uint8) (40 + r.nextInt (60))));
            }
        return img;
    }();
    return image;
}

void YoVoxLookAndFeel::drawGrain (juce::Graphics& g, juce::Rectangle<float> area, float opacity)
{
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (area.toNearestInt());
    g.setTiledImageFill (grainImage(), 0, 0, opacity);
    g.fillRect (area);
}

void YoVoxLookAndFeel::drawChassis (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto& p = palette();
    juce::ColourGradient fill (p.background.brighter (p.light ? 0.06f : 0.08f), area.getX(), area.getY(),
                               p.background.darker (p.light ? 0.10f : 0.3f), area.getX(), area.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRect (area);
    drawGrain (g, area, p.light ? 0.10f : 0.07f);
}

void YoVoxLookAndFeel::drawBar (juce::Graphics& g, juce::Rectangle<float> area, bool topEdge)
{
    const auto& p = palette();
    juce::ColourGradient fill (p.chassisTop.brighter (p.light ? 0.08f : 0.05f), 0.0f, area.getY(),
                               p.chassisTop.darker (p.light ? 0.08f : 0.2f), 0.0f, area.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRect (area);

    // Brushed lines.
    juce::Random r (17);
    for (float yy = area.getY(); yy < area.getBottom(); yy += 2.0f)
    {
        g.setColour ((r.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (p.light ? 0.035f : 0.025f));
        g.drawHorizontalLine ((int) yy, area.getX(), area.getRight());
    }

    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.25f : 0.7f));
    g.drawHorizontalLine (juce::roundToInt (topEdge ? area.getBottom() - 1.0f : area.getY()), area.getX(), area.getRight());
    g.setColour (juce::Colours::white.withAlpha (p.light ? 0.6f : 0.06f));
    g.drawHorizontalLine (juce::roundToInt (topEdge ? area.getY() : area.getY() + 1.0f), area.getX(), area.getRight());
}

void YoVoxLookAndFeel::drawScrew (juce::Graphics& g, juce::Point<float> c, float radius)
{
    const auto& p = palette();
    const auto r = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c);
    juce::ColourGradient fill (metalTop(), r.getX(), r.getY(), metalBottom(), r.getRight(), r.getBottom(), false);
    g.setGradientFill (fill);
    g.fillEllipse (r);
    g.setColour (juce::Colours::black.withAlpha (p.light ? 0.35f : 0.7f));
    g.drawEllipse (r, 0.7f);
    g.drawLine (c.x - radius * 0.6f, c.y + radius * 0.3f, c.x + radius * 0.6f, c.y - radius * 0.3f, 0.9f);
}

void YoVoxLookAndFeel::drawPanel (juce::Graphics& g, juce::Rectangle<float> area, bool withScrews)
{
    const auto& p = palette();
    constexpr float corner = 10.0f;

    // Soft drop shadow under the plate.
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha ((p.light ? 0.05f : 0.12f) * (float) (4 - i)));
        g.fillRoundedRectangle (area.translated (0.0f, (float) i).expanded ((float) i * 0.5f), corner + (float) i);
    }

    juce::ColourGradient fill (p.panel.brighter (p.light ? 0.05f : 0.06f), area.getX(), area.getY(),
                               p.panel.darker (p.light ? 0.07f : 0.15f), area.getX(), area.getBottom(), false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (area, corner);

    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (area, corner);
        g.reduceClipRegion (clip);

        // Brushed metal: faint horizontal strokes.
        juce::Random r ((juce::int64) (area.getX() * 31.0f + area.getY()));
        for (float yy = area.getY(); yy < area.getBottom(); yy += 1.5f)
        {
            g.setColour ((r.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (p.light ? 0.03f + 0.03f * r.nextFloat() : 0.02f * r.nextFloat()));
            g.drawHorizontalLine ((int) yy, area.getX(), area.getRight());
        }
        drawGrain (g, area, p.light ? 0.05f : 0.05f);
    }

    g.setColour (p.panelEdge);
    g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
    g.setColour (p.panelHighlight);
    g.drawHorizontalLine (juce::roundToInt (area.getY() + 1.0f), area.getX() + corner, area.getRight() - corner);

    if (withScrews)
    {
        const float inset = 8.0f, radius = 3.0f;
        drawScrew (g, { area.getX() + inset, area.getY() + inset }, radius);
        drawScrew (g, { area.getRight() - inset, area.getY() + inset }, radius);
        drawScrew (g, { area.getX() + inset, area.getBottom() - inset }, radius);
        drawScrew (g, { area.getRight() - inset, area.getBottom() - inset }, radius);
    }
}

void YoVoxLookAndFeel::drawScreen (juce::Graphics& g, juce::Rectangle<float> area, float corner)
{
    const auto& p = palette();

    // Bezel: a thin dark lip and a light catch-line below it.
    g.setColour (juce::Colours::white.withAlpha (p.light ? 0.7f : 0.06f));
    g.drawRoundedRectangle (area.translated (0.0f, 1.0f), corner, 1.0f);

    juce::ColourGradient glass (p.screen.brighter (0.12f), area.getX(), area.getY(),
                                p.screen.darker (0.2f), area.getX(), area.getBottom(), false);
    g.setGradientFill (glass);
    g.fillRoundedRectangle (area, corner);

    juce::Graphics::ScopedSaveState save (g);
    juce::Path clip;
    clip.addRoundedRectangle (area, corner);
    g.reduceClipRegion (clip);

    // Inner shadow on the top edge, and a diagonal sheen.
    juce::ColourGradient shadow (juce::Colours::black.withAlpha (0.55f), 0.0f, area.getY(),
                                 juce::Colours::transparentBlack, 0.0f, area.getY() + 10.0f, false);
    g.setGradientFill (shadow);
    g.fillRect (area.withHeight (10.0f));

    juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.06f), area.getX(), area.getY(),
                                juce::Colours::white.withAlpha (0.0f), area.getX() + area.getWidth() * 0.5f, area.getY() + area.getHeight() * 0.6f, false);
    g.setGradientFill (sheen);
    g.fillRect (area);

    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);
}

void YoVoxLookAndFeel::drawWell (juce::Graphics& g, juce::Rectangle<float> area, float corner)
{
    const auto& p = palette();
    g.setColour (p.well);
    g.fillRoundedRectangle (area, corner);
    juce::ColourGradient shade (juce::Colours::black.withAlpha (0.5f), 0.0f, area.getY(),
                                juce::Colours::transparentBlack, 0.0f, area.getY() + juce::jmin (6.0f, area.getHeight() * 0.5f), false);
    g.setGradientFill (shade);
    g.fillRoundedRectangle (area, corner);
    g.setColour (juce::Colours::white.withAlpha (p.light ? 0.6f : 0.05f));
    g.drawHorizontalLine (juce::roundToInt (area.getBottom()), area.getX() + corner, area.getRight() - corner);
}

void YoVoxLookAndFeel::drawPanelTitle (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title)
{
    const auto& p = palette();
    g.setColour (p.textDim);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)).withExtraKerningFactor (0.12f));
    g.drawText (title.toUpperCase(), area, juce::Justification::centredLeft, true);
}

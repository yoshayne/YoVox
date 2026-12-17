#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

// The YoVox look (M12a): machined metal knobs whose glow follows their value,
// recessed slider tracks, raised buttons that turn gold when on, inset menu
// fields, and helpers for the brushed panels, dark glass screens and wells
// that the editor paints behind the controls. Colours come from
// YoVoxTheme's palette, so the same code draws the Silver and Black looks.
class YoVoxLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    YoVoxLookAndFeel();

    // Re-reads the palette (call after the look changes, then
    // sendLookAndFeelChange() on the editor).
    void applyPalette();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawLabel (juce::Graphics&, juce::Label&) override;

    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;

    // Background pieces, drawn by the editor into its cached background.
    static void drawChassis (juce::Graphics&, juce::Rectangle<float> area);
    static void drawBar (juce::Graphics&, juce::Rectangle<float> area, bool topEdge);
    static void drawPanel (juce::Graphics&, juce::Rectangle<float> area, bool withScrews = true);
    static void drawScreen (juce::Graphics&, juce::Rectangle<float> area, float cornerSize = 10.0f);
    static void drawWell (juce::Graphics&, juce::Rectangle<float> area, float cornerSize = 4.0f);
    static void drawPanelTitle (juce::Graphics&, juce::Rectangle<float> area, const juce::String& title);

    // A brushed-metal power glyph (used by power toggles and the orb).
    static void drawPowerGlyph (juce::Graphics&, juce::Rectangle<float> area, juce::Colour);

private:
    static const juce::Image& grainImage();
    static void drawGrain (juce::Graphics&, juce::Rectangle<float> area, float opacity);
    static void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YoVoxLookAndFeel)
};

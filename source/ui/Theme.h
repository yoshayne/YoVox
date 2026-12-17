#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// YoVox's two looks (M12a, Shayne's decision 2026-12-17): Silver is the
// default, Black is the alternative in Settings. The look is a per-computer
// preference, stored in YoVox's settings file next to the window size. It is
// not a plugin parameter and is not saved in projects or presets, so
// switching it can never change the sound (CLAUDE.md ground rule 5).
//
// All interface colours come from the palette below. Components ask for a
// role (text, dim text, panel, screen...) instead of a fixed colour, so the
// whole window follows the look.
namespace YoVoxTheme
{
    enum class Look { silver = 0, black };

    struct Palette
    {
        bool light;                 // true for Silver

        juce::Colour background;    // window chassis
        juce::Colour chassisTop;    // top and bottom bars
        juce::Colour panel;         // module panels
        juce::Colour panelEdge;     // panel outline
        juce::Colour panelHighlight;// bevel light on the top edge
        juce::Colour subPanel;      // a box inside a panel (Studio sub-sections)

        juce::Colour text;          // main text on panels
        juce::Colour textDim;       // labels
        juce::Colour textFaint;     // captions, hints
        juce::Colour accent;        // gold fills (knob arcs, "on" buttons)
        juce::Colour accentText;    // gold text that must stay readable on the panel
        juce::Colour onAccentText;  // text on a gold fill

        juce::Colour button;        // raised button face
        juce::Colour buttonText;
        juce::Colour field;         // combo box / text field face
        juce::Colour fieldText;

        juce::Colour well;          // dark recess (meters, tracks)
        juce::Colour screen;        // dark glass displays (graphs, orb, note view)
        juce::Colour screenText;    // text inside a screen
        juce::Colour screenTextDim;
        juce::Colour screenGrid;    // grid lines inside a screen

        juce::Colour good;          // "voiced" / OK green
        juce::Colour warn;          // red (negative correlation, clipping)
        juce::Colour cool;          // EQ cut colour (blue)
    };

    Look getLook();
    const Palette& palette();
    const Palette& paletteFor (Look);

    // Switches every open YoVox window. persist = false is for tests (it does
    // not write the settings file).
    void setLook (Look, bool persist = true);

    // Window size as a fraction of the design size (0.75 .. 1.5), or 0 when
    // none has been saved on this computer yet.
    double getSavedWindowScale();
    void saveWindowScale (double scale);

    // Listeners are told on the message thread when the look changes.
    void addListener (juce::ChangeListener*);
    void removeListener (juce::ChangeListener*);

    // Text roles for labels: the YoVox LookAndFeel picks the colour from the
    // palette, so labels follow the look without being touched again.
    enum class Role { normal = 0, dim, faint, accent, title, screen, screenDim };
    void setRole (juce::Component&, Role);
    Role getRole (const juce::Component&);
    juce::Colour colourFor (Role);

    // Knob/slider glow (SPEC_UI.md 1): the glow follows the value.
    // heat = drive (amber -> red-orange), air = excite (gold -> icy white),
    // tone = warmth (deep amber -> bright cream), bipolar = EQ gain
    // (warm when boosting, cool when cutting). none = the plain gold arc.
    enum class Glow { none = 0, gold, heat, air, tone, bipolar };
    void setGlow (juce::Component&, Glow);
    Glow getGlow (const juce::Component&);

    // "Knobs follow the macros" (M12b): while a macro moves a control, the
    // editor's MacroFollower stores the value the engine really uses on the
    // slider. The look then draws the pointer, arc and glow at that value
    // and a small gold mark at the user's own value (the slider's value).
    // Absent = no macro offset: drawn as usual.
    inline const juce::Identifier effectiveValueProperty { "yovoxEffectiveValue" };
    inline bool hasEffectiveValue (const juce::Slider& s) { return s.getProperties().contains (effectiveValueProperty); }
    inline double displayedValue (const juce::Slider& s)
    {
        const auto& v = s.getProperties()[effectiveValueProperty];
        return v.isVoid() ? s.getValue() : (double) v;
    }

    // The glow colour at a given position (t = 0..1; for bipolar -1..+1).
    juce::Colour glowColour (Glow, float t);
}

// Short names used by the older drawing code: they now follow the look.
// Each is a small object that turns into the current palette colour
// wherever a juce::Colour is needed.
namespace YoVoxColours
{
    struct ThemeColour
    {
        juce::Colour (*get)();
        operator juce::Colour() const { return get(); }
        juce::Colour darker (float amount = 0.4f) const { return get().darker (amount); }
        juce::Colour brighter (float amount = 0.4f) const { return get().brighter (amount); }
        juce::Colour withAlpha (float alpha) const { return get().withAlpha (alpha); }
        juce::Colour withMultipliedAlpha (float alpha) const { return get().withMultipliedAlpha (alpha); }
        juce::Colour interpolatedWith (juce::Colour other, float proportion) const { return get().interpolatedWith (other, proportion); }
    };

    inline const ThemeColour gold          { [] { return YoVoxTheme::palette().accent; } };
    inline const ThemeColour goldText      { [] { return YoVoxTheme::palette().accentText; } };
    inline const ThemeColour panel         { [] { return YoVoxTheme::palette().subPanel; } };
    inline const ThemeColour panelEdge     { [] { return YoVoxTheme::palette().panelEdge; } };
    inline const ThemeColour text          { [] { return YoVoxTheme::palette().text; } };
    inline const ThemeColour textDim       { [] { return YoVoxTheme::palette().textDim; } };
    inline const ThemeColour textFaint     { [] { return YoVoxTheme::palette().textFaint; } };
    inline const ThemeColour well          { [] { return YoVoxTheme::palette().well; } };
    inline const ThemeColour screen        { [] { return YoVoxTheme::palette().screen; } };
    inline const ThemeColour screenText    { [] { return YoVoxTheme::palette().screenText; } };
    inline const ThemeColour screenTextDim { [] { return YoVoxTheme::palette().screenTextDim; } };
    inline const ThemeColour screenGrid    { [] { return YoVoxTheme::palette().screenGrid; } };
    inline const ThemeColour warn          { [] { return YoVoxTheme::palette().warn; } };
}

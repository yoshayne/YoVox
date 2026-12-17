#include "Theme.h"

namespace YoVoxTheme
{
    namespace
    {
        const Palette silverPalette {
            true,
            juce::Colour (0xffc3c7cd),   // background
            juce::Colour (0xffd3d6db),   // chassisTop
            juce::Colour (0xffdfe2e6),   // panel
            juce::Colour (0x40000000),   // panelEdge
            juce::Colour (0xccffffff),   // panelHighlight
            juce::Colour (0xffd2d5da),   // subPanel
            juce::Colour (0xff1c1f24),   // text
            juce::Colour (0xff474c55),   // textDim
            juce::Colour (0xff6f747c),   // textFaint
            juce::Colour (0xffd4a85a),   // accent
            juce::Colour (0xff8a5a14),   // accentText
            juce::Colour (0xff1a1306),   // onAccentText
            juce::Colour (0xffeceef1),   // button
            juce::Colour (0xff23262b),   // buttonText
            juce::Colour (0xfff4f5f7),   // field
            juce::Colour (0xff1c1f24),   // fieldText
            juce::Colour (0xff2a2d33),   // well
            juce::Colour (0xff15171c),   // screen
            juce::Colour (0xffeceef2),   // screenText
            juce::Colour (0xa6eceef2),   // screenTextDim
            juce::Colour (0x14ffffff),   // screenGrid
            juce::Colour (0xff2e8a3a),   // good
            juce::Colour (0xffc8463f),   // warn
            juce::Colour (0xff5aa0d8),   // cool
        };

        const Palette blackPalette {
            false,
            juce::Colour (0xff111215),   // background
            juce::Colour (0xff17181c),   // chassisTop
            juce::Colour (0xff1d1f24),   // panel
            juce::Colour (0x26ffffff),   // panelEdge
            juce::Colour (0x14ffffff),   // panelHighlight
            juce::Colour (0xff23262c),   // subPanel
            juce::Colour (0xffeeeeee),   // text
            juce::Colour (0xb3ffffff),   // textDim
            juce::Colour (0x73ffffff),   // textFaint
            juce::Colour (0xffd4a85a),   // accent
            juce::Colour (0xffd4a85a),   // accentText
            juce::Colour (0xff1a1306),   // onAccentText
            juce::Colour (0xff2b2e35),   // button
            juce::Colour (0xffe6e6e6),   // buttonText
            juce::Colour (0xff16181c),   // field
            juce::Colour (0xffeeeeee),   // fieldText
            juce::Colour (0xff0d0e11),   // well
            juce::Colour (0xff0c0d10),   // screen
            juce::Colour (0xffeceef2),   // screenText
            juce::Colour (0x99eceef2),   // screenTextDim
            juce::Colour (0x12ffffff),   // screenGrid
            juce::Colour (0xff5cc46a),   // good
            juce::Colour (0xffd9534f),   // warn
            juce::Colour (0xff6fb3ea),   // cool
        };

        struct State
        {
            State()
            {
                juce::PropertiesFile::Options options;
                options.applicationName = "YoVox";
                options.folderName = "R.O. Media Studios";
                options.filenameSuffix = ".settings";
                options.osxLibrarySubFolder = "Application Support";
                options.commonToAllUsers = false;
                options.millisecondsBeforeSaving = 0;
                properties = std::make_unique<juce::PropertiesFile> (options);
                look = properties->getValue ("look", "silver") == "black" ? Look::black : Look::silver;
            }

            std::unique_ptr<juce::PropertiesFile> properties;
            Look look = Look::silver;
            juce::ChangeBroadcaster broadcaster;
        };

        State& state()
        {
            static State s;
            return s;
        }

        const juce::Identifier roleId { "yvRole" };
        const juce::Identifier glowId { "yvGlow" };

        juce::Colour lerp (juce::Colour a, juce::Colour b, float t)
        {
            return a.interpolatedWith (b, juce::jlimit (0.0f, 1.0f, t));
        }
    }

    Look getLook() { return state().look; }
    const Palette& paletteFor (Look look) { return look == Look::black ? blackPalette : silverPalette; }
    const Palette& palette() { return paletteFor (state().look); }

    void setLook (Look look, bool persist)
    {
        auto& s = state();
        if (persist)
        {
            s.properties->setValue ("look", look == Look::black ? "black" : "silver");
            s.properties->saveIfNeeded();
        }

        if (look == s.look)
            return;

        s.look = look;
        s.broadcaster.sendSynchronousChangeMessage();
    }

    double getSavedWindowScale()
    {
        const double v = state().properties->getDoubleValue ("windowScale", 0.0);
        return v > 0.0 ? juce::jlimit (0.75, 1.5, v) : 0.0;
    }

    void saveWindowScale (double scale)
    {
        auto& s = state();
        s.properties->setValue ("windowScale", juce::jlimit (0.75, 1.5, scale));
        s.properties->saveIfNeeded();
    }

    void addListener (juce::ChangeListener* l) { state().broadcaster.addChangeListener (l); }
    void removeListener (juce::ChangeListener* l) { state().broadcaster.removeChangeListener (l); }

    void setRole (juce::Component& c, Role role)
    {
        c.getProperties().set (roleId, (int) role);
        c.repaint();
    }

    Role getRole (const juce::Component& c)
    {
        return (Role) (int) c.getProperties().getWithDefault (roleId, (int) Role::normal);
    }

    juce::Colour colourFor (Role role)
    {
        const auto& p = palette();
        switch (role)
        {
            case Role::dim:       return p.textDim;
            case Role::faint:     return p.textFaint;
            case Role::accent:    return p.accentText;
            case Role::title:     return p.text;
            case Role::screen:    return p.screenText;
            case Role::screenDim: return p.screenTextDim;
            case Role::normal:    break;
        }
        return p.text;
    }

    void setGlow (juce::Component& c, Glow glow)
    {
        c.getProperties().set (glowId, (int) glow);
        c.repaint();
    }

    Glow getGlow (const juce::Component& c)
    {
        return (Glow) (int) c.getProperties().getWithDefault (glowId, (int) Glow::gold);
    }

    juce::Colour glowColour (Glow glow, float t)
    {
        const juce::Colour gold (0xffd4a85a);
        switch (glow)
        {
            case Glow::heat:    return lerp (juce::Colour (255, 196, 106), juce::Colour (255, 84, 36), t);
            case Glow::air:     return lerp (juce::Colour (232, 196, 120), juce::Colour (232, 246, 255), t);
            case Glow::tone:    return lerp (juce::Colour (150, 86, 26), juce::Colour (255, 236, 170), t);
            case Glow::bipolar: return t >= 0.0f ? lerp (gold, juce::Colour (255, 150, 60), t)
                                                 : lerp (gold, palette().cool, -t);
            case Glow::gold:
            case Glow::none:    break;
        }
        return gold;
    }
}

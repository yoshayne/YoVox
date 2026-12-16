#include "KeyScalePicker.h"

namespace
{
    const juce::Colour gold     { 0xffD4A85A };
    const juce::Colour panel    { 0xff222226 };
    const juce::Colour offFill  { 0xff2b2b31 };
    const juce::Colour inScale  { 0xff35353c };

    const juce::StringArray shortScaleNames { "Chromatic", "Major", "Minor", "Dorian", "Pent Maj", "Pent Min",
                                              "Blues", "Custom", "Harm Maj", "Harm Min" };

    void styleButton (juce::TextButton& b, juce::Colour fill, juce::Colour text, float alpha)
    {
        b.setColour (juce::TextButton::buttonColourId, fill);
        b.setColour (juce::TextButton::buttonOnColourId, fill);
        b.setColour (juce::TextButton::textColourOffId, text);
        b.setColour (juce::TextButton::textColourOnId, text);
        b.setAlpha (alpha);
    }
}

KeyScalePicker::KeyScalePicker (juce::AudioProcessorValueTreeState& state) : apvts (state)
{
    setComponentID ("keyScalePicker");

    for (auto* b : { &flatsButton, &sharpsButton })
    {
        b->setConnectedEdges (b == &flatsButton ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft);
        addAndMakeVisible (*b);
    }
    flatsButton.setTooltip ("Spell notes with flats (Db, Eb, Gb, Ab, Bb). Display only: the sound is the same.");
    sharpsButton.setTooltip ("Spell notes with sharps (C#, D#, F#, G#, A#). Display only: the sound is the same.");
    flatsButton.onClick  = [this] { apvts.state.setProperty (Params::noteNamesFlatsProperty, true, nullptr); };
    sharpsButton.onClick = [this] { apvts.state.setProperty (Params::noteNamesFlatsProperty, false, nullptr); };

    for (int pc = 0; pc < 12; ++pc)
    {
        auto& b = keyButtons[(size_t) pc];
        b.onClick = [this, pc] { keyClicked (pc); };
        addAndMakeVisible (b);
    }

    for (int i = 0; i < Params::numScales; ++i)
    {
        auto& b = scaleButtons[(size_t) i];
        b.setButtonText (shortScaleNames[i]);
        b.onClick = [this, i] { if (scaleAttachment != nullptr) scaleAttachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    scaleButtons[(size_t) Params::Scale::Chromatic].setTooltip ("Every note is allowed: the voice goes to the nearest semitone.");
    scaleButtons[(size_t) Params::Scale::Custom].setTooltip ("Choose the allowed notes yourself: click notes in the grid above to turn them on or off.");
    scaleButtons[(size_t) Params::Scale::HarmonicMinor].setTooltip ("Minor with a raised 7th.");
    scaleButtons[(size_t) Params::Scale::HarmonicMajor].setTooltip ("Major with a lowered 6th.");

    notesLabel.setJustificationType (juce::Justification::centred);
    notesLabel.setFont (juce::Font (juce::FontOptions (12.0f)));
    notesLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    notesLabel.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (notesLabel);

    // Attachments call back on the message thread whenever the parameter
    // changes (clicks, automation, presets, project reload).
    if (auto* p = apvts.getParameter (Params::key))
        keyAttachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { currentKey = juce::jlimit (0, 11, juce::roundToInt (v)); refresh(); });
    if (auto* p = apvts.getParameter (Params::scale))
        scaleAttachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { currentScale = juce::jlimit (0, Params::numScales - 1, juce::roundToInt (v)); refresh(); });
    for (int i = 0; i < Params::numNoteMaskSlots; ++i)
        if (auto* p = apvts.getParameter (Params::noteMaskParamIds[(size_t) i]))
            maskAttachments[(size_t) i] = std::make_unique<juce::ParameterAttachment> (*p, [this, i] (float v) { mask[(size_t) i] = v > 0.5f; refresh(); });

    if (keyAttachment != nullptr) keyAttachment->sendInitialUpdate();
    if (scaleAttachment != nullptr) scaleAttachment->sendInitialUpdate();
    for (auto& a : maskAttachments)
        if (a != nullptr) a->sendInitialUpdate();

    apvts.state.addListener (this);
    refresh();
}

KeyScalePicker::~KeyScalePicker()
{
    apvts.state.removeListener (this);
}

void KeyScalePicker::keyClicked (int pitchClass)
{
    if (currentScale == (int) Params::Scale::Custom)
    {
        if (auto& a = maskAttachments[(size_t) pitchClass])
            a->setValueAsCompleteGesture (mask[(size_t) pitchClass] ? 0.0f : 1.0f);
    }
    else if (keyAttachment != nullptr)
    {
        keyAttachment->setValueAsCompleteGesture ((float) pitchClass);
    }
}

void KeyScalePicker::valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& property)
{
    if (property == Params::noteNamesFlatsProperty)
        refresh();
}

void KeyScalePicker::refresh()
{
    const bool flats = Params::prefersFlats (apvts.state);
    const bool custom = currentScale == (int) Params::Scale::Custom;
    const bool chromatic = currentScale == (int) Params::Scale::Chromatic;

    styleButton (flatsButton, flats ? gold : offFill, flats ? juce::Colours::black : juce::Colours::white, 1.0f);
    styleButton (sharpsButton, flats ? offFill : gold, flats ? juce::Colours::white : juce::Colours::black, 1.0f);

    juce::StringArray allowedNames;
    for (int pc = 0; pc < 12; ++pc)
    {
        auto& b = keyButtons[(size_t) pc];
        b.setButtonText (Params::noteName (pc, flats));

        const bool allowed = Params::isPitchClassAllowed (pc, currentKey, currentScale, mask);
        if (custom)
        {
            styleButton (b, allowed ? gold : offFill, allowed ? juce::Colours::black : juce::Colours::white.withAlpha (0.6f), 1.0f);
            b.setTooltip ("Click to " + juce::String (allowed ? "remove " : "allow ") + Params::noteName (pc, flats));
        }
        else if (chromatic)
        {
            styleButton (b, offFill, juce::Colours::white, 0.45f);
            b.setTooltip ("Chromatic uses every note, so no key is needed.");
        }
        else if (pc == currentKey)
        {
            styleButton (b, gold, juce::Colours::black, 1.0f);
            b.setTooltip ("The key (root note).");
        }
        else
        {
            styleButton (b, allowed ? inScale : offFill, allowed ? gold : juce::Colours::white.withAlpha (0.45f), 1.0f);
            b.setTooltip ("Click to make " + Params::noteName (pc, flats) + " the key.");
        }
    }

    // List the allowed notes starting from the key.
    const int start = (custom || chromatic) ? 0 : currentKey;
    for (int i = 0; i < 12; ++i)
    {
        const int pc = (start + i) % 12;
        if (Params::isPitchClassAllowed (pc, currentKey, currentScale, mask))
            allowedNames.add (Params::noteName (pc, flats));
    }

    for (int i = 0; i < Params::numScales; ++i)
    {
        const bool on = i == currentScale;
        styleButton (scaleButtons[(size_t) i], on ? gold : offFill, on ? juce::Colours::black : juce::Colours::white, 1.0f);
    }

    if (chromatic)
        notesLabel.setText ("All 12 notes", juce::dontSendNotification);
    else if (custom && allowedNames.isEmpty())
        notesLabel.setText ("No notes on: click notes above", juce::dontSendNotification);
    else
        notesLabel.setText ((custom ? "Custom: " : "Notes: ") + allowedNames.joinIntoString (" "), juce::dontSendNotification);

    repaint();
}

void KeyScalePicker::paint (juce::Graphics& g)
{
    g.setColour (panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
}

void KeyScalePicker::resized()
{
    auto area = getLocalBounds().reduced (6);

    // 1 toggle row + 4 key rows + 5 scale rows, plus the notes line and gaps.
    const int notesHeight = 18;
    const int gapTotal = 6 + 8;
    const int rowHeight = juce::jlimit (18, 34, (area.getHeight() - notesHeight - gapTotal) / 10);

    auto toggleRow = area.removeFromTop (rowHeight);
    flatsButton.setBounds (toggleRow.removeFromLeft (toggleRow.getWidth() / 2).reduced (1, 1));
    sharpsButton.setBounds (toggleRow.reduced (1, 1));
    area.removeFromTop (6);

    const int keyWidth = area.getWidth() / 3;
    for (int row = 0; row < 4; ++row)
    {
        auto r = area.removeFromTop (rowHeight);
        for (int col = 0; col < 3; ++col)
            keyButtons[(size_t) (row * 3 + col)].setBounds ((col == 2 ? r : r.removeFromLeft (keyWidth)).reduced (2, 2));
    }
    area.removeFromTop (8);

    const int scaleWidth = area.getWidth() / 2;
    for (int row = 0; row < 5; ++row)
    {
        auto r = area.removeFromTop (rowHeight);
        scaleButtons[(size_t) scaleOrder[(size_t) (row * 2)]].setBounds (r.removeFromLeft (scaleWidth).reduced (2, 2));
        scaleButtons[(size_t) scaleOrder[(size_t) (row * 2 + 1)]].setBounds (r.reduced (2, 2));
    }

    notesLabel.setBounds (area.removeFromTop (notesHeight));
}

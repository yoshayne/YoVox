#include "PitchOrb.h"
#include "YoVoxLookAndFeel.h"

namespace
{
    juce::String noteWithOctave (int midi, bool flats)
    {
        return Params::noteName (midi, flats) + juce::String (midi / 12 - 1);
    }

    // Letters along a circle. Text on the lower half reads left to right
    // when letterAngle is negative (angles run clockwise from 12 o'clock).
    void drawTextOnArc (juce::Graphics& g, const juce::String& text, juce::Point<float> centre, float radius,
                        float centreAngle, float letterAngle)
    {
        const bool lowerHalf = std::cos (centreAngle) < 0.0f;
        const int n = text.length();
        float angle = centreAngle - letterAngle * (float) (n - 1) * 0.5f;
        for (int i = 0; i < n; ++i, angle += letterAngle)
        {
            juce::Graphics::ScopedSaveState save (g);
            const auto p = centre.getPointOnCircumference (radius, angle);
            g.addTransform (juce::AffineTransform::rotation (lowerHalf ? angle - juce::MathConstants<float>::pi : angle, p.x, p.y));
            g.drawText (juce::String::charToString (text[i]), juce::Rectangle<float> (14.0f, 14.0f).withCentre (p),
                        juce::Justification::centred, false);
        }
    }
}

PitchOrb::PitchOrb (YoVoxAudioProcessor& p) : processor (p)
{
    setComponentID ("pitchOrb");
    setTooltip ("The note you are singing, how far off it is (cents) and the note YoVox is tuning it to. "
                "The ring marks -50 to +50 cents. Live from the pitch engine.");
    startTimerHz (30);
    timerCallback();
}

PitchOrb::~PitchOrb()
{
    stopTimer();
    processor.getOrbAnalyzerFifo().setEnabled (false);
}

namespace
{
    constexpr float lowestHz = 80.0f, highestHz = 12000.0f;
}

float PitchOrb::bandCentreHz (int band)
{
    const float t = ((float) band + 0.5f) / (float) numBands;
    return lowestHz * std::pow (highestHz / lowestHz, t);
}

int PitchOrb::bandForFrequency (float hz)
{
    const float t = std::log (juce::jlimit (lowestHz, highestHz, hz) / lowestHz) / std::log (highestHz / lowestHz);
    return juce::jlimit (0, numBands - 1, (int) (t * (float) numBands));
}

void PitchOrb::visibilityChanged()
{
    if (! isShowing())
        processor.getOrbAnalyzerFifo().setEnabled (false);
}

void PitchOrb::updateSpectrum (bool force)
{
    auto& fifo = processor.getOrbAnalyzerFifo();
    const bool wanted = force || isShowing();
    fifo.setEnabled (wanted);
    if (! wanted)
    {
        bandLevels.fill (0.0f);
        return;
    }

    analyzer.update (fifo);

    // Each bar: the loudest point of its band (sampled across the band),
    // -72 dB -> empty, -12 dB -> full; quick to rise, slower to fall.
    const double sr = processor.getCurrentSampleRate();
    for (int b = 0; b < numBands; ++b)
    {
        const float lo = lowestHz * std::pow (highestHz / lowestHz, (float) b / (float) numBands);
        const float hi = lowestHz * std::pow (highestHz / lowestHz, (float) (b + 1) / (float) numBands);
        float db = -100.0f;
        for (int k = 0; k <= 4; ++k)
            db = juce::jmax (db, analyzer.getLevelDb (lo + (hi - lo) * (float) k / 4.0f, sr));

        const float target = juce::jlimit (0.0f, 1.0f, (db + 72.0f) / 60.0f);
        auto& level = bandLevels[(size_t) b];
        level = target > level ? 0.4f * level + 0.6f * target : 0.82f * level + 0.18f * target;
        if (level < 0.002f)
            level = 0.0f;
    }
}

void PitchOrb::timerCallback()
{
    const auto snapshot = processor.getPitchSnapshot();
    const auto correction = processor.getPitchCorrectorSnapshot();
    const auto& state = processor.apvts.state;
    const bool flats = Params::prefersFlats (state);
    const float ref = processor.apvts.getRawParameterValue (Params::refTuning)->load();

    const bool newOn = processor.apvts.getRawParameterValue (Params::moduleOnParamId (Params::ModuleSlot::Pitch))->load() > 0.5f;
    const bool newVoiced = snapshot.voiced && snapshot.f0Hz > 0.0f;

    juce::String newNote ("--"), newCents, newTarget;
    float newCentsValue = 0.0f;

    if (newVoiced)
    {
        const float midi = 69.0f + 12.0f * std::log2 (snapshot.f0Hz / juce::jmax (1.0f, ref));
        const int nearest = juce::roundToInt (midi);
        newCentsValue = (midi - (float) nearest) * 100.0f;
        newNote = noteWithOctave (nearest, flats);
        newCents = (newCentsValue >= 0.0f ? "+" : "") + juce::String (juce::roundToInt (newCentsValue)) + " ct";

        if (newOn && correction.targetF0Hz > 0.0f)
        {
            const int target = juce::roundToInt (69.0f + 12.0f * std::log2 (correction.targetF0Hz / juce::jmax (1.0f, ref)));
            newTarget = juce::String::fromUTF8 ("\xe2\x86\x92 ") + noteWithOctave (target, flats);
        }
    }

    const int scaleIndex = juce::jlimit (0, Params::scaleChoices.size() - 1,
                                         juce::roundToInt (processor.apvts.getRawParameterValue (Params::scale)->load()));
    const int keyIndex = juce::jlimit (0, 11, juce::roundToInt (processor.apvts.getRawParameterValue (Params::key)->load()));
    const bool keyless = scaleIndex == (int) Params::Scale::Chromatic || scaleIndex == (int) Params::Scale::Custom;
    const auto newScale = (keyless ? Params::scaleChoices[scaleIndex]
                                   : Params::noteName (keyIndex, flats) + " " + Params::scaleChoices[scaleIndex]).toUpperCase();

    // Input level glow (engine-published peak), with a gentle fall.
    const float level = juce::jlimit (0.0f, 1.0f, (processor.getInputPeakDb() + 48.0f) / 48.0f);
    const float newGlow = level > glow ? level : glow * 0.88f + level * 0.12f;

    const auto previousBands = bandLevels;
    updateSpectrum();
    bool spectrumMoved = false;
    for (int b = 0; b < numBands; ++b)
        spectrumMoved = spectrumMoved || std::abs (previousBands[(size_t) b] - bandLevels[(size_t) b]) > 0.004f;

    const bool changed = spectrumMoved || newNote != noteText || newCents != centsText || newTarget != targetText || newScale != scaleText
                      || newVoiced != voiced || newOn != pitchOn || std::abs (newGlow - glow) > 0.01f
                      || std::abs (newCentsValue - cents) > 0.5f;

    noteText = newNote;
    centsText = newCents;
    targetText = newTarget;
    scaleText = newScale;
    voiced = newVoiced;
    pitchOn = newOn;
    glow = newGlow;
    cents = newCentsValue;

    if (changed)
        repaint();
}

void PitchOrb::paint (juce::Graphics& g)
{
    const auto& p = YoVoxTheme::palette();
    const auto bounds = getLocalBounds().toFloat();
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float outer = size * 0.5f - 2.0f;
    const float bezelWidth = size * 0.075f;
    const float glassR = outer - bezelWidth;
    const auto gold = p.accent;

    // Bezel: a machined ring.
    {
        const auto ring = juce::Rectangle<float> (outer * 2.0f, outer * 2.0f).withCentre (centre);
        g.setColour (juce::Colours::black.withAlpha (p.light ? 0.25f : 0.6f));
        g.fillEllipse (ring.translated (0.0f, 3.0f));
        juce::ColourGradient metal (p.light ? juce::Colour (0xfffafbfc) : juce::Colour (0xff5d616a), ring.getX(), ring.getY(),
                                    p.light ? juce::Colour (0xff8e949c) : juce::Colour (0xff141518), ring.getRight(), ring.getBottom(), false);
        g.setGradientFill (metal);
        g.fillEllipse (ring);
        for (int i = 0; i < 90; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 90.0f;
            g.setColour (juce::Colours::black.withAlpha (p.light ? 0.10f : 0.25f));
            g.drawLine ({ centre.getPointOnCircumference (outer - 1.0f, a), centre.getPointOnCircumference (outer - bezelWidth * 0.45f, a) }, 0.8f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawEllipse (ring, 1.0f);
    }

    // Glass sphere.
    const auto glass = juce::Rectangle<float> (glassR * 2.0f, glassR * 2.0f).withCentre (centre);
    {
        juce::ColourGradient sphere (p.screen.brighter (0.35f), centre.x - glassR * 0.3f, centre.y - glassR * 0.45f,
                                     p.screen.darker (0.4f), centre.x + glassR, centre.y + glassR, true);
        g.setGradientFill (sphere);
        g.fillEllipse (glass);

        // A glowing core that pulses with the voice (engine input level).
        if (pitchOn && glow > 0.02f)
        {
            const float coreR = glassR * (0.42f + 0.16f * glow);
            juce::ColourGradient core (gold.withAlpha (0.30f * glow), centre.x, centre.y,
                                       gold.withAlpha (0.0f), centre.x + coreR, centre.y, true);
            core.addColour (0.55, gold.withAlpha (0.16f * glow));
            g.setGradientFill (core);
            g.fillEllipse (juce::Rectangle<float> (coreR * 2.0f, coreR * 2.0f).withCentre (centre));

            juce::ColourGradient rim (gold.withAlpha (0.0f), centre.x, centre.y, gold.withAlpha (0.0f), centre.x + glassR, centre.y, true);
            rim.addColour (0.80, gold.withAlpha (0.0f));
            rim.addColour (0.93, gold.withAlpha (0.20f * glow));
            g.setGradientFill (rim);
            g.fillEllipse (glass);
        }

        if (pitchOn)
            drawSpectrum (g, centre, glassR, voiced ? gold : p.screenText);

        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawEllipse (glass, 1.5f);
    }

    // Cents ring: -50..+50 across the top of the glass.
    const float tickR = glassR - 8.0f;
    const float span = juce::MathConstants<float>::pi / 3.0f;   // +-60 degrees
    for (int c = -50; c <= 50; c += 10)
    {
        const float a = span * (float) c / 50.0f;
        const float len = c == 0 ? 12.0f : (c % 50 == 0 ? 9.0f : 6.0f);
        g.setColour (c == 0 ? gold : p.screenTextDim);
        g.drawLine ({ centre.getPointOnCircumference (tickR, a), centre.getPointOnCircumference (tickR - len, a) }, c == 0 ? 2.0f : 1.2f);
    }

    if (voiced && pitchOn)
    {
        const float a = span * juce::jlimit (-50.0f, 50.0f, cents) / 50.0f;
        const auto tip = centre.getPointOnCircumference (tickR - 2.0f, a);
        const bool inTune = std::abs (cents) < 5.0f;
        const auto marker = inTune ? p.good.brighter (0.3f) : p.screenText;
        g.setColour (marker.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (tip));
        g.setColour (marker);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (tip));
    }

    // Arc caption along the bottom of the glass.
    g.setColour (p.screenTextDim);
    g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
    drawTextOnArc (g, "PITCH ENGINE", centre, glassR - 12.0f, juce::MathConstants<float>::pi, -0.075f);

    // Centre text.
    auto text = glass.reduced (glassR * 0.25f);
    const float noteSize = glassR * 0.42f;
    if (! pitchOn)
    {
        g.setColour (p.screenTextDim);
        g.setFont (juce::Font (juce::FontOptions (noteSize * 0.6f, juce::Font::bold)));
        g.drawText ("OFF", text, juce::Justification::centred);
        return;
    }

    auto noteRow = text.withSizeKeepingCentre (text.getWidth(), noteSize * 1.1f).translated (0.0f, -noteSize * 0.25f);
    g.setColour (voiced ? gold.brighter (0.15f) : p.screenTextDim);
    g.setFont (juce::Font (juce::FontOptions (noteSize, juce::Font::bold)));
    g.drawText (noteText, noteRow, juce::Justification::centred);

    g.setFont (juce::Font (juce::FontOptions (noteSize * 0.32f)));
    g.setColour (p.screenText);
    auto infoRow = juce::Rectangle<float> (text.getX(), noteRow.getBottom(), text.getWidth(), noteSize * 0.4f);
    juce::String info = centsText;
    if (targetText.isNotEmpty())
        info << "   " << targetText;
    g.drawText (voiced ? info : juce::String(), infoRow, juce::Justification::centred);

    g.setFont (juce::Font (juce::FontOptions (noteSize * 0.26f, juce::Font::bold)));
    g.setColour (voiced ? p.good.brighter (0.3f) : p.screenTextDim);
    auto voicingRow = infoRow.translated (0.0f, infoRow.getHeight() + 2.0f).withHeight (noteSize * 0.32f);
    g.drawText (voiced ? "VOICED" : "UNVOICED", voicingRow, juce::Justification::centred);

    g.setColour (p.screenTextDim);
    g.setFont (juce::Font (juce::FontOptions (noteSize * 0.26f, juce::Font::bold)).withExtraKerningFactor (0.08f));
    g.drawText (scaleText, juce::Rectangle<float> (text.getX(), noteRow.getY() - noteSize * 0.45f, text.getWidth(), noteSize * 0.34f),
                juce::Justification::centred);
}

void PitchOrb::drawSpectrum (juce::Graphics& g, juce::Point<float> centre, float glassR, juce::Colour colour)
{
    // 40 bands mirrored: band 0 (lows) at the bottom, the last (highs) at
    // the top, on both the right and the left of the note.
    const float base = glassR * 0.62f;
    const float maxLength = glassR * 0.20f;
    const float step = juce::MathConstants<float>::pi / (float) numBands;
    const float barWidth = juce::jmax (1.5f, base * step * 0.55f);

    for (int b = 0; b < numBands; ++b)
    {
        const float level = bandLevels[(size_t) b];
        const float angle = juce::MathConstants<float>::pi - step * ((float) b + 0.5f);
        const float length = 2.0f + maxLength * level;

        for (float side : { 1.0f, -1.0f })
        {
            const float a = angle * side;
            const auto from = centre.getPointOnCircumference (base, a);
            const auto to = centre.getPointOnCircumference (base + length, a);
            g.setColour (colour.withAlpha (0.10f + 0.25f * level));
            g.drawLine ({ from, to }, barWidth * 2.2f);
            g.setColour (colour.withAlpha (0.30f + 0.65f * level));
            g.drawLine ({ from, to }, barWidth);
        }
    }
}

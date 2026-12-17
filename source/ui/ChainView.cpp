#include "ChainView.h"
#include "ChainStrip.h"
#include "YoVoxLookAndFeel.h"

namespace
{
    using Slot = Params::ModuleSlot;

    juce::String dbText (float db)
    {
        return db <= -99.0f ? juce::String ("-inf dB") : juce::String (db, 1) + " dB";
    }

    // What each card's activity bar shows (empty = no bar for that module).
    juce::String activityName (Slot slot)
    {
        switch (slot)
        {
            case Slot::Cleanup: return "Gate";
            case Slot::Comp:    return "GR";
            case Slot::DeEss:   return "De-ess";
            case Slot::Space:   return "Duck";
            default:            return {};
        }
    }
}

ChainView::ChainView (YoVoxAudioProcessor& p) : processor (p)
{
    setComponentID ("chainView");
    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        auto& b = power[(size_t) i];
        b.setComponentID ("chainPower" + juce::String (i));
        b.setTooltip ("Turn " + Params::moduleDisplayNames[(size_t) i] + " on or off.");
        powerAttachments[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            processor.apvts, Params::moduleOnParamIds[(size_t) i], b);
        b.onStateChange = [this] { repaint(); };
        addAndMakeVisible (b);
    }
    startTimerHz (15);
}

ChainView::~ChainView()
{
    stopTimer();
}

bool ChainView::isOn (Slot slot) const
{
    return processor.apvts.getRawParameterValue (Params::moduleOnParamId (slot))->load() > 0.5f;
}

void ChainView::setSummary (Slot slot, const juce::String& text)
{
    if (summaries[(size_t) slot] != text)
    {
        summaries[(size_t) slot] = text;
        repaint (cards[(size_t) slot]);
    }
}

void ChainView::timerCallback()
{
    if (! isShowing())
        return;

    std::array<float, Params::numModuleSlots> next {};
    next[(size_t) Slot::Cleanup] = processor.getGateReductionDb();
    next[(size_t) Slot::Comp]    = processor.getCompGainReductionDb();
    next[(size_t) Slot::DeEss]   = processor.getDeEssReductionDb();
    next[(size_t) Slot::Space]   = juce::jmax (processor.getReverbDuckDb(), processor.getDelayDuckDb());

    bool changed = false;
    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        const float v = isOn ((Slot) i) ? std::abs (next[(size_t) i]) : 0.0f;
        if (std::abs (v - activityDb[(size_t) i]) > 0.05f)
            changed = true;
        activityDb[(size_t) i] = v;
    }

    const float in = processor.getInputPeakDb(), out = processor.getOutputPeakDb(), lim = processor.getLimiterReductionDb();
    if (std::abs (in - inputPeakDb) > 0.2f || std::abs (out - outputPeakDb) > 0.2f || std::abs (lim - limiterDb) > 0.05f)
        changed = true;
    inputPeakDb = in;
    outputPeakDb = out;
    limiterDb = lim;

    if (changed)
        repaint();
}

void ChainView::resized()
{
    // Input, nine modules, Output in one row, with arrows between them.
    auto area = getLocalBounds().reduced (20, 0);
    constexpr int capWidth = 96, arrow = 20;
    const int moduleWidth = (area.getWidth() - 2 * capWidth - (Params::numModuleSlots + 1) * arrow) / Params::numModuleSlots;
    const int top = 150, height = 250;

    int x = area.getX();
    inputCard = { x, top, capWidth, height };
    x += capWidth + arrow;
    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        cards[(size_t) i] = { x, top, moduleWidth, height };
        power[(size_t) i].setBounds (x + 8, top + 8, 24, 24);
        x += moduleWidth + arrow;
    }
    outputCard = { x, top, area.getRight() - x, height };
}

void ChainView::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < Params::numModuleSlots; ++i)
        if (cards[(size_t) i].contains (e.getPosition()))
            openModule ((Slot) i);
}

void ChainView::mouseMove (const juce::MouseEvent& e)
{
    int now = -1;
    for (int i = 0; i < Params::numModuleSlots; ++i)
        if (cards[(size_t) i].contains (e.getPosition()))
            now = i;
    if (now != hovered)
    {
        hovered = now;
        setMouseCursor (now >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void ChainView::mouseExit (const juce::MouseEvent&)
{
    if (hovered >= 0)
    {
        hovered = -1;
        repaint();
    }
}

void ChainView::paint (juce::Graphics& g)
{
    const auto& p = YoVoxTheme::palette();

    // Intro line.
    g.setColour (p.textDim);
    g.setFont (juce::Font (juce::FontOptions (14.0f)));
    g.drawText ("Your voice runs left to right through every module. Click a module to open it in Studio; "
                "the power buttons turn modules on or off.",
                getLocalBounds().reduced (24, 0).withTop (40).withHeight (22), juce::Justification::centredLeft);

    // Group captions over the cards (the same groups as the Studio tabs).
    g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)).withExtraKerningFactor (0.18f));
    for (const auto& group : ChainStrip::groups())
    {
        const auto first = cards[(size_t) group.first];
        const auto last = cards[(size_t) ((int) group.first + group.count - 1)];
        const auto span = juce::Rectangle<int>::leftTopRightBottom (first.getX(), first.getY() - 30, last.getRight(), first.getY() - 10).toFloat();
        g.setColour (p.accent.withAlpha (0.7f));
        g.fillRoundedRectangle (span.withY (span.getBottom() - 3.0f).withHeight (2.0f), 1.0f);
        g.setColour (p.textDim);
        g.drawText (group.name, span.withTrimmedBottom (4.0f), juce::Justification::centred);
    }

    auto drawCard = [&] (juce::Rectangle<int> r, bool lit, bool hover)
    {
        auto b = r.toFloat();
        g.setColour (juce::Colours::black.withAlpha (p.light ? 0.18f : 0.5f));
        g.fillRoundedRectangle (b.translated (0.0f, 3.0f), 8.0f);
        const auto face = hover ? p.button.brighter (0.06f) : p.button;
        juce::ColourGradient fill (face.brighter (0.05f), 0.0f, b.getY(), face.darker (p.light ? 0.10f : 0.2f), 0.0f, b.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (lit ? p.accent : juce::Colours::black.withAlpha (p.light ? 0.25f : 0.6f));
        g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, lit ? 1.5f : 1.0f);
    };

    auto arrowAfter = [&] (juce::Rectangle<int> r)
    {
        const float y = (float) r.getCentreY();
        const float x = (float) r.getRight() + 5.0f;
        juce::Path a;
        a.startNewSubPath (x, y - 6.0f);
        a.lineTo (x + 9.0f, y);
        a.lineTo (x, y + 6.0f);
        g.setColour (p.textFaint);
        g.strokePath (a, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    // Input cap.
    drawCard (inputCard, false, false);
    {
        auto r = inputCard.reduced (8);
        g.setColour (p.text);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText ("Input", r.removeFromTop (28), juce::Justification::centred);
        g.setColour (p.textDim);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawFittedText ("Trim " + juce::String (processor.apvts.getRawParameterValue (Params::inTrim)->load(), 1) + " dB\n"
                          + "Peak " + dbText (inputPeakDb), r.removeFromTop (44), juce::Justification::centred, 2);
    }
    arrowAfter (inputCard);

    for (int i = 0; i < Params::numModuleSlots; ++i)
    {
        const auto slot = (Slot) i;
        const auto r = cards[(size_t) i];
        const bool on = isOn (slot);
        drawCard (r, on && hovered == i, hovered == i);
        arrowAfter (r);

        auto body = r.reduced (10);
        body.removeFromTop (30);   // power button row
        g.setColour (on ? p.text : p.textFaint);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawFittedText (Params::moduleDisplayNames[(size_t) i], body.removeFromTop (24), juce::Justification::centredLeft, 1, 0.8f);

        g.setColour (on ? p.textDim : p.textFaint);
        g.setFont (juce::Font (juce::FontOptions (12.5f)));
        const auto summaryText = on ? summaries[(size_t) i].replace (juce::String::fromUTF8 (" \xc2\xb7 "), "\n") : juce::String ("Off");
        g.drawFittedText (summaryText, body.removeFromTop (84), juce::Justification::topLeft, 5, 0.85f);

        // Live activity bar (0..12 dB).
        const auto name = activityName (slot);
        if (name.isNotEmpty())
        {
            auto meter = body.removeFromBottom (40);
            g.setColour (p.textFaint);
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            const float db = activityDb[(size_t) i];
            g.drawText (name + (db > 0.05f ? "  -" + juce::String (db, 1) + " dB" : juce::String()), meter.removeFromTop (16), juce::Justification::centredLeft);
            const auto well = meter.removeFromTop (10).toFloat();
            YoVoxLookAndFeel::drawWell (g, well, 3.0f);
            const float t = juce::jlimit (0.0f, 1.0f, db / 12.0f);
            if (t > 0.0f)
            {
                g.setColour (p.accent);
                g.fillRoundedRectangle (well.reduced (1.5f).withWidth ((well.getWidth() - 3.0f) * t), 2.0f);
            }
        }

        if (hovered == i)
        {
            g.setColour (p.accentText);
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            g.drawText ("Open in Studio", r.reduced (10).removeFromBottom (14), juce::Justification::centredRight);
        }
    }

    // Output cap.
    drawCard (outputCard, false, false);
    {
        auto r = outputCard.reduced (8);
        g.setColour (p.text);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText ("Output", r.removeFromTop (28), juce::Justification::centred);
        g.setColour (p.textDim);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        auto value = [this] (const juce::String& id) { return processor.apvts.getRawParameterValue (id)->load(); };
        juce::String text;
        text << "Mix " << juce::roundToInt (value (Params::mix)) << " %\n"
             << "Gain " << juce::String (value (Params::outGain), 1) << " dB\n"
             << "Limiter " << (value (Params::limiterOn) > 0.5f ? (limiterDb > 0.05f ? "-" + juce::String (limiterDb, 1) + " dB" : juce::String ("on")) : juce::String ("off")) << "\n"
             << "Peak " << dbText (outputPeakDb);
        g.drawFittedText (text, r.removeFromTop (90), juce::Justification::centred, 4);
    }

    // The fixed order note.
    g.setColour (p.textFaint);
    g.setFont (juce::Font (juce::FontOptions (12.5f)));
    g.drawText ("The order is fixed in this version. Global Mix blends the finished voice with the time-aligned dry input; "
                "the safety limiter comes last.",
                getLocalBounds().reduced (24, 0).withTop (cards[0].getBottom() + 30).withHeight (20), juce::Justification::centredLeft);
}

#include "EqGraph.h"
#include "YoVoxLookAndFeel.h"

#include <cmath>

#include "MeterComponents.h"

namespace
{
    constexpr float nodeRadius = 9.0f;
    constexpr float leftMargin = 34.0f;   // room for the dB labels
    constexpr float bottomMargin = 18.0f; // room for the frequency labels

    bool sameSettings (const ToneEQ::Settings& a, const ToneEQ::Settings& b)
    {
        auto eq = [] (float x, float y) { return juce::exactlyEqual (x, y); };

        if (a.toneOn != b.toneOn || a.hpOn != b.hpOn || a.lpOn != b.lpOn
            || a.hpSlope != b.hpSlope || a.lpSlope != b.lpSlope
            || ! eq (a.hpFreqHz, b.hpFreqHz) || ! eq (a.lpFreqHz, b.lpFreqHz))
            return false;

        for (size_t i = 0; i < a.bands.size(); ++i)
        {
            const auto& x = a.bands[i];
            const auto& y = b.bands[i];
            if (x.on != y.on || x.type != y.type || ! eq (x.freqHz, y.freqHz)
                || ! eq (x.gainDb, y.gainDb) || ! eq (x.q, y.q) || x.dynamic != y.dynamic)
                return false;
        }

        return true;
    }

    juce::String frequencyLabel (float hz)
    {
        return hz >= 1000.0f ? juce::String (juce::roundToInt (hz / 1000.0f)) + "k" : juce::String ((int) hz);
    }
}

EqGraph::EqGraph (YoVoxAudioProcessor& p, bool isInteractive)
    : processor (p), interactive (isInteractive)
{
    setOpaque (false);
    setInterceptsMouseClicks (interactive, false);
    settings = processor.readToneSettings();
    shownSettings = processor.readEffectiveToneSettings();
    startTimerHz (30);
}

EqGraph::~EqGraph()
{
    if (interactive)
        processor.getEqAnalyzerFifo().setEnabled (false);
}

void EqGraph::setSelectedBand (int band)
{
    if (selectedBand == band)
        return;
    selectedBand = band;
    repaint();
}

juce::Rectangle<float> EqGraph::plotArea() const
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);

    if (interactive)
    {
        r.removeFromLeft (leftMargin);
        r.removeFromBottom (bottomMargin);
    }

    return r;
}

float EqGraph::frequencyToX (float hz) const noexcept
{
    const auto r = plotArea();
    return r.getX() + r.getWidth() * std::log (juce::jlimit (minHz, maxHz, hz) / minHz) / std::log (maxHz / minHz);
}

float EqGraph::xToFrequency (float x) const noexcept
{
    const auto r = plotArea();
    const float t = juce::jlimit (0.0f, 1.0f, (x - r.getX()) / juce::jmax (1.0f, r.getWidth()));
    return minHz * std::pow (maxHz / minHz, t);
}

float EqGraph::gainToY (float db) const noexcept
{
    const auto r = plotArea();
    return r.getCentreY() - (db / rangeInUse) * r.getHeight() * 0.5f;
}

float EqGraph::yToGain (float y) const noexcept
{
    const auto r = plotArea();
    return (r.getCentreY() - y) / juce::jmax (1.0f, r.getHeight() * 0.5f) * rangeInUse;
}

juce::Point<float> EqGraph::getBandNodePosition (int band) const
{
    // M12b: the node sits where the engine has the band (knobs follow the
    // macros); drawUserMark shows the user's own gain when they differ.
    const auto& b = shownSettings.bands[(size_t) band];
    return { frequencyToX (b.freqHz), gainToY (juce::jlimit (-rangeInUse, rangeInUse, b.gainDb)) };
}

float EqGraph::displayRangeDb() const
{
    if (! interactive)
        return Params::eqGainRangeDb;

    const int r = (int) processor.apvts.state.getProperty (Params::eqDisplayRangeProperty, 18);
    return (float) (r == 12 || r == 24 ? r : 18);
}

bool EqGraph::analyzerWanted() const
{
    return interactive && (bool) processor.apvts.state.getProperty (Params::eqAnalyzerOnProperty, true);
}

void EqGraph::updateAnalyzerFeed()
{
    if (! interactive)
        return;

    const bool wanted = analyzerWanted() && isShowing();
    auto& fifo = processor.getEqAnalyzerFifo();

    if (wanted != fifo.isEnabled())
    {
        fifo.setEnabled (wanted);
        if (! wanted)
            analyzer.clear();
    }

    processor.setEqAnalyzerPostEq ((int) processor.apvts.state.getProperty (Params::eqAnalyzerSourceProperty, 1) != 0);
}

void EqGraph::visibilityChanged()
{
    updateAnalyzerFeed();
}

void EqGraph::resized()
{
    rebuildCurve();
}

void EqGraph::timerCallback()
{
    bool changed = false;

    const float range = displayRangeDb();
    if (! juce::exactlyEqual (range, rangeInUse))
    {
        rangeInUse = range;
        changed = true;
    }

    const auto latest = processor.readToneSettings();
    const auto latestShown = processor.readEffectiveToneSettings();
    if (! sameSettings (latest, settings) || ! sameSettings (latestShown, shownSettings))
    {
        settings = latest;
        shownSettings = latestShown;
        changed = true;
    }

    if (updateDynamicGains())
        changed = true;

    if (changed)
        rebuildCurve();

    updateAnalyzerFeed();

    if (analyzerWanted() && isShowing() && analyzer.update (processor.getEqAnalyzerFifo()))
    {
        const auto r = plotArea();
        const double sr = processor.getCurrentSampleRate();
        analyzerPath.clear();
        analyzerPath.startNewSubPath (r.getX(), r.getBottom());

        for (float x = r.getX(); x <= r.getRight(); x += 2.0f)
        {
            // Analyzer scale: 0 dBFS at the top, -90 dB at the bottom.
            const float db = analyzer.getLevelDb (xToFrequency (x), sr);
            const float y = juce::jmap (juce::jlimit (-90.0f, 0.0f, db), -90.0f, 0.0f, r.getBottom(), r.getY());
            analyzerPath.lineTo (x, y);
        }

        analyzerPath.lineTo (r.getRight(), r.getBottom());
        analyzerPath.closeSubPath();
        changed = true;
    }

    if (changed)
        repaint();
}

bool EqGraph::updateDynamicGains()
{
    // The engine's live change for each dynamic band (CLAUDE.md ground
    // rule 6: display values come from the engine).
    bool changed = false;

    for (int b = 0; b < Params::numEqBands; ++b)
    {
        const auto& band = settings.bands[(size_t) b];
        float live = (settings.toneOn && band.on && band.dynamic) ? processor.getEqDynamicGainDb (b) : 0.0f;
        if (std::abs (live) < 0.01f)
            live = 0.0f; // back at the set gain

        if (std::abs (live - shownDynamicDb[(size_t) b]) > 0.02f || (juce::exactlyEqual (live, 0.0f) != juce::exactlyEqual (shownDynamicDb[(size_t) b], 0.0f)))
        {
            shownDynamicDb[(size_t) b] = live;
            changed = true;
        }
    }

    return changed;
}

juce::Path EqGraph::buildCurve (const ToneEQ::Settings& s) const
{
    const auto r = plotArea();
    const double sr = processor.getCurrentSampleRate();
    juce::Path path;

    bool first = true;
    for (float x = r.getX(); x <= r.getRight() + 0.5f; x += 1.5f)
    {
        const double db = ToneEQ::responseDb (s, xToFrequency (x), sr);
        const float y = juce::jlimit (r.getY(), r.getBottom(), gainToY ((float) db));

        if (first)
            path.startNewSubPath (x, y);
        else
            path.lineTo (x, y);
        first = false;
    }

    return path;
}

void EqGraph::rebuildCurve()
{
    curvePath = buildCurve (shownSettings);

    // The live curve: the same response with each dynamic band's current
    // change added, drawn only while a dynamic band is actually moving.
    bool anyMoving = false;
    auto live = shownSettings;
    for (int b = 0; b < Params::numEqBands; ++b)
    {
        if (juce::exactlyEqual (shownDynamicDb[(size_t) b], 0.0f))
            continue;
        anyMoving = true;
        auto& band = live.bands[(size_t) b];
        band.gainDb = juce::jlimit (-Params::eqDynTotalGainLimitDb, Params::eqDynTotalGainLimitDb, band.gainDb + shownDynamicDb[(size_t) b]);
    }

    if (anyMoving)
        liveCurvePath = buildCurve (live);
    else
        liveCurvePath.clear();
}

void EqGraph::paint (juce::Graphics& g)
{
    const auto r = plotArea();

    YoVoxLookAndFeel::drawScreen (g, getLocalBounds().toFloat(), 6.0f);

    // Grid.
    g.setFont (juce::Font (juce::FontOptions (12.0f)));

    for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = frequencyToX (hz);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());

        if (interactive)
        {
            g.setColour (YoVoxColours::screenTextDim);
            g.drawText (frequencyLabel (hz), juce::Rectangle<float> (x - 20.0f, r.getBottom() + 2.0f, 40.0f, bottomMargin - 2.0f),
                        juce::Justification::centred);
        }
    }

    const float step = rangeInUse / 2.0f;
    for (float db = -rangeInUse; db <= rangeInUse + 0.01f; db += step)
    {
        const float y = gainToY (db);
        g.setColour (juce::Colours::white.withAlpha (juce::exactlyEqual (db, 0.0f) ? 0.2f : 0.07f));
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());

        if (interactive)
        {
            g.setColour (YoVoxColours::screenTextDim);
            g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db),
                        juce::Rectangle<float> (2.0f, y - 8.0f, leftMargin - 6.0f, 16.0f), juce::Justification::centredRight);
        }
    }

    // The selected band's zone (SPEC_UI.md 2.1, hard borders): the node
    // can only move inside this shaded area.
    if (interactive && selectedBand >= 0 && settings.bands[(size_t) selectedBand].on)
    {
        const auto& zone = Params::eqBandZones[(size_t) selectedBand];
        const float x1 = frequencyToX (zone.minHz), x2 = frequencyToX (zone.maxHz);
        g.setColour (YoVoxColours::gold.withAlpha (dragTarget == DragTarget::band ? 0.10f : 0.05f));
        g.fillRect (juce::Rectangle<float> (x1, r.getY(), x2 - x1, r.getHeight()));
        g.setColour (YoVoxColours::gold.withAlpha (0.35f));
        g.drawVerticalLine ((int) x1, r.getY(), r.getBottom());
        g.drawVerticalLine ((int) x2, r.getY(), r.getBottom());
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.drawText (Params::eqBandZoneNames[selectedBand] + " zone",
                    juce::Rectangle<float> (x1 + 4.0f, r.getY() + 2.0f, juce::jmax (60.0f, x2 - x1 - 8.0f), 14.0f),
                    juce::Justification::centredLeft);
    }

    if (analyzerWanted() && ! analyzerPath.isEmpty())
    {
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.fillPath (analyzerPath);
    }

    // Curve (dimmed while the Tone module is bypassed).
    const auto curveColour = settings.toneOn ? YoVoxColours::gold : juce::Colours::white.withAlpha (0.3f);
    g.setColour (curveColour.withAlpha (0.15f));
    juce::Path fill (curvePath);
    fill.lineTo (r.getRight(), gainToY (0.0f));
    fill.lineTo (r.getX(), gainToY (0.0f));
    fill.closeSubPath();
    g.fillPath (fill);
    g.setColour (liveCurvePath.isEmpty() ? curveColour : curveColour.withAlpha (0.55f));
    g.strokePath (curvePath, juce::PathStrokeType (interactive ? 2.0f : 1.5f));

    // M10: the live curve of the dynamic bands, brighter, over the set curve.
    if (! liveCurvePath.isEmpty())
    {
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        g.strokePath (liveCurvePath, juce::PathStrokeType (interactive ? 1.6f : 1.2f));
    }

    if (! interactive)
        return;

    // HP / LP nodes (only while switched on).
    auto drawPassNode = [&] (bool on, float hz, const juce::String& text)
    {
        if (! on)
            return;
        const juce::Point<float> c { frequencyToX (hz), gainToY (0.0f) };
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawRoundedRectangle (juce::Rectangle<float> (18.0f, 14.0f).withCentre (c), 3.0f, 1.5f);
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.drawText (text, juce::Rectangle<float> (18.0f, 14.0f).withCentre (c), juce::Justification::centred);
    };
    drawPassNode (settings.hpOn, settings.hpFreqHz, "HP");
    drawPassNode (settings.lpOn, settings.lpFreqHz, "LP");

    // Band nodes, numbered 1..5; switched-off bands have no node.
    for (int b = 0; b < Params::numEqBands; ++b)
    {
        if (! settings.bands[(size_t) b].on)
            continue;

        const auto c = getBandNodePosition (b);
        const bool selected = b == selectedBand;

        // A dynamic band: a ring marks it, and a line runs from the set gain
        // to where the engine has the gain right now.
        if (settings.bands[(size_t) b].dynamic)
        {
            const float liveDb = juce::jlimit (-rangeInUse, rangeInUse, shownSettings.bands[(size_t) b].gainDb + shownDynamicDb[(size_t) b]);
            const juce::Point<float> liveNode { c.x, gainToY (liveDb) };
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            if (! juce::exactlyEqual (shownDynamicDb[(size_t) b], 0.0f))
            {
                g.drawLine ({ c, liveNode }, 2.0f);
                g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (liveNode));
            }
            g.drawEllipse (juce::Rectangle<float> (nodeRadius * 2.0f + 6.0f, nodeRadius * 2.0f + 6.0f).withCentre (c), 1.0f);
        }

        // M12b: a macro is moving this band; a gold mark keeps the user's
        // own gain visible, joined to the node.
        const float userDb = settings.bands[(size_t) b].gainDb;
        if (std::abs (shownSettings.bands[(size_t) b].gainDb - userDb) > 0.01f)
        {
            const juce::Point<float> userPoint { c.x, gainToY (juce::jlimit (-rangeInUse, rangeInUse, userDb)) };
            const juce::Colour mark (0xffe8b04a);
            g.setColour (mark.withAlpha (0.7f));
            g.drawLine ({ userPoint, c }, 1.2f);
            juce::Path diamond;
            diamond.addRectangle (-4.0f, -4.0f, 8.0f, 8.0f);
            diamond.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi * 0.25f).translated (userPoint));
            g.setColour (mark);
            g.fillPath (diamond);
        }

        const auto circle = juce::Rectangle<float> (nodeRadius * 2.0f, nodeRadius * 2.0f).withCentre (c);

        g.setColour (selected ? YoVoxColours::gold : YoVoxColours::panel.brighter (0.3f));
        g.fillEllipse (circle);
        g.setColour (selected ? juce::Colours::black : YoVoxColours::gold);
        g.drawEllipse (circle, 1.5f);
        g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
        g.drawText (juce::String (b + 1), circle, juce::Justification::centred);
    }
}

void EqGraph::beginGesture (const juce::String& id)
{
    if (auto* p = processor.apvts.getParameter (id))
        p->beginChangeGesture();
}

void EqGraph::setParameter (const juce::String& id, float plainValue)
{
    if (auto* p = processor.apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

void EqGraph::endGesture (const juce::String& id)
{
    if (auto* p = processor.apvts.getParameter (id))
        p->endChangeGesture();
}

void EqGraph::mouseDown (const juce::MouseEvent& e)
{
    dragTarget = DragTarget::none;
    dragBand = -1;
    const auto pos = e.position;

    // Bands first (they sit on top), then the HP/LP nodes.
    for (int b = Params::numEqBands - 1; b >= 0; --b)
    {
        if (settings.bands[(size_t) b].on && getBandNodePosition (b).getDistanceFrom (pos) <= nodeRadius + 3.0f)
        {
            dragTarget = DragTarget::band;
            dragBand = b;
            dragGainOffsetDb = shownSettings.bands[(size_t) b].gainDb - settings.bands[(size_t) b].gainDb;
            setSelectedBand (b);
            if (onBandSelected) onBandSelected (b);
            beginGesture (Params::eqBandParamId (b, "Freq"));
            beginGesture (Params::eqBandParamId (b, "Gain"));
            return;
        }
    }

    auto near = [&] (bool on, float hz) { return on && juce::Point<float> (frequencyToX (hz), gainToY (0.0f)).getDistanceFrom (pos) <= 12.0f; };

    if (near (settings.hpOn, settings.hpFreqHz))
    {
        dragTarget = DragTarget::highPass;
        beginGesture (Params::eqHpFreq);
    }
    else if (near (settings.lpOn, settings.lpFreqHz))
    {
        dragTarget = DragTarget::lowPass;
        beginGesture (Params::eqLpFreq);
    }
}

void EqGraph::mouseDrag (const juce::MouseEvent& e)
{
    const float hz = xToFrequency (e.position.x);

    switch (dragTarget)
    {
        case DragTarget::band:
        {
            // Hard borders: the parameter's own range is the band's zone.
            const auto& zone = Params::eqBandZones[(size_t) dragBand];
            setParameter (Params::eqBandParamId (dragBand, "Freq"), juce::jlimit (zone.minHz, zone.maxHz, hz));
        }
            setParameter (Params::eqBandParamId (dragBand, "Gain"),
                          juce::jlimit (-Params::eqGainRangeDb, Params::eqGainRangeDb, yToGain (e.position.y) - dragGainOffsetDb));
            break;
        case DragTarget::highPass:
            setParameter (Params::eqHpFreq, juce::jlimit (Params::eqHpMinHz, Params::eqHpMaxHz, hz));
            break;
        case DragTarget::lowPass:
            setParameter (Params::eqLpFreq, juce::jlimit (Params::eqLpMinHz, Params::eqLpMaxHz, hz));
            break;
        case DragTarget::none:
            return;
    }

    // Redraw straight away rather than on the next timer tick.
    settings = processor.readToneSettings();
    shownSettings = processor.readEffectiveToneSettings();
    rebuildCurve();
    repaint();
}

void EqGraph::mouseUp (const juce::MouseEvent&)
{
    switch (dragTarget)
    {
        case DragTarget::band:
            endGesture (Params::eqBandParamId (dragBand, "Freq"));
            endGesture (Params::eqBandParamId (dragBand, "Gain"));
            break;
        case DragTarget::highPass: endGesture (Params::eqHpFreq); break;
        case DragTarget::lowPass:  endGesture (Params::eqLpFreq); break;
        case DragTarget::none: break;
    }

    dragTarget = DragTarget::none;
}

void EqGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (int b = 0; b < Params::numEqBands; ++b)
    {
        if (settings.bands[(size_t) b].on && getBandNodePosition (b).getDistanceFrom (e.position) <= nodeRadius + 3.0f)
        {
            const auto id = Params::eqBandParamId (b, "Gain");
            beginGesture (id);
            setParameter (id, 0.0f);
            endGesture (id);
            return;
        }
    }
}

void EqGraph::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (selectedBand < 0 || ! settings.bands[(size_t) selectedBand].on)
        return;

    const auto id = Params::eqBandParamId (selectedBand, "Q");
    const float q = settings.bands[(size_t) selectedBand].q * std::pow (1.15f, wheel.deltaY * 4.0f);
    beginGesture (id);
    setParameter (id, juce::jlimit (Params::eqQMin, Params::eqQMax, q));
    endGesture (id);
}

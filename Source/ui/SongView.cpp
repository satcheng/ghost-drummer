#include "SongView.h"
#include "Theme.h"
#include "core/Kit.h"
#include "i18n/Strings.h"
#include "EditLabel.h"

void SongView::setSong (const SongAnalysis* a, std::shared_ptr<const Performance> p)
{
    analysis = a;
    performance = std::move (p);
    cacheDirty = true;
    repaint();
}

void SongView::setPlayheadBeat (std::optional<double> beat)
{
    if (beat != playheadBeat)
    {
        const auto before = playheadX();
        playheadBeat = beat;
        const auto after = playheadX();
        if (before != after)
        {
            repaintPlayheadAt (before);
            repaintPlayheadAt (after);
        }
    }
}

std::optional<float> SongView::playheadX() const
{
    if (! playheadBeat || performance == nullptr || analysis == nullptr || ! analysis->isValid())
        return std::nullopt;
    const double bar = *playheadBeat / analysis->beatsPerBar - performance->firstBar;
    if (bar < 0.0 || bar > analysis->numBars)
        return std::nullopt;
    return xForBar (bar);
}

void SongView::repaintPlayheadAt (std::optional<float> x)
{
    if (x)
        repaint (juce::roundToInt (*x) - 3, 0, 6, getHeight());
}

void SongView::flash (double fromBar, double toBar)
{
    if (fromBar < 0.0 || analysis == nullptr || ! analysis->isValid())
        return;
    repaint (flashArea().getSmallestIntegerContainer().expanded (4));
    flashFrom = fromBar;
    flashTo = juce::jmax (toBar, fromBar + 0.1);
    flashStart = juce::Time::getMillisecondCounter();
    startTimerHz (30);
}

float SongView::flashAlpha() const
{
    const auto elapsed = juce::Time::getMillisecondCounter() - flashStart;
    if (flashStart == 0 || elapsed >= flashMs)
        return 0.0f;
    const float t = (float) elapsed / (float) flashMs;
    return 1.0f - t * t; // se apaga despacio al principio y rápido al final
}

juce::Rectangle<float> SongView::flashArea() const
{
    const float x0 = xForBar (flashFrom), x1 = juce::jmax (xForBar (flashTo), x0 + 4.0f);
    return { x0 - 3.0f, rowArea (0).getY(), x1 - x0 + 6.0f, rowArea (6).getBottom() - rowArea (0).getY() };
}

void SongView::timerCallback()
{
    repaint (flashArea().getSmallestIntegerContainer().expanded (4));
    if (flashAlpha() <= 0.0f)
    {
        flashStart = 0;
        stopTimer();
    }
}

void SongView::setEmptyMessage (const juce::String& m)
{
    emptyMessage = m;
    cacheDirty = true;
    repaint();
}

juce::Rectangle<float> SongView::rowArea (int index) const
{
    // A 860 x 480 se compactan los espacios y la onda, conservando los carriles MIDI.
    const float compact = juce::jlimit (0.0f, 1.0f, (322.0f - (float) getHeight()) / 88.0f);
    const float rowGap = 8.0f - 4.0f * compact;
    const auto height = [&] (int row)
    {
        const float reduction = row == 0 ? 8.0f : row == 1 ? 48.0f : row == 2 ? 8.0f : 0.0f;
        return (float) rows[(size_t) row].height - reduction * compact;
    };
    float y = 0.0f;
    for (int i = 0; i < index; ++i)
        y += height (i) + rowGap;
    return { (float) labelWidth + 12.0f, y, (float) getWidth() - labelWidth - 12.0f, height (index) };
}

float SongView::xForBar (double bar) const
{
    const auto r = rowArea (0);
    const int n = analysis != nullptr ? juce::jmax (1, analysis->numBars) : 1;
    return r.getX() + (float) (bar / n) * r.getWidth();
}

void SongView::paint (juce::Graphics& g)
{
    // Imagen a la resolución real de la pantalla (x2 en Retina)
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (cacheDirty || ! juce::approximatelyEqual (scale, cacheScale) || cache.getWidth() != juce::roundToInt ((float) getWidth() * scale)
        || cache.getHeight() != juce::roundToInt ((float) getHeight() * scale))
    {
        cache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)),
                             juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
        juce::Graphics cg (cache);
        cg.addTransform (juce::AffineTransform::scale (scale));
        paintStatic (cg);
        cacheScale = scale;
        cacheDirty = false;
    }
    g.drawImageTransformed (cache, juce::AffineTransform::scale (1.0f / scale));

    // Lo que acaba de cambiar el agente
    if (const float alpha = flashAlpha(); alpha > 0.0f && analysis != nullptr && analysis->isValid())
    {
        const auto r = flashArea();
        g.setColour (theme::accent.withAlpha (0.18f * alpha));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (theme::accent.withAlpha (alpha));
        g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
    }

    // Cursor de reproducción sobre la onda y los carriles
    if (const auto x = playheadX())
    {
        g.setColour (theme::text);
        g.fillRect (*x - 1.0f, rowArea (1).getY(), 2.0f, rowArea (6).getBottom() - rowArea (1).getY());
    }
}

void SongView::paintStatic (juce::Graphics& g)
{
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto r = rowArea (i);
        g.setColour (theme::muted);
        g.setFont (theme::mono (12.0f));
        g.drawText (rows[(size_t) i].name, 0, (int) r.getY(), labelWidth, (int) r.getHeight(), juce::Justification::centredLeft);
        if (i > 0)
        {
            g.setColour (theme::grid);
            g.fillRect (r.getX(), r.getBottom() - 1.0f, r.getWidth(), 1.0f);
        }
    }

    if (analysis == nullptr || ! analysis->isValid())
    {
        auto r = rowArea (1).withBottom (rowArea (6).getBottom());
        g.setColour (theme::background);
        g.fillRect (r);
        g.setColour (theme::muted);
        g.setFont (theme::body (14.0f));
        g.drawFittedText (emptyMessage, r.reduced (16.0f).toNearestInt(), juce::Justification::centred, 3);
        return;
    }

    // Misma escala temporal que los eventos, dentro de la imagen estática en caché.
    const float top = rowArea (0).getY(), bottom = rowArea (6).getBottom();
    const float barWidth = rowArea (0).getWidth() / (float) analysis->numBars;
    int gridStride = 1;
    while ((float) gridStride * barWidth < 16.0f)
        gridStride *= 2;
    g.setColour (theme::grid);
    for (int bar = 0; bar <= analysis->numBars; bar += gridStride)
        g.fillRect (xForBar (bar), top, 1.0f, bottom - top);
    g.setColour (theme::border);
    for (const auto& section : analysis->sections)
        g.fillRect (xForBar (section.firstBar), top, 1.0f, bottom - top);

    paintRuler (g, rowArea (0));
    paintWave (g, rowArea (1));
    paintEnergy (g, rowArea (2));
    for (int row = 3; row < 7; ++row)
        paintHits (g, rowArea (row), row);
    paintEdits (g);
}

// Cambios por tramos: una franja sobre los carriles de la batería, con su nombre si cabe
void SongView::paintEdits (juce::Graphics& g)
{
    const float top = rowArea (3).getY() - 3.0f, bottom = rowArea (6).getBottom() + 3.0f;
    const int bpb = analysis->beatsPerBar;
    for (auto& e : analysis->edits)
    {
        const float x0 = xForBar (e.fromBeat / bpb);
        const float x1 = juce::jmax (xForBar (e.toBeat / bpb), x0 + 3.0f);
        const juce::Rectangle<float> r (x0, top, x1 - x0, bottom - top);
        g.setColour (theme::accent.withAlpha (0.10f));
        g.fillRect (r);
        g.setColour (theme::accent.withAlpha (0.7f));
        g.fillRect (r.withWidth (1.5f));
        const auto label = editLabel (e);
        g.setFont (theme::strong (9.5f));
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), label) + 10.0f;
        if (r.getWidth() >= w + 4.0f)
        {
            const auto tag = juce::Rectangle<float> (x0 + 4.0f, rowArea (3).getCentreY() - 7.0f, w, 14.0f);
            g.setColour (theme::accent);
            g.fillRoundedRectangle (tag, 3.0f);
            g.setColour (theme::onAccent);
            g.drawText (label, tag, juce::Justification::centred, false);
        }
    }
}

// Regla como la de Ableton: arriba el número de compás, abajo el tiempo (m:ss) desde el
// inicio del set. El tempo es el de la toma, que no cambia dentro de ella.
void SongView::paintRuler (juce::Graphics& g, juce::Rectangle<float> area)
{
    const int first = performance != nullptr ? performance->firstBar : 0; // compás de Ableton del inicio de la toma (0 = compás 1)
    const int n = analysis->numBars;
    const float barWidth = area.getWidth() / (float) juce::jmax (1, n);
    const float mid = area.getCentreY();

    // Compases: cada 1, 2, 4, 8... para que los números no se pisen
    int stride = 1;
    while ((float) stride * barWidth < 32.0f)
        stride *= 2;
    g.setFont (theme::mono (11.0f));
    for (int b = 0; b <= n; ++b)
    {
        const float x = xForBar (b);
        const bool numbered = (first + b) % stride == 0;
        if (! numbered && barWidth < 4.0f) // con compases muy estrechos, solo los numerados
            continue;
        g.setColour (theme::border);
        g.fillRect (x, numbered ? area.getY() : mid - 4.0f, 1.0f, numbered ? mid - area.getY() : 4.0f);
        if (numbered && x + 30.0f <= area.getRight())
        {
            g.setColour (theme::text);
            g.drawText (juce::String (first + b + 1), juce::Rectangle<float> (x + 3.0f, area.getY(), 30.0f, mid - area.getY()),
                        juce::Justification::centredLeft, false);
        }
    }

    // Tiempo: el paso redondo más corto que deja sitio a la etiqueta
    const double secondsPerBar = analysis->beatsPerBar * 60.0 / analysis->bpm;
    const double pixelsPerSecond = barWidth / secondsPerBar;
    double step = 600.0;
    for (const double s : { 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0 })
        if (s * pixelsPerSecond >= 44.0)
        {
            step = s;
            break;
        }
    const double start = first * secondsPerBar, end = (first + n) * secondsPerBar;
    g.setFont (theme::mono (10.0f));
    for (double t = std::ceil (start / step) * step; t <= end + 1e-6; t += step)
    {
        const float x = xForBar (t / secondsPerBar - first);
        g.setColour (theme::border);
        g.fillRect (x, area.getBottom() - 4.0f, 1.0f, 4.0f);
        if (x + 40.0f <= area.getRight())
        {
            const int total = juce::roundToInt (t);
            g.setColour (theme::muted);
            g.drawText (juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2),
                        juce::Rectangle<float> (x + 3.0f, mid, 40.0f, area.getBottom() - mid), juce::Justification::centredLeft, false);
        }
    }
}

void SongView::paintWave (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto& w = analysis->wave;
    const int points = (int) w.size();
    const float mid = area.getCentreY();
    const float half = area.getHeight() * 0.45f;
    const int columns = (int) area.getWidth() / 2;

    // Una barra cada 2 px con el pico de los puntos que caen dentro
    g.setColour (theme::wave.withAlpha (0.75f));
    for (int c = 0; c < columns; ++c)
    {
        const int p0 = c * points / columns, p1 = juce::jmax (p0 + 1, (c + 1) * points / columns);
        float peak = 0.0f;
        for (int p = p0; p < p1 && p < points; ++p)
            peak = juce::jmax (peak, w[(size_t) p]);
        const float h = juce::jmax (1.0f, peak * half);
        g.fillRect (area.getX() + (float) c * 2.0f, mid - h, 1.0f, h * 2.0f);
    }

    // Acentos fuertes de la toma (como mucho uno por corchea si no caben)
    const int stepsPerBar = analysis->stepsPerBar();
    const int steps = (int) analysis->stepAccent.size();
    const float stepWidth = area.getWidth() / (float) juce::jmax (1, steps);
    const int stride = stepWidth >= 3.0f ? 1 : stepWidth >= 1.5f ? 2 : 4;
    g.setColour (theme::teal);
    for (int s = 0; s < steps; s += stride)
    {
        float acc = 0.0f;
        for (int k = s; k < juce::jmin (steps, s + stride); ++k)
            acc = juce::jmax (acc, analysis->stepLow[(size_t) k]);
        if (acc > 0.5f) // solo ataques graves: son los que sigue el bombo
            g.fillRect (xForBar ((double) s / stepsPerBar), area.getY(), 1.5f, area.getHeight());
    }
}

void SongView::paintEnergy (juce::Graphics& g, juce::Rectangle<float> area)
{
    const int n = analysis->numBars;
    const float barW = area.getWidth() / (float) n;
    for (int b = 0; b < n; ++b)
    {
        const float e = analysis->barEnergy[(size_t) b];
        const float h = e * area.getHeight();
        g.setColour (theme::accent.withAlpha (0.35f + 0.65f * e));
        g.fillRect (area.getX() + (float) b * barW + 1.0f, area.getBottom() - h, juce::jmax (1.0f, barW - 2.0f), h);
    }
}

void SongView::paintHits (juce::Graphics& g, juce::Rectangle<float> area, int row)
{
    if (performance == nullptr)
        return;

    const double origin = performance->firstBar;
    const int bpb = performance->beatsPerBar;
    auto barOf = [&] (const DrumHit& h) { return h.beat / bpb - origin; };
    // Crash de entrada de sección (los demás crashes marcan el tiempo y van con los platos)
    auto isSectionStart = [&] (const DrumHit& h)
    {
        return std::any_of (performance->sections.begin(), performance->sections.end(),
                            [&] (auto& s) { return s.hasCrash && std::abs (h.beat - s.firstBar * (double) bpb) < 0.05; });
    };

    if (row == 3)
    {
        // Fills (rectángulo en el último compás de la sección)
        for (auto& s : performance->sections)
            if (s.hasFill)
            {
                const double last = s.firstBar - origin + s.numBars - 1;
                auto r = juce::Rectangle<float> (xForBar (last), area.getY() + 2.0f, xForBar (last + 1) - xForBar (last), area.getHeight() - 4.0f);
                g.setColour (theme::accent.withAlpha (0.85f));
                g.fillRoundedRectangle (r, 2.0f);
                if (r.getWidth() > 26.0f)
                {
                    g.setColour (theme::onAccent);
                    g.setFont (theme::strong (9.5f));
                    g.drawText ("FILL", r, juce::Justification::centred, false);
                }
            }
    }

    for (auto& h : performance->hits)
    {
        const float x = xForBar (barOf (h));
        switch (row)
        {
            case 3:
                if (h.piece == kit::Crash && isSectionStart (h))
                {
                    g.setColour (theme::text);
                    g.fillRect (x - 4.0f, area.getCentreY() - 4.0f, 8.0f, 8.0f);
                }
                else if (kit::isTom (h.piece))
                {
                    g.setColour (theme::text.withAlpha (0.85f));
                    g.fillRect (x, area.getY() + 5.0f, 1.5f, area.getHeight() - 10.0f);
                }
                break;
            case 4:
                if (kit::isTimeKeeper (h.piece) || (h.piece == kit::Crash && ! isSectionStart (h)))
                {
                    const bool ride = h.piece == kit::Ride || h.piece == kit::RideBell || h.piece == kit::Crash;
                    g.setColour ((ride ? theme::text : theme::neutralMidi).withAlpha (0.4f + 0.6f * h.velocity));
                    g.fillRect (x, area.getY() + (h.piece == kit::HatOpen ? 3.0f : 6.0f), 1.0f, area.getHeight() - (h.piece == kit::HatOpen ? 6.0f : 12.0f));
                }
                break;
            case 5:
                if (h.piece == kit::Snare || h.piece == kit::SideStick)
                {
                    const float inset = 4.0f + (1.0f - h.velocity) * 5.0f; // los ghost notes, más cortos
                    g.setColour (theme::text.withAlpha (0.4f + 0.6f * h.velocity));
                    g.fillRect (x, area.getY() + inset, 2.0f, area.getHeight() - 2.0f * inset);
                }
                break;
            case 6:
                if (h.piece == kit::Kick)
                {
                    g.setColour (theme::teal.withAlpha (0.45f + 0.55f * h.velocity));
                    g.fillRect (x, area.getY() + 4.0f, 2.0f, area.getHeight() - 8.0f);
                }
                break;
            default:
                break;
        }
    }
}

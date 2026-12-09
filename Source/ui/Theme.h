#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Ghost Signal: superficies planas y color reservado a la información musical.
namespace theme
{
const juce::Colour background { 0xff111214 };
const juce::Colour panel      { 0xff24272b };
const juce::Colour border     { 0xff42454a };
const juce::Colour grid       { 0xff2b2d31 };
const juce::Colour lane       { background };
const juce::Colour button     { panel };
const juce::Colour buttonEdge { border };
const juce::Colour text       { 0xffeae8e3 };
const juce::Colour muted      { 0xffa4a6a9 };
const juce::Colour accent     { 0xffff6b21 };
const juce::Colour onAccent   { background };
const juce::Colour teal       { 0xff58bdb5 };
const juce::Colour neutralMidi { 0xff85888c };
const juce::Colour wave       { teal };
const juce::Colour danger     { 0xffe0695a };
constexpr float radius = 4.0f;

// Equivalentes locales en macOS; no se descargan ni se embeben fuentes nuevas.
inline juce::Font title (float size)  { return juce::Font (juce::FontOptions ("Avenir Next", size, juce::Font::bold)); }
inline juce::Font body (float size)   { return juce::Font (juce::FontOptions (size)); }
inline juce::Font strong (float size) { return title (size); }
inline juce::Font mono (float size)   { return juce::Font (juce::FontOptions ("Menlo", size, juce::Font::plain)); }

inline void drawGhost (juce::Graphics& g, juce::Rectangle<float> bounds)
{
    juce::Path ghost;
    ghost.startNewSubPath (8.0f, 56.0f);
    ghost.lineTo (8.0f, 28.0f);
    ghost.cubicTo (8.0f, 14.745f, 18.745f, 4.0f, 32.0f, 4.0f);
    ghost.cubicTo (45.255f, 4.0f, 56.0f, 14.745f, 56.0f, 28.0f);
    ghost.lineTo (56.0f, 56.0f);
    ghost.lineTo (44.0f, 46.0f);
    ghost.lineTo (32.0f, 56.0f);
    ghost.lineTo (20.0f, 46.0f);
    ghost.closeSubPath();
    ghost.setUsingNonZeroWinding (false);
    ghost.addRoundedRectangle (18.0f, 25.0f, 6.0f, 16.0f, 3.0f);
    ghost.addRoundedRectangle (29.0f, 16.0f, 6.0f, 31.0f, 3.0f);
    ghost.addRoundedRectangle (40.0f, 25.0f, 6.0f, 16.0f, 3.0f);
    g.setColour (text);
    g.fillPath (ghost, ghost.getTransformToScaleToFit (bounds, true));
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::TextButton::buttonColourId, button);
        setColour (juce::TextButton::buttonOnColourId, accent);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, onAccent);
        setColour (juce::Label::textColourId, text);
        setColour (juce::TextEditor::backgroundColourId, lane);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, buttonEdge);
        setColour (juce::TextEditor::focusedOutlineColourId, accent);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, lane);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::TooltipWindow::backgroundColourId, panel);
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, buttonEdge);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::headerTextColourId, muted);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour (juce::PopupMenu::highlightedTextColourId, onAccent);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
        const float size = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (size, size);
        const auto c = r.getCentre();

        // Arco de valor
        juce::Path track, value;
        track.addCentredArc (c.x, c.y, size * 0.5f, size * 0.5f, 0.0f, startAngle, endAngle, true);
        value.addCentredArc (c.x, c.y, size * 0.5f, size * 0.5f, 0.0f, startAngle, startAngle + pos * (endAngle - startAngle), true);
        g.setColour (border);
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (s.isEnabled() ? accent.withAlpha (0.8f) : muted);
        g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Cuerpo
        auto knob = r.reduced (size * 0.12f);
        g.setColour (panel);
        g.fillEllipse (knob);
        g.setColour (buttonEdge);
        g.drawEllipse (knob, 1.5f);

        // Indicador
        const float angle = startAngle + pos * (endAngle - startAngle);
        juce::Path tick;
        const float rad = knob.getWidth() * 0.5f;
        tick.addRoundedRectangle (-1.5f, -rad + 4.0f, 3.0f, rad * 0.45f, 1.5f);
        g.setColour (accent);
        g.fillPath (tick, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto fill = bg;
        if (down)      fill = fill.brighter (0.15f);
        else if (over) fill = fill.brighter (0.07f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, radius);
        if (! b.getToggleState() && bg != accent)
        {
            g.setColour (buttonEdge);
            g.drawRoundedRectangle (r, radius, 1.0f);
        }
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return strong (13.0f); }
};
} // namespace theme

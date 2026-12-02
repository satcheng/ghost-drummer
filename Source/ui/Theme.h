#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Colores y dibujo de controles del panel (boceto en Claude Design)
namespace theme
{
const juce::Colour background { 0xff16161a };
const juce::Colour panel      { 0xff1f1f24 };
const juce::Colour border     { 0xff2e2e35 };
const juce::Colour lane       { 0xff18181c };
const juce::Colour button     { 0xff26262c };
const juce::Colour buttonEdge { 0xff3a3a42 };
const juce::Colour text       { 0xffede8df };
const juce::Colour muted      { 0xffa8a39a };
const juce::Colour accent     { 0xfff2a33a };
const juce::Colour onAccent   { 0xff1a1408 };
const juce::Colour teal       { 0xff5fb3b3 };
const juce::Colour lilac      { 0xffc9a6e8 };
const juce::Colour wave       { 0xff6e6a63 };
const juce::Colour danger     { 0xffe0695a };

// Color de la letra de cada etiqueta de sección
inline juce::Colour labelColour (int label, bool introOrOutro)
{
    if (introOrOutro)
        return muted;
    static const juce::Colour colours[] { teal, accent, lilac, juce::Colour (0xff8fc46a), juce::Colour (0xffe08a8a) };
    return colours[label % 5];
}

inline juce::Font title (float size)  { return juce::Font (juce::FontOptions (size, juce::Font::bold)); }
inline juce::Font body (float size)   { return juce::Font (juce::FontOptions (size)); }
inline juce::Font strong (float size) { return juce::Font (juce::FontOptions (size, juce::Font::bold)); }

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
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a42), knob.getX() + knob.getWidth() * 0.4f, knob.getY() + knob.getHeight() * 0.35f,
                                                 juce::Colour (0xff222227), knob.getRight(), knob.getBottom(), true));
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
        g.fillRoundedRectangle (r, 8.0f);
        if (! b.getToggleState() && bg != accent)
        {
            g.setColour (buttonEdge);
            g.drawRoundedRectangle (r, 8.0f, 1.0f);
        }
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return strong (13.0f); }
};
} // namespace theme

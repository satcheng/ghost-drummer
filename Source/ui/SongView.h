#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "analysis/SongAnalysis.h"
#include "core/Performance.h"
#include "i18n/Strings.h"

// Vista de la canción: secciones (clicables), onda con acentos y cursor de
// reproducción, energía por compás y un carril por grupo de piezas con lo que
// toca la batería.
class SongView : public juce::Component,
                 private juce::Timer
{
public:
    std::function<void (int)> onSectionSelected;

    void setSong (const SongAnalysis* analysis, std::shared_ptr<const Performance> performance, int selectedSection);
    void setPlayheadBeat (std::optional<double> beat); // en negras de Ableton; nullopt = oculto
    void setEmptyMessage (const juce::String& message);

    // Destaca un momento un tramo (compases de la toma): lo que acaba de cambiar el agente
    void flash (double fromBar, double toBar);

    void paint (juce::Graphics&) override;
    void resized() override { cacheDirty = true; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int labelWidth = 96;

private:
    struct Row
    {
        juce::String name;
        int height;
    };
    juce::Rectangle<float> rowArea (int index) const;
    float xForBar (double bar) const;              // compás relativo a la toma
    int sectionAt (juce::Point<float> p) const;

    void paintStatic (juce::Graphics&);             // todo menos el cursor
    std::optional<float> playheadX() const;
    void repaintPlayheadAt (std::optional<float> x);
    void paintSections (juce::Graphics&, juce::Rectangle<float>);
    void paintWave (juce::Graphics&, juce::Rectangle<float>);
    void paintEnergy (juce::Graphics&, juce::Rectangle<float>);
    void paintHits (juce::Graphics&, juce::Rectangle<float>, int row);
    void paintEdits (juce::Graphics&);
    void timerCallback() override;
    juce::Rectangle<float> flashArea() const;

    const SongAnalysis* analysis = nullptr;
    std::shared_ptr<const Performance> performance;
    int selected = -1;
    std::optional<double> playheadBeat;
    juce::String emptyMessage;

    double flashFrom = 0.0, flashTo = 0.0;
    juce::uint32 flashStart = 0;
    static constexpr juce::uint32 flashMs = 2500;
    float flashAlpha() const;

    // Lo que no cambia al reproducir se dibuja una vez en una imagen; cada fotograma solo
    // repinta la franja del cursor (la vista entera a 30 fps costaba un tercio de núcleo)
    juce::Image cache;
    float cacheScale = 0.0f;
    bool cacheDirty = true;

    const std::vector<Row> rows { { i18n::tr ("Sections"), 40 }, { i18n::tr ("Take"), 110 }, { i18n::tr ("Energy"), 36 },
                                  { i18n::tr ("Crash \xc2\xb7 toms"), 22 }, { i18n::tr ("Cymbals"), 22 }, { i18n::tr ("Snare"), 22 },
                                  { i18n::tr ("Kick"), 22 } };
};

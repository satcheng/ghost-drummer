#include "PluginEditor.h"
#include "core/Kit.h"

namespace
{
const juce::StringArray audioExtensions { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg" };

void styleLabel (juce::Label& l, juce::Font f, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    l.setFont (f);
    l.setColour (juce::Label::textColourId, c);
    l.setJustificationType (j);
    l.setInterceptsMouseClicks (false, false);
}
} // namespace

// ---------------------------------------------------------------------------
DrummerEditor::Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text)
    : attachment (state, paramId, slider)
{
    addAndMakeVisible (slider);
    addAndMakeVisible (name);
    addAndMakeVisible (value);
    name.setText (text, juce::dontSendNotification);
    styleLabel (name, theme::strong (13.0f), theme::text, juce::Justification::centred);
    styleLabel (value, theme::body (12.0f), theme::muted, juce::Justification::centred);
    auto* param = state.getParameter (paramId);
    auto update = [this, param] { value.setText (param->getCurrentValueAsText(), juce::dontSendNotification); };
    slider.onValueChange = update;
    slider.setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
    slider.setTooltip (param->getName (64) + ": arrastra arriba o abajo, doble clic para volver al valor inicial");
    update();
}

void DrummerEditor::Knob::resized()
{
    auto r = getLocalBounds();
    value.setBounds (r.removeFromBottom (18));
    name.setBounds (r.removeFromBottom (20));
    slider.setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight())));
}

void DrummerEditor::Switch::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat().withSizeKeepingCentre (52.0f, 28.0f);
    const bool on = getToggleState();
    g.setColour (on ? theme::accent : theme::buttonEdge.brighter (over ? 0.1f : 0.0f));
    g.fillRoundedRectangle (r, 14.0f);
    g.setColour (theme::text);
    g.fillEllipse (juce::Rectangle<float> (22.0f, 22.0f).withPosition (on ? r.getRight() - 25.0f : r.getX() + 3.0f, r.getY() + 3.0f));
}

void DrummerEditor::DragMidiButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool ready = editor.proc.getPerformance() != nullptr && ! editor.proc.getPerformance()->hits.empty();
    const auto c = ready ? theme::accent : theme::muted;
    juce::Path border;
    border.addRoundedRectangle (r, 8.0f);
    juce::Path dashed;
    const float dashes[] { 5.0f, 3.0f };
    juce::PathStrokeType (1.2f).createDashedStroke (dashed, border, dashes, 2);
    g.setColour (c);
    g.fillPath (dashed);

    auto content = r.reduced (14.0f, 0.0f);
    auto icon = content.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f);
    juce::Path arrow;
    arrow.startNewSubPath (icon.getCentreX(), icon.getY());
    arrow.lineTo (icon.getCentreX(), icon.getBottom() - 4.0f);
    arrow.startNewSubPath (icon.getX() + 3.0f, icon.getCentreY());
    arrow.lineTo (icon.getCentreX(), icon.getBottom() - 4.0f);
    arrow.lineTo (icon.getRight() - 3.0f, icon.getCentreY());
    arrow.startNewSubPath (icon.getX(), icon.getBottom());
    arrow.lineTo (icon.getRight(), icon.getBottom());
    g.strokePath (arrow, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    content.removeFromLeft (8.0f);
    g.setFont (theme::strong (13.0f));
    g.drawText ("Arrastrar MIDI a Ableton", content, juce::Justification::centredLeft, true);
}

void DrummerEditor::DragMidiButton::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 5)
        return;
    dragging = true;

    if (! editor.proc.getLicense().isLicensed())
    {
        editor.showLicense (true);
        return;
    }
    auto file = editor.proc.exportMidi();
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
    else
    {
        editor.transientMessage = "Primero carga y analiza una toma";
        editor.transientTicks = 90;
    }
}

void DrummerEditor::DragMidiButton::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
    {
        editor.transientMessage = editor.proc.getLicense().isLicensed()
                                      ? juce::String::fromUTF8 ("Arrástralo a una pista MIDI de Ableton, en el compás donde empieza la toma")
                                      : "Exportar MIDI necesita licencia (modo demo)";
        editor.transientTicks = 120;
    }
    dragging = false;
}

// ---------------------------------------------------------------------------
DrummerEditor::LicensePanel::LicensePanel (DrummerEditor& e) : editor (e)
{
    addAndMakeVisible (key);
    addAndMakeVisible (activate);
    addAndMakeVisible (close);
    addAndMakeVisible (message);
    key.setMultiLine (true, true);
    key.setTextToShowWhenEmpty (juce::String::fromUTF8 ("Pega aquí tu licencia (DG1-...)"), theme::muted);
    key.setFont (theme::body (13.0f));
    styleLabel (message, theme::body (13.0f), theme::muted, juce::Justification::topLeft);
    message.setText (juce::String::fromUTF8 ("En modo demo la batería se calla 3 segundos cada minuto y no se puede exportar el MIDI. "
                                             "Con la licencia desaparecen los dos límites."), juce::dontSendNotification);
    activate.setColour (juce::TextButton::buttonColourId, theme::accent);
    activate.setColour (juce::TextButton::textColourOffId, theme::onAccent);

    const juce::String buyUrl (DG_BUY_URL);
    if (buyUrl.isNotEmpty())
    {
        addAndMakeVisible (buy);
        buy.onClick = [buyUrl] { juce::URL (buyUrl).launchInDefaultBrowser(); };
    }

    activate.onClick = [this]
    {
        if (editor.proc.getLicense().activate (key.getText()))
        {
            editor.refreshLicense();
            editor.showLicense (false);
        }
        else
        {
            message.setColour (juce::Label::textColourId, theme::danger);
            message.setText (juce::String::fromUTF8 ("Esa licencia no es válida. Cópiala entera, desde DG1- hasta el final."), juce::dontSendNotification);
        }
    };
    close.onClick = [this] { editor.showLicense (false); };
}

void DrummerEditor::LicensePanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));
    auto card = getLocalBounds().withSizeKeepingCentre (520, 330).toFloat();
    g.setColour (theme::panel);
    g.fillRoundedRectangle (card, 12.0f);
    g.setColour (theme::border);
    g.drawRoundedRectangle (card, 12.0f, 1.0f);
    g.setColour (theme::text);
    g.setFont (theme::title (20.0f));
    g.drawText ("Activar deGuevara Drummer", card.reduced (24.0f).removeFromTop (28.0f), juce::Justification::centredLeft);
}

void DrummerEditor::LicensePanel::resized()
{
    auto card = getLocalBounds().withSizeKeepingCentre (520, 330).reduced (24);
    card.removeFromTop (36);
    message.setBounds (card.removeFromTop (48));
    card.removeFromTop (8);
    key.setBounds (card.removeFromTop (110));
    card.removeFromTop (16);
    auto buttons = card.removeFromTop (44);
    activate.setBounds (buttons.removeFromLeft (120));
    buttons.removeFromLeft (8);
    if (buy.isVisible())
        buy.setBounds (buttons.removeFromLeft (170));
    close.setBounds (buttons.removeFromRight (100));
}

void DrummerEditor::LicensePanel::mouseDown (const juce::MouseEvent& e)
{
    if (! getLocalBounds().withSizeKeepingCentre (520, 330).contains (e.getPosition()))
        editor.showLicense (false);
}

// ---------------------------------------------------------------------------
DrummerEditor::DrummerEditor (DrummerProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      startBarAttachment (p.params, "startBar", startBar)
{
    setLookAndFeel (&lnf);

    for (auto* b : { &loadButton, &analyseButton, &licenseButton, &variationButton })
        addAndMakeVisible (b);
    addAndMakeVisible (dragButton);
    loadButton.onClick = [this] { chooseFile(); };
    loadButton.setTooltip (juce::String::fromUTF8 ("Elige la toma o un bounce de la canción, exportado desde el compás 1"));
    analyseButton.setColour (juce::TextButton::buttonColourId, theme::accent);
    analyseButton.setColour (juce::TextButton::textColourOffId, theme::onAccent);
    analyseButton.setTooltip ("Vuelve a analizar la toma con el tempo actual de Ableton");
    analyseButton.onClick = [this]
    {
        if (proc.getAudioFile().existsAsFile())
            proc.analyseFile (proc.getAudioFile());
        else
            chooseFile();
    };
    licenseButton.onClick = [this] { showLicense (true); };
    agentButton.setClickingTogglesState (true);
    agentButton.setTooltip (juce::String::fromUTF8 ("Pídele cambios como a un batería: «el puente más tranquilo», «sin redoble antes del estribillo»..."));
    agentButton.onClick = [this]
    {
        agentPanel.setVisible (agentButton.getToggleState());
        agentPanel.toFront (true);
    };
    agentPanel.onClose = [this] { agentButton.setToggleState (false, juce::sendNotification); };
    addAndMakeVisible (agentButton);
    addChildComponent (agentPanel);
    variationButton.setTooltip ("Mismos ajustes, otros grooves y fills");
    variationButton.onClick = [this] { proc.regenerate (true); };

    for (auto* l : { &fileLabel, &infoLabel, &startBarLabel })
        addAndMakeVisible (l);
    styleLabel (fileLabel, theme::title (15.0f), theme::text);
    styleLabel (infoLabel, theme::body (13.0f), theme::muted);
    styleLabel (startBarLabel, theme::body (12.0f), theme::muted, juce::Justification::centredRight);
    startBarLabel.setText (juce::String::fromUTF8 ("Empieza en el compás"), juce::dontSendNotification);
    addAndMakeVisible (startBar);
    startBar.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 26);
    startBar.setTooltip (juce::String::fromUTF8 ("Compás de Ableton donde empieza la toma analizada"));

    addAndMakeVisible (songView);
    songView.onSectionSelected = [this] (int s)
    {
        selectedSection = s;
        refreshSong();
    };

    // Estilos: botones de radio conectados al parámetro
    auto* styleParam = p.params.getParameter ("style");
    for (int i = 0; i < groove::NumStyles; ++i)
    {
        auto* b = styleButtons.add (new juce::TextButton (groove::styleNames[(size_t) i]));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (1);
        b->onClick = [this, i]
        {
            if (styleButtons[i]->getToggleState() && styleAttachment != nullptr)
                styleAttachment->setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (b);
    }
    styleAttachment = std::make_unique<juce::ParameterAttachment> (*styleParam, [this] (float v)
    {
        if (auto* b = styleButtons[juce::roundToInt (v)])
            b->setToggleState (true, juce::dontSendNotification);
    });
    styleAttachment->sendInitialUpdate();

    knobs.add (new Knob (p.params, "intensity", "Intensidad"));
    knobs.add (new Knob (p.params, "complexity", "Complejidad"));
    knobs.add (new Knob (p.params, "feel", "Feel"));
    knobs.add (new Knob (p.params, "humanize", "Humanize"));
    knobs.add (new Knob (p.params, "follow", "Acentos"));
    knobs.add (new Knob (p.params, "room", "Sala"));
    knobs.add (new Knob (p.params, "volume", "Volumen"));
    for (auto* k : knobs)
        addAndMakeVisible (k);

    for (auto* l : { &sectionLetter, &sectionName, &sectionRange, &grooveLabel, &grooveValue, &energyLabel, &fillLabel, &crashLabel })
        addAndMakeVisible (l);
    styleLabel (sectionLetter, theme::title (22.0f), theme::accent);
    styleLabel (sectionName, theme::title (17.0f), theme::text);
    styleLabel (sectionRange, theme::body (13.0f), theme::muted);
    for (auto* l : { &grooveLabel, &energyLabel, &fillLabel, &crashLabel })
        styleLabel (*l, theme::body (13.0f), theme::muted);
    styleLabel (grooveValue, theme::strong (13.0f), theme::text);
    grooveLabel.setText ("Groove", juce::dontSendNotification);
    energyLabel.setText (juce::String::fromUTF8 ("Energía"), juce::dontSendNotification);
    fillLabel.setText ("Fill al final", juce::dontSendNotification);
    crashLabel.setText ("Crash al entrar", juce::dontSendNotification);

    for (auto* s : { &fillSwitch, &crashSwitch })
        addAndMakeVisible (s);
    fillSwitch.setTitle (juce::String::fromUTF8 ("Fill al final de la sección"));
    crashSwitch.setTitle (juce::String::fromUTF8 ("Crash al entrar en la sección"));
    fillSwitch.onClick = [this] { proc.setSectionFill (selectedSection, fillSwitch.getToggleState()); };
    crashSwitch.onClick = [this] { proc.setSectionCrash (selectedSection, crashSwitch.getToggleState()); };

    proc.addChangeListener (this);
    refreshSong();
    refreshLicense();

    setResizable (true, true);
    setResizeLimits (1000, 700, 1800, 1200);
    setSize (1280, 760);
    startTimerHz (30);
}

DrummerEditor::~DrummerEditor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

// ---------------------------------------------------------------------------
void DrummerEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    // Logo y título
    auto logo = juce::Rectangle<float> (20.0f, 26.0f, 36.0f, 36.0f);
    g.setColour (theme::accent);
    g.drawEllipse (logo.reduced (1.0f), 2.0f);
    juce::Path drum;
    auto d = logo.reduced (10.0f);
    drum.addCentredArc (d.getCentreX(), d.getY() + 3.0f, d.getWidth() / 2, 3.0f, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
    drum.startNewSubPath (d.getX(), d.getY() + 3.0f);
    drum.lineTo (d.getX(), d.getBottom() - 3.0f);
    drum.addCentredArc (d.getCentreX(), d.getBottom() - 3.0f, d.getWidth() / 2, 3.0f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
    drum.lineTo (d.getRight(), d.getY() + 3.0f);
    g.strokePath (drum, juce::PathStrokeType (1.6f));

    g.setColour (theme::text);
    g.setFont (theme::title (20.0f));
    g.drawText ("deGuevara Drummer", 68, 24, 260, 24, juce::Justification::centredLeft);
    g.setColour (theme::muted);
    g.setFont (theme::body (12.0f));
    g.drawText (juce::String::fromUTF8 ("Kit: Big Rusty · 12 piezas"), 68, 46, 260, 18, juce::Justification::centredLeft);

    // Estado: sincronización con Ableton o lo que esté pasando
    g.setColour (theme::panel);
    g.fillRoundedRectangle (statusPill.toFloat(), 8.0f);
    g.setColour (theme::border);
    g.drawRoundedRectangle (statusPill.toFloat().reduced (0.5f), 8.0f, 1.0f);
    const auto st = proc.getStatus();
    const auto dot = st == DrummerProcessor::Status::Error ? theme::danger
                   : st == DrummerProcessor::Status::Analysing ? theme::accent
                   : proc.host.known.load() ? theme::teal : theme::muted;
    auto pill = statusPill.reduced (12, 0);
    g.setColour (dot);
    g.fillEllipse (pill.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat());
    pill.removeFromLeft (8);
    g.setColour (st == DrummerProcessor::Status::Error ? theme::danger : theme::muted);
    g.setFont (theme::body (13.0f));
    const auto text = transientTicks > 0 ? transientMessage
                    : st == DrummerProcessor::Status::Analysing || st == DrummerProcessor::Status::Error ? proc.getStatusText()
                    : hostStatus();
    g.drawFittedText (text, pill, juce::Justification::centredLeft, 1);

    // Paneles
    for (auto r : { songPanel, stylePanel, sectionPanel })
    {
        g.setColour (theme::panel);
        g.fillRoundedRectangle (r.toFloat(), 12.0f);
        g.setColour (theme::border);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 12.0f, 1.0f);
    }

    // Leyenda del panel de canción
    auto legend = juce::Rectangle<int> (songPanel.getRight() - 470, songPanel.getY() + 14, 250, 22);
    g.setFont (theme::body (12.0f));
    g.setColour (theme::teal);
    g.fillRect (legend.getX(), legend.getCentreY() - 1, 10, 2);
    g.setColour (theme::muted);
    g.drawText ("Acentos de la toma", legend.getX() + 16, legend.getY(), 110, legend.getHeight(), juce::Justification::centredLeft);
    g.setColour (theme::accent);
    g.fillRoundedRectangle ((float) legend.getX() + 132.0f, (float) legend.getCentreY() - 5.0f, 10.0f, 10.0f, 2.0f);
    g.setColour (theme::muted);
    g.drawText (juce::String::fromUTF8 ("Energía"), legend.getX() + 148, legend.getY(), 100, legend.getHeight(), juce::Justification::centredLeft);

    // Estilo
    g.setColour (theme::text);
    g.setFont (theme::title (15.0f));
    g.drawText ("Estilo", stylePanel.getX() + 20, stylePanel.getY() + 14, 200, 22, juce::Justification::centredLeft);
    g.setColour (theme::muted);
    g.setFont (theme::body (12.0f));
    g.drawFittedText (juce::String::fromUTF8 ("Grooves de baterías reales (Groove MIDI Dataset), adaptados a los acentos de tu toma."),
                      stylePanel.getX() + 20, stylePanel.getBottom() - 92, 300, 34, juce::Justification::topLeft, 2);
    g.setColour (theme::border);
    g.fillRect (stylePanel.getX() + 340, stylePanel.getY() + 16, 1, stylePanel.getHeight() - 32);

    // Barra de energía de la sección
    if (! energyBar.isEmpty())
    {
        g.setColour (theme::border);
        g.fillRoundedRectangle (energyBar.toFloat(), 3.0f);
        g.setColour (theme::accent);
        g.fillRoundedRectangle (energyBar.toFloat().withWidth ((float) energyBar.getWidth() * sectionEnergy), 3.0f);
        g.setColour (theme::text);
        g.setFont (theme::body (13.0f));
        g.drawText (juce::String (juce::roundToInt (sectionEnergy * 100)) + " %", energyBar.getRight() + 8, energyBar.getCentreY() - 10, 44, 20,
                    juce::Justification::centredRight);
    }
}

void DrummerEditor::resized()
{
    auto r = getLocalBounds().reduced (20);

    // Cabecera
    auto header = r.removeFromTop (48);
    header.removeFromLeft (300);
    dragButton.setBounds (header.removeFromRight (230).withSizeKeepingCentre (230, 44));
    header.removeFromRight (8);
    analyseButton.setBounds (header.removeFromRight (100).withSizeKeepingCentre (100, 44));
    header.removeFromRight (8);
    loadButton.setBounds (header.removeFromRight (120).withSizeKeepingCentre (120, 44));
    header.removeFromRight (8);
    licenseButton.setBounds (header.removeFromRight (150).withSizeKeepingCentre (150, 36));
    header.removeFromRight (8);
    agentButton.setBounds (header.removeFromRight (180).withSizeKeepingCentre (180, 36));
    header.removeFromRight (12);
    statusPill = header.withSizeKeepingCentre (header.getWidth(), 36);
    r.removeFromTop (16);

    // Conversación con el batería: panel lateral por encima del resto
    agentPanel.setBounds (r.withLeft (r.getRight() - 420));

    // Panel de canción
    songPanel = r.removeFromTop (392);
    auto song = songPanel.reduced (16);
    auto songHeader = song.removeFromTop (26);
    fileLabel.setBounds (songHeader.removeFromLeft (260));
    infoLabel.setBounds (songHeader.removeFromLeft (juce::jmax (0, songHeader.getWidth() - 490)));
    startBar.setBounds (songHeader.removeFromRight (110));
    startBarLabel.setBounds (songHeader.removeFromRight (160));
    song.removeFromTop (12);
    songView.setBounds (song);
    r.removeFromTop (16);

    // Estilo y knobs | sección seleccionada
    sectionPanel = r.removeFromRight (juce::roundToInt ((float) r.getWidth() * 0.29f));
    r.removeFromRight (16);
    stylePanel = r;

    auto style = stylePanel.reduced (20, 16);
    auto left = style.removeFromLeft (300);
    left.removeFromTop (34);
    auto grid = left.removeFromTop (96);
    for (int i = 0; i < styleButtons.size(); ++i)
    {
        const int col = i % 3, row = i / 3;
        const int w = (grid.getWidth() - 16) / 3;
        styleButtons[i]->setBounds (grid.getX() + col * (w + 8), grid.getY() + row * 52, w, 44);
    }
    variationButton.setBounds (left.removeFromBottom (36).removeFromLeft (150));

    style.removeFromLeft (40);
    const int kw = style.getWidth() / knobs.size();
    for (auto* k : knobs)
        k->setBounds (style.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (kw, 110), juce::jmin (style.getHeight(), 150)));

    auto sec = sectionPanel.reduced (20, 16);
    auto title = sec.removeFromTop (30);
    sectionLetter.setBounds (title.removeFromLeft (28));
    sectionName.setBounds (title.removeFromLeft (130));
    sectionRange.setBounds (title);
    sec.removeFromTop (10);
    auto row = [&sec] { auto x = sec.removeFromTop (34); sec.removeFromTop (4); return x; };
    auto g1 = row();
    grooveLabel.setBounds (g1.removeFromLeft (110));
    grooveValue.setBounds (g1);
    auto e1 = row();
    energyLabel.setBounds (e1.removeFromLeft (110));
    energyBar = e1.withTrimmedRight (52).withSizeKeepingCentre (e1.getWidth() - 52, 6);
    auto f1 = row();
    fillLabel.setBounds (f1.removeFromLeft (110));
    fillSwitch.setBounds (f1.removeFromLeft (60));
    auto c1 = row();
    crashLabel.setBounds (c1.removeFromLeft (110));
    crashSwitch.setBounds (c1.removeFromLeft (60));

    if (licensePanel != nullptr)
        licensePanel->setBounds (getLocalBounds());
}

// ---------------------------------------------------------------------------
void DrummerEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    agentPanel.refresh();
    refreshSong();
}

void DrummerEditor::refreshSong()
{
    const auto& a = proc.getAnalysis();
    const auto st = proc.getStatus();
    if (! a.isValid())
        selectedSection = 0;
    selectedSection = juce::jlimit (0, juce::jmax (0, (int) a.sections.size() - 1), selectedSection);

    songView.setEmptyMessage (st == DrummerProcessor::Status::Analysing
                                  ? juce::String ("Analizando la toma...")
                                  : juce::String::fromUTF8 ("Arrastra aquí tu toma (o un bounce desde el compás 1) y la batería se adaptará a ella.\n"
                                                            "Usa el mismo tempo que en Ableton: el análisis lee el tempo de la canción."));
    songView.setSong (a.isValid() ? &a : nullptr, proc.getPerformance(), selectedSection);

    if (a.isValid())
    {
        fileLabel.setText (a.fileName, juce::dontSendNotification);
        const int secs = juce::roundToInt (a.durationSeconds);
        infoLabel.setText (juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2) + juce::String::fromUTF8 (" · ")
                               + juce::String (a.numBars) + juce::String::fromUTF8 (" compases · ") + juce::String (a.bpm, 1) + " BPM",
                           juce::dontSendNotification);
    }
    else
    {
        fileLabel.setText ("Sin toma", juce::dontSendNotification);
        infoLabel.setText ({}, juce::dontSendNotification);
    }
    refreshSection();
    dragButton.repaint();
    repaint();
}

void DrummerEditor::refreshSection()
{
    const auto& a = proc.getAnalysis();
    const bool has = a.isValid() && juce::isPositiveAndBelow (selectedSection, (int) a.sections.size());
    for (juce::Component* c : { (juce::Component*) &sectionLetter, (juce::Component*) &sectionName, (juce::Component*) &sectionRange,
                                (juce::Component*) &grooveLabel, (juce::Component*) &grooveValue, (juce::Component*) &energyLabel,
                                (juce::Component*) &fillLabel, (juce::Component*) &crashLabel, (juce::Component*) &fillSwitch,
                                (juce::Component*) &crashSwitch })
        c->setVisible (has);
    if (! has)
    {
        energyBar = {};
        return;
    }
    resized();

    const auto& s = a.sections[(size_t) selectedSection];
    const bool edge = s.role == SectionRole::Intro || s.role == SectionRole::Outro || s.role == SectionRole::Break;
    sectionLetter.setText (a.letterFor (s), juce::dontSendNotification);
    sectionLetter.setColour (juce::Label::textColourId, theme::labelColour (s.label, edge));
    sectionName.setText (roleName (s.role), juce::dontSendNotification);
    const int first = (int) proc.params.getRawParameterValue ("startBar")->load() + s.firstBar;
    sectionRange.setText ("Compases " + juce::String (first) + juce::String::fromUTF8 ("–") + juce::String (first + s.numBars - 1), juce::dontSendNotification);
    sectionEnergy = s.energy;

    juce::String groove = "-";
    if (auto perf = proc.getPerformance())
        if (juce::isPositiveAndBelow (selectedSection, (int) perf->sections.size()))
            groove = juce::String (perf->sections[(size_t) selectedSection].grooveName).replace ("/", juce::String::fromUTF8 (" · "));
    grooveValue.setText (groove, juce::dontSendNotification);
    fillSwitch.setToggleState (s.fill, juce::dontSendNotification);
    crashSwitch.setToggleState (s.crash, juce::dontSendNotification);
}

void DrummerEditor::refreshLicense()
{
    const auto& lic = proc.getLicense();
    licenseButton.setButtonText (lic.isLicensed() ? "Licencia activa" : juce::String::fromUTF8 ("Demo · Activar"));
    licenseButton.setTooltip (lic.isLicensed() ? "Licencia de " + lic.licensee() : juce::String::fromUTF8 ("Activa tu licencia para quitar los límites del modo demo"));
    licenseButton.setColour (juce::TextButton::textColourOffId, lic.isLicensed() ? theme::muted : theme::accent);
    dragButton.repaint();
}

void DrummerEditor::showLicense (bool show)
{
    if (show)
    {
        licensePanel = std::make_unique<LicensePanel> (*this);
        addAndMakeVisible (*licensePanel);
        licensePanel->setBounds (getLocalBounds());
        licensePanel->key.grabKeyboardFocus();
    }
    else
    {
        // Se destruye después: puede venir de un botón del propio panel
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<DrummerEditor> (this)]
        {
            if (safe != nullptr)
                safe->licensePanel.reset();
        });
        if (licensePanel != nullptr)
            licensePanel->setVisible (false);
    }
}

void DrummerEditor::timerCallback()
{
    if (transientTicks > 0 && --transientTicks == 0)
        repaint (statusPill);

    std::optional<double> beat;
    if (proc.host.playing.load())
        beat = proc.host.ppq.load();
    songView.setPlayheadBeat (beat);

    const auto s = hostStatus();
    if (s != lastHostStatus)
    {
        lastHostStatus = s;
        repaint (statusPill);
    }
}

juce::String DrummerEditor::hostStatus() const
{
    const auto& h = proc.host;
    if (! h.known.load())
        return juce::String::fromUTF8 ("Sin transporte del DAW · 120 BPM");
    auto s = juce::String (juce::String::fromUTF8 ("Sincronizado con Ableton · ")) + juce::String (h.bpm.load(), 1) + juce::String::fromUTF8 (" BPM · ")
           + juce::String (h.numerator.load()) + "/" + juce::String (h.denominator.load());
    // Prueba del sidechain (issue #11): si llega sonido, se dice y con qué nivel
    const float side = proc.sidechainLevel.load();
    if (side > 0.001f)
        s = juce::String::fromUTF8 ("Oyendo el sidechain · ")
            + juce::String (juce::roundToInt (juce::Decibels::gainToDecibels (side))) + " dB";
    const auto& a = proc.getAnalysis();
    if (a.isValid() && std::abs (a.bpm - h.bpm.load()) > 0.05)
        s = "El tempo ha cambiado (" + juce::String (a.bpm, 1) + juce::String::fromUTF8 (" → ") + juce::String (h.bpm.load(), 1) + " BPM): pulsa Analizar";
    return s;
}

void DrummerEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige la toma o el bounce de la canción"),
                                                   proc.getAudioFile().existsAsFile() ? proc.getAudioFile() : juce::File(),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                                  proc.analyseFile (f);
                          });
}

bool DrummerEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && audioExtensions.contains (juce::File (files[0]).getFileExtension().toLowerCase());
}

void DrummerEditor::filesDropped (const juce::StringArray& files, int, int)
{
    if (isInterestedInFileDrag (files))
        proc.analyseFile (juce::File (files[0]));
}

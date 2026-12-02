#include "PluginEditor.h"
#include "core/Kit.h"
#include "i18n/Strings.h"

namespace
{
const juce::StringArray audioExtensions { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg" };

// «rock/beat_3 (light)» → «Rock · beat 3 (light)», traducido
juce::String grooveLabelFor (const std::string& name)
{
    auto text = juce::String (name);
    if (text == "tacet")
        return i18n::tr ("Waits, then comes in");
    text = text.replace (" (light)", " (" + i18n::tr ("light") + ")").replace ("_", " ")
               .replace ("/", juce::String::fromUTF8 (" \xc2\xb7 "));
    return text.substring (0, 1).toUpperCase() + text.substring (1);
}

// Valor de un knob en el idioma de la interfaz. Los parámetros dan su texto en inglés para el
// host (Ableton lo guarda); aquí solo cambian los que llevan palabras.
juce::String valueText (const juce::String& paramId, juce::RangedAudioParameter& param)
{
    const float v = param.convertFrom0to1 (param.getValue());
    if (paramId == paramid::feel)
    {
        const int ms = juce::roundToInt (v);
        return ms == 0 ? i18n::tr ("On the beat") : ms > 0 ? i18n::tr ("Behind +%1 ms", ms) : i18n::tr ("Ahead %1 ms", ms);
    }
    if (paramId == paramid::volume && v <= -35.9f)
        return i18n::tr ("Silent");
    return param.getCurrentValueAsText();
}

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
    auto update = [this, param, paramId] { value.setText (valueText (paramId, *param), juce::dontSendNotification); };
    slider.onValueChange = update;
    slider.setDoubleClickReturnValue (true, (double) param->convertFrom0to1 (param->getDefaultValue()));
    slider.setTooltip (i18n::tr ("%1: drag up or down, double-click to reset", param->getName (64)));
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
    // Con batería lista es la acción principal (relleno); antes, un hueco punteado y apagado
    const bool ready = editor.proc.getPerformance() != nullptr && ! editor.proc.getPerformance()->hits.empty();
    auto c = theme::muted;
    if (ready)
    {
        g.setColour (isMouseOver() ? theme::accent.brighter (0.1f) : theme::accent);
        g.fillRoundedRectangle (r, 8.0f);
        c = theme::onAccent;
    }
    else
    {
        juce::Path border;
        border.addRoundedRectangle (r, 8.0f);
        juce::Path dashed;
        const float dashes[] { 5.0f, 3.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, border, dashes, 2);
        g.setColour (c);
        g.fillPath (dashed);
    }
    g.setColour (c);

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
    g.drawText (i18n::tr ("Drag MIDI to Ableton"), content, juce::Justification::centredLeft, true);
}

void DrummerEditor::DragMidiButton::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 5)
        return;
    dragging = true;

    auto file = editor.proc.exportMidi();
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
    else
    {
        editor.transientMessage = i18n::tr ("Load and analyse a take first");
        editor.transientTicks = 90;
    }
}

void DrummerEditor::DragMidiButton::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
    {
        editor.transientMessage = i18n::tr ("Drag it onto a MIDI track in Ableton, at the bar where the take starts");
        editor.transientTicks = 120;
    }
    dragging = false;
}

// ---------------------------------------------------------------------------
DrummerEditor::DrummerEditor (DrummerProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      startBarAttachment (p.params, "startBar", startBar)
{
    setLookAndFeel (&lnf);

    for (auto* b : { &loadButton, &analyseButton, &variationButton })
        addAndMakeVisible (b);
    addAndMakeVisible (dragButton);
    loadButton.onClick = [this] { chooseFile(); };
    loadButton.setTooltip (i18n::tr ("Choose the take or a bounce of the song, exported from bar 1"));
    analyseButton.setTooltip (i18n::tr ("Analyse the take again at Ableton's current tempo"));
    analyseButton.onClick = [this]
    {
        if (proc.getAudioFile().existsAsFile())
            proc.analyseFile (proc.getAudioFile());
        else if (proc.getRecorder().heardSignal())
            proc.analyseListened();
        else
            chooseFile();
    };
    agentButton.setClickingTogglesState (true);
    // Abierto se marca sin naranja: el naranja queda para la acción principal
    agentButton.setColour (juce::TextButton::buttonOnColourId, theme::buttonEdge);
    agentButton.setColour (juce::TextButton::textColourOnId, theme::accent);
    agentButton.setTooltip (i18n::tr ("Ask for changes like you would ask a drummer: \"calmer in the bridge\", \"no fill before the chorus\"..."));
    agentButton.onClick = [this] { showAgent (agentButton.getToggleState()); };
    agentPanel.onClose = [this] { agentButton.setToggleState (false, juce::sendNotification); };
    agentPanel.setTitle (i18n::tr ("Talk to the drummer"));
    addAndMakeVisible (agentButton);
    addChildComponent (agentPanel);
    variationButton.setTooltip (i18n::tr ("Same settings, different grooves and fills"));
    variationButton.onClick = [this] { proc.regenerate (true); };

    for (auto* l : { &fileLabel, &infoLabel, &startBarLabel })
        addAndMakeVisible (l);
    styleLabel (fileLabel, theme::title (15.0f), theme::text);
    styleLabel (infoLabel, theme::body (13.0f), theme::muted);
    styleLabel (startBarLabel, theme::body (12.0f), theme::muted, juce::Justification::centredRight);
    startBarLabel.setText (i18n::tr ("Starts at bar"), juce::dontSendNotification);
    addAndMakeVisible (startBar);
    startBar.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 26);
    startBar.setTooltip (i18n::tr ("Ableton bar where the analysed take starts"));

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

    knobs.add (new Knob (p.params, "intensity", i18n::tr ("Intensity")));
    knobs.add (new Knob (p.params, "complexity", i18n::tr ("Complexity")));
    knobs.add (new Knob (p.params, "feel", i18n::tr ("Feel")));
    knobs.add (new Knob (p.params, "humanize", i18n::tr ("Humanize")));
    knobs.add (new Knob (p.params, "follow", i18n::tr ("Accents")));
    knobs.add (new Knob (p.params, "room", i18n::tr ("Room")));
    knobs.add (new Knob (p.params, "volume", i18n::tr ("Volume")));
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
    grooveLabel.setText (i18n::tr ("Groove"), juce::dontSendNotification);
    energyLabel.setText (i18n::tr ("Energy"), juce::dontSendNotification);
    fillLabel.setText (i18n::tr ("Fill at the end"), juce::dontSendNotification);
    crashLabel.setText (i18n::tr ("Crash on entry"), juce::dontSendNotification);

    for (auto* s : { &fillSwitch, &crashSwitch })
        addAndMakeVisible (s);
    fillSwitch.setTitle (i18n::tr ("Fill at the end of the section"));
    crashSwitch.setTitle (i18n::tr ("Crash on entering the section"));
    fillSwitch.onClick = [this] { proc.setSectionFill (selectedSection, fillSwitch.getToggleState()); };
    crashSwitch.onClick = [this] { proc.setSectionCrash (selectedSection, crashSwitch.getToggleState()); };

    // Accesibilidad: nombres para VoiceOver y orden de tabulación de arriba abajo
    dragButton.setTitle (i18n::tr ("Drag MIDI to Ableton"));
    dragButton.setDescription (i18n::tr ("Drag it onto a MIDI track in Ableton, at the bar where the take starts"));
    songView.setTitle (i18n::tr ("Sections"));
    songView.setDescription (i18n::tr ("Click a section, or use the arrow keys, to edit its fill and crash"));
    songView.setWantsKeyboardFocus (true);
    startBar.setTitle (i18n::tr ("Starts at bar"));
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);

    proc.addChangeListener (this);
    refreshSong();

    setResizable (true, true);
    setResizeLimits (minWidth, minHeight, maxWidth, maxHeight);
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
    g.drawText (i18n::tr ("Kit: Big Rusty") + juce::String::fromUTF8 (" \xc2\xb7 ") + i18n::tr ("12 pieces"), 68, 46, 260, 18, juce::Justification::centredLeft);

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
                    : lastHostStatus; // se calcula en el timer: hostStatus() consume el pico del sidechain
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
    g.drawText (i18n::tr ("Take accents"), legend.getX() + 16, legend.getY(), 110, legend.getHeight(), juce::Justification::centredLeft);
    g.setColour (theme::accent);
    g.fillRoundedRectangle ((float) legend.getX() + 132.0f, (float) legend.getCentreY() - 5.0f, 10.0f, 10.0f, 2.0f);
    g.setColour (theme::muted);
    g.drawText (i18n::tr ("Energy"), legend.getX() + 148, legend.getY(), 100, legend.getHeight(), juce::Justification::centredLeft);

    // Estilo
    g.setColour (theme::text);
    g.setFont (theme::title (15.0f));
    g.drawText (i18n::tr ("Style"), stylePanel.getX() + 20, stylePanel.getY() + 14, 200, 22, juce::Justification::centredLeft);
    g.setColour (theme::muted);
    g.setFont (theme::body (12.0f));
    g.drawFittedText (i18n::tr ("Grooves from real drummers (Groove MIDI Dataset), adapted to the accents of your take."),
                      stylePanel.getX() + 20, stylePanel.getBottom() - 92, 300, 34, juce::Justification::topLeft, 2, 1.0f);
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
    constexpr int controlHeight = 40;
    auto header = r.removeFromTop (48);
    header.removeFromLeft (300);
    dragButton.setBounds (header.removeFromRight (230).withSizeKeepingCentre (230, controlHeight));
    header.removeFromRight (8);
    analyseButton.setBounds (header.removeFromRight (110).withSizeKeepingCentre (110, controlHeight));
    header.removeFromRight (8);
    loadButton.setBounds (header.removeFromRight (120).withSizeKeepingCentre (120, controlHeight));
    header.removeFromRight (8);
    agentButton.setBounds (header.removeFromRight (180).withSizeKeepingCentre (180, controlHeight));
    header.removeFromRight (12);
    statusPill = header.withSizeKeepingCentre (header.getWidth(), controlHeight);
    r.removeFromTop (16);

    // Conversación con el batería: columna a la derecha; el resto se queda con lo que sobra
    if (agentPanel.isVisible())
    {
        agentPanel.setBounds (r.removeFromRight (agentWidth));
        r.removeFromRight (agentGap);
    }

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
}

// ---------------------------------------------------------------------------
void DrummerEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    agentPanel.refresh();
    refreshSong();
}

void DrummerEditor::refreshPrimaryAction()
{
    // Destaca lo siguiente que hay que hacer: analizar (sin toma o con otro tempo) o arrastrar el MIDI
    const auto& a = proc.getAnalysis();
    const bool needsAnalysis = ! a.isValid() || std::abs (a.bpm - proc.host.bpm.load()) > 0.05;
    analyseButton.setColour (juce::TextButton::buttonColourId, needsAnalysis ? theme::accent : theme::button);
    analyseButton.setColour (juce::TextButton::textColourOffId, needsAnalysis ? theme::onAccent : theme::text);
    dragButton.repaint();
}

void DrummerEditor::showAgent (bool show)
{
    if (agentPanel.isVisible() == show)
        return;
    // La ventana crece para el chat en vez de taparle sitio al panel
    const int extra = show ? agentWidth + agentGap : -(agentWidth + agentGap);
    agentPanel.setVisible (show);
    if (show)
        setResizeLimits (minWidth + agentWidth + agentGap, minHeight, maxWidth + agentWidth + agentGap, maxHeight);
    setSize (getWidth() + extra, getHeight());
    if (! show)
        setResizeLimits (minWidth, minHeight, maxWidth, maxHeight);
    resized();
    if (show)
        agentPanel.grabKeyboardFocus();
}

void DrummerEditor::refreshSong()
{
    const auto& a = proc.getAnalysis();
    const auto st = proc.getStatus();
    if (! a.isValid())
        selectedSection = 0;
    selectedSection = juce::jlimit (0, juce::jmax (0, (int) a.sections.size() - 1), selectedSection);

    songView.setEmptyMessage (st == DrummerProcessor::Status::Analysing
                                  ? i18n::tr ("Analysing the take...")
                                  : i18n::tr ("Drop your take here (or a bounce from bar 1) and the drums will follow it.") + "\n"
                                        + i18n::tr ("Use the same tempo as in Ableton: the analysis reads the song's tempo."));
    songView.setSong (a.isValid() ? &a : nullptr, proc.getPerformance(), selectedSection);

    if (a.isValid())
    {
        fileLabel.setText (a.fileName, juce::dontSendNotification);
        const int secs = juce::roundToInt (a.durationSeconds);
        infoLabel.setText (i18n::tr ("%1 \xc2\xb7 %2 bars \xc2\xb7 %3 BPM", juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2),
                                     a.numBars, juce::String (a.bpm, 1)),
                           juce::dontSendNotification);
    }
    else
    {
        fileLabel.setText (i18n::tr ("No take"), juce::dontSendNotification);
        infoLabel.setText ({}, juce::dontSendNotification);
    }
    refreshSection();
    refreshPrimaryAction();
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
    sectionName.setText (i18n::tr (roleName (s.role)), juce::dontSendNotification);
    const int first = (int) proc.params.getRawParameterValue ("startBar")->load() + s.firstBar;
    sectionRange.setText (s.numBars == 1 ? i18n::tr ("Bar %1", first) : i18n::tr ("Bars %1\xe2\x80\x93%2", first, first + s.numBars - 1), juce::dontSendNotification);
    sectionEnergy = s.energy;

    juce::String groove = "-";
    if (auto perf = proc.getPerformance())
        if (juce::isPositiveAndBelow (selectedSection, (int) perf->sections.size()))
            groove = grooveLabelFor (perf->sections[(size_t) selectedSection].grooveName);
    grooveValue.setText (groove, juce::dontSendNotification);
    fillSwitch.setToggleState (s.fill, juce::dontSendNotification);
    crashSwitch.setToggleState (s.crash, juce::dontSendNotification);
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
        refreshPrimaryAction();
    }
}

juce::String DrummerEditor::hostStatus() const
{
    const auto& h = proc.host;
    if (! h.known.load())
        return i18n::tr ("No DAW transport \xc2\xb7 120 BPM");
    if (h.playing.load() && ! proc.isListening())
    {
        // Sonando pero sin escuchar: dice por qué, para poder arreglarlo desde Ableton
        const float peak = proc.sidechain.peak.exchange (0.0f);
        if (proc.sidechain.channels.load() == 0)
            return i18n::tr ("Sidechain off: pick the take's track in the plugin's Sidechain");
        if (peak < 1.0e-4f)
            return i18n::tr ("The sidechain is silent: check the take's track and Pre FX");
    }
    if (proc.isListening())
    {
        const int secs = (int) proc.getRecorder().recordedSeconds();
        return i18n::tr ("Listening to the sidechain \xc2\xb7 %1", juce::String::formatted ("%d:%02d", secs / 60, secs % 60));
    }
    auto s = i18n::tr ("Synced to Ableton \xc2\xb7 %1 BPM \xc2\xb7 %2/%3", juce::String (h.bpm.load(), 1), h.numerator.load(), h.denominator.load());
    const auto& a = proc.getAnalysis();
    if (a.isValid() && std::abs (a.bpm - h.bpm.load()) > 0.05 && ! proc.getAudioFile().existsAsFile())
        s = i18n::tr ("Tempo changed (%1 \xe2\x86\x92 %2 BPM): play the song again", juce::String (a.bpm, 1), juce::String (h.bpm.load(), 1));
    else if (a.isValid() && std::abs (a.bpm - h.bpm.load()) > 0.05)
        s = i18n::tr ("Tempo changed (%1 \xe2\x86\x92 %2 BPM): press Analyse", juce::String (a.bpm, 1), juce::String (h.bpm.load(), 1));
    return s;
}

void DrummerEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> (i18n::tr ("Choose the take or the song bounce"),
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

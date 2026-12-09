#include "PluginEditor.h"
#include "i18n/Strings.h"

namespace
{
void styleLabel (juce::Label& l, juce::Font f, juce::Colour c)
{
    l.setFont (f);
    l.setColour (juce::Label::textColourId, c);
    l.setJustificationType (juce::Justification::centredLeft);
    l.setInterceptsMouseClicks (false, false);
}
} // namespace

// ---------------------------------------------------------------------------
void DrummerEditor::DragMidiButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    // Con batería lista es la acción principal (relleno); antes, un hueco punteado y apagado
    const bool ready = editor.proc.getPerformance() != nullptr && ! editor.proc.getPerformance()->hits.empty();
    auto c = theme::muted;
    if (ready)
    {
        g.setColour (isMouseOver() ? theme::accent.brighter (0.1f) : theme::accent);
        g.fillRoundedRectangle (r, theme::radius);
        c = theme::onAccent;
    }
    else
    {
        juce::Path border;
        border.addRoundedRectangle (r, theme::radius);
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
        editor.showMessage (i18n::tr ("Play the song first so the drummer can listen to it"), 90);
}

void DrummerEditor::DragMidiButton::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
    {
        const int bar = (int) editor.proc.params.getRawParameterValue (paramid::startBar)->load();
        editor.showMessage (i18n::tr ("Drag it onto a MIDI track in Ableton, at bar %1", bar), 120);
    }
    dragging = false;
}

void DrummerEditor::CopyConnectButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (isMouseOver())
    {
        g.setColour (theme::button);
        g.fillEllipse (r.reduced (1.0f));
    }
    // Dos hojas: la de detrás asoma por arriba y a la izquierda
    const auto icon = r.withSizeKeepingCentre (12.0f, 14.0f);
    const float x = icon.getX(), y = icon.getY();
    juce::Path back;
    back.startNewSubPath (x, y + 10.0f);
    back.lineTo (x, y + 1.5f);
    back.quadraticTo (x, y, x + 1.5f, y);
    back.lineTo (x + 8.0f, y);
    juce::Path front;
    front.addRoundedRectangle (x + 3.0f, y + 3.0f, 9.0f, 11.0f, 1.5f);
    g.setColour (isMouseOver() ? theme::text : theme::muted);
    const juce::PathStrokeType stroke (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.strokePath (back, stroke);
    g.strokePath (front, stroke);
}

void DrummerEditor::CopyConnectButton::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition()))
        return;
    editor.showConnectMenu();
}

juce::String DrummerEditor::bridgePath()
{
    // El instalador deja el puente para todos los usuarios; compilado a mano, va en la carpeta del usuario
    const juce::File shared ("/Library/Application Support/Ghost Drummer/bin/ghost-drummer-mcp");
    const auto own = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                         .getChildFile ("Application Support/Ghost Drummer/bin/ghost-drummer-mcp");
    return (shared.existsAsFile() || ! own.existsAsFile() ? shared : own).getFullPathName();
}

void DrummerEditor::copyConnectRequest()
{
    // Va en inglés, como todo lo que lee un agente. Los agentes en sandbox no pueden cambiar su
    // configuración: que den el comando exacto en vez de rendirse.
    juce::SystemClipboard::copyTextToClipboard (
        "Add a local MCP server (stdio) named \"ghost-drummer\" for the current user. Its command is: \""
        + bridgePath() + "\" (no arguments). If you can't change your own configuration, "
        "give me the exact command to run in my terminal.");
    showMessage (i18n::tr ("Copied: paste it in your agent's chat"), 120);
}

void DrummerEditor::showConnectMenu()
{
    // Los agentes instalados en este Mac se conectan con un clic; para los demás, el texto copiado
    const auto found = agents::detect (juce::File::getSpecialLocation (juce::File::userHomeDirectory),
                                       mcpName, bridgePath());
    if (found.empty())
    {
        copyConnectRequest();
        return;
    }
    juce::PopupMenu menu;
    menu.setLookAndFeel (&lnf);
    menu.addSectionHeader (i18n::tr ("Connect Ghost Drummer to"));
    for (size_t i = 0; i < found.size(); ++i)
        menu.addItem ((int) i + 1, found[i].agent->name, true, found[i].connected);
    menu.addSeparator();
    menu.addItem (copyItem, i18n::tr ("Copy the request for another agent"));

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&copyButton),
                        [safe = juce::Component::SafePointer<DrummerEditor> (this), found] (int id)
                        {
                            if (safe == nullptr || id == 0)
                                return;
                            if (id == copyItem)
                                return safe->copyConnectRequest();
                            const auto& f = found[(size_t) id - 1];
                            const juce::String name (f.agent->name);
                            if (agents::connect (f, mcpName, bridgePath()).wasOk())
                                return safe->showMessage (i18n::tr ("Added to %1: restart it so it loads Ghost Drummer", name), 240);
                            safe->copyConnectRequest();
                            safe->showMessage (i18n::tr ("Couldn't change %1's settings. The request is copied: paste it in its chat", name), 240);
                        });
}

// ---------------------------------------------------------------------------
DrummerEditor::DrummerEditor (DrummerProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    agentNoteShown = proc.getAgentNote().serial; // al abrir la ventana no se destaca lo de antes
    setLookAndFeel (&lnf);

    addAndMakeVisible (dragButton);
    dragButton.setTitle (i18n::tr ("Drag MIDI to Ableton"));
    addChildComponent (copyButton);
    copyButton.setTitle (i18n::tr ("Connect your agent"));
    agentWasConnected = proc.isAgentConnected();
    copyButton.setVisible (! agentWasConnected);

    addAndMakeVisible (listenButton);
    listenButton.onClick = [this] { proc.setListenEnabled (! proc.isListenEnabled()); };
    updateListenButton();

    for (auto* l : { &fileLabel, &infoLabel })
        addAndMakeVisible (l);
    styleLabel (fileLabel, theme::title (15.0f), theme::text);
    styleLabel (infoLabel, theme::mono (12.0f), theme::muted);

    addAndMakeVisible (songView);
    songView.setTitle (i18n::tr ("Song"));

    setFocusContainerType (FocusContainerType::keyboardFocusContainer);

    proc.addChangeListener (this);
    lastHostStatus = hostStatus();
    refreshSong();

    setResizable (true, true);
    setResizeLimits (860, 480, 1800, 1100);
    setSize (1100, 600);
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
    theme::drawGhost (g, { 20.0f, 24.0f, 36.0f, 40.0f });

    g.setColour (theme::text);
    g.setFont (theme::title (20.0f));
    g.drawText ("Ghost Drummer", 68, 24, 200, 24, juce::Justification::centredLeft);
    const auto titleWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (theme::title (20.0f), "Ghost Drummer"));
    g.setColour (theme::muted);
    g.setFont (theme::mono (11.0f));
    // La versión, para saber qué instalador tiene cada uno cuando algo falla
    g.drawText ("v" JucePlugin_VersionString, 68 + titleWidth + 8, 24, 60, 24, juce::Justification::centredLeft);
    g.drawText (i18n::tr ("Kit: DRSKit") + juce::String::fromUTF8 (" \xc2\xb7 ") + i18n::tr ("12 pieces"), 68, 48, 200, 16, juce::Justification::centredLeft);

    // Estado: qué está haciendo el batería
    g.setColour (theme::panel);
    g.fillRoundedRectangle (statusPill.toFloat(), theme::radius);
    const auto st = proc.getStatus();
    const bool listening = proc.isListening();
    const auto dot = st == DrummerProcessor::Status::Error ? theme::danger
                   : st == DrummerProcessor::Status::Analysing || listening ? theme::accent
                   : proc.host.known.load() ? theme::teal : theme::muted;
    auto pill = statusPill.reduced (14, 0);
    g.setColour (dot);
    g.fillEllipse (pill.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat());
    pill.removeFromLeft (10);
    g.setColour (st == DrummerProcessor::Status::Error ? theme::danger : listening ? theme::text : theme::muted);
    g.setFont (theme::mono (12.0f));
    const auto text = transientTicks > 0 ? transientMessage
                    : st == DrummerProcessor::Status::Analysing || st == DrummerProcessor::Status::Error ? proc.getStatusText()
                    : lastHostStatus; // se calcula en el timer: hostStatus() consume el pico del sidechain
    g.drawFittedText (text, pill, juce::Justification::centredLeft, 2, 1.0f);

    // Superficies continuas: la canción y el pie se separan sin tarjetas anidadas.
    g.setColour (theme::border);
    g.fillRect (songPanel.getX(), songPanel.getY(), songPanel.getWidth(), 1);
    g.fillRect (agentPanel.getX(), agentPanel.getY(), agentPanel.getWidth(), 1);

    // Leyenda del panel de canción
    if (proc.getAnalysis().isValid())
    {
        auto legend = juce::Rectangle<int> (songPanel.getRight() - 260, songPanel.getY() + 16, 240, 22);
        g.setFont (theme::body (12.0f));
        g.setColour (theme::teal);
        g.fillRect (legend.getX(), legend.getCentreY() - 1, 10, 2);
        g.setColour (theme::muted);
        g.drawText (i18n::tr ("Take accents"), legend.getX() + 16, legend.getY(), 110, legend.getHeight(), juce::Justification::centredLeft);
        g.setColour (theme::accent);
        g.fillRoundedRectangle ((float) legend.getX() + 140.0f, (float) legend.getCentreY() - 5.0f, 10.0f, 10.0f, 2.0f);
        g.setColour (theme::muted);
        g.drawText (i18n::tr ("Energy"), legend.getX() + 156, legend.getY(), 84, legend.getHeight(), juce::Justification::centredLeft);
    }

    // Agente: la conversación que maneja al batería, por MCP
    auto agent = agentPanel.reduced (20, 0);
    g.setColour (theme::text);
    g.setFont (theme::title (15.0f));
    g.drawText (i18n::tr ("Agent"), agent.removeFromLeft (90), juce::Justification::centredLeft);
    const bool connected = proc.isAgentConnected();
    const bool ready = proc.isMcpListening();
    g.setColour (connected ? theme::teal : ready ? theme::muted : theme::danger);
    g.fillEllipse (agent.removeFromLeft (8).withSizeKeepingCentre (8, 8).toFloat());
    agent.removeFromLeft (10);
    g.setFont (theme::mono (12.0f));
    g.setColour (connected ? theme::text : theme::muted);
    g.drawText (connected ? i18n::tr ("Agent connected") : ready ? i18n::tr ("No agent connected") : i18n::tr ("MCP unavailable"),
                agent.removeFromLeft (200), juce::Justification::centredLeft);
    if (copyButton.isVisible())
        agent.removeFromRight (copyButton.getWidth() + 8);
    const auto& note = proc.getAgentNote();
    if (note.text.isNotEmpty())
    {
        // Lo último que ha cambiado el agente
        g.setColour (theme::accent);
        g.setFont (theme::strong (13.0f));
        g.drawFittedText (i18n::tr ("Last change: %1", note.text), agent.reduced (0, 8), juce::Justification::centredRight, 2, 1.0f);
        return;
    }
    g.setColour (theme::muted);
    g.setFont (theme::body (13.0f));
    g.drawFittedText (connected ? i18n::tr ("Style, intensity, fills and everything else are changed from the conversation.")
                                : i18n::tr ("Connect your agent"),
                      agent.reduced (0, 8), juce::Justification::centredRight, 2, 1.0f);
}

void DrummerEditor::resized()
{
    auto r = getLocalBounds().reduced (20);

    // Cabecera: título | estado | arrastrar MIDI
    auto header = r.removeFromTop (48);
    header.removeFromLeft (260);
    dragButton.setBounds (header.removeFromRight (220).withSizeKeepingCentre (220, 40));
    header.removeFromRight (12);
    listenButton.setBounds (header.removeFromRight (150).withSizeKeepingCentre (150, 40));
    header.removeFromRight (12);
    statusPill = header.withSizeKeepingCentre (header.getWidth(), 40);
    r.removeFromTop (16);

    // Agente, abajo
    agentPanel = r.removeFromBottom (56);
    copyButton.setBounds (agentPanel.reduced (16, 0).removeFromRight (32).withSizeKeepingCentre (32, 32));
    r.removeFromBottom (16);

    // Canción
    songPanel = r;
    auto song = songPanel.reduced (16);
    auto songHeader = song.removeFromTop (26);
    fileLabel.setBounds (songHeader.removeFromLeft (160));
    infoLabel.setBounds (songHeader.removeFromLeft (juce::jmax (0, songHeader.getWidth() - 252)));
    song.removeFromTop (12);
    songView.setBounds (song);
}

// ---------------------------------------------------------------------------
void DrummerEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshSong();
}

void DrummerEditor::showMessage (const juce::String& text, int ticks)
{
    transientMessage = text;
    transientTicks = ticks;
    repaint (statusPill);
}

void DrummerEditor::updateListenButton()
{
    const bool on = proc.isListenEnabled();
    listenButton.setButtonText (on ? i18n::tr ("Pause listening") : i18n::tr ("Resume listening"));
}

void DrummerEditor::refreshSong()
{
    updateListenButton();
    const auto& a = proc.getAnalysis();
    const auto st = proc.getStatus();

    songView.setEmptyMessage (st == DrummerProcessor::Status::Analysing
                                  ? i18n::tr ("Analysing the take...")
                                  : i18n::tr ("In this plugin's Sidechain, pick the track with your take and play the song from bar 1.") + "\n"
                                        + i18n::tr ("When you stop, the drummer plays along."));
    songView.setSong (a.isValid() ? &a : nullptr, proc.getPerformance());

    if (a.isValid())
    {
        fileLabel.setText (a.fileName, juce::dontSendNotification);
        const int secs = juce::roundToInt (a.durationSeconds);
        // El estilo se cambia desde la conversación: aquí solo se ve cuál suena
        const auto* style = proc.params.getParameter (paramid::style);
        infoLabel.setText (i18n::tr ("%1 \xc2\xb7 %2 bars \xc2\xb7 %3 BPM", juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2),
                                     a.numBars, juce::String (a.bpm, 1))
                               + juce::String::fromUTF8 (" \xc2\xb7 ") + style->getCurrentValueAsText(),
                           juce::dontSendNotification);
    }
    else
    {
        fileLabel.setText (i18n::tr ("No take yet"), juce::dontSendNotification);
        infoLabel.setText ({}, juce::dontSendNotification);
    }
    dragButton.repaint();
    repaint();
}

void DrummerEditor::timerCallback()
{
    if (transientTicks > 0 && --transientTicks == 0)
        repaint (statusPill);

    std::optional<double> beat;
    if (proc.host.playing.load())
        beat = proc.host.ppq.load();
    songView.setPlayheadBeat (beat);

    if (const auto& note = proc.getAgentNote(); note.serial != agentNoteShown)
    {
        agentNoteShown = note.serial;
        songView.flash (note.fromBar, note.toBar);
        repaint (agentPanel);
    }

    if (const bool connected = proc.isAgentConnected(); connected != agentWasConnected)
    {
        agentWasConnected = connected;
        copyButton.setVisible (! connected);
        repaint (agentPanel);
    }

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
        return i18n::tr ("No DAW transport \xc2\xb7 120 BPM");
    if (! proc.isListenEnabled())
        return i18n::tr ("Listening paused: the drums stay as they are");
    if (h.playing.load() && ! proc.isListening() && ! proc.getAnalysis().isValid())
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
    const auto& a = proc.getAnalysis();
    if (a.isValid() && std::abs (a.bpm - h.bpm.load()) > 0.05)
        return i18n::tr ("Tempo changed (%1 \xe2\x86\x92 %2 BPM): play the song again", juce::String (a.bpm, 1), juce::String (h.bpm.load(), 1));
    if (! a.isValid())
        return i18n::tr ("Waiting for the song \xc2\xb7 %1 BPM \xc2\xb7 %2/%3", juce::String (h.bpm.load(), 1), h.numerator.load(), h.denominator.load());
    return i18n::tr ("Synced to Ableton \xc2\xb7 %1 BPM \xc2\xb7 %2/%3", juce::String (h.bpm.load(), 1), h.numerator.load(), h.denominator.load());
}


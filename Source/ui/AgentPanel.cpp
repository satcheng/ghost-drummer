#include "AgentPanel.h"
#include "Theme.h"
#include "PluginProcessor.h"

AgentPanel::AgentPanel (DrummerProcessor& p) : proc (p)
{
    title.setText (juce::String::fromUTF8 ("Hablar con el batería"), juce::dontSendNotification);
    title.setFont (theme::title (17.0f));
    status.setFont (theme::body (12.5f));
    status.setColour (juce::Label::textColourId, theme::muted);
    noLicense.setText (juce::String::fromUTF8 ("Para hablar con el batería hace falta activar tu licencia: "
                                               "el saldo para las conversaciones va asociado a ella."),
                       juce::dontSendNotification);
    noLicense.setFont (theme::body (13.0f));
    noLicense.setJustificationType (juce::Justification::topLeft);

    history.setMultiLine (true, true);
    history.setReadOnly (true);
    history.setCaretVisible (false);
    history.setScrollbarsShown (true);
    history.setFont (theme::body (14.0f));
    history.setColour (juce::TextEditor::backgroundColourId, theme::lane);

    input.setTextToShowWhenEmpty (juce::String::fromUTF8 ("Ej.: en el estribillo dale más caña"), theme::muted);
    input.setFont (theme::body (14.0f));
    input.onReturnKey = [this] { send(); };

    sendButton.setButtonText ("Enviar");
    sendButton.onClick = [this] { send(); };
    creditsButton.setButtonText ("Recargar saldo");
    creditsButton.onClick = [this] { proc.openCreditsPage(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };

    for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &status, (juce::Component*) &noLicense,
                                (juce::Component*) &history, (juce::Component*) &input, (juce::Component*) &sendButton,
                                (juce::Component*) &creditsButton, (juce::Component*) &closeButton })
        addAndMakeVisible (c);
    refresh();
}

void AgentPanel::refresh()
{
    const bool licensed = proc.canTalkToDrummer();
    noLicense.setVisible (! licensed);
    for (juce::Component* c : { (juce::Component*) &history, (juce::Component*) &input, (juce::Component*) &sendButton,
                                (juce::Component*) &creditsButton })
        c->setVisible (licensed);

    const auto& chat = proc.getChat();
    if (chat.size() != shownLines)
    {
        shownLines = chat.size();
        history.clear();
        for (auto& line : chat)
        {
            history.setColour (juce::TextEditor::textColourId, line.fromDrummer ? theme::accent : theme::muted);
            history.insertTextAtCaret (line.fromDrummer ? juce::String::fromUTF8 ("Batería\n") : juce::String::fromUTF8 ("Tú\n"));
            history.setColour (juce::TextEditor::textColourId, theme::text);
            history.insertTextAtCaret (line.text + "\n\n");
        }
        history.moveCaretToEnd();
    }

    const bool thinking = proc.isDrummerThinking();
    input.setEnabled (! thinking);
    sendButton.setEnabled (! thinking);
    // Sin saldo, el botón de recarga se resalta
    const bool needsCredit = proc.drummerNeedsCredit();
    creditsButton.setColour (juce::TextButton::buttonColourId, needsCredit ? theme::accent : theme::button);
    creditsButton.setColour (juce::TextButton::textColourOffId, needsCredit ? theme::onAccent : theme::text);

    const auto balance = proc.getDrummerBalance();
    status.setText (thinking ? juce::String::fromUTF8 ("El batería está pensando…")
                             : balance.isNotEmpty() ? "Saldo: " + balance : juce::String(),
                    juce::dontSendNotification);
}

void AgentPanel::send()
{
    const auto text = input.getText().trim();
    if (text.isEmpty() || proc.isDrummerThinking())
        return;
    input.clear();
    proc.askDrummer (text);
}

void AgentPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (theme::panel);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (theme::buttonEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
}

void AgentPanel::resized()
{
    auto r = getLocalBounds().reduced (16);
    auto top = r.removeFromTop (28);
    closeButton.setBounds (top.removeFromRight (70));
    title.setBounds (top);
    r.removeFromTop (8);

    noLicense.setBounds (r.withHeight (90));

    auto bottom = r.removeFromBottom (30);
    creditsButton.setBounds (bottom.removeFromRight (140));
    status.setBounds (bottom);
    r.removeFromBottom (8);

    auto row = r.removeFromBottom (34);
    sendButton.setBounds (row.removeFromRight (80));
    row.removeFromRight (8);
    input.setBounds (row);
    r.removeFromBottom (8);
    history.setBounds (r);
}

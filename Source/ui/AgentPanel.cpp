#include "AgentPanel.h"
#include "Theme.h"
#include "agent/Session.h"
#include "i18n/Strings.h"

namespace
{
// Gasto aproximado en dólares con los precios de Claude Opus 5.5 (por millón de tokens):
// entrada 4, salida 20, lectura de caché 0,20, escritura de caché 5
double costUsd (const agent::Usage& u)
{
    return ((double) u.input * 4.0 + (double) u.output * 20.0 + (double) u.cacheRead * 0.2 + (double) u.cacheWrite * 5.0) / 1.0e6;
}
} // namespace

AgentPanel::AgentPanel (agent::Session& s) : session (s)
{
    title.setText (i18n::tr ("Talk to the drummer"), juce::dontSendNotification);
    title.setFont (theme::title (17.0f));
    status.setFont (theme::body (12.5f));
    status.setColour (juce::Label::textColourId, theme::muted);
    keyHelp.setText (i18n::tr ("To talk to the drummer you need an Anthropic API key (console.anthropic.com). "
                               "It is stored only on this computer, never in the project."),
                     juce::dontSendNotification);
    keyHelp.setFont (theme::body (13.0f));
    keyHelp.setJustificationType (juce::Justification::topLeft);

    history.setMultiLine (true, true);
    history.setReadOnly (true);
    history.setCaretVisible (false);
    history.setScrollbarsShown (true);
    history.setFont (theme::body (14.0f));
    history.setColour (juce::TextEditor::backgroundColourId, theme::lane);

    input.setTextToShowWhenEmpty (i18n::tr ("E.g. hit harder in the chorus"), theme::muted);
    input.setFont (theme::body (14.0f));
    input.onReturnKey = [this] { send(); };

    keyInput.setPasswordCharacter ((juce::juce_wchar) 0x2022);
    keyInput.setTextToShowWhenEmpty ("sk-ant-...", theme::muted);
    keyInput.onReturnKey = [this] { keyButton.triggerClick(); };

    sendButton.setButtonText (i18n::tr ("Send"));
    sendButton.onClick = [this] { send(); };
    keyButton.setButtonText (i18n::tr ("Save key"));
    keyButton.onClick = [this]
    {
        session.setKey (keyInput.getText());
        keyInput.clear();
        editingKey = false;
        refresh();
    };
    changeKeyButton.setButtonText (i18n::tr ("Change key"));
    changeKeyButton.onClick = [this] { editingKey = true; refresh(); };
    newButton.setButtonText (i18n::tr ("New conversation"));
    newButton.setTooltip (i18n::tr ("Forget the conversation so each message costs little again"));
    newButton.onClick = [this] { session.newConversation(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };

    for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &status, (juce::Component*) &keyHelp,
                                (juce::Component*) &history, (juce::Component*) &input, (juce::Component*) &keyInput,
                                (juce::Component*) &sendButton, (juce::Component*) &keyButton,
                                (juce::Component*) &changeKeyButton, (juce::Component*) &newButton,
                                (juce::Component*) &closeButton })
        addAndMakeVisible (c);
    refresh();
}

void AgentPanel::showKeyForm (bool show)
{
    keyHelp.setVisible (show);
    keyInput.setVisible (show);
    keyButton.setVisible (show);
    history.setVisible (! show);
    input.setVisible (! show);
    sendButton.setVisible (! show);
    changeKeyButton.setVisible (! show);
    newButton.setVisible (! show);
}

void AgentPanel::refresh()
{
    showKeyForm (editingKey || ! session.hasKey());

    const auto& chat = session.lines();
    if (chat.size() != shownLines)
    {
        shownLines = chat.size();
        history.clear();
        for (auto& line : chat)
        {
            history.setColour (juce::TextEditor::textColourId, line.fromDrummer ? theme::accent : theme::muted);
            history.insertTextAtCaret ((line.fromDrummer ? i18n::tr ("Drummer") : i18n::tr ("You")) + "\n");
            history.setColour (juce::TextEditor::textColourId, theme::text);
            history.insertTextAtCaret (line.text + "\n\n");
        }
        history.moveCaretToEnd();
    }

    const bool thinking = session.isThinking();
    input.setEnabled (! thinking);
    sendButton.setEnabled (! thinking);
    newButton.setEnabled (! thinking && ! chat.empty());
    const auto cost = costUsd (session.usage());
    status.setText (thinking ? i18n::tr ("The drummer is thinking\xe2\x80\xa6")
                             : cost > 0.0 ? i18n::tr ("Spent this session: ~$%1", juce::String (cost, 3))
                                          : juce::String(),
                    juce::dontSendNotification);
}

void AgentPanel::send()
{
    const auto text = input.getText().trim();
    if (text.isEmpty() || session.isThinking())
        return;
    input.clear();
    session.ask (text);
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

    auto bottom = r.removeFromBottom (18);
    status.setBounds (bottom);
    r.removeFromBottom (8);

    // Formulario de la clave
    auto key = r;
    keyHelp.setBounds (key.removeFromTop (90));
    keyInput.setBounds (key.removeFromTop (32));
    key.removeFromTop (8);
    keyButton.setBounds (key.removeFromTop (32).removeFromLeft (140));

    // Conversación
    auto row = r.removeFromBottom (34);
    sendButton.setBounds (row.removeFromRight (80));
    row.removeFromRight (8);
    input.setBounds (row);
    r.removeFromBottom (8);
    auto links = r.removeFromBottom (24);
    changeKeyButton.setBounds (links.removeFromRight (120));
    links.removeFromRight (8);
    newButton.setBounds (links.removeFromRight (160));
    r.removeFromBottom (6);
    history.setBounds (r);
}

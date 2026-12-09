#include "i18n/Strings.h"

class I18nTests : public juce::UnitTest
{
public:
    I18nTests() : juce::UnitTest ("Idioma", "GhostDrummer") {}

    void runTest() override
    {
        beginTest ("En inglés el texto sale tal cual, con los argumentos");
        i18n::setLanguage ("en");
        expectEquals (i18n::tr ("Bars %1\xe2\x80\x93%2", 3, 10), juce::String::fromUTF8 ("Bars 3\xe2\x80\x93" "10"));

        beginTest ("En español se traduce, con tildes y signos");
        i18n::setLanguage ("es");
        expectEquals (i18n::tr ("Agent"), juce::String ("Agente"));
        expectEquals (i18n::tr ("Energy"), juce::String::fromUTF8 ("Energ\xc3\xad" "a"));
        expectEquals (i18n::tr ("Synced to Ableton \xc2\xb7 %1 BPM \xc2\xb7 %2/%3", "110.0", 4, 4),
                      juce::String::fromUTF8 ("Sincronizado con Ableton \xc2\xb7 110.0 BPM \xc2\xb7 4/4"));
        expect (i18n::tr ("Sidechain off: pick the take's track in the plugin's Sidechain").startsWith ("Sidechain apagado"),
                "los apóstrofos de la tabla se leen bien");

        beginTest ("Un texto sin traducción sale en inglés");
        expectEquals (i18n::tr ("Not in the table"), juce::String ("Not in the table"));

        i18n::setLanguage ("en");
    }
};

static I18nTests i18nTests;

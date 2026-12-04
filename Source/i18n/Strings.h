#pragma once
#include <juce_core/juce_core.h>

// Textos de la interfaz: se escriben en inglés y tr() devuelve la traducción del idioma elegido
// (por defecto, el del sistema). Las traducciones están en Spanish.cpp.
//
// No usa TRANS ni LocalisedStrings::setCurrentMappings: eso cambia una tabla global del proceso
// y, dentro de Ableton, afectaría a otros plugins hechos con JUCE.
namespace i18n
{
// "en" o "es". Vacío: el idioma del sistema. Se llama antes de crear la interfaz (o en los tests).
void setLanguage (const juce::String& code);
juce::String language();

juce::String tr (const juce::String& english);

// Los literales se leen como UTF-8 (pueden llevar «·», «–» o «→»)
inline juce::String tr (const char* english) { return tr (juce::String::fromUTF8 (english)); }

// tr() con %1, %2... sustituidos por los argumentos
template <typename... Args>
juce::String tr (const char* english, const Args&... args)
{
    auto text = tr (english);
    int i = 1;
    ((text = text.replace ("%" + juce::String (i++), juce::String (args))), ...);
    return text;
}

// Tabla de traducción al español, en el formato de juce::LocalisedStrings
juce::String spanishTable();
} // namespace i18n

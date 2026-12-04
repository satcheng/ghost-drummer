#include "Strings.h"

namespace i18n
{
namespace
{
juce::String& currentCode()
{
    static juce::String code;
    return code;
}

juce::String systemLanguage()
{
    return juce::SystemStats::getUserLanguage().substring (0, 2).toLowerCase() == "es" ? "es" : "en";
}

const juce::LocalisedStrings& spanish()
{
    static const juce::LocalisedStrings table (spanishTable(), false);
    return table;
}
} // namespace

void setLanguage (const juce::String& code)
{
    currentCode() = code;
}

juce::String language()
{
    return currentCode().isNotEmpty() ? currentCode() : systemLanguage();
}

juce::String tr (const juce::String& english)
{
    return language() == "es" ? spanish().translate (english) : english;
}
} // namespace i18n

#pragma once
#include "analysis/SongAnalysis.h"
#include "i18n/Strings.h"

// Nombre de un cambio por tramo para la interfaz, traducido
inline juce::String editLabel (const Edit& e)
{
    switch (e.action)
    {
        case EditAction::Stop:        return i18n::tr ("Stop");
        case EditAction::Silence:     return i18n::tr ("Silence");
        case EditAction::KickOnly:    return i18n::tr ("Kick only");
        case EditAction::CymbalsOnly: return i18n::tr ("Cymbals only");
        case EditAction::NoSnare:     return i18n::tr ("No snare");
        case EditAction::Crash:       return i18n::tr ("Crash");
        case EditAction::Fill:        return i18n::tr ("Fill");
        case EditAction::Dynamics:    return e.amount >= 0.0f ? i18n::tr ("Louder") : i18n::tr ("Softer");
        case EditAction::CountIn:     return i18n::tr ("Count-in");
        case EditAction::LeadIn:      return i18n::tr ("Lead-in");
        default:                      return {};
    }
}

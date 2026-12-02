#include "Strings.h"

// Traducción al español de los textos de la interfaz (formato de juce::LocalisedStrings).
// La clave es el texto en inglés tal cual aparece en el código; %1, %2... se sustituyen después.
// Un texto sin traducir se ve en inglés: Tests/I18nTests.cpp comprueba que no falte ninguno.
namespace i18n
{
juce::String spanishTable()
{
    return juce::String::fromUTF8 (R"tr(
language: Spanish
countries: es mx ar co cl pe ve uy ec bo py cr pa do gt hn sv ni cu pr

"Drag MIDI to Ableton" = "Arrastrar MIDI a Ableton"
"Energy" = "Energía"
"Kit: Big Rusty" = "Kit: Big Rusty"
"12 pieces" = "12 piezas"
"Take accents" = "Acentos de la toma"
"Analysing the take..." = "Analizando la toma..."
"%1 · %2 bars · %3 BPM" = "%1 · %2 compases · %3 BPM"
"No DAW transport · 120 BPM" = "Sin transporte del DAW · 120 BPM"
"Synced to Ableton · %1 BPM · %2/%3" = "Sincronizado con Ableton · %1 BPM · %2/%3"
"Can't read %1 (use WAV, AIFF, FLAC, MP3 or OGG)" = "No se puede leer %1 (usa WAV, AIFF, FLAC, MP3 u OGG)"
"The audio is too short to analyse" = "El audio es demasiado corto para analizarlo"
"Only 4/4 for now: the song is in %1/%2" = "De momento solo 4/4: la canción está en %1/%2"
"Analysing %1 at %2 BPM..." = "Analizando %1 a %2 BPM..."
"%1 · %2 bars · %3 sections" = "%1 · %2 compases · %3 secciones"
"The audio format is not valid" = "El formato del audio no es válido"
"The audio has %1 channels: at most %2 can be analysed" = "El audio tiene %1 canales: como mucho se analizan %2"
"The audio is longer than %1 minutes" = "El audio dura más de %1 minutos"
"Sections" = "Secciones"
"Take" = "Toma"
"Crash · toms" = "Crash · toms"
"Cymbals" = "Platos"
"Snare" = "Caja"
"Kick" = "Bombo"
"Listening to the sidechain · %1" = "Escuchando el sidechain · %1"
"Analysing what it heard at %1 BPM..." = "Analizando lo escuchado a %1 BPM..."
"Tempo changed (%1 → %2 BPM): play the song again" = "El tempo ha cambiado (%1 → %2 BPM): vuelve a reproducir la canción"
"Sidechain off: pick the take's track in the plugin's Sidechain" = "Sidechain apagado: elige la pista de la toma en el Sidechain del plugin"
"The sidechain is silent: check the take's track and Pre FX" = "El sidechain no recibe sonido: revisa la pista de la toma y Pre FX"
"Play the song first so the drummer can listen to it" = "Primero reproduce la canción para que el batería la escuche"
"Drag it onto a MIDI track in Ableton, at bar %1" = "Arrástralo a una pista MIDI de Ableton, en el compás %1"
"Song" = "Canción"
"In this plugin's Sidechain, pick the track with your take and play the song from bar 1." = "En el Sidechain de este plugin, elige la pista con tu toma y reproduce la canción desde el compás 1."
"No take yet" = "Aún sin toma"
"Waiting for the song · %1 BPM · %2/%3" = "Esperando la canción · %1 BPM · %2/%3"
"Agent" = "Agente"
"No agent connected" = "Ningún agente conectado"
"Style, intensity, fills and everything else are changed from the conversation." = "El estilo, la intensidad, los fills y todo lo demás se cambian desde la conversación."
"When you stop, the drummer plays along." = "Al parar, el batería toca contigo."
"Agent connected" = "Agente conectado"
"MCP unavailable" = "MCP no disponible"
"Connect it with the MCP server: ghost-drummer-mcp" = "Conéctalo con el servidor MCP: ghost-drummer-mcp"
"Intro" = "Intro"
"Verse" = "Estrofa"
"Chorus" = "Estribillo"
"Bridge" = "Puente"
"Outro" = "Final"
"Break" = "Parón"
"Part" = "Parte"
)tr");
}
} // namespace i18n

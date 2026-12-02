#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>
#include <optional>

// Lectura de la toma para analizarla. El fichero lo elige el músico pero puede venir de cualquier
// sitio: se limitan duración, canales y frecuencia para que la memoria nunca pase de unos cientos
// de MB (20 minutos a 48 kHz en mono son unos 230 MB).
namespace analysis
{
inline constexpr double maxAudioSeconds = 20.0 * 60.0;
inline constexpr int maxAudioChannels = 8;
inline constexpr double maxAnalysisRate = 48000.0; // por encima se promedia (el análisis no necesita más)

struct MonoAudio
{
    juce::AudioBuffer<float> samples;
    double sampleRate = 0.0;
};

// Mezcla a mono y baja a maxAnalysisRate o menos mientras lee, por bloques. Si el fichero no se
// puede analizar, devuelve nullopt y deja el motivo en error; si se cancela, nullopt sin error.
std::optional<MonoAudio> readMono (juce::AudioFormatReader& reader, juce::String& error,
                                   const std::function<bool()>& shouldCancel = {});
} // namespace analysis

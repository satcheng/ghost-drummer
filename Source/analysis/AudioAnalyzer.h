#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include "SongAnalysis.h"

// Análisis offline de una toma: ataques (spectral flux) por semicorchea,
// energía y rasgos por compás, y la onda para pintar. No incluye la
// estructura (ver Structure.h).
namespace analysis
{
struct Options
{
    double bpm = 120.0;
    int beatsPerBar = 4;
    std::function<bool()> shouldCancel;   // se consulta de vez en cuando
};

SongAnalysis analyze (const juce::AudioBuffer<float>& audio, double sampleRate, const Options& options);
} // namespace analysis

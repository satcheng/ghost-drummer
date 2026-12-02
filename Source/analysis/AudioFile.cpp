#include "AudioFile.h"
#include <cmath>

namespace analysis
{
std::optional<MonoAudio> readMono (juce::AudioFormatReader& reader, juce::String& error,
                                   const std::function<bool()>& shouldCancel)
{
    const double rate = reader.sampleRate;
    const int channels = (int) reader.numChannels;
    if (! std::isfinite (rate) || rate < 8000.0 || rate > 768000.0 || channels < 1)
    {
        error = juce::String::fromUTF8 ("El formato del audio no es válido");
        return std::nullopt;
    }
    if (channels > maxAudioChannels)
    {
        error = "El audio tiene " + juce::String (channels) + juce::String::fromUTF8 (" canales: como mucho se analizan ")
              + juce::String (maxAudioChannels);
        return std::nullopt;
    }
    if (reader.lengthInSamples <= 0 || (double) reader.lengthInSamples > maxAudioSeconds * rate)
    {
        error = juce::String::fromUTF8 ("El audio dura más de ") + juce::String ((int) (maxAudioSeconds / 60.0)) + " minutos";
        return std::nullopt;
    }

    // Cada «factor» muestras de entrada se promedian en una de salida
    const int factor = juce::jmax (1, (int) std::ceil (rate / maxAnalysisRate - 1.0e-9));
    const auto length = reader.lengthInSamples;
    MonoAudio out;
    out.sampleRate = rate / factor;
    out.samples.setSize (1, (int) ((length + factor - 1) / factor));
    out.samples.clear();
    auto* dest = out.samples.getWritePointer (0);

    const int blockLength = factor * 8192;
    juce::AudioBuffer<float> block (channels, blockLength);
    const float scale = 1.0f / (float) channels;
    for (juce::int64 pos = 0; pos < length; pos += blockLength)
    {
        if (shouldCancel && shouldCancel())
            return std::nullopt;
        const int n = (int) juce::jmin ((juce::int64) blockLength, length - pos);
        block.clear();
        reader.read (&block, 0, n, pos, true, true);
        for (int i = 0; i < n; i += factor)
        {
            const int count = juce::jmin (factor, n - i);
            float sum = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
            {
                const auto* x = block.getReadPointer (ch, i);
                for (int k = 0; k < count; ++k)
                    sum += x[k];
            }
            dest[(pos + i) / factor] = sum * scale / (float) count;
        }
    }
    return out;
}
} // namespace analysis

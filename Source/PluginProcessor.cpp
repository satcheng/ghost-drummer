#include "PluginProcessor.h"

BateriaVirtualAudioProcessor::BateriaVirtualAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    addParameter (volumen = new juce::AudioParameterFloat (juce::ParameterID { "volumen", 1 },
                                                           "Volumen", 0.0f, 1.5f, 0.8f));

    // Carpeta de samples: Documentos/BateriaVirtual/samples
    auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                      .getChildFile ("BateriaVirtual")
                      .getChildFile ("samples");

    missingSamples = sampler.loadSamples (folder);
    if (missingSamples.size() > 0)
        DBG ("Faltan samples: " + missingSamples.joinIntoString (", "));
}

void BateriaVirtualAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sampler.prepare (sampleRate);
}

bool BateriaVirtualAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void BateriaVirtualAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    int pos = 0;

    // Renderiza a trozos entre eventos MIDI para que cada golpe caiga en su muestra exacta
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, numSamples, meta.samplePosition);
        sampler.render (buffer, pos, t - pos);
        pos = t;

        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
            sampler.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
    }

    sampler.render (buffer, pos, numSamples - pos);
    buffer.applyGain (volumen->get());
}

juce::AudioProcessorEditor* BateriaVirtualAudioProcessor::createEditor()
{
    // Editor genérico de momento; la UI propia vendrá más adelante
    return new juce::GenericAudioProcessorEditor (*this);
}

void BateriaVirtualAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::MemoryOutputStream (destData, false).writeFloat (volumen->get());
}

void BateriaVirtualAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (sizeInBytes >= (int) sizeof (float))
        *volumen = juce::MemoryInputStream (data, (size_t) sizeInBytes, false).readFloat();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BateriaVirtualAudioProcessor();
}

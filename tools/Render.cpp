// Prueba el plugin entero sin DAW: analiza una toma con un tempo dado, simula
// el transporte de Ableton y escribe
//   - <salida>/bateria.wav: solo la batería
//   - <salida>/mezcla.wav: batería + toma
//   - <salida>/bateria.mid: lo que se exportaría a Ableton
//   - <salida>/panel.png: captura de la interfaz
//
// Uso: Render <audio> <bpm> <carpeta salida> [estilo 0-5] [compás en la captura]
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "export/MidiExport.h"

namespace
{
struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> out (f.createOutputStream().release());
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
} // namespace

int main (int argc, char* argv[])
{
    if (argc < 4)
    {
        std::cerr << "Uso: Render <audio> <bpm> <carpeta salida> [estilo 0-5] [compás en la captura]\n";
        return 1;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const auto input = cwd.getChildFile (argv[1]);
    const double bpm = juce::String (argv[2]).getDoubleValue();
    const auto outDir = cwd.getChildFile (argv[3]);
    outDir.createDirectory();

    auto proc = std::make_unique<DrummerProcessor>();
    if (argc > 4)
        if (auto* style = proc->params.getParameter ("style"))
            style->setValueNotifyingHost (style->convertTo0to1 (juce::String (argv[4]).getFloatValue()));

    // El host avisa del tempo antes de analizar (como Ableton con el transporte parado)
    FakePlayHead head;
    head.bpm = bpm;
    head.playing = false;
    proc->setPlayHead (&head);
    const double rate = 44100.0;
    const int block = 512;
    proc->setPlayConfigDetails (0, 2, rate, block);
    proc->prepareToPlay (rate, block);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    proc->processBlock (buf, midi);

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    proc->analyseFile (input);
    for (int i = 0; i < 1200 && proc->getStatus() == DrummerProcessor::Status::Analysing; ++i)
        pump (50);
    std::cout << proc->getStatusText() << " (" << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - t0) << " ms)\n";
    if (proc->getStatus() != DrummerProcessor::Status::Ready)
        return 1;
    pump (100); // regenerar tras cambiar parámetros

    const auto& a = proc->getAnalysis();
    for (auto& s : a.sections)
        std::cout << "  " << a.letterFor (s) << " " << roleName (s.role) << ": compases " << s.firstBar + 1 << "-"
                  << s.firstBar + s.numBars << ", energía " << juce::roundToInt (s.energy * 100) << "%"
                  << (s.fill ? ", fill" : "") << (s.crash ? ", crash" : "") << "\n";
    auto perf = proc->getPerformance();
    std::cout << "  " << perf->hits.size() << " golpes\n";

    // Reproducción simulada desde el compás 1
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (input));
    const int len = (int) (reader->lengthInSamples * rate / reader->sampleRate) + (int) (2 * rate);
    juce::AudioBuffer<float> drums (2, len);
    drums.clear();
    head.playing = true;
    for (int pos = 0; pos < len; pos += block)
    {
        const int n = juce::jmin (block, len - pos);
        juce::AudioBuffer<float> b (2, n);
        head.ppq = pos / rate * bpm / 60.0;
        midi.clear();
        proc->processBlock (b, midi);
        for (int ch = 0; ch < 2; ++ch)
            drums.copyFrom (ch, pos, b, ch, 0, n);
    }

    // Mezcla con la toma (si está a otra frecuencia se avisa: no se remuestrea)
    juce::AudioBuffer<float> take ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&take, 0, take.getNumSamples(), 0, true, true);
    if (std::abs (reader->sampleRate - rate) > 1.0)
        std::cout << "  Aviso: la toma va a " << reader->sampleRate << " Hz; la mezcla no la remuestrea\n";
    // Toma y batería a un nivel parecido (RMS), como en una mezcla de maqueta
    const int common = juce::jmin (take.getNumSamples(), len);
    const float drumsRms = drums.getRMSLevel (0, 0, common), takeRms = take.getRMSLevel (0, 0, common);
    const float takeGain = takeRms > 0.0f ? 1.1f * drumsRms / takeRms : 1.0f;
    juce::AudioBuffer<float> mix (drums);
    for (int ch = 0; ch < 2; ++ch)
        mix.addFrom (ch, 0, take, juce::jmin (ch, take.getNumChannels() - 1), 0, common, takeGain);
    const float peak = mix.getMagnitude (0, mix.getNumSamples());
    if (peak > 0.98f)
        mix.applyGain (0.98f / peak);

    writeWav (outDir.getChildFile ("bateria.wav"), drums, rate);
    writeWav (outDir.getChildFile ("mezcla.wav"), mix, rate);
    midiexport::writeFile (*perf, outDir.getChildFile ("bateria.mid"));

    // Captura de la interfaz con el cursor en un compás
    head.playing = true;
    head.ppq = (argc > 5 ? juce::String (argv[5]).getDoubleValue() - 1.0 : 6.0) * 4.0;
    juce::AudioBuffer<float> b (2, block);
    midi.clear();
    proc->processBlock (b, midi);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (1180, 760);
    pump (200);
    auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    auto png = outDir.getChildFile ("panel.png");
    png.deleteFile();
    juce::FileOutputStream pngOut (png);
    juce::PNGImageFormat().writeImageToStream (img, pngOut);
    editor.reset();
    proc->setPlayHead (nullptr);

    std::cout << "Escrito en " << outDir.getFullPathName() << "\n";
    return 0;
}

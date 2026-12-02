#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

// Graba lo que entra por el sidechain mientras Ableton reproduce, colocado en su sitio de la
// canción: la muestra 0 es el compás 1 de Ableton. Si se vuelve a reproducir un trozo, se
// sobrescribe; si se empieza a mitad de canción, lo anterior queda en silencio.
//
// Se guarda en mono y a 22-24 kHz (el análisis no mira por encima de 12 kHz), así que 10 minutos
// son unos 58 MB. La memoria se reserva en prepare(); write() no reserva ni bloquea.
class TakeRecorder
{
public:
    static constexpr double maxSeconds = 10.0 * 60.0;

    // Hilo de mensajes o prepareToPlay. Borra lo grabado.
    void prepare (double hostSampleRate);

    // Hilo de audio. songSample: posición del bloque en la canción, en muestras del host
    // (desde el compás 1). bpm: tempo de Ableton; si cambia, se empieza de cero.
    void write (const juce::AudioBuffer<float>& input, int64_t songSample, double bpm);

    // Hilo de mensajes
    struct Take
    {
        juce::AudioBuffer<float> samples; // mono
        double sampleRate = 0.0;
        double bpm = 0.0;
    };
    Take copy() const;        // lo grabado hasta ahora, desde el compás 1
    void clear();

    double recordedSeconds() const { return rate > 0.0 ? (double) end.load() / rate : 0.0; }
    bool heardSignal() const { return signal.load(); }
    int generation() const { return version.load(); } // cambia al borrar o al empezar de cero por otro tempo

private:
    juce::AudioBuffer<float> buffer;
    double rate = 0.0;
    int factor = 1;                // muestras del host por muestra guardada

    // Estado del promedio entre bloques (se toca siempre con el lock cogido)
    int64_t nextSongSample = -1;
    double sum = 0.0;
    int count = 0;
    int64_t group = -1;

    std::atomic<int> end { 0 };     // muestras grabadas desde el compás 1
    std::atomic<double> takeBpm { 0.0 };
    std::atomic<bool> signal { false };
    std::atomic<int> version { 0 };
    mutable juce::SpinLock lock;    // el hilo de audio solo lo intenta: si está ocupado, no graba ese bloque
};

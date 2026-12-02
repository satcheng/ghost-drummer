#include "TakeRecorder.h"

void TakeRecorder::prepare (double hostSampleRate)
{
    const juce::SpinLock::ScopedLockType l (lock);
    factor = juce::jmax (1, (int) (hostSampleRate / 22050.0));
    rate = hostSampleRate / factor;
    buffer.setSize (1, (int) (maxSeconds * rate) + 1, false, true, false);
    buffer.clear();
    end = 0;
    takeBpm = 0.0;
    signal = false;
    nextSongSample = -1;
    count = 0;
    group = -1;
    ++version;
}

void TakeRecorder::write (const juce::AudioBuffer<float>& input, int64_t songSample, double bpm)
{
    const int channels = input.getNumChannels(), n = input.getNumSamples();
    if (channels == 0 || n == 0 || songSample < 0 || ! std::isfinite (bpm) || bpm <= 0.0)
        return;

    const juce::SpinLock::ScopedTryLockType l (lock);
    if (! l.isLocked() || buffer.getNumSamples() == 0)
        return;

    float* out = buffer.getWritePointer (0);
    const int capacity = buffer.getNumSamples();

    // Otro tempo: lo grabado ya no cuadra con los compases
    if (std::abs (takeBpm.load() - bpm) > 0.01)
    {
        if (end.load() > 0)
            juce::FloatVectorOperations::clear (out, end.load());
        end = 0;
        signal = false;
        takeBpm = bpm;
        nextSongSample = -1;
        ++version;
    }

    // Un salto en la reproducción: el promedio a medias no sigue
    if (songSample != nextSongSample)
    {
        count = 0;
        sum = 0.0;
        group = -1;
    }
    nextSongSample = songSample + n;

    const float scale = 1.0f / (float) channels;
    int newEnd = end.load();
    bool heard = false;
    for (int i = 0; i < n; ++i)
    {
        const int64_t g = (songSample + i) / factor;
        if (g >= capacity)
            break;
        if (g != group)
        {
            group = g;
            sum = 0.0;
            count = 0;
        }
        float x = 0.0f;
        for (int ch = 0; ch < channels; ++ch)
            x += input.getSample (ch, i);
        x *= scale;
        heard = heard || std::abs (x) > 1.0e-4f;
        sum += x;
        ++count;
        // Se escribe el promedio parcial: el grupo se completa en las siguientes muestras
        out[g] = (float) (sum / count);
        newEnd = juce::jmax (newEnd, (int) g + 1);
    }

    end = newEnd;
    if (heard)
        signal = true;
}

TakeRecorder::Take TakeRecorder::copy() const
{
    Take t;
    const juce::SpinLock::ScopedLockType l (lock);
    t.sampleRate = rate;
    t.bpm = takeBpm.load();
    const int len = end.load();
    if (len > 0)
    {
        t.samples.setSize (1, len);
        t.samples.copyFrom (0, 0, buffer, 0, 0, len);
    }
    return t;
}

void TakeRecorder::clear()
{
    {
        const juce::SpinLock::ScopedLockType l (lock);
        if (end.load() > 0)
            juce::FloatVectorOperations::clear (buffer.getWritePointer (0), end.load());
        end = 0;
        signal = false;
        takeBpm = 0.0;
        nextSongSample = -1;
    }
    ++version;
}

#pragma once
// Teste Vocal: toca um WAV/MP3/AIFF/FLAC do usuario DENTRO do plugin, no lugar
// da entrada da faixa, passando pelo motor real. Seguro para tempo real:
// - o arquivo e decodificado inteiro na thread de mensagens (load);
// - a troca de buffer usa SpinLock com tryLock na thread de audio (nunca bloqueia);
// - o buffer antigo e liberado na thread de mensagens (sem desalocar no audio).
// Reamostragem linear quando a taxa do arquivo difere da do projeto.
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <memory>

class TestPlayer {
public:
    TestPlayer() { formats.registerBasicFormats(); } // WAV, AIFF, FLAC, Ogg, MP3 (JUCE_USE_MP3AUDIOFORMAT=1)

    juce::String getWildcard() const { return formats.getWildcardForAllFormats(); }

    // Thread de mensagens. Retorna mensagem de erro vazia em caso de sucesso.
    juce::String load(const juce::File& file) {
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if (reader == nullptr) return "Formato nao suportado ou arquivo invalido";
        const double seconds = (double) reader->lengthInSamples / reader->sampleRate;
        if (seconds > kMaxSeconds) return "Arquivo maior que 10 minutos";
        auto data = std::make_shared<Clip>();
        data->sampleRate = reader->sampleRate;
        data->audio.setSize((int) juce::jmin(2u, reader->numChannels), (int) reader->lengthInSamples);
        reader->read(&data->audio, 0, (int) reader->lengthInSamples, 0, true, data->audio.getNumChannels() > 1);
        data->name = file.getFileName();
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            incoming = std::move(data);
            retired.reset();
        }
        playing.store(false);
        rewindRequested.store(true);
        return {};
    }

    void collectGarbage() { // thread de mensagens (timer do editor)
        const juce::SpinLock::ScopedTryLockType sl(lock);
        if (sl.isLocked()) retired.reset();
    }

    void setPlaying(bool p) { playing.store(p && hasClip.load()); }
    bool isPlaying() const { return playing.load(); }
    void setLoop(bool l) { loop.store(l); }
    bool isLooping() const { return loop.load(); }
    void rewind() { rewindRequested.store(true); }
    bool hasFile() const { return hasClip.load(); }
    double getPosition() const { return positionSec.load(); }
    double getLength() const { return lengthSec.load(); }
    juce::String getFileName() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        auto c = incoming ? incoming : current;
        return c ? c->name : juce::String();
    }

    // Thread de audio: substitui a entrada pelo arquivo quando tocando.
    bool render(juce::AudioBuffer<float>& buffer, int numChannels, double hostRate) {
        {
            const juce::SpinLock::ScopedTryLockType sl(lock);
            if (sl.isLocked() && incoming) {
                retired = std::move(current);
                current = std::move(incoming);
                hasClip.store(true);
                lengthSec.store(current->audio.getNumSamples() / current->sampleRate);
            }
        }
        if (rewindRequested.exchange(false)) pos = 0.0;
        if (!playing.load() || !current) return false;

        const auto& a = current->audio;
        const int len = a.getNumSamples(), srcCh = a.getNumChannels();
        const double step = current->sampleRate / hostRate;
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            if (pos >= len - 1) {
                if (loop.load()) pos = 0.0;
                else { playing.store(false); for (int c = 0; c < numChannels; ++c) buffer.clear(c, i, buffer.getNumSamples() - i); break; }
            }
            const int i0 = (int) pos;
            const float frac = (float) (pos - i0);
            for (int c = 0; c < numChannels; ++c) {
                const float* s = a.getReadPointer(juce::jmin(c, srcCh - 1));
                buffer.setSample(c, i, s[i0] + (s[i0 + 1] - s[i0]) * frac);
            }
            pos += step;
        }
        positionSec.store(pos / current->sampleRate);
        return true;
    }

private:
    struct Clip { juce::AudioBuffer<float> audio; double sampleRate = 44100.0; juce::String name; };
    static constexpr double kMaxSeconds = 600.0;

    juce::AudioFormatManager formats;
    mutable juce::SpinLock lock;
    std::shared_ptr<Clip> incoming, current, retired;
    std::atomic<bool> playing { false }, loop { true }, hasClip { false }, rewindRequested { false };
    std::atomic<double> positionSec { 0.0 }, lengthSec { 0.0 };
    double pos = 0.0;
};

#pragma once
// Pitch shifter TD-PSOLA em tempo real, sincronizado ao periodo detectado.
//
// Por que PSOLA e nao phase vocoder: para voz monofonica, o PSOLA desloca a
// periodicidade (F0) mantendo cada grao (= resposta do trato vocal) intacto,
// entao os FORMANTES SAO PRESERVADOS naturalmente, sem envelope espectral
// estimado, com latencia menor e sem o "phasiness"/metalico do vocoder.
//
// Funcionamento: graos Hann de 2T (T = periodo de analise) sao lidos em
// marcas de analise espacadas de T e somados (overlap-add) em marcas de
// sintese espacadas de T/ratio. Com ratio = 1 a reconstrucao e identidade
// (Hann a 50% soma 1). A soma das janelas e acumulada e usada para
// normalizar o ganho durante transicoes de periodo (sem "bombeamento").
//
// Latencia fixa = setLatency(D), exige D >= 2 * periodo maximo + 2.
// Nenhuma alocacao em process().
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mixaura {

class PsolaShifter {
public:
    void allocate(int ringSizePow2, int maxPeriodSamples) {
        size = ringSizePow2;
        mask = (int64_t) size - 1;
        maxT = maxPeriodSamples;
        in.assign((size_t) size, 0.0f);
        acc.assign((size_t) size, 0.0f);
        wsum.assign((size_t) size, 0.0f);
        window.resize(kWindowSize + 1);
        for (int i = 0; i <= kWindowSize; ++i) {
            const double u = (double) i / kWindowSize * 2.0 - 1.0; // -1..1
            window[(size_t) i] = (float) (0.5 * (1.0 + std::cos(3.14159265358979323846 * u)));
        }
    }

    void setLatency(int samples) { latency = samples; }

    void reset() {
        std::fill(in.begin(), in.end(), 0.0f);
        std::fill(acc.begin(), acc.end(), 0.0f);
        std::fill(wsum.begin(), wsum.end(), 0.0f);
        w = 0; nextSynth = 0.0; anaMark = 0.0; lastDry = 0.0f;
    }

    // Sinal original atrasado exatamente pela latencia (para bypass alinhado).
    float delayedDry() const { return lastDry; }

    float process(float x, float periodSamples, float ratio) {
        in[(size_t) (w & mask)] = x;
        const int64_t t = w - latency; // instante de saida
        const int T = std::clamp((int) std::lround(periodSamples), 16, maxT);
        const float invT = 1.0f / (float) T;

        while (nextSynth <= (double) (t + T)) {
            // Marca de analise = ultima marca <= marca de sintese (permite latencia 2T).
            // Marcas avancam exatamente um periodo detectado: graos coerentes em fase.
            // (Alinhamento a picos glotais foi testado e medido PIOR em notas agudas.)
            while (anaMark + T <= nextSynth) anaMark += T;
            const int64_t s = (int64_t) std::llround(nextSynth);
            const int64_t c = (int64_t) std::llround(anaMark);
            const int lo = (int) std::max<int64_t>(-(T - 1), t - s + 1); // nunca escreve atras da leitura
            const int hi = (int) std::min<int64_t>(T - 1, w - c);        // nunca le o futuro
            for (int k = lo; k <= hi; ++k) {
                const float wv = window[(size_t) ((k * invT + 1.0f) * 0.5f * kWindowSize)];
                const size_t si = (size_t) ((s + k) & mask);
                acc[si] += in[(size_t) ((c + k) & mask)] * wv;
                wsum[si] += wv;
            }
            nextSynth += (double) T / (double) ratio;
        }

        const size_t ri = (size_t) (t & mask);
        const float y = acc[ri], ws = wsum[ri];
        acc[ri] = 0.0f;
        wsum[ri] = 0.0f;
        lastDry = in[ri];
        ++w;
        // Avoid injecting artificial silence when no grain covers this sample.
        // Use latency-aligned dry audio as fallback and normalize by actual
        // overlap weight to prevent level steps and crackles on transients.
        // Blend smoothly to latency-aligned dry audio at low window coverage.
        // A hard wet/dry switch at a Hann-window edge can create tiny ticks,
        // especially during larger downward shifts and transient consonants.
        const float coverage = std::clamp((ws - 0.02f) / 0.23f, 0.0f, 1.0f);
        const float smoothCoverage = coverage * coverage * (3.0f - 2.0f * coverage);
        const float wet = ws > 0.02f ? y / ws : lastDry;
        return lastDry + (wet - lastDry) * smoothCoverage;
    }

private:
    static constexpr int kWindowSize = 4096;
    std::vector<float> in, acc, wsum, window;
    int size = 0, maxT = 1024, latency = 0;
    int64_t mask = 0, w = 0;
    double nextSynth = 0.0, anaMark = 0.0;
    float lastDry = 0.0f;
};

} // namespace mixaura

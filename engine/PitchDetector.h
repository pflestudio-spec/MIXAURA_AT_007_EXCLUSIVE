#pragma once
// Detector de F0 monofonico baseado em YIN (de Cheveigne & Kawahara, 2002):
// - funcao diferenca + CMND (normalizacao pela media cumulativa) -> rejeita
//   picos harmonicos que enganam detectores "maior pico do espectro";
// - primeiro minimo abaixo do limiar (evita erro de oitava para baixo);
// - guarda de oitava temporal (evita saltos de oitava para cima/baixo
//   quando o candidato vizinho a nota anterior e quase tao bom);
// - interpolacao parabolica (precisao sub-amostra, < 1 cent em vogais);
// - gate de energia + hangover para respiracoes e silencios.
// Toda memoria e alocada em allocate(); analyse() nao aloca.
#include <algorithm>
#include <cmath>
#include <vector>

namespace mixaura {

class PitchDetector {
public:
    struct Result {
        float frequency = 0.0f;
        float periodSamples = 0.0f;
        float confidence = 0.0f; // 1 - d'(tau)
        bool voiced = false;
    };

    void allocate(double sampleRate, float lowestHz) {
        capacityLag = (int) std::ceil(sampleRate / lowestHz) + 4;
        diff.assign((size_t) capacityLag + 2, 0.0f);
    }

    void configure(double sampleRate, float minHz, float maxHz) {
        sr = sampleRate;
        maxLag = std::min(capacityLag, (int) std::ceil(sr / minHz));
        minLag = std::max(2, (int) std::floor(sr / maxHz));
        integration = maxLag;
        reset();
    }

    int frameSize() const { return integration + maxLag + 1; }
    void reset() { prevTau = 0.0f; hang = 0; }

    // x: frameSize() amostras, a mais recente no fim.
    // threshold: limiar do CMND (0.06 = exigente ... 0.22 = relaxado).
    Result analyse(const float* x, float threshold) {
        Result r;
        const int n = frameSize();
        double energy = 0.0;
        for (int i = 0; i < n; ++i) energy += (double) x[i] * x[i];
        const float rms = (float) std::sqrt(energy / n);
        if (rms < kSilenceRms) return unvoiced(r);

        for (int tau = 1; tau <= maxLag; ++tau) {
            const float* a = x;
            const float* b = x + tau;
            float s = 0.0f;
            for (int j = 0; j < integration; ++j) {
                const float d = a[j] - b[j];
                s += d * d;
            }
            diff[(size_t) tau] = s;
        }
        diff[0] = 1.0f;
        double running = 0.0;
        for (int tau = 1; tau <= maxLag; ++tau) {
            running += diff[(size_t) tau];
            diff[(size_t) tau] = running > 0.0 ? (float) (diff[(size_t) tau] * tau / running) : 1.0f;
        }

        int tau = -1;
        for (int t = minLag; t <= maxLag; ++t) {
            if (diff[(size_t) t] < threshold) {
                while (t + 1 <= maxLag && diff[(size_t) t + 1] < diff[(size_t) t]) ++t;
                tau = t;
                break;
            }
        }
        if (tau < 0) return unvoiced(r);

        // Guarda de oitava temporal.
        // Assimetrica: num sinal periodico d'(2T) ~ d'(T), entao "voltar" para o
        // periodo dobrado exige evidencia de que ele e ESTRITAMENTE melhor; caso
        // contrario o detector travava na sub-oitava apos uma transicao (bug v1).
        if (prevTau > 0.0f) {
            const float ratio = (float) tau / prevTau;
            if (std::abs(ratio - 0.5f) < 0.06f) {
                const int alt = localMin(tau * 2);
                if (alt > 0 && diff[(size_t) alt] < diff[(size_t) tau] - kOctaveEvidence) tau = alt;
            } else if (std::abs(ratio - 2.0f) < 0.12f) {
                const int alt = localMin(tau / 2);
                if (alt > 0 && diff[(size_t) alt] < diff[(size_t) tau] + kOctaveTolerance) tau = alt;
            }
        }

        float refined = (float) tau;
        if (tau > minLag && tau < maxLag) {
            const float s0 = diff[(size_t) tau - 1], s1 = diff[(size_t) tau], s2 = diff[(size_t) tau + 1];
            const float denom = s0 - 2.0f * s1 + s2;
            if (std::abs(denom) > 1e-9f) refined += std::clamp(0.5f * (s0 - s2) / denom, -0.5f, 0.5f);
        }

        r.periodSamples = refined;
        r.frequency = (float) (sr / refined);
        r.confidence = std::clamp(1.0f - diff[(size_t) tau], 0.0f, 1.0f);
        r.voiced = true;
        prevTau = refined;
        hang = 0;
        return r;
    }

private:
    static constexpr float kSilenceRms = 0.0025f;  // ~ -52 dBFS
    static constexpr float kOctaveTolerance = 0.12f;
    static constexpr float kOctaveEvidence = 0.05f;

    int localMin(int centre) const {
        const int lo = std::max(minLag, centre - 3), hi = std::min(maxLag, centre + 3);
        if (lo > hi) return -1;
        int best = lo;
        for (int t = lo + 1; t <= hi; ++t) if (diff[(size_t) t] < diff[(size_t) best]) best = t;
        return best;
    }

    Result unvoiced(Result r) {
        if (++hang > 4) prevTau = 0.0f;
        return r;
    }

    std::vector<float> diff;
    double sr = 44100.0;
    int capacityLag = 0, minLag = 2, maxLag = 2, integration = 2, hang = 0;
    float prevTau = 0.0f;
};

} // namespace mixaura

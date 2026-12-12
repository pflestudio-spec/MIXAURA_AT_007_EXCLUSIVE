#pragma once
// Auto-Key: estimativa de tonalidade por histograma de classes de nota
// (chroma de notas estaveis) correlacionado com os perfis de Krumhansl-Kessler
// para as 24 tonalidades (12 maiores + 12 menores).
//
// Robustez:
// - So conta notas SUSTENTADAS (>= 80 ms na mesma nota, desvio < 45 cents),
//   usando o centro da nota (vibrato ja removido pelo motor). Slides,
//   passagens rapidas, respiracoes e silencios nao entram.
// - Peso = duracao x confianca do detector (rejeita leituras duvidosas).
// - Memoria com decaimento exponencial (30 s) -> acompanha modulacoes reais
//   sem reagir a uma nota isolada.
// - Confirmacao: evidencia minima (3 s ponderados), correlacao >= 0.55,
//   margem >= 0.03 sobre a 2a colocada e mesma vencedora por 3 avaliacoes
//   seguidas (1.5 s). Antes disso, estado = "analisando" (nao inventa).
// - Troca de tonalidade ja confirmada so com vantagem >= 0.08 sustentada por
//   6 avaliacoes (3 s): histerese contra oscilacoes.
#include <algorithm>
#include <array>
#include <cmath>

namespace mixaura {

class KeyDetector {
public:
    struct State {
        int key = -1;          // 0..11 (C..B), -1 = ainda analisando
        bool minor = false;
        bool confirmed = false;
        float confidence = 0.0f;
        float evidenceSeconds = 0.0f;
    };

    void prepare(double) { reset(); }

    void reset() {
        hist.fill(0.0f);
        total = 0.0f; heldNote = -1; heldSec = 0.0; sinceEval = 0.0;
        pending = -1; pendingCount = 0; confirmedIdx = -1;
        state = State {};
    }

    void push(bool voiced, float midiCentre, float confidence, double hopSec) {
        const float decay = (float) std::exp(-hopSec / kMemorySeconds);
        for (auto& h : hist) h *= decay;
        total *= decay;

        if (voiced) {
            const int note = (int) std::lround(midiCentre);
            const bool inTune = std::abs(midiCentre - (float) note) < 0.45f;
            if (inTune && note == heldNote) heldSec += hopSec;
            else { heldNote = inTune ? note : -1; heldSec = 0.0; }
            if (heldNote >= 0 && heldSec >= kMinHoldSeconds) {
                const float wgt = (float) hopSec * confidence;
                hist[(size_t) (((heldNote % 12) + 12) % 12)] += wgt;
                total += wgt;
            }
        } else {
            heldNote = -1;
            heldSec = 0.0;
        }

        sinceEval += hopSec;
        if (sinceEval >= kEvalInterval) { sinceEval = 0.0; evaluate(); }
        state.evidenceSeconds = total;
    }

    const State& getState() const { return state; }

private:
    void evaluate() {
        if (total < kMinEvidence) return;
        std::array<float, 24> r {};
        for (int k = 0; k < 24; ++k)
            r[(size_t) k] = correlate(k % 12, k >= 12 ? kMinorProfile : kMajorProfile);

        int best = 0, second = 1;
        if (r[1] > r[0]) std::swap(best, second);
        for (int k = 2; k < 24; ++k) {
            if (r[(size_t) k] > r[(size_t) best]) { second = best; best = k; }
            else if (r[(size_t) k] > r[(size_t) second]) second = k;
        }
        const float margin = r[(size_t) best] - r[(size_t) second];

        if (best == pending) ++pendingCount; else { pending = best; pendingCount = 1; }

        if (confirmedIdx < 0) {
            if (r[(size_t) best] >= 0.55f && margin >= 0.03f && pendingCount >= 3) confirmedIdx = best;
        } else if (best != confirmedIdx) {
            if (r[(size_t) best] - r[(size_t) confirmedIdx] >= 0.08f && pendingCount >= 6) confirmedIdx = best;
        }

        if (confirmedIdx >= 0) {
            state.key = confirmedIdx % 12;
            state.minor = confirmedIdx >= 12;
            state.confirmed = true;
            state.confidence = std::clamp(r[(size_t) confirmedIdx], 0.0f, 1.0f);
        }
    }

    float correlate(int tonic, const std::array<float, 12>& profile) const {
        float mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += hist[(size_t) ((i + tonic) % 12)]; my += profile[(size_t) i]; }
        mx /= 12.0f; my /= 12.0f;
        float sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i) {
            const float dx = hist[(size_t) ((i + tonic) % 12)] - mx, dy = profile[(size_t) i] - my;
            sxy += dx * dy; sxx += dx * dx; syy += dy * dy;
        }
        return (sxx > 1e-12f && syy > 1e-12f) ? sxy / std::sqrt(sxx * syy) : 0.0f;
    }

    static constexpr double kMemorySeconds = 30.0;
    static constexpr double kMinHoldSeconds = 0.08;
    static constexpr double kEvalInterval = 0.5;
    static constexpr float kMinEvidence = 3.0f;
    static constexpr std::array<float, 12> kMajorProfile { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static constexpr std::array<float, 12> kMinorProfile { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };

    std::array<float, 12> hist {};
    float total = 0.0f;
    int heldNote = -1, pending = -1, pendingCount = 0, confirmedIdx = -1;
    double heldSec = 0.0, sinceEval = 0.0;
    State state;
};

} // namespace mixaura

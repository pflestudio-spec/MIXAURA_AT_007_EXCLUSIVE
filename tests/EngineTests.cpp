// Bateria de testes objetivos do motor (sinais sinteticos de voz).
// Executar: ./engine_tests  -> imprime PASS/FAIL e metricas. Retorno != 0 se algo falhar.
// Sinal "vocal": pulso glotal (soma de harmonicos com queda -12 dB/oit) moldado por
// 3 formantes fixos (vogal /a/), com vibrato, deriva e ruido opcionais.
#include "Presets.h"
#include "TuneEngine.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include <string>
#include <cstdlib>

using namespace mixaura;
static const double SR = 48000.0;
static int failures = 0;

static void check(bool ok, const char* name, double value, const char* unit) {
    std::printf("[%s] %-48s %10.3f %s\n", ok ? "PASS" : "FAIL", name, value, unit);
    if (!ok) ++failures;
}

static float formantGain(double f) {
    const double F[3] = { 730, 1090, 2440 }, B[3] = { 90, 110, 160 };
    double g = 0;
    for (int i = 0; i < 3; ++i) g += 1.0 / (1.0 + std::pow((f - F[i]) / B[i], 2.0));
    return (float) (0.15 + g);
}

// midiCurve(t) -> nota MIDI fracionaria
template <typename Curve>
static std::vector<float> synthVoice(double seconds, Curve midiCurve, double noise = 0.0) {
    std::vector<float> out((size_t) (seconds * SR));
    std::mt19937 rng(7);
    std::normal_distribution<float> n(0.0f, 1.0f);
    double phase = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        const double t = i / SR;
        const double f0 = 440.0 * std::pow(2.0, (midiCurve(t) - 69.0) / 12.0);
        phase += f0 / SR;
        double s = 0;
        for (int h = 1; h * f0 < SR * 0.45 && h <= 40; ++h)
            s += formantGain(h * f0) / (h * h) * std::sin(6.283185307 * h * phase);
        out[i] = (float) (0.25 * s + noise * n(rng));
    }
    return out;
}

static double toMidi(double f) { return 69.0 + 12.0 * std::log2(f / 440.0); }

// Mede F0 da saida com um detector independente (configuracao HQ, limiar exigente).
static std::vector<double> measureMidi(const std::vector<float>& x, double skipSec) {
    PitchDetector d;
    d.allocate(SR, 50.0f);
    d.configure(SR, 50.0f, 1100.0f);
    std::vector<double> m;
    for (size_t pos = (size_t) (skipSec * SR); pos + d.frameSize() < x.size(); pos += 480) {
        auto r = d.analyse(&x[pos], 0.1f);
        if (r.voiced) m.push_back(toMidi(r.frequency));
    }
    return m;
}

// Grade fixa: NaN quando nao vozeado (mantem quadros alinhados no tempo).
static std::vector<double> measureGrid(const std::vector<float>& x, size_t start, size_t len) {
    PitchDetector d; d.allocate(SR, 50.0f); d.configure(SR, 50.0f, 1100.0f);
    std::vector<double> m;
    for (size_t pos = start; pos + d.frameSize() < std::min(x.size(), start + len); pos += 480) {
        auto r = d.analyse(&x[pos], 0.1f);
        m.push_back(r.voiced ? toMidi(r.frequency) : NAN);
    }
    return m;
}

static std::vector<float> run(TuneEngine& e, std::vector<float> x) {
    const int block = 256;
    for (size_t i = 0; i < x.size(); i += block) {
        float* ch[1] = { &x[i] };
        e.process(ch, 1, (int) std::min<size_t>(block, x.size() - i));
    }
    return x;
}

static void testDetectorAccuracy() {
    const double notes[] = { 40, 45, 52, 57, 64, 69, 76, 81 }; // E2 .. A5 (graves a agudas)
    double worst = 0;
    int octaveErrors = 0;
    for (double n : notes) {
        auto x = synthVoice(1.0, [n](double) { return n + 0.13; });
        for (double m : measureMidi(x, 0.1)) {
            const double err = std::abs(m - (n + 0.13)) * 100.0;
            if (err > 600) ++octaveErrors; else worst = std::max(worst, err);
        }
    }
    check(worst < 3.0, "Deteccao F0 E2..A5: pior erro", worst, "cents");
    check(octaveErrors == 0, "Deteccao F0: erros de oitava", octaveErrors, "frames");
}

static double meanAbsErrorToNearest(const std::vector<double>& m) {
    double s = 0;
    for (double v : m) s += std::abs(v - std::round(v));
    return m.empty() ? 1e9 : s / m.size() * 100.0;
}

static void testCorrection(const char* name, double base, double detuneCents, CorrectionMode mode, double maxErr) {
    TuneEngine e;
    e.prepare(SR, QualityMode::LowLatency);
    EngineParams p;
    p.scale = ScaleType::Chromatic;
    p.mode = mode;
    p.retuneMs = 10;
    p.flexTune = 0;
    p.humanize = 0;
    e.setParams(p);
    auto x = synthVoice(2.0, [&](double) { return base + detuneCents / 100.0; });
    auto y = run(e, x);
    check(meanAbsErrorToNearest(measureMidi(y, 0.5)) < maxErr, name, meanAbsErrorToNearest(measureMidi(y, 0.5)), "cents");
}

static void testVibratoPreserved() {
    TuneEngine e;
    e.prepare(SR, QualityMode::LowLatency);
    EngineParams p;
    p.scale = ScaleType::Chromatic; p.retuneMs = 20; p.naturalVibrato = 0.5f; p.flexTune = 0;
    e.setParams(p);
    auto x = synthVoice(3.0, [](double t) { return 60.3 + 0.4 * std::sin(6.283 * 5.5 * t); });
    auto m = measureMidi(run(e, x), 0.8);
    double mn = 1e9, mx = -1e9, mean = 0;
    for (double v : m) { mn = std::min(mn, v); mx = std::max(mx, v); mean += v; }
    mean /= std::max<size_t>(1, m.size());
    check(std::abs(mean - 60.0) * 100 < 8, "Vibrato: centro corrigido p/ C4", std::abs(mean - 60.0) * 100, "cents");
    check((mx - mn) > 0.5 && (mx - mn) < 1.1, "Vibrato: profundidade pico-a-pico preservada", (mx - mn) * 100, "cents");
}

static void testScaleRespected() {
    TuneEngine e;
    e.prepare(SR, QualityMode::LowLatency);
    EngineParams p;
    p.key = 0; p.scale = ScaleType::Major; p.retuneMs = 5; p.flexTune = 0;
    e.setParams(p);
    auto x = synthVoice(2.0, [](double) { return 61.2; }); // C#4 + 20c -> deve ir para D4 (62)? dist C=1.2, D=0.8
    auto m = measureMidi(run(e, x), 0.5);
    double mean = 0;
    for (double v : m) mean += v;
    mean /= std::max<size_t>(1, m.size());
    check(std::abs(mean - 62.0) < 0.08, "Escala C maior: C#+20c -> D4", mean, "midi");
}

static void testDisabledNote() {
    TuneEngine e;
    e.prepare(SR, QualityMode::LowLatency);
    EngineParams p;
    p.scale = ScaleType::Chromatic; p.retuneMs = 5; p.flexTune = 0;
    p.enabledNotes = (uint16_t) (0x0FFF & ~(1u << 4)); // desliga E
    e.setParams(p);
    auto m = measureMidi(run(e, synthVoice(2.0, [](double) { return 64.1; })), 0.5);
    double mean = 0;
    for (double v : m) mean += v;
    mean /= std::max<size_t>(1, m.size());
    check(std::abs(mean - 65.0) < 0.08 || std::abs(mean - 63.0) < 0.08, "Nota E desabilitada: evita E4", mean, "midi");
}

static void testAutoKey() {
    TuneEngine e;
    e.prepare(SR, QualityMode::LowLatency);
    EngineParams p;
    p.autoKey = AutoKeyMode::Detect;
    e.setParams(p);
    // Melodia em G maior com enfase em G/D/B, notas de 400 ms, com vibrato leve e pausas.
    const int mel[] = { 67, 71, 74, 72, 71, 69, 67, 66, 67, 74, 71, 67, 64, 66, 67, 62 };
    auto x = synthVoice(25.0, [&](double t) {
        const int idx = (int) (t / 0.4) % 16;
        // Cantor 35 cents acima: Auto-Key deve reconhecer a tonalidade mesmo desafinado.
        return mel[idx] + 0.35 + 0.15 * std::sin(6.283 * 5 * t);
    });
    for (size_t i = 0; i < x.size(); ++i) if (std::fmod(i / SR, 3.2) > 3.0) x[i] = 0; // respiracoes
    int changes = 0, lastKey = -2;
    double firstConfirmSec = -1.0;
    for (size_t i = 0; i < x.size(); i += 256) {
        float* ch[1] = { &x[i] };
        e.process(ch, 1, (int) std::min<size_t>(256, x.size() - i));
        const bool confirmed = e.telemetry.keyConfirmed.load();
        if (confirmed && firstConfirmSec < 0.0) firstConfirmSec = (double) i / SR;
        const int k = confirmed ? e.telemetry.detectedKey.load() : -1;
        if (k != lastKey && lastKey != -2 && lastKey != -1) ++changes;
        lastKey = k;
    }
    const bool ok = e.telemetry.keyConfirmed.load() && e.telemetry.detectedKey.load() == 7 && !e.telemetry.detectedMinor.load();
    check(ok, "Auto-Key: melodia em G maior -> G maior", e.telemetry.detectedKey.load(), "key");
    check(changes == 0, "Auto-Key: trocas apos confirmacao", changes, "trocas");
    check(firstConfirmSec >= 0.0 && firstConfirmSec < 3.0, "Auto-Key: confirma em menos de 3 s", firstConfirmSec, "segundos");
}

static void testAutoKeyWaitsBeforeConfirmation() {
    TuneEngine e;
    e.prepare(SR, QualityMode::LowLatency);
    EngineParams p;
    p.autoKey = AutoKeyMode::Detect;
    p.key = 0; p.scale = ScaleType::Major; p.retuneMs = 0; p.flexTune = 0;
    e.setParams(p);
    auto x = synthVoice(1.0, [](double) { return 61.2; }); // C# fora de C maior
    const auto original = x;
    auto y = run(e, x);
    const size_t latency = (size_t) e.getLatencySamples();
    double maxError = 0.0;
    for (size_t i = latency + 64; i < y.size(); ++i)
        maxError = std::max(maxError, (double) std::abs(y[i] - original[i - latency]));
    check(!e.telemetry.keyConfirmed.load() && maxError < 1e-6,
          "Auto-Key: sinal seco ate confirmar tonalidade", maxError, "erro maximo");
}

static void testSilenceAndNoise() {
    TuneEngine e;
    e.prepare(SR, QualityMode::LowLatency);
    e.setParams(EngineParams {});
    std::vector<float> x((size_t) SR, 0.0f);
    std::mt19937 rng(1);
    std::normal_distribution<float> n(0.0f, 0.02f);
    for (size_t i = x.size() / 2; i < x.size(); ++i) x[i] = n(rng);
    auto y = run(e, x);
    double peak = 0;
    for (float v : y) peak = std::max(peak, (double) std::abs(v));
    check(peak < 0.2, "Silencio/ruido: sem explosao de nivel", peak, "pico");
}

static void testLatencyAndCpu() {
    for (auto q : { QualityMode::LowLatency, QualityMode::HighQuality }) {
        TuneEngine e;
        e.prepare(SR, q);
        EngineParams p;
        e.setParams(p);
        auto x = synthVoice(10.0, [](double t) { return 57 + 0.3 * std::sin(t); });
        std::vector<float> l = x, r = x;
        auto t0 = std::chrono::high_resolution_clock::now();
        for (size_t i = 0; i < x.size(); i += 512) {
            float* ch[2] = { &l[i], &r[i] };
            e.process(ch, 2, (int) std::min<size_t>(512, x.size() - i));
        }
        const double sec = std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - t0).count();
        const char* name = q == QualityMode::LowLatency ? "Baixa Latencia" : "Alta Qualidade";
        std::printf("[INFO] %-14s latencia = %d amostras (%.1f ms)  CPU estereo = %.2f%% de 1 nucleo\n",
            name, e.getLatencySamples(), e.getLatencySamples() / SR * 1000.0, sec / 10.0 * 100.0);
    }
}


static double meanOf(const std::vector<double>& m) { double s = 0; for (double v : m) s += v; return m.empty() ? -1 : s / m.size(); }

static void testAllTwelveNotes() {
    int ok = 0;
    for (int pc = 0; pc < 12; ++pc) {
        TuneEngine e; e.prepare(SR, QualityMode::LowLatency);
        EngineParams p; p.scale = ScaleType::Chromatic; p.retuneMs = 5; p.flexTune = 0;
        p.enabledNotes = (uint16_t) (1u << pc); // SO esta nota habilitada
        e.setParams(p);
        const double target = 60 + pc;
        auto m = measureMidi(run(e, synthVoice(1.2, [&](double) { return target + 0.3; })), 0.5);
        if (std::abs(meanOf(m) - target) < 0.08) ++ok;
    }
    check(ok == 12, "12 notas: cada nota isolada como destino", ok, "/12");
}

static void testChromaticAllKeys() {
    int ok = 0;
    for (int key = 0; key < 12; ++key) {
        const uint16_t mask = allowedNotes(key, ScaleType::Chromatic, 0x0FFF);
        if (mask == 0x0FFF) ++ok;
    }
    check(ok == 12, "Cromatico: 12 tons x 12 notas disponiveis", ok, "/12");
}

static void testManualScaleConfirmation() {
    TuneEngine e; e.prepare(SR, QualityMode::LowLatency);
    EngineParams p;
    p.autoKey = AutoKeyMode::Detect;
    p.scaleConfirmed = true; // usuário confirmou a tonalidade escolhida manualmente
    p.key = 9; p.scale = ScaleType::Major; // A maior
    p.retuneMs = 5; p.flexTune = 0;
    e.setParams(p);
    auto m = measureMidi(run(e, synthVoice(1.8, [](double) { return 60.2; })), 0.5);
    const double mean = meanOf(m);
    check(std::abs(mean - 61.0) < 0.08, "Escala manual confirmada: C4 -> C#4 em A maior", mean, "midi");
}

static void testLargeDownshiftSeam() {
    TuneEngine e; e.prepare(SR, QualityMode::LowLatency);
    EngineParams p;
    p.scale = ScaleType::Chromatic;
    p.enabledNotes = (uint16_t) (1u << 6); // F# only: C4 must move down to F#3
    p.retuneMs = 5; p.flexTune = 0; p.humanize = 0;
    e.setParams(p);
    auto x = synthVoice(2.0, [](double) { return 60.0; });
    auto y = run(e, x);
    const auto m = measureMidi(y, 0.5);
    const double mean = meanOf(m);
    double inStep = 0.0, outStep = 0.0;
    for (size_t i = 1; i < x.size(); ++i) inStep = std::max(inStep, (double) std::abs(x[i] - x[i - 1]));
    for (size_t i = 3000; i < y.size(); ++i) outStep = std::max(outStep, (double) std::abs(y[i] - y[i - 1]));
    check(std::abs(mean - 54.0) < 0.12, "Grande descida: destino F#3", mean, "midi");
    check(outStep < inStep * 1.7, "Grande descida: sem estalo de janela", outStep / inStep, "x");
}

static void testAllScales() {
    int ok = 0;
    for (int sc = 0; sc < (int) ScaleType::NumScales; ++sc) {
        for (int key : { 0, 5, 9 }) {
            TuneEngine e; e.prepare(SR, QualityMode::LowLatency);
            EngineParams p; p.key = key; p.scale = (ScaleType) sc; p.retuneMs = 5; p.flexTune = 0;
            e.setParams(p);
            const uint16_t mask = allowedNotes(key, (ScaleType) sc, 0x0FFF);
            auto m = measureMidi(run(e, synthVoice(1.0, [](double) { return 66.4; })), 0.5);
            const double out = meanOf(m);
            const int n = (int) std::lround(out);
            if (std::abs(out - n) < 0.08 && isAllowed(mask, n)) ++ok;
        }
    }
    check(ok == 39, "13 escalas x 3 tons: saida sempre na escala", ok, "/39");
}

static void testSlide() {
    TuneEngine e; e.prepare(SR, QualityMode::LowLatency);
    EngineParams p; p.scale = ScaleType::Chromatic; p.retuneMs = 40; p.flexTune = 0.55f; e.setParams(p);
    auto m = measureMidi(run(e, synthVoice(2.0, [](double t) { return 55 + 5 * std::min(1.0, t / 2.0); })), 0.3);
    int jumps = 0; for (size_t i = 1; i < m.size(); ++i) if (std::abs(m[i] - m[i - 1]) > 1.5) ++jumps;
    check(jumps == 0, "Slide G3->C4: sem saltos > 1.5 st entre frames", jumps, "saltos");
}

static void testClicksOnNoteChange() {
    TuneEngine e; e.prepare(SR, QualityMode::LowLatency);
    EngineParams p; p.scale = ScaleType::Major; p.mode = CorrectionMode::HardTune; e.setParams(p);
    auto x = synthVoice(3.0, [](double t) { const int seq[] = { 60, 62, 64, 65, 67, 65, 64, 62 }; return seq[(int) (t / 0.375) % 8] + 0.35; });
    double inStep = 0; for (size_t i = 1; i < x.size(); ++i) inStep = std::max(inStep, (double) std::abs(x[i] - x[i - 1]));
    auto y = run(e, x);
    double outStep = 0; for (size_t i = 3000; i < y.size(); ++i) outStep = std::max(outStep, (double) std::abs(y[i] - y[i - 1]));
    check(outStep < inStep * 1.6, "Troca de notas (Hard Tune): sem cliques (max delta / entrada)", outStep / inStep, "x");
}

static void testLongSession() {
    TuneEngine e; e.prepare(SR, QualityMode::LowLatency);
    EngineParams p; p.autoKey = AutoKeyMode::Detect; e.setParams(p);
    auto x = synthVoice(60.0, [](double t) { return 57 + 3 * std::sin(0.5 * t) + 0.2 * std::sin(31 * t); }, 0.003);
    auto y = run(e, x);
    bool finite = true; double peak = 0;
    for (float v : y) { if (!std::isfinite(v)) finite = false; peak = std::max(peak, (double) std::abs(v)); }
    check(finite && peak < 1.5, "Sessao de 60 s (Auto-Key aplicado): sem NaN/estouro", peak, "pico");
}

static EngineParams fromPreset(const PresetDef& d) {
    EngineParams p;
    p.scale = ScaleType::Major; p.retuneMs = d.retuneMs; p.amount = d.amount / 100; p.flexTune = d.flexTune / 100;
    p.humanize = d.humanize / 100; p.naturalVibrato = d.vibrato / 100; p.tracking = d.tracking / 100;
    p.mode = (CorrectionMode) d.mode;
    return p;
}

static void testPresets() {
    // Melodia em C maior desafinada (+30c) com vibrato leve, nota grave e aguda, melisma de 90 ms.
    auto melody = [](double t) {
        const int seq[] = { 48, 52, 55, 60, 64, 67, 72, 76, 74, 72, 71, 72 };
        const double noteLen = t < 3.0 ? 0.25 : 0.09; // ultimo trecho = melisma
        return seq[(int) (t / noteLen) % 12] + 0.30 + 0.12 * std::sin(6.283 * 5.5 * t);
    };
    auto x = synthVoice(4.0, melody);
    double inStep = 0; for (size_t i = 1; i < x.size(); ++i) inStep = std::max(inStep, (double) std::abs(x[i] - x[i - 1]));
    int ok = 0; double strongestErr = 0, naturalErr = 0;
    std::printf("       %-22s %8s %8s %8s %6s\n", "preset", "erro(c)", "degrau", "pico", "oitava");
    for (size_t k = 0; k < kPresets.size(); ++k) {
        TuneEngine e; e.prepare(SR, QualityMode::LowLatency); e.setParams(fromPreset(kPresets[k]));
        auto y = run(e, x);
        bool finite = true; double peak = 0, step = 0;
        for (size_t i = 1; i < y.size(); ++i) {
            if (!std::isfinite(y[i])) finite = false;
            peak = std::max(peak, (double) std::abs(y[i]));
            if (i > 3000) step = std::max(step, (double) std::abs(y[i] - y[i - 1]));
        }
        const size_t lat = (size_t) e.getLatencySamples();
        auto m = measureMidi(std::vector<float>(y.begin() + lat, y.begin() + (size_t) (3.0 * SR) + lat), 0.3);
        auto ref = measureMidi(std::vector<float>(x.begin(), x.begin() + (size_t) (3.0 * SR)), 0.3);
        auto gOut = measureGrid(y, (size_t) (0.3 * SR) + lat, (size_t) (2.7 * SR));
        auto gIn = measureGrid(x, (size_t) (0.3 * SR), (size_t) (2.7 * SR));
        // Erro de oitava real persiste; 1 quadro isolado de 10 ms numa virada de nota
        // e artefato do medidor (janela cobre duas notas). Conta >= 2 quadros seguidos.
        int octave = 0;
        auto bad = [&](size_t i) { return std::isfinite(gOut[i]) && std::isfinite(gIn[i]) && std::abs(gOut[i] - gIn[i]) > 6.0; };
        for (size_t i = 1; i < std::min(gOut.size(), gIn.size()); ++i)
            if (bad(i) && bad(i - 1)) {
                if (octave < 3 && std::getenv("DIAG")) std::printf("         t=%.3fs in=%.2f out=%.2f\n", 0.3 + i * 0.01, gIn[i], gOut[i]);
                ++octave;
            }
        int refOutliers = 0; for (double v : ref) if (v < 46 || v > 80) ++refOutliers;
        if (k == 0) std::printf("       (medicao da ENTRADA: %d frames fora da faixa nas viradas de nota)\n", refOutliers);
        const double err = meanAbsErrorToNearest(m);
        std::printf("       %-22s %8.2f %8.2fx %8.3f %6d\n", kPresets[k].name, err, step / inStep, peak, octave);
        if (k == 0) naturalErr = err;
        if (std::string(kPresets[k].name) == "Auto-Tune Trap Pesado") strongestErr = err;
        if (finite && peak < 1.0 && step < inStep * 1.8 && octave == 0) ++ok;
    }
    check(ok == (int) kPresets.size(), "Presets: todos sem NaN/clique/estouro/oitava", ok, "/16");
    check(strongestErr < naturalErr, "Presets: Hard Trap corrige mais que Natural Vocal", strongestErr, "cents");
}

int main() {
    testDetectorAccuracy();
    testCorrection("Correcao Natural: A3 +35c", 57, 35, CorrectionMode::Natural, 4.0);
    testCorrection("Correcao Natural: E2 -40c (grave)", 40, -40, CorrectionMode::Natural, 5.0);
    testCorrection("Correcao Hard Tune: A5 +45c (agudo)", 81, 45, CorrectionMode::HardTune, 4.0);
    testVibratoPreserved();
    testScaleRespected();
    testDisabledNote();
    testAutoKey();
    testAutoKeyWaitsBeforeConfirmation();
    testSilenceAndNoise();
    testAllTwelveNotes();
    testChromaticAllKeys();
    testManualScaleConfirmation();
    testLargeDownshiftSeam();
    testAllScales();
    testSlide();
    testClicksOnNoteChange();
    testLongSession();
    testPresets();
    testLatencyAndCpu();
    std::printf("\n%s (%d falha(s))\n", failures == 0 ? "TODOS OS TESTES PASSARAM" : "HA FALHAS", failures);
    return failures == 0 ? 0 : 1;
}

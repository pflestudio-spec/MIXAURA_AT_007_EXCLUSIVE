#pragma once
// Motor completo: deteccao -> decisao musical -> suavizacao -> PSOLA.
// C++17 puro, sem dependencia de JUCE (testavel offline).
#include "KeyDetector.h"
#include "PitchDetector.h"
#include "PsolaShifter.h"
#include "Scales.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace mixaura {

enum class QualityMode : int { LowLatency = 0, HighQuality = 1 };
enum class CorrectionMode : int { Natural = 0, HardTune = 1 };
enum class AutoKeyMode : int { Off = 0, Detect = 1 };

struct EngineParams {
    int key = 0;
    ScaleType scale = ScaleType::Major;
    uint16_t enabledNotes = 0x0FFF;   // 12 notas, C = bit 0
    float retuneMs = 15.0f;           // 0 .. 400 ms
    float amount = 1.0f;              // intensidade da correcao 0..1
    float flexTune = 0.55f;           // 0..1
    float humanize = 0.25f;           // 0..1
    float naturalVibrato = 0.5f;      // 0..1 (0.5 = vibrato original, 0 = removido, 1 = dobrado)
    float tracking = 1.0f;            // 0 exigente .. 1 relaxado
    CorrectionMode mode = CorrectionMode::Natural;
    AutoKeyMode autoKey = AutoKeyMode::Off;
    bool scaleConfirmed = false;
    bool bypass = false;
};

struct Telemetry {
    std::atomic<float> inputMidi { 0.0f }, outputMidi { 0.0f }, targetMidi { -1.0f };
    std::atomic<float> inLevel { 0.0f }, outLevel { 0.0f };
    std::atomic<bool> voiced { false };
    std::atomic<int> activeMask { 0x0FFF };
    std::atomic<int> detectedKey { -1 };
    std::atomic<bool> detectedMinor { false }, keyConfirmed { false };
    std::atomic<float> keyConfidence { 0.0f }, keyEvidence { 0.0f };
};

class TuneEngine {
public:
    static constexpr int kMaxChannels = 2;

    void prepare(double sampleRate, QualityMode q); // aloca (thread de mensagens / prepareToPlay)
    void setQuality(QualityMode q);                 // sem alocacao
    QualityMode getQuality() const { return quality; }
    int getLatencySamples() const { return latency; }
    void setParams(const EngineParams& p) {
        if (p.autoKey != params.autoKey) {
            keyDetector.reset();
            telemetry.keyConfirmed.store(false);
            telemetry.detectedKey.store(-1);
            telemetry.detectedMinor.store(false);
            telemetry.keyConfidence.store(0.0f);
            telemetry.keyEvidence.store(0.0f);
        }
        params = p;
    }
    void process(float* const* channels, int numChannels, int numSamples);
    void reset();

    Telemetry telemetry;

private:
    void analyseHop();
    void applyControl(const PitchDetector::Result& r);
    uint16_t currentMask() const;
    int chooseTarget(float midi, uint16_t mask) const;
    float coefForMs(float ms) const;

    static constexpr float kHighQualityMinHz = 50.0f, kLowLatencyMinHz = 60.0f, kMaxHz = 1100.0f;
    static constexpr int kFifo = 16;

    EngineParams params;
    QualityMode quality = QualityMode::LowLatency;
    double sr = 44100.0;
    int latency = 0, hop = 256, hopCounter = 0, maxPeriod = 512;

    PitchDetector detector;
    KeyDetector keyDetector;
    std::array<PsolaShifter, kMaxChannels> shifters;

    std::vector<float> analysisRing, frame;
    int64_t aMask = 0, aw = 0;
    std::array<PitchDetector::Result, kFifo> fifo {};
    int64_t fifoW = 0;
    std::array<float, 3> medianBuf {};
    int medianCount = 0;

    // estado musical
    float centre = 0.0f;
    bool wasVoiced = false;
    int currentTarget = -1;
    float sustainSec = 0.0f, unvoicedSec = 0.0f;

    // alvos (por hop) e valores suavizados (por amostra)
    float desiredShift = 0.0f, desiredVib = 0.0f, targetPeriod = 245.0f, retuneCoef = 1.0f;
    float shiftSlow = 0.0f, vibTerm = 0.0f, period = 245.0f, bypassGain = 1.0f;
    float fastCoef = 1.0f, periodCoef = 1.0f, bypassCoef = 1.0f;
};

} // namespace mixaura

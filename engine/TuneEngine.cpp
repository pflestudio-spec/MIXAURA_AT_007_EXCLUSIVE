#include "TuneEngine.h"
#include <algorithm>
#include <cmath>

namespace mixaura {
namespace {
int nextPow2(int v) { int p = 1; while (p < v) p <<= 1; return p; }
float smoothstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

float TuneEngine::coefForMs(float ms) const {
    const double samples = std::max(1.0, (double) ms * 0.001 * sr);
    return (float) (1.0 - std::exp(-1.0 / samples));
}

void TuneEngine::prepare(double sampleRate, QualityMode q) {
    sr = sampleRate;
    const int cap = (int) std::ceil(sr / kHighQualityMinHz) + 4; // dimensiona para o pior caso (HQ)
    detector.allocate(sr, kHighQualityMinHz);
    analysisRing.assign((size_t) nextPow2(cap * 4), 0.0f);
    aMask = (int64_t) analysisRing.size() - 1;
    frame.assign((size_t) cap * 2 + 8, 0.0f);
    for (auto& s : shifters) s.allocate(nextPow2(cap * 8), cap);
    keyDetector.prepare(sr);
    fastCoef = coefForMs(5.0f);
    periodCoef = coefForMs(3.5f);
    bypassCoef = coefForMs(20.0f);
    setQuality(q);
}

void TuneEngine::setQuality(QualityMode q) {
    quality = q;
    const bool hq = q == QualityMode::HighQuality;
    const float minHz = hq ? kHighQualityMinHz : kLowLatencyMinHz;
    detector.configure(sr, minHz, kMaxHz);
    maxPeriod = (int) std::ceil(sr / minHz);
    hop = std::max(16, (int) std::lround(sr * (hq ? 0.0040 : 0.0058)));
    latency = 2 * maxPeriod + 4;
    for (auto& s : shifters) s.setLatency(latency);
    reset();
}

void TuneEngine::reset() {
    std::fill(analysisRing.begin(), analysisRing.end(), 0.0f);
    aw = 0; hopCounter = 0; fifoW = 0; medianCount = 0;
    for (auto& s : shifters) s.reset();
    detector.reset();
    keyDetector.reset();
    centre = 0.0f; wasVoiced = false; currentTarget = -1; sustainSec = 0.0f; unvoicedSec = 0.0f;
    const float defPeriod = (float) (sr / 180.0);
    desiredShift = desiredVib = shiftSlow = vibTerm = 0.0f;
    targetPeriod = period = defPeriod;
    retuneCoef = coefForMs(20.0f);
    bypassGain = params.bypass ? 0.0f : 1.0f;
}

uint16_t TuneEngine::currentMask() const {
    const auto& ks = keyDetector.getState();
    if (params.autoKey == AutoKeyMode::Detect && !params.scaleConfirmed) return 0;
    return allowedNotes(params.key, params.scale, params.enabledNotes);
}

int TuneEngine::chooseTarget(float midi, uint16_t mask) const {
    const int base = (int) std::floor(midi);
    int best = -1;
    float bestDist = 1e9f;
    for (int d = -6; d <= 7; ++d) {
        const int n = base + d;
        if (!isAllowed(mask, n)) continue;
        const float dist = std::abs(midi - (float) n);
        // Em um empate de tritono (ex.: C4 entre F#3 e F#4), pequenas
        // variacoes do detector nao devem inverter a oitava escolhida.
        // Trate diferencas menores que 2 cents como empate e prefira a nota grave.
        constexpr float tieToleranceSemitones = 0.02f;
        if (dist < bestDist - tieToleranceSemitones
            || (std::abs(dist - bestDist) <= tieToleranceSemitones && (best < 0 || n < best))) {
            bestDist = dist;
            best = n;
        }
    }
    // Histerese de 15 cents: nao alterna entre duas notas quando a voz fica no meio.
    if (currentTarget >= 0 && isAllowed(mask, currentTarget)) {
        const float curDist = std::abs(midi - (float) currentTarget);
        if (curDist < 1.0f && curDist < bestDist + 0.15f) return currentTarget;
    }
    return best;
}

void TuneEngine::analyseHop() {
    const int n = detector.frameSize();
    for (int i = 0; i < n; ++i) frame[(size_t) i] = analysisRing[(size_t) ((aw - n + i) & aMask)];
    const float threshold = 0.06f + 0.16f * std::clamp(params.tracking, 0.0f, 1.0f);
    fifo[(size_t) (fifoW % kFifo)] = detector.analyse(frame.data(), threshold);
    ++fifoW;

    // Alinha o controle ao grao que o PSOLA esta sintetizando:
    // centro da analise = w - n/2 ; centro do grao ~ w - latency + T.
    const float offset = (float) latency - 0.5f * (float) n - period;
    const int delayHops = std::clamp((int) std::lround(offset / (float) hop), 0, kFifo - 1);
    PitchDetector::Result r;
    if (fifoW - 1 - delayHops >= 0) r = fifo[(size_t) ((fifoW - 1 - delayHops) % kFifo)];

    if (quality == QualityMode::HighQuality) { // mediana de 3 periodos: remove outliers isolados
        if (r.voiced) {
            medianBuf[(size_t) (medianCount % 3)] = r.periodSamples;
            ++medianCount;
            if (medianCount >= 3) {
                auto m = medianBuf;
                std::sort(m.begin(), m.end());
                r.periodSamples = m[1];
                r.frequency = (float) (sr / m[1]);
            }
        } else medianCount = 0;
    }
    applyControl(r);
}

void TuneEngine::applyControl(const PitchDetector::Result& r) {
    const float hopSec = (float) hop / (float) sr;
    const bool hard = params.mode == CorrectionMode::HardTune;

    if (r.voiced && r.frequency > 0.0f) {
        const float m = 69.0f + 12.0f * std::log2(r.frequency / 440.0f);
        // Centro da nota (passa-baixa ~3 Hz) separa a nota do vibrato (4-7 Hz).
        const float centreCoef = 1.0f - std::exp(-6.2831853f * 3.0f * hopSec);
        if (!wasVoiced || std::abs(m - centre) > 0.8f) centre = m; else centre += (m - centre) * centreCoef;
        const float vib = m - centre;
        unvoicedSec = 0.0f;
        wasVoiced = true;

        const uint16_t mask = currentMask();
        telemetry.activeMask.store(mask);
        if (mask == 0) { // nenhuma nota permitida: nao corrige (evita saltos absurdos)
            desiredShift = 0.0f; desiredVib = 0.0f; currentTarget = -1;
        } else {
            const int target = chooseTarget(centre, mask);
            if (target != currentTarget) { currentTarget = target; sustainSec = 0.0f; } else sustainSec += hopSec;
            const float dev = (float) target - centre;
            const float flex = hard ? 0.0f : params.flexTune;
            // Flex Tune: desvios grandes (intencao do cantor) recebem menos correcao.
            const float amountEff = params.amount * (1.0f - flex * smoothstep(0.1f, 0.6f, std::abs(dev)));
            desiredShift = amountEff * dev;
            const float vibGain = hard ? 0.0f : params.naturalVibrato * 2.0f;
            desiredVib = (vibGain - 1.0f) * vib * params.amount;
            float retune = hard ? 0.0f : params.retuneMs;
            if (!hard) { // Humanize: notas sustentadas recebem correcao mais lenta
                const float s = std::clamp((sustainSec - 0.12f) / 0.3f, 0.0f, 1.0f);
                retune += params.humanize * s * 400.0f;
            }
            retuneCoef = coefForMs(std::max(retune, 3.0f));
        }
        targetPeriod = r.periodSamples;
        telemetry.inputMidi.store(m);
        telemetry.targetMidi.store((float) currentTarget);
        telemetry.voiced.store(true);
    } else {
        unvoicedSec += hopSec;
        if (unvoicedSec > 0.04f) { // consoantes/respiracoes: volta suavemente ao original
            desiredShift = 0.0f; desiredVib = 0.0f;
            targetPeriod = (float) (sr / 180.0);
            retuneCoef = coefForMs(20.0f);
            wasVoiced = false;
            telemetry.voiced.store(false);
        }
        if (unvoicedSec > 0.15f) currentTarget = -1;
    }

    if (params.autoKey != AutoKeyMode::Off) {
        keyDetector.push(r.voiced, centre, r.confidence, hopSec);
        const auto& ks = keyDetector.getState();
        telemetry.detectedKey.store(ks.key);
        telemetry.detectedMinor.store(ks.minor);
        telemetry.keyConfirmed.store(ks.confirmed);
        telemetry.keyConfidence.store(ks.confidence);
        telemetry.keyEvidence.store(ks.evidenceSeconds);
    }
}

void TuneEngine::process(float* const* channels, int numChannels, int numSamples) {
    numChannels = std::clamp(numChannels, 1, kMaxChannels);
    float inPeak = 0.0f, outPeak = 0.0f, lastShift = 0.0f;
    const bool waitingForAutoKey = params.autoKey == AutoKeyMode::Detect && !params.scaleConfirmed;
    const float bypassTarget = (params.bypass || waitingForAutoKey) ? 0.0f : 1.0f;

    for (int i = 0; i < numSamples; ++i) {
        float mono = 0.0f;
        for (int c = 0; c < numChannels; ++c) mono += channels[c][i];
        mono /= (float) numChannels;
        analysisRing[(size_t) (aw & aMask)] = mono;
        ++aw;
        if (++hopCounter >= hop) { hopCounter = 0; analyseHop(); }

        shiftSlow += (desiredShift - shiftSlow) * retuneCoef;
        vibTerm += (desiredVib - vibTerm) * fastCoef;
        period += (targetPeriod - period) * periodCoef;
        // Auto-Key mantém o sinal seco até o usuário confirmar a escala detectada.
        if (waitingForAutoKey) bypassGain = 0.0f;
        else bypassGain += (bypassTarget - bypassGain) * bypassCoef;
        const float shift = std::clamp(shiftSlow + vibTerm, -12.0f, 12.0f);
        const float ratio = std::exp2(shift / 12.0f);
        lastShift = shift;

        bool bad = false;
        for (int c = 0; c < numChannels; ++c) {
            const float x = channels[c][i];
            inPeak = std::max(inPeak, std::abs(x));
            const float wet = shifters[(size_t) c].process(x, period, ratio);
            const float dry = shifters[(size_t) c].delayedDry();
            float y = dry + (wet - dry) * bypassGain;
            if (!std::isfinite(y)) { y = 0.0f; bad = true; }
            channels[c][i] = y;
            outPeak = std::max(outPeak, std::abs(y));
        }
        if (bad) reset(); // protecao contra estado invalido (nunca deve ocorrer)
    }
    telemetry.inLevel.store(inPeak);
    telemetry.outLevel.store(outPeak);
    telemetry.outputMidi.store(telemetry.inputMidi.load() + lastShift);
}

} // namespace mixaura

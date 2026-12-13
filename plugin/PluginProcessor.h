#pragma once
#include "Presets.h"
#include "TuneEngine.h"
#include "LicenseClient.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace ParamIDs {
inline const juce::String key { "key" }, scale { "scale" }, retune { "retuneSpeed" }, amount { "amount" },
    flex { "flexTune" }, humanize { "humanize" }, vibrato { "naturalVibrato" }, tracking { "tracking" },
    mode { "mode" }, autoKey { "autoKey" }, quality { "quality" }, bypass { "bypass" }, scaleConfirmed { "scaleConfirmed" };
inline juce::String note(int i) { return "note" + juce::String(i); }
}

class AutoTuneProcessor : public juce::AudioProcessor {
public:
    AutoTuneProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    // Presets de fabrica: expostos ao host como programas e na interface.
    int getNumPrograms() override { return (int) mixaura::kPresets.size(); }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter() const override;

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // Atualiza os campos Key/Scale com a detecção; a correção só começa após confirmação.
    bool syncDetectedKeySelection();
    bool confirmDetectedScale();

    bool isLicensed() const noexcept { return licenseClient.isLicensed(); }
    bool hasStoredLicenseToken() const { return licenseClient.hasStoredToken(); }
    bool requestLicenseApproval(const juce::String& email, juce::String& message) { return licenseClient.requestApproval(email, message); }
    bool activateLicense(const juce::String& email, const juce::String& code, juce::String& message) { return licenseClient.activate(email, code, message); }
    bool validateStoredLicense(juce::String& message) { return licenseClient.validateStored(message); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;
    mixaura::TuneEngine engine;

private:
    std::atomic<float>* p(const juce::String& id) { return apvts.getRawParameterValue(id); }
    std::atomic<float> *keyP, *scaleP, *retuneP, *amountP, *flexP, *humanizeP, *vibratoP, *trackingP,
        *modeP, *autoKeyP, *qualityP, *bypassP, *scaleConfirmedP;
    std::array<std::atomic<float>*, 12> noteP {};
    int activeQuality = -1;
    int currentPreset = 0;
    MixAuraLicenseClient licenseClient;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AutoTuneProcessor)
};

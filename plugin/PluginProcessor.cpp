#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace mixaura;

juce::AudioProcessorValueTreeState::ParameterLayout AutoTuneProcessor::createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    StringArray notes, scales;
    for (auto* n : kNoteNames) notes.add(n);
    for (auto* s : kScaleNames) scales.add(s);

    auto pct = AudioParameterFloatAttributes().withLabel("%");
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID { ParamIDs::key, 1 }, "Key", notes, 0));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID { ParamIDs::scale, 1 }, "Scale", scales, 1));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID { ParamIDs::retune, 1 }, "Retune Speed",
        NormalisableRange<float>(0.0f, 400.0f, 0.1f, 0.35f), 15.0f, AudioParameterFloatAttributes().withLabel("ms")));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID { ParamIDs::amount, 1 }, "Correction Amount",
        NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f, pct));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID { ParamIDs::flex, 1 }, "Flex Tune",
        NormalisableRange<float>(0.0f, 100.0f, 0.1f), 55.0f, pct));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID { ParamIDs::humanize, 1 }, "Humanize",
        NormalisableRange<float>(0.0f, 100.0f, 0.1f), 25.0f, pct));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID { ParamIDs::vibrato, 1 }, "Natural Vibrato",
        NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f, pct));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID { ParamIDs::tracking, 1 }, "Tracking",
        NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f, pct));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID { ParamIDs::mode, 1 }, "Mode",
        StringArray { "Natural", "Hard Tune" }, 0));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID { ParamIDs::autoKey, 1 }, "Auto-Key",
        StringArray { "Off", "Auto-Key" }, 1));
    // Nao automatizavel: muda a latencia reportada ao host.
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID { ParamIDs::quality, 1 }, "Quality",
        StringArray { "Low Latency", "High Quality" }, 0, AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID { ParamIDs::scaleConfirmed, 1 }, "Confirm Scale", false));
    layout.add(std::make_unique<AudioParameterBool>(ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));
    for (int i = 0; i < 12; ++i)
        layout.add(std::make_unique<AudioParameterBool>(ParameterID { ParamIDs::note(i), 1 },
            String("Note ") + kNoteNames[i], true));
    return layout;
}

AutoTuneProcessor::AutoTuneProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "MixAuraAutoTune007", createLayout()) {
    keyP = p(ParamIDs::key); scaleP = p(ParamIDs::scale); retuneP = p(ParamIDs::retune);
    amountP = p(ParamIDs::amount); flexP = p(ParamIDs::flex); humanizeP = p(ParamIDs::humanize);
    vibratoP = p(ParamIDs::vibrato); trackingP = p(ParamIDs::tracking); modeP = p(ParamIDs::mode);
    autoKeyP = p(ParamIDs::autoKey); qualityP = p(ParamIDs::quality); bypassP = p(ParamIDs::bypass);
    scaleConfirmedP = p(ParamIDs::scaleConfirmed);
    for (int i = 0; i < 12; ++i) noteP[(size_t) i] = p(ParamIDs::note(i));
}

bool AutoTuneProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

juce::AudioProcessorParameter* AutoTuneProcessor::getBypassParameter() const {
    return apvts.getParameter(ParamIDs::bypass);
}

void AutoTuneProcessor::prepareToPlay(double sampleRate, int) {
    activeQuality = (int) qualityP->load();
    engine.prepare(sampleRate, (QualityMode) activeQuality); // unica alocacao do motor
    setLatencySamples(engine.getLatencySamples());
}

void AutoTuneProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    if (!license.isAuthorized()) { buffer.clear(); return; }
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c) buffer.clear(c, 0, buffer.getNumSamples());

    const int q = (int) qualityP->load();
    if (q != activeQuality) { // sem alocacao: buffers ja dimensionados para Alta Qualidade
        activeQuality = q;
        engine.setQuality((QualityMode) q);
        setLatencySamples(engine.getLatencySamples());
    }

    EngineParams ep;
    ep.key = (int) keyP->load();
    ep.scale = (ScaleType) (int) scaleP->load();
    uint16_t mask = 0;
    for (int i = 0; i < 12; ++i) if (noteP[(size_t) i]->load() > 0.5f) mask = (uint16_t) (mask | (1u << i));
    ep.enabledNotes = mask;
    ep.retuneMs = retuneP->load();
    ep.amount = amountP->load() * 0.01f;
    ep.flexTune = flexP->load() * 0.01f;
    ep.humanize = humanizeP->load() * 0.01f;
    ep.naturalVibrato = vibratoP->load() * 0.01f;
    ep.tracking = trackingP->load() * 0.01f;
    ep.mode = (CorrectionMode) (int) modeP->load();
    ep.autoKey = (AutoKeyMode) (int) autoKeyP->load();
    ep.scaleConfirmed = scaleConfirmedP->load() > 0.5f;
    ep.bypass = bypassP->load() > 0.5f;
    engine.setParams(ep);

    engine.process(buffer.getArrayOfWritePointers(), juce::jmin(numIn, TuneEngine::kMaxChannels), buffer.getNumSamples());
}

bool AutoTuneProcessor::syncDetectedKeySelection() {
    if (!engine.telemetry.keyConfirmed.load()) return false;
    const int key = engine.telemetry.detectedKey.load();
    const int scale = engine.telemetry.detectedMinor.load() ? (int) ScaleType::NaturalMinor : (int) ScaleType::Major;
    auto set = [this](const juce::String& id, int index) {
        auto* param = apvts.getParameter(id);
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1((float) index));
        param->endChangeGesture();
    };
    set(ParamIDs::key, key);
    set(ParamIDs::scale, scale);
    return true;
}

bool AutoTuneProcessor::confirmDetectedScale() {
    // Confirm the current Key/Scale fields. They may be Auto-Key's detection
    // or a deliberate manual selection by the user.
    auto* param = apvts.getParameter(ParamIDs::scaleConfirmed);
    param->beginChangeGesture();
    param->setValueNotifyingHost(1.0f);
    param->endChangeGesture();
    return true;
}

void AutoTuneProcessor::getStateInformation(juce::MemoryBlock& dest) {
    auto state = apvts.copyState();
    state.setProperty("version", 1, nullptr);
    state.setProperty("preset", currentPreset, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, dest);
}

void AutoTuneProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) {
            auto tree = juce::ValueTree::fromXml(*xml);
            currentPreset = (int) tree.getProperty("preset", 0);
            apvts.replaceState(tree);
        }
}

void AutoTuneProcessor::setCurrentProgram(int index) {
    if (index < 0 || index >= (int) kPresets.size()) return;
    currentPreset = index;
    const auto& pr = kPresets[(size_t) index];
    auto set = [this](const juce::String& id, float value) {
        auto* param = apvts.getParameter(id);
        param->beginChangeGesture();
        param->setValueNotifyingHost(param->convertTo0to1(value));
        param->endChangeGesture();
    };
    set(ParamIDs::retune, pr.retuneMs);
    set(ParamIDs::amount, pr.amount);
    set(ParamIDs::flex, pr.flexTune);
    set(ParamIDs::humanize, pr.humanize);
    set(ParamIDs::vibrato, pr.vibrato);
    set(ParamIDs::tracking, pr.tracking);
    set(ParamIDs::mode, (float) pr.mode);
}

const juce::String AutoTuneProcessor::getProgramName(int index) {
    return index >= 0 && index < (int) kPresets.size() ? juce::String(kPresets[(size_t) index].name) : juce::String();
}

juce::AudioProcessorEditor* AutoTuneProcessor::createEditor() { return new AutoTuneEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AutoTuneProcessor(); }

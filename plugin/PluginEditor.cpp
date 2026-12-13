#include "PluginEditor.h"

using namespace juce;

const Colour MixAuraLookAndFeel::accent { 0xff1fa6ff };
const Colour MixAuraLookAndFeel::panel { 0xff10161f };
const Colour MixAuraLookAndFeel::background { 0xff080b10 };
const Colour MixAuraLookAndFeel::text { 0xffdfe6ee };

MixAuraLookAndFeel::MixAuraLookAndFeel() {
    setColour(ComboBox::backgroundColourId, Colour(0xff0c1118));
    setColour(ComboBox::outlineColourId, Colour(0xff26313f));
    setColour(ComboBox::textColourId, text);
    setColour(ComboBox::arrowColourId, text);
    setColour(PopupMenu::backgroundColourId, Colour(0xff0c1118));
    setColour(PopupMenu::highlightedBackgroundColourId, accent.withAlpha(0.35f));
    setColour(Slider::textBoxTextColourId, text);
    setColour(Slider::textBoxBackgroundColourId, Colour(0xff0c1118));
    setColour(Slider::textBoxOutlineColourId, Colour(0xff26313f));
    setColour(Label::textColourId, text);
    setColour(TextButton::buttonColourId, Colour(0xff121a24));
    setColour(TextButton::buttonOnColourId, accent.withAlpha(0.85f));
    setColour(TextButton::textColourOffId, text);
    setColour(TextButton::textColourOnId, Colours::white);
}

void MixAuraLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) {
    auto b = Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(4.0f);
    const float r = jmin(b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);

    Path track, value;
    track.addCentredArc(c.x, c.y, r - 3, r - 3, 0, a0, a1, true);
    value.addCentredArc(c.x, c.y, r - 3, r - 3, 0, a0, ang, true);
    g.setColour(Colour(0xff1b2633));
    g.strokePath(track, PathStrokeType(4.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(accent.withAlpha(0.35f));
    g.strokePath(value, PathStrokeType(9.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(accent);
    g.strokePath(value, PathStrokeType(4.0f, PathStrokeType::curved, PathStrokeType::rounded));

    const float kr = r * 0.68f;
    g.setGradientFill(ColourGradient(Colour(0xff2a3440), c.x, c.y - kr, Colour(0xff07090d), c.x, c.y + kr, false));
    g.fillEllipse(c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour(Colour(0xff313d4b));
    g.drawEllipse(c.x - kr, c.y - kr, kr * 2, kr * 2, 1.0f);
    Path ptr;
    ptr.addRoundedRectangle(-1.5f, -kr + 4, 3.0f, kr * 0.45f, 1.5f);
    g.setColour(text);
    g.fillPath(ptr, AffineTransform::rotation(ang).translated(c.x, c.y));
}

AutoTuneEditor::AutoTuneEditor(AutoTuneProcessor& p) : AudioProcessorEditor(p), proc(p) {
    setLookAndFeel(&lnf);
    setupCombo(key, ParamIDs::key, "Key");
    setupCombo(scale, ParamIDs::scale, "Scale");
    setupCombo(mode, ParamIDs::mode, "Mode");
    setupCombo(autoKey, ParamIDs::autoKey, "Auto-Key");
    setupKnob(retune, ParamIDs::retune, "Retune Speed");
    setupKnob(humanize, ParamIDs::humanize, "Humanize");
    setupKnob(flex, ParamIDs::flex, "Flex Tune");
    setupKnob(vibrato, ParamIDs::vibrato, "Natural Vibrato");
    setupKnob(tracking, ParamIDs::tracking, "Tracking");
    setupKnob(amount, ParamIDs::amount, "Amount");

    bypassBtn.setClickingTogglesState(true);
    addAndMakeVisible(bypassBtn);
    bypassAtt = std::make_unique<ButtonAtt>(proc.apvts, ParamIDs::bypass, bypassBtn);

    for (int i = 0; i < 12; ++i) {
        auto& b = noteBtns[(size_t) i];
        b.setButtonText(mixaura::kNoteNames[i]);
        b.setClickingTogglesState(true);
        b.setTooltip("Habilita/desabilita a nota como destino de correcao");
        addAndMakeVisible(b);
        noteAtts[(size_t) i] = std::make_unique<ButtonAtt>(proc.apvts, ParamIDs::note(i), b);
    }

    autoKeyBtn.setClickingTogglesState(true);
    autoKeyBtn.onClick = [this] {
        auto* p = proc.apvts.getParameter(ParamIDs::autoKey);
        const int next = autoKeyBtn.getToggleState() ? 1 : 0;
        p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1((float) next)); p->endChangeGesture();
        auto* confirmed = proc.apvts.getParameter(ParamIDs::scaleConfirmed);
        confirmed->beginChangeGesture(); confirmed->setValueNotifyingHost(0.0f); confirmed->endChangeGesture();
        confirmScaleBtn.setEnabled(false);
    };
    addAndMakeVisible(autoKeyBtn);
    confirmScaleBtn.onClick = [this] { proc.confirmDetectedScale(); };
    addAndMakeVisible(confirmScaleBtn);
    keyStatus.setJustificationType(Justification::centredLeft);
    keyStatus.setFont(Font(FontOptions(13.0f)));
    addAndMakeVisible(keyStatus);

    juce::String lastCategory;
    for (int i = 0; i < (int) mixaura::kPresets.size(); ++i) {
        const juce::String cat = mixaura::kPresets[(size_t) i].category;
        if (cat != lastCategory) { presetBox.addSectionHeading(cat == "Estilos" ? "Inspirados em estilos (nao oficiais)" : cat); lastCategory = cat; }
        presetBox.addItem(proc.getProgramName(i), i + 1);
    }
    presetBox.setSelectedId(proc.getCurrentProgram() + 1, dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram(presetBox.getSelectedId() - 1); };
    licenseEmail.setTextToShowWhenEmpty("Seu Gmail", Colour(0xff7f8b99));
    licenseEmail.setInputRestrictions(254, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789@._+-");
    licenseCode.setTextToShowWhenEmpty("Senha dos clientes ou chave do proprietário", Colour(0xff7f8b99));
    licenseCode.setInputRestrictions(80, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-");
    addAndMakeVisible(licenseEmail);
    addAndMakeVisible(licenseCode);
    addAndMakeVisible(requestLicenseBtn);
    addAndMakeVisible(activateLicenseBtn);
    licenseStatus.setText("Ative sua licença para liberar o processamento de áudio.", dontSendNotification);
    licenseStatus.setJustificationType(Justification::centred);
    licenseStatus.setColour(Label::textColourId, Colour(0xffdfe6ee));
    addAndMakeVisible(licenseStatus);
    requestLicenseBtn.onClick = [this] {
        juce::String message;
        const bool sent = proc.requestLicenseApproval(licenseEmail.getText(), message);
        licenseStatus.setText(message, dontSendNotification);
        if (sent) licenseCode.grabKeyboardFocus();
    };
    activateLicenseBtn.onClick = [this] {
        juce::String message;
        if (proc.activateLicense(licenseEmail.getText(), licenseCode.getText(), message)) {
            licenseTokenPresent = true;
            licenseCheckDone = true;
            licenseCheckTicks = 0;
            licenseStatus.setText(message, dontSendNotification);
            setProcessingUiVisible(true);
            repaint();
        } else licenseStatus.setText(message, dontSendNotification);
    };

    presetLabel.setText("Preset", dontSendNotification);
    presetLabel.setFont(Font(FontOptions(14.0f, Font::bold)));
    addAndMakeVisible(presetBox);
    addAndMakeVisible(presetLabel);

    inHist.fill(-1.0f);
    outHist.fill(-1.0f);
    setSize(900, 580);
    licenseTokenPresent = proc.hasStoredLicenseToken();
    setProcessingUiVisible(proc.isLicensed());
    startTimerHz(30);
}

AutoTuneEditor::~AutoTuneEditor() {
    stopTimer();
    if (licenseThread.joinable()) licenseThread.join();
    setLookAndFeel(nullptr);
}

void AutoTuneEditor::setProcessingUiVisible(bool visible) {
    juce::Component* components[] = { &key.box, &key.label, &scale.box, &scale.label,
        &mode.box, &mode.label, &autoKey.box, &autoKey.label, &retune.slider, &retune.label,
        &humanize.slider, &humanize.label, &flex.slider, &flex.label, &vibrato.slider, &vibrato.label,
        &tracking.slider, &tracking.label, &amount.slider, &amount.label, &bypassBtn, &autoKeyBtn,
        &confirmScaleBtn, &keyStatus, &presetBox, &presetLabel };
    for (auto* component : components) component->setVisible(visible);
    for (auto& button : noteBtns) button.setVisible(visible);
    licenseEmail.setVisible(!visible);
    licenseCode.setVisible(!visible);
    requestLicenseBtn.setVisible(!visible);
    activateLicenseBtn.setVisible(!visible);
    licenseStatus.setVisible(!visible);
}

void AutoTuneEditor::setupKnob(Knob& k, const String& id, const String& name) {
    k.slider.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(Slider::TextBoxBelow, false, 74, 20);
    k.label.setText(name, dontSendNotification);
    k.label.setJustificationType(Justification::centred);
    k.label.setFont(Font(FontOptions(14.0f, Font::bold)));
    addAndMakeVisible(k.slider);
    addAndMakeVisible(k.label);
    k.att = std::make_unique<SliderAtt>(proc.apvts, id, k.slider);
}

void AutoTuneEditor::setupCombo(Combo& c, const String& id, const String& name) {
    auto* param = dynamic_cast<AudioParameterChoice*>(proc.apvts.getParameter(id));
    c.box.addItemList(param->choices, 1);
    c.label.setText(name, dontSendNotification);
    c.label.setFont(Font(FontOptions(14.0f, Font::bold)));
    addAndMakeVisible(c.box);
    addAndMakeVisible(c.label);
    c.att = std::make_unique<ComboAtt>(proc.apvts, id, c.box);
}

void AutoTuneEditor::resized() {
    auto placeCombo = [](Combo& c, int x, int y, int w) {
        c.label.setBounds(x, y, w, 18);
        c.box.setBounds(x, y + 20, w, 26);
    };
    auto placeKnob = [](Knob& k, int x, int y) {
        k.label.setBounds(x - 10, y, 120, 18);
        k.slider.setBounds(x, y + 18, 100, 96);
    };
    placeCombo(key, 24, 140, 96);
    placeCombo(scale, 128, 140, 110);
    placeCombo(mode, 24, 196, 96);
    autoKeyBtn.setBounds(128, 196, 110, 26);
    confirmScaleBtn.setBounds(128, 226, 110, 26);
    placeKnob(retune, 26, 308);
    placeKnob(humanize, 134, 308);

    placeKnob(flex, 660, 130);
    placeKnob(vibrato, 660, 248);
    placeKnob(tracking, 660, 366);
    placeKnob(amount, 548, 130);
    amount.slider.setVisible(true);

    dialArea = { 330.0f, 130.0f, 210.0f, 210.0f };
    graphArea = { 250.0f, 360.0f, 395.0f, 120.0f };
    meterArea = { 790.0f, 130.0f, 90.0f, 350.0f };

    presetLabel.setBounds(660, 14, 60, 26);
    presetBox.setBounds(720, 14, 166, 26);
    keyStatus.setBounds(24, 432, 214, 20);


    licenseEmail.setBounds(270, 220, 360, 34);
    licenseCode.setBounds(270, 264, 360, 34);
    requestLicenseBtn.setBounds(270, 310, 174, 36);
    activateLicenseBtn.setBounds(456, 310, 174, 36);
    licenseStatus.setBounds(210, 360, 480, 44);

    bypassBtn.setBounds(20, 512, 90, 34);
    const int noteW = 54, noteX = 124;
    for (int i = 0; i < 12; ++i) noteBtns[(size_t) i].setBounds(noteX + i * (noteW + 4), 512, noteW, 34);
}

void AutoTuneEditor::paint(Graphics& g) {
    g.setGradientFill(ColourGradient(Colour(0xff121923), 0, 0, MixAuraLookAndFeel::background, 0, (float) getHeight(), false));
    g.fillAll();

    // Cabecalho / marca
    g.setColour(Colour(0xff0b1017));
    g.fillRect(0, 0, getWidth(), 112);
    g.setColour(MixAuraLookAndFeel::accent.withAlpha(0.6f));
    g.fillRect(0, 111, getWidth(), 1);
    g.setColour(MixAuraLookAndFeel::text);
    g.setFont(Font(FontOptions(34.0f, Font::bold | Font::italic)));
    g.drawText("MixAura", 24, 18, 220, 40, Justification::left);
    g.setColour(MixAuraLookAndFeel::accent);
    g.setFont(Font(FontOptions(20.0f, Font::bold | Font::italic)));
    g.drawText("AudioLab", 110, 56, 140, 26, Justification::left);
    g.setColour(MixAuraLookAndFeel::text.withAlpha(0.8f));
    g.setFont(Font(FontOptions(15.0f)));
    g.drawText("MixAura AudioLab", 300, 14, 300, 20, Justification::centred);
    g.setFont(Font(FontOptions(40.0f, Font::bold | Font::italic)));
    g.setColour(MixAuraLookAndFeel::text);
    g.drawText("Auto-Tune", 270, 32, 260, 46, Justification::right);
    g.setColour(MixAuraLookAndFeel::accent);
    g.drawText("007", 536, 32, 100, 46, Justification::left);
    g.setColour(MixAuraLookAndFeel::text.withAlpha(0.7f));
    g.setFont(Font(FontOptions(11.0f)));
    g.drawText("C O R R E C A O   D E   A F I N A C A O   P R O F I S S I O N A L", 230, 80, 440, 16, Justification::centred);

    // Paineis
    g.setColour(MixAuraLookAndFeel::panel);
    g.fillRoundedRectangle(14.0f, 128.0f, 234.0f, 364.0f, 8.0f);
    g.fillRoundedRectangle(782.0f, 124.0f, 104.0f, 368.0f, 8.0f);
    g.fillRoundedRectangle(10.0f, 502.0f, 880.0f, 54.0f, 8.0f);

    drawTargetDial(g, dialArea);
    drawGraph(g, graphArea);
    drawMeters(g, meterArea);
    if (!proc.isLicensed()) {
        g.setColour(Colour(0xff080b10).withAlpha(0.97f));
        g.fillRoundedRectangle(150.0f, 150.0f, 600.0f, 300.0f, 14.0f);
        g.setColour(MixAuraLookAndFeel::accent);
        g.drawRoundedRectangle(150.0f, 150.0f, 600.0f, 300.0f, 14.0f, 1.5f);
        g.setColour(MixAuraLookAndFeel::text);
        g.setFont(Font(FontOptions(25.0f, Font::bold)));
        g.drawText("ATIVAÇÃO DO MIXAURA AUTO-TUNE", 180, 170, 540, 36, Justification::centred);
        g.setFont(Font(FontOptions(13.0f)));
        g.drawText("Solicite aprovação do seu Gmail ou informe sua senha de ativação.", 180, 198, 540, 20, Justification::centred);
        g.setColour(Colour(0xfff2b84b));
        g.drawText("O processamento de áudio fica bloqueado até a licença ser validada.", 180, 414, 540, 18, Justification::centred);
    }
}

void AutoTuneEditor::drawTargetDial(Graphics& g, Rectangle<float> a) {
    const auto& t = proc.engine.telemetry;
    const auto c = a.getCentre();
    const float r = a.getWidth() * 0.5f;
    const bool voiced = t.voiced.load();
    const float target = t.targetMidi.load();
    const float cents = voiced && target >= 0 ? (t.inputMidi.load() - target) * 100.0f : 0.0f;

    g.setColour(Colour(0xff0a0f15));
    g.fillEllipse(a);
    g.setColour(Colour(0xff1f2a37));
    g.drawEllipse(a.reduced(2), 2.0f);

    // Escala de desvio: -50 .. +50 cents
    const float a0 = -2.4f, a1 = 2.4f;
    for (int i = 0; i <= 40; ++i) {
        const float ang = a0 + (a1 - a0) * i / 40.0f;
        const float v = -50.0f + i * 2.5f;
        const bool lit = voiced && ((cents >= 0 && v >= 0 && v <= cents) || (cents < 0 && v <= 0 && v >= cents));
        g.setColour(lit ? MixAuraLookAndFeel::accent : Colour(0xff1c2733));
        Line<float> tick(c.getPointOnCircumference(r - 22, ang), c.getPointOnCircumference(r - 8, ang));
        g.drawLine(tick, i == 20 ? 3.0f : 2.0f);
    }

    String name = "--";
    if (target >= 0) name = String(mixaura::kNoteNames[((int) target) % 12]).upToFirstOccurrenceOf("/", false, false) + String((int) target / 12 - 1);
    g.setColour(target >= 0 ? MixAuraLookAndFeel::accent : MixAuraLookAndFeel::text.withAlpha(0.3f));
    g.setFont(Font(FontOptions(52.0f, Font::bold)));
    g.drawText(name, a.withSizeKeepingCentre(r * 1.6f, 60.0f).translated(0, -8), Justification::centred);
    g.setColour(MixAuraLookAndFeel::text.withAlpha(0.8f));
    g.setFont(Font(FontOptions(14.0f)));
    g.drawText(voiced ? String(cents, 1) + " cents" : "Target", a.withSizeKeepingCentre(r, 20.0f).translated(0, 36), Justification::centred);
    if (voiced) {
        const float in = t.inputMidi.load();
        const int n = (int) std::lround(in);
        const String detected = String(mixaura::kNoteNames[((n % 12) + 12) % 12]).upToFirstOccurrenceOf("/", false, false) + String(n / 12 - 1);
        g.setColour(MixAuraLookAndFeel::text.withAlpha(0.55f));
        g.setFont(Font(FontOptions(12.0f)));
        g.drawText("Detectada: " + detected + "  ->  Corrigida", a.withSizeKeepingCentre(r * 1.6f, 16.0f).translated(0, 58), Justification::centred);
    }
}

void AutoTuneEditor::drawGraph(Graphics& g, Rectangle<float> a) {
    g.setColour(Colour(0xff0a0f15));
    g.fillRoundedRectangle(a, 6.0f);
    float centre = 0.0f;
    int count = 0;
    for (float v : outHist) if (v > 0) { centre += v; ++count; }
    if (count == 0) return;
    centre /= (float) count;
    const float range = 6.0f; // +-6 semitons
    auto yFor = [&](float m) { return jlimit(a.getY(), a.getBottom(), a.getCentreY() - (m - centre) / range * a.getHeight() * 0.5f); };

    g.setColour(Colour(0xff17212c));
    for (int s = -5; s <= 5; ++s) g.drawHorizontalLine((int) yFor(std::round(centre) + s), a.getX(), a.getRight());

    auto drawLine = [&](const std::array<float, kHistory>& h, Colour col, float th) {
        Path path;
        bool started = false;
        for (int i = 0; i < kHistory; ++i) {
            const float v = h[(size_t) ((histPos + i) % kHistory)];
            const float x = a.getX() + a.getWidth() * i / (float) (kHistory - 1);
            if (v <= 0) { started = false; continue; }
            if (!started) { path.startNewSubPath(x, yFor(v)); started = true; } else path.lineTo(x, yFor(v));
        }
        g.setColour(col);
        g.strokePath(path, PathStrokeType(th));
    };
    drawLine(inHist, Colour(0xff6b7785), 1.2f);
    drawLine(outHist, MixAuraLookAndFeel::accent, 2.0f);
    g.setColour(MixAuraLookAndFeel::text.withAlpha(0.5f));
    g.setFont(Font(FontOptions(11.0f)));
    g.drawText("cinza: entrada   azul: corrigido", a.reduced(6).removeFromTop(14), Justification::left);
}

void AutoTuneEditor::drawMeters(Graphics& g, Rectangle<float> a) {
    auto toDb = [](float v) { return Decibels::gainToDecibels(v, -60.0f); };
    auto bar = [&](Rectangle<float> r, float level, const String& label) {
        g.setColour(Colour(0xff0a0f15));
        g.fillRect(r);
        const float norm = jlimit(0.0f, 1.0f, (toDb(level) + 60.0f) / 60.0f);
        auto fill = r.withTop(r.getBottom() - r.getHeight() * norm);
        g.setColour(level > 0.98f ? Colours::red : MixAuraLookAndFeel::accent);
        g.fillRect(fill);
        g.setColour(MixAuraLookAndFeel::text.withAlpha(0.7f));
        g.setFont(Font(FontOptions(12.0f)));
        g.drawText(label, r.withY(r.getBottom() + 2).withHeight(14), Justification::centred);
    };
    auto area = a.withTrimmedBottom(20);
    bar(area.removeFromLeft(26).reduced(2, 0), meterIn, "In");
    area.removeFromLeft(6);
    bar(area.removeFromLeft(26).reduced(2, 0), meterOut, "Out");
    g.setFont(Font(FontOptions(11.0f)));
    for (int db : { 0, -12, -24, -36, -48 }) {
        const float y = a.getY() + (a.getHeight() - 20) * (1.0f - (db + 60.0f) / 60.0f);
        g.drawText(String(db), (int) area.getX() + 2, (int) y - 6, 30, 12, Justification::left);
    }
}

void AutoTuneEditor::timerCallback() {
    if (licenseCheckFinished.exchange(false)) {
        std::string message;
        {
            const std::lock_guard<std::mutex> lock(licenseMessageMutex);
            message = licenseMessage;
        }
        licenseCheckDone = true;
        licenseCheckTicks = 0;
        setProcessingUiVisible(proc.isLicensed());
        licenseStatus.setText(juce::String::fromUTF8(message.c_str()), dontSendNotification);
    }

    if (licenseTokenPresent && (!licenseCheckDone || ++licenseCheckTicks >= 1800)
        && !licenseCheckRunning.exchange(true)) {
        if (licenseThread.joinable()) licenseThread.join();
        licenseThread = std::thread([this] {
            juce::String message;
            proc.validateStoredLicense(message);
            {
                const std::lock_guard<std::mutex> lock(licenseMessageMutex);
                licenseMessage = message.toStdString();
            }
            licenseCheckFinished.store(true);
            licenseCheckRunning.store(false);
        });
    }

    if (!proc.isLicensed()) { repaint(); return; }
    const auto& t = proc.engine.telemetry;
    const bool voiced = t.voiced.load();
    inHist[(size_t) histPos] = voiced ? t.inputMidi.load() : -1.0f;
    outHist[(size_t) histPos] = voiced ? t.outputMidi.load() : -1.0f;
    histPos = (histPos + 1) % kHistory;
    meterIn = jmax(t.inLevel.load(), meterIn * 0.85f);
    meterOut = jmax(t.outLevel.load(), meterOut * 0.85f);

    // Destaca as notas que estao realmente ativas (escala x notas habilitadas x Auto-Key).
    const int mask = t.activeMask.load();
    if (mask != lastMask) {
        lastMask = mask;
        for (int i = 0; i < 12; ++i)
            noteBtns[(size_t) i].setColour(TextButton::buttonOnColourId,
                ((mask >> i) & 1) ? MixAuraLookAndFeel::accent : MixAuraLookAndFeel::accent.withAlpha(0.3f));
    }

    const int autoMode = (int) proc.apvts.getRawParameterValue(ParamIDs::autoKey)->load();
    autoKeyBtn.setToggleState(autoMode != 0, dontSendNotification);
    String status;
    if (autoMode == 0) status = "Auto-Key desligado";
    else if (t.keyConfirmed.load()) {
        const int detectedKey = t.detectedKey.load();
        const int detectedScale = t.detectedMinor.load() ? 2 : 1;
        if (detectedKey != lastSyncedKey || detectedScale != lastSyncedScale) {
            if (proc.syncDetectedKeySelection()) {
                lastSyncedKey = detectedKey; lastSyncedScale = detectedScale;
                auto* confirmed = proc.apvts.getParameter(ParamIDs::scaleConfirmed);
                confirmed->beginChangeGesture(); confirmed->setValueNotifyingHost(0.0f); confirmed->endChangeGesture();
            }
        }
        const bool confirmed = proc.apvts.getRawParameterValue(ParamIDs::scaleConfirmed)->load() > 0.5f;
        status = String("Detectado: ") + mixaura::kNoteNames[detectedKey] + (t.detectedMinor.load() ? " menor" : " maior")
               + (confirmed ? "  |  Escala confirmada" : "  |  confirme a escala");
        confirmScaleBtn.setEnabled(!confirmed);
    } else {
        status = "Analisando... " + String(t.keyEvidence.load(), 1) + " s de evidencia";
        confirmScaleBtn.setEnabled(false);
    }
    keyStatus.setText(status, dontSendNotification);
    if (autoMode == 0) confirmScaleBtn.setEnabled(false);

    if (proc.getCurrentProgram() != lastPreset) {
        lastPreset = proc.getCurrentProgram();
        presetBox.setSelectedId(lastPreset + 1, dontSendNotification);
    }

    repaint(dialArea.toNearestInt().expanded(4));
    repaint(graphArea.toNearestInt().expanded(4));
    repaint(meterArea.toNearestInt().expanded(4));
}

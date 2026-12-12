#pragma once
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <atomic>

class MixAuraLicenseManager final : private juce::Thread {
public:
    MixAuraLicenseManager() : juce::Thread("MixAura License Worker") {
        const auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("MixAura");
        dir.createDirectory();
        dataFile = dir.getChildFile("autotune-license.properties");
        juce::PropertiesFile::Options opts;
        opts.applicationName = "MixAuraAutoTune007";
        opts.filenameSuffix = "settings";
        opts.osxLibrarySubFolder = "Application Support";
        properties = std::make_unique<juce::PropertiesFile>(dataFile, opts);
        deviceId = properties->getValue("deviceId");
        if (deviceId.isEmpty()) { deviceId = juce::Uuid().toString().removeCharacters("{}-"); properties->setValue("deviceId", deviceId); properties->saveIfNeeded(); }
        email = properties->getValue("email");
        token = properties->getValue("token");
        if (token.isNotEmpty() && email.isNotEmpty()) { pendingAction = "validate"; startThread(); }
    }
    ~MixAuraLicenseManager() override { stopThread(3000); }
    void startTrial(const juce::String& e) { enqueue("startTrial", e, {}); }
    void activate(const juce::String& e, const juce::String& c) { enqueue("activate", e, c); }
    bool isAuthorized() const noexcept { return authorized.load(); }
    juce::String getStatus() const { const juce::ScopedLock sl(lock); return status; }
    juce::String getEmail() const { const juce::ScopedLock sl(lock); return email; }
private:
    void enqueue(const juce::String& action, const juce::String& e, const juce::String& code) {
        { const juce::ScopedLock sl(lock); pendingAction=action; pendingEmail=e.trim().toLowerCase(); pendingCode=code.trim(); status="Conectando ao servidor de licenças..."; }
        startThread();
    }
    void run() override {
        while (!threadShouldExit()) {
            juce::String action, e, code, savedToken;
            { const juce::ScopedLock sl(lock); action=pendingAction; e=pendingEmail.isNotEmpty()?pendingEmail:email; code=pendingCode; savedToken=token; pendingAction.clear(); pendingEmail.clear(); pendingCode.clear(); }
            if (action.isEmpty()) break;
            juce::DynamicObject::Ptr payload = new juce::DynamicObject();
            payload->setProperty("action", action);
            payload->setProperty("productId", "mixaura-autotune");
            payload->setProperty("email", e);
            payload->setProperty("deviceId", deviceId);
            if (action == "activate") payload->setProperty("code", code);
            if (action == "validate") payload->setProperty("token", savedToken);
            auto url = juce::URL("https://jnsz5sed4b.zite.so/api/license.json").withPOSTData(juce::JSON::toString(juce::var(payload.get())));
            int httpStatus=0;
            auto stream=url.createInputStream(juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withExtraHeaders("Content-Type: application/json\r\nAccept: application/json\r\n")
                .withConnectionTimeoutMs(10000).withStatusCode(&httpStatus).withNumRedirectsToFollow(3));
            juce::var response;
            if (stream) response=juce::JSON::parse(stream->readEntireStreamAsString());
            auto* obj=response.getDynamicObject();
            const bool ok=obj && (bool)obj->getProperty("ok");
            if (ok && (action=="startTrial" || action=="activate")) {
                const auto newToken=obj->getProperty("token").toString();
                if (newToken.isNotEmpty()) { token=newToken; email=e; properties->setValue("token",token); properties->setValue("email",email); properties->saveIfNeeded(); }
            }
            if (action=="validate") authorized.store(ok && (bool)obj->getProperty("active"));
            else if (ok) authorized.store(true);
            else authorized.store(false);
            { const juce::ScopedLock sl(lock);
              if (ok) status = action=="validate" ? "Licença validada." : (obj->getProperty("type").toString()=="trial" ? "Teste gratuito de 7 dias ativado." : "Licença ativada com sucesso.");
              else status = obj ? obj->getProperty("error").toString() : "Não foi possível conectar ao servidor. Verifique a internet.";
              if (status.isEmpty()) status="Licença não autorizada.";
            }
        }
    }
    juce::File dataFile;
    std::unique_ptr<juce::PropertiesFile> properties;
    juce::String deviceId, email, token, pendingAction, pendingEmail, pendingCode, status="Informe seu e-mail e ative a licença.";
    mutable juce::CriticalSection lock;
    std::atomic<bool> authorized { false };
};

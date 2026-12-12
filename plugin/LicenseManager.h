#pragma once
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <atomic>
#include <cstdint>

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
        if (deviceId.isEmpty()) {
            deviceId = juce::Uuid().toString().removeCharacters("{}-");
            properties->setValue("deviceId", deviceId);
            properties->saveIfNeeded();
        }
        email = properties->getValue("email");
        token = properties->getValue("token");
        expiryTimeMs.store(properties->getValue("trialExpiryMs").getLargeIntValue());
        if (token.isNotEmpty() && email.isNotEmpty()) {
            pendingAction = "validate";
            startThread();
        }
    }

    ~MixAuraLicenseManager() override { signalThreadShouldExit(); stopThread(3000); }

    void startTrial(const juce::String& e, const juce::String& trialKey) {
        enqueue("startTrial", e, trialKey);
    }
    void activate(const juce::String& e, const juce::String& c) {
        enqueue("activate", e, c);
    }
    bool isAuthorized() const noexcept {
        const auto expiry = expiryTimeMs.load();
        if (expiry > 0 && juce::Time::getCurrentTime().toMilliseconds() >= expiry)
            return false;
        return authorized.load();
    }
    juce::String getStatus() const { const juce::ScopedLock sl(lock); return status; }
    juce::String getEmail() const { const juce::ScopedLock sl(lock); return email; }

private:
    void enqueue(const juce::String& action, const juce::String& e, const juce::String& code) {
        {
            const juce::ScopedLock sl(lock);
            pendingAction = action;
            pendingEmail = e.trim().toLowerCase();
            pendingCode = code.trim();
            status = "Conectando ao servidor de licenças...";
        }
        startThread();
    }

    void run() override {
        int idleSeconds = 0;
        while (!threadShouldExit()) {
            juce::String action, e, code, savedToken;
            {
                const juce::ScopedLock sl(lock);
                action = pendingAction;
                e = pendingEmail.isNotEmpty() ? pendingEmail : email;
                code = pendingCode;
                savedToken = token;
                pendingAction.clear();
                pendingEmail.clear();
                pendingCode.clear();
            }

            if (action.isEmpty()) {
                if (savedToken.isEmpty()) break;
                if (++idleSeconds >= 60) {
                    action = "validate";
                    idleSeconds = 0;
                } else {
                    juce::Thread::sleep(1000);
                    continue;
                }
            } else {
                idleSeconds = 0;
            }

            juce::DynamicObject::Ptr payload = new juce::DynamicObject();
            payload->setProperty("action", action);
            payload->setProperty("productId", "mixaura-autotune");
            payload->setProperty("email", e);
            payload->setProperty("deviceId", deviceId);
            if (action == "activate") payload->setProperty("code", code);
            if (action == "startTrial") payload->setProperty("trialCode", code);
            if (action == "validate") payload->setProperty("token", savedToken);

            auto url = juce::URL("https://jnsz5sed4b.zite.so/api/license.json")
                .withPOSTData(juce::JSON::toString(juce::var(payload.get())));
            int httpStatus = 0;
            auto stream = url.createInputStream(juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                .withExtraHeaders("Content-Type: application/json\\r\\nAccept: application/json\\r\\n")
                .withConnectionTimeoutMs(10000).withStatusCode(&httpStatus).withNumRedirectsToFollow(3));
            juce::var response;
            if (stream) response = juce::JSON::parse(stream->readEntireStreamAsString());
            auto* obj = response.getDynamicObject();
            const bool hasResponse = obj != nullptr;
            const bool ok = hasResponse && (bool) obj->getProperty("ok");

            if (ok && (action == "startTrial" || action == "activate")) {
                const auto newToken = obj->getProperty("token").toString();
                if (newToken.isNotEmpty()) {
                    token = newToken;
                    email = e;
                    properties->setValue("token", token);
                    properties->setValue("email", email);
                    properties->saveIfNeeded();
                }
            }

            if (ok && (action == "startTrial" || (action == "validate" && obj->getProperty("type").toString() == "trial"))) {
                auto remaining = (juce::int64) obj->getProperty("remainingMs");
                if (remaining > 0) {
                    const auto expiry = juce::Time::getCurrentTime().toMilliseconds() + remaining;
                    expiryTimeMs.store(expiry);
                    properties->setValue("trialExpiryMs", juce::String(expiry));
                    properties->saveIfNeeded();
                }
            }
            if (ok && action == "activate") {
                expiryTimeMs.store(0);
                properties->removeValue("trialExpiryMs");
                properties->saveIfNeeded();
            }

            if (ok) {
                authorized.store(true);
            } else if (hasResponse) {
                authorized.store(false);
                if ((bool) obj->getProperty("trialExpired")) {
                    expiryTimeMs.store(juce::Time::getCurrentTime().toMilliseconds());
                }
            }

            {
                const juce::ScopedLock sl(lock);
                if (ok) {
                    status = action == "validate" ? "Licença validada."
                        : (obj->getProperty("type").toString() == "trial"
                            ? "Teste gratuito de 7 dias ativado."
                            : "Licença ativada com sucesso.");
                } else if (hasResponse) {
                    status = obj->getProperty("error").toString();
                } else {
                    status = "Sem conexão com o servidor. A licença será verificada novamente.";
                }
                if (status.isEmpty()) status = "Licença não autorizada.";
            }
        }
    }

    juce::File dataFile;
    std::unique_ptr<juce::PropertiesFile> properties;
    juce::String deviceId, email, token, pendingAction, pendingEmail, pendingCode, status = "Informe seu e-mail e a chave de licença.";
    mutable juce::CriticalSection lock;
    std::atomic<bool> authorized { false };
    std::atomic<juce::int64> expiryTimeMs { 0 };
};

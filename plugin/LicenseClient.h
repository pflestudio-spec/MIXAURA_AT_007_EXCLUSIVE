#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <string>
#include <utility>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <winhttp.h>
#endif

class MixAuraLicenseClient {
public:
    bool isLicensed() const noexcept { return licensed.load(); }
    bool hasStoredToken() const { return !readCredentials().second.isEmpty(); }

    bool requestApproval(const juce::String& email, juce::String& message) {
        auto result = post("request", email, {}, {});
        message = result.getProperty("message", result.getProperty("error", "Não foi possível enviar a solicitação.")).toString();
        return (bool) result.getProperty("pendingApproval", false);
    }

    bool activate(const juce::String& email, const juce::String& code, juce::String& message) {
        auto result = post("activate", email, code, {});
        if (!(bool) result.getProperty("ok", false)) {
            message = result.getProperty("error", "Ativação recusada.").toString();
            licensed.store(false);
            return false;
        }
        const auto token = result.getProperty("token", {}).toString();
        if (token.isEmpty()) {
            message = "O servidor não retornou um token de licença.";
            licensed.store(false);
            return false;
        }
        saveCredentials(email.trim().toLowerCase(), token);
        licensed.store(true);
        message = result.getProperty("type", "buyer").toString() == "owner"
            ? "Licença vitalícia do proprietário ativada."
            : "Licença ativada neste dispositivo.";
        return true;
    }

    bool validateStored(juce::String& message) {
        const auto credentials = readCredentials();
        if (credentials.second.isEmpty()) {
            licensed.store(false);
            message = "Informe seu Gmail e a senha de ativação.";
            return false;
        }
        auto result = post("validate", credentials.first, {}, credentials.second);
        const bool ok = (bool) result.getProperty("ok", false)
            && (bool) result.getProperty("active", false);
        licensed.store(ok);
        message = ok ? "Licença validada." : result.getProperty("error", "Licença não autorizada.").toString();
        return ok;
    }

private:
    juce::File dataFolder() const {
        auto folder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("MixAura").getChildFile("AutoTune007");
        folder.createDirectory();
        return folder;
    }

    juce::String deviceId() const {
        auto file = dataFolder().getChildFile("device.id");
        if (file.existsAsFile()) {
            auto value = file.loadFileAsString().trim();
            if (value.length() >= 16) return value;
        }
        auto value = juce::Uuid().toString().removeCharacters("{}-");
        file.replaceWithText(value);
        return value;
    }

    std::pair<juce::String, juce::String> readCredentials() const {
        auto lines = juce::StringArray::fromLines(dataFolder().getChildFile("license.dat").loadFileAsString());
        if (lines.size() < 2) return {};
        return { lines[0].trim(), lines[1].trim() };
    }

    void saveCredentials(const juce::String& email, const juce::String& token) {
        dataFolder().getChildFile("license.dat").replaceWithText(email + "\n" + token);
    }

    juce::var post(const juce::String& action, const juce::String& email,
                   const juce::String& code, const juce::String& token) const {
        juce::DynamicObject::Ptr body = new juce::DynamicObject();
        body->setProperty("action", action);
        body->setProperty("productId", "mixaura-autotune");
        body->setProperty("email", email.trim().toLowerCase());
        body->setProperty("deviceId", deviceId());
        if (code.isNotEmpty()) body->setProperty("code", code.trim());
        if (token.isNotEmpty()) body->setProperty("token", token);
        const auto json = juce::JSON::toString(juce::var(body.get()));
        const std::string bytes(json.toStdString());
#if JUCE_WINDOWS
        HINTERNET session = WinHttpOpen(L"MixAuraAutoTune007/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                       WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) return {};
        WinHttpSetTimeouts(session, 5000, 5000, 7000, 7000);
        HINTERNET connection = WinHttpConnect(session, L"jnsz5sed4b.zite.so", INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!connection) { WinHttpCloseHandle(session); return {}; }
        HINTERNET request = WinHttpOpenRequest(connection, L"POST", L"/api/license.json", nullptr,
                                               WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                               WINHTTP_FLAG_SECURE);
        if (!request) { WinHttpCloseHandle(connection); WinHttpCloseHandle(session); return {}; }
        const wchar_t* headers = L"Content-Type: application/json\r\nAccept: application/json\r\n";
        BOOL sent = WinHttpSendRequest(request, headers, (DWORD)-1L,
                                       (LPVOID) bytes.data(), (DWORD) bytes.size(),
                                       (DWORD) bytes.size(), 0);
        if (sent) sent = WinHttpReceiveResponse(request, nullptr);
        std::string response;
        if (sent) {
            DWORD available = 0;
            while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
                std::string chunk(available, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0) break;
                chunk.resize(read);
                response += chunk;
            }
        }
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        if (response.empty()) return {};
        return juce::JSON::parse(juce::String::fromUTF8(response.c_str()));
#else
        juce::ignoreUnused(bytes);
        return {};
#endif
    }

    std::atomic<bool> licensed { false };
};

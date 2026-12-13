#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <utility>

class MixAuraLicenseClient {
public:
    bool isLicensed() const noexcept { return licensed.load(); }
    bool hasStoredToken() const;
    bool requestApproval(const juce::String& email, juce::String& message);
    bool activate(const juce::String& email, const juce::String& code, juce::String& message);
    bool validateStored(juce::String& message);

private:
    juce::File dataFolder() const;
    juce::String deviceId() const;
    std::pair<juce::String, juce::String> readCredentials() const;
    void saveCredentials(const juce::String& email, const juce::String& token);
    juce::var post(const juce::String& action, const juce::String& email,
                   const juce::String& code, const juce::String& token) const;
    std::atomic<bool> licensed { false };
};

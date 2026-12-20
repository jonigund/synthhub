#include "profiles/DeviceMatcher.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace cartucho {
namespace {

// "00 20 6B" ou "00206b": bytes hexadecimais, espaços ignorados. Vazio se inválido.
std::vector<uint8_t> hexToBytes(const juce::String &text) {
    std::vector<uint8_t> out;
    std::string digits;
    for (const char c : text.toStdString())
        if (!std::isspace(static_cast<unsigned char>(c)))
            digits.push_back(c);
    if (digits.empty() || digits.size() % 2 != 0)
        return {};
    for (size_t i = 0; i < digits.size(); i += 2) {
        const std::string pair = digits.substr(i, 2);
        if (!std::isxdigit(static_cast<unsigned char>(pair[0])) ||
            !std::isxdigit(static_cast<unsigned char>(pair[1])))
            return {};
        out.push_back(static_cast<uint8_t>(std::stoi(pair, nullptr, 16)));
    }
    return out;
}

bool containsSubsequence(const std::vector<uint8_t> &haystack, const std::vector<uint8_t> &needle) {
    if (needle.empty() || needle.size() > haystack.size())
        return false;
    return std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end()) != haystack.end();
}

} // namespace

DeviceMatch DeviceMatcher::match(const std::vector<Profile> &profiles, const juce::String &portName,
                                 IdentityProbe &probe) {
    std::vector<uint8_t> reply;
    if (probe.hasOutput(portName))
        reply = probe.requestIdentity(portName, kIdentityRequest, kIdentityTimeoutMs);
    return choose(profiles, portName, reply);
}

DeviceMatch DeviceMatcher::choose(const std::vector<Profile> &profiles, const juce::String &portName,
                                  const std::vector<uint8_t> &identityReply) {
    if (!identityReply.empty()) {
        for (size_t i = 0; i < profiles.size(); ++i) {
            const auto identity = hexToBytes(profiles[i].match.identity.value_or(juce::String()));
            if (containsSubsequence(identityReply, identity))
                return {static_cast<int>(i), MatchReason::Identity};
        }
    }

    for (size_t i = 0; i < profiles.size(); ++i) {
        for (const auto &pattern : profiles[i].match.portNameContains) {
            if (pattern.isNotEmpty() && portName.containsIgnoreCase(pattern))
                return {static_cast<int>(i), MatchReason::PortName};
        }
    }

    return {};
}

} // namespace cartucho

#include "sip_phone.hpp"
#include <algorithm>
#include <cctype>

// The rules of sip_phone.hpp that need no linphone (tests/ link them alone).
namespace sip {
namespace {
std::string lower(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
// "pbx.local:5060" -> "pbx.local"; "[fe80::1]:5060" -> "fe80::1".
std::string hostOfServer(const std::string& server) {
    if (!server.empty() && server.front() == '[') {
        const auto end = server.find(']');
        return lower(server.substr(1, end == std::string::npos ? std::string::npos : end - 1));
    }
    const auto colon = server.find(':');
    return lower(colon != std::string::npos && server.find(':', colon + 1) == std::string::npos
                     ? server.substr(0, colon) : server);
}
std::string transportParameter(const config::Settings& s) {
    return s.transport == "udp" ? std::string() : ";transport=" + s.transport;
}
std::string serverAddressOf(const config::Settings& s) {
    std::string address = "sip:" + s.server;
    if (s.server.find(':') == std::string::npos || s.server.front() == '[') {
        const bool bracketsPort = !s.server.empty() && s.server.front() == '[' && s.server.find("]:") != std::string::npos;
        if (!bracketsPort && s.port != 5060) address += ":" + std::to_string(s.port);
    }
    return address + transportParameter(s);
}
}

std::string hostOf(const std::string& server) { return hostOfServer(server); }
std::string serverAddress(const config::Settings& settings) { return serverAddressOf(settings); }

bool callerAllowed(const config::Settings& settings, const std::string& user, const std::string& domain) {
    if (settings.callersFromServerOnly) {
        if (settings.server.empty() || lower(domain) != hostOfServer(settings.server)) return false;
    }
    if (settings.allowAll) return true;
    return std::find(settings.allowedNumbers.begin(), settings.allowedNumbers.end(), user) != settings.allowedNumbers.end();
}

std::string dialAddress(const config::Settings& settings, const std::string& extension) {
    if (extension.rfind("sip:", 0) == 0 || extension.rfind("sips:", 0) == 0) return extension;
    if (extension.find('@') != std::string::npos) return "sip:" + extension;
    std::string address = "sip:" + extension + "@" + settings.server;
    if (settings.server.find(':') == std::string::npos && settings.port != 5060) address += ":" + std::to_string(settings.port);
    return address + transportParameter(settings);
}

}

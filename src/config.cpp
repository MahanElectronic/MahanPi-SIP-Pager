#include "config.hpp"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace config {
namespace {
const char* const kAlertCodes[kAlertCount] = {"call", "pillow", "wc", "cpr"};

[[noreturn]] void bad(const std::string& field, const std::string& why) {
    throw std::invalid_argument(field + ": " + why);
}
const json* member(const json& object, const char* name) {
    if (!object.is_object()) return nullptr;
    const auto it = object.find(name);
    return it == object.end() || it->is_null() ? nullptr : &*it;
}
const json& section(const json& document, const char* name) {
    static const json empty = json::object();
    const json* value = member(document, name);
    if (!value) return empty;
    if (!value->is_object()) bad(name, "must be an object");
    return *value;
}
void readString(const json& object, const char* section, const char* name, std::string& out, size_t maxLength = 128) {
    const json* value = member(object, name);
    if (!value) return;
    const std::string field = std::string(section) + "." + name;
    if (!value->is_string()) bad(field, "must be text");
    std::string text = value->get<std::string>();
    if (text.size() > maxLength) bad(field, "is longer than " + std::to_string(maxLength) + " bytes");
    for (unsigned char c : text) if (c < 0x20) bad(field, "has a control character");
    out = text;
}
void readBool(const json& object, const char* section, const char* name, bool& out) {
    const json* value = member(object, name);
    if (!value) return;
    if (!value->is_boolean()) bad(std::string(section) + "." + name, "must be true or false");
    out = value->get<bool>();
}
void readInt(const json& object, const char* section, const char* name, int& out, int low, int high) {
    const json* value = member(object, name);
    if (!value) return;
    const std::string field = std::string(section) + "." + name;
    if (!value->is_number_integer()) bad(field, "must be a whole number");
    const long long number = value->get<long long>();
    if (number < low || number > high)
        bad(field, "must be from " + std::to_string(low) + " to " + std::to_string(high));
    out = static_cast<int>(number);
}
void readChoice(const json& object, const char* section, const char* name, std::string& out,
                std::initializer_list<const char*> choices) {
    std::string value = out;
    readString(object, section, name, value);
    for (const char* choice : choices) if (value == choice) { out = value; return; }
    std::string list;
    for (const char* choice : choices) list += (list.empty() ? "" : ", ") + std::string(choice);
    bad(std::string(section) + "." + name, "must be one of " + list);
}
std::string trim(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}
// A SIP user part or extension: what a phone keypad and a SIP URI user part
// take, and an optional "@host" (another server).
bool extensionText(const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    for (unsigned char c : value)
        if (!(std::isalnum(c) || std::strchr("*#+._-@:", c))) return false;
    return true;
}
bool hostText(const std::string& value) {
    if (value.empty() || value.size() > 253) return false;
    for (unsigned char c : value)
        if (!(std::isalnum(c) || c == '.' || c == '-' || c == ':' || c == '[' || c == ']')) return false;
    return true;
}
}

LampLook parseLampLook(const std::string& text) {
    LampLook look;
    if (text == "none") return look;
    const auto colon = text.find(':');
    const std::string color = text.substr(0, colon);
    const std::string pattern = colon == std::string::npos ? std::string("steady") : text.substr(colon + 1);
    if (color == "green") look.color = LampColor::Green;
    else if (color == "yellow") look.color = LampColor::Yellow;
    else if (color == "red") look.color = LampColor::Red;
    else throw std::invalid_argument("the colour is green, yellow, red or none");
    if (pattern == "steady") look.pattern = LampPattern::Steady;
    else if (pattern == "slow") look.pattern = LampPattern::Slow;
    else if (pattern == "fast") look.pattern = LampPattern::Fast;
    else throw std::invalid_argument("the pattern is steady, slow or fast");
    return look;
}

std::string lampLookText(const LampLook& look) {
    static const char* const colors[] = {"none", "green", "yellow", "red"};
    static const char* const patterns[] = {"steady", "slow", "fast"};
    if (look.color == LampColor::None) return "none";
    return std::string(colors[static_cast<int>(look.color)]) + ":" + patterns[static_cast<int>(look.pattern)];
}

int clockMinutes(const std::string& text) {
    if (text.size() != 5 || text[2] != ':') return -1;
    for (int i : {0, 1, 3, 4}) if (text[i] < '0' || text[i] > '9') return -1;
    const int hours = (text[0] - '0') * 10 + (text[1] - '0');
    const int minutes = (text[3] - '0') * 10 + (text[4] - '0');
    if (hours > 23 || minutes > 59) return -1;
    return hours * 60 + minutes;
}

const char* alertCode(Alert alert) { return kAlertCodes[static_cast<int>(alert)]; }
bool alertFromCode(const std::string& code, Alert& out) {
    for (int i = 0; i < kAlertCount; ++i)
        if (code == kAlertCodes[i]) { out = static_cast<Alert>(i); return true; }
    return false;
}

KeyAction parseKeyAction(const std::string& text) {
    KeyAction action;
    const auto colon = text.find(':');
    const std::string verb = text.substr(0, colon);
    const std::string rest = colon == std::string::npos ? std::string() : text.substr(colon + 1);
    using T = KeyAction::Type;
    if (verb == "none" && rest.empty()) return action;
    if (verb == "raise") {
        if (!alertFromCode(rest, action.alert)) throw std::invalid_argument("unknown call \"" + rest + "\"");
        action.type = T::Raise;
        return action;
    }
    if (verb == "clear") {
        std::stringstream list(rest);
        std::string code;
        while (std::getline(list, code, ',')) {
            Alert alert;
            if (!alertFromCode(trim(code), alert)) throw std::invalid_argument("unknown call \"" + code + "\"");
            action.clears.push_back(alert);
        }
        if (action.clears.empty()) throw std::invalid_argument("clear names no call");
        action.type = T::Clear;
        return action;
    }
    if (verb == "menu") {
        if (rest == "ok") action.type = T::MenuOk;
        else if (rest == "up") action.type = T::MenuUp;
        else if (rest == "down") action.type = T::MenuDown;
        else if (rest == "back") action.type = T::MenuBack;
        else throw std::invalid_argument("menu takes ok, up, down or back");
        return action;
    }
    if (verb == "volume") {
        if (rest == "up") action.type = T::VolumeUp;
        else if (rest == "down") action.type = T::VolumeDown;
        else throw std::invalid_argument("volume takes up or down");
        return action;
    }
    throw std::invalid_argument("unknown action \"" + text + "\"");
}

std::string keyActionText(const KeyAction& action) {
    using T = KeyAction::Type;
    switch (action.type) {
    case T::Raise: return std::string("raise:") + alertCode(action.alert);
    case T::Clear: {
        std::string text = "clear:";
        for (size_t i = 0; i < action.clears.size(); ++i) text += (i ? "," : "") + std::string(alertCode(action.clears[i]));
        return text;
    }
    case T::MenuOk: return "menu:ok";
    case T::MenuUp: return "menu:up";
    case T::MenuDown: return "menu:down";
    case T::MenuBack: return "menu:back";
    case T::VolumeUp: return "volume:up";
    case T::VolumeDown: return "volume:down";
    default: return "none";
    }
}

Settings defaults() {
    Settings s;
    // The keys of the old board's device tree (Old design/.../sun8i-v3s-licheepi-zero.dts):
    // call 115, cpr 114, done 353, CPR Done 352, WC 1, Under Pillow 28,
    // wc cancel 103, and seven unnamed keys 130 to 136 at 1.6 to 2.8 V. Those
    // seven are out of the device tree now (no panel has them, the user,
    // 2026-12-31): the 6.12 LRADC driver reads 0 to 2.0 V only and its press
    // detection has a threshold near 1.9 V (the test bench, 2026-12-31).
    // The pager on the test bench (6.12, 2026-12-31) has four keys, right
    // to left: CPR Done 352 (0.76-0.89 V), Done 353 (0.57-0.63 V), CPR 114
    // (0.35 V), Call 115 (0.13 V). WC, WC cancel and Under Pillow are not on
    // its panel: they are the IO board's opto inputs, out of the device tree
    // for now (their voltage changes from board to board; the user,
    // 2026-12-31). The next IO board takes them to GPIOs with these codes. Hold Done 5 s for the
    // menu; there Done is next, CPR Done is OK and Call is back (WC cancel
    // too, where there is one). CPR is never a menu key: it always calls.
    // Hold CPR Done 5 s for the patient's details (detailsKey).
    const std::pair<int, const char*> table[] = {
        {115, "raise:call"}, {28, "raise:pillow"}, {1, "raise:wc"}, {114, "raise:cpr"},
        {353, "clear:call,pillow"}, {352, "clear:cpr"}, {103, "clear:wc"},
    };
    for (const auto& [code, text] : table) s.keys[code] = parseKeyAction(text);
    using T = KeyAction::Type;
    s.menuKeys = {{353, T::MenuDown}, {352, T::MenuOk}, {115, T::MenuBack}, {103, T::MenuBack}};
    // The codec's mixer as the 6.12 kernel leaves it is not what a call needs
    // (amixer on the LCD board, 6.12.121, 2026-12-31): the headphone output
    // from the DAC directly, unmuted, the DAC at full scale; Mic1 into the
    // ADC, the mixer not; the ADC at its middle step. Headphone and Mic1
    // Boost themselves follow speaker_volume and mic_volume.
    s.mixerInit = {
        {"sset", "Headphone Source", "DAC"}, {"sset", "Headphone", "unmute"}, {"sset", "DAC", "63"},
        {"sset", "Mic1", "cap"}, {"sset", "Mixer", "nocap"}, {"sset", "ADC Gain", "3"},
    };
    return s;
}

Settings fromJson(const json& document) {
    if (!document.is_object()) bad("settings", "must be a JSON object");
    Settings s = defaults();
    const json& device = section(document, "device");
    readString(device, "device", "name", s.deviceName, 64);

    readChoice(device, "device", "language", s.language, {"fa", "en"});

    const json& sip = section(document, "sip");
    readBool(sip, "sip", "enabled", s.sipEnabled);
    readString(sip, "sip", "server", s.server, 253);
    s.server = trim(s.server);
    if (!s.server.empty() && !hostText(s.server)) bad("sip.server", "is not a host name or address");
    readInt(sip, "sip", "port", s.port, 1, 65535);
    readChoice(sip, "sip", "transport", s.transport, {"udp", "tcp", "tls"});
    readString(sip, "sip", "username", s.username, 64);
    s.username = trim(s.username);
    if (!s.username.empty() && !extensionText(s.username)) bad("sip.username", "has a character a SIP user name cannot have");
    readString(sip, "sip", "password", s.password, 128);
    readString(sip, "sip", "display_name", s.displayName, 64);
    readInt(sip, "sip", "register_expires", s.registerExpires, 60, 86400);
    readBool(sip, "sip", "allow_all", s.allowAll);
    readBool(sip, "sip", "callers_from_server_only", s.callersFromServerOnly);
    readBool(sip, "sip", "echo_cancellation", s.echoCancellation);
    if (const json* list = member(sip, "allowed_numbers")) {
        if (!list->is_array() || list->size() > 64) bad("sip.allowed_numbers", "must be a list of at most 64 numbers");
        s.allowedNumbers.clear();
        for (const auto& item : *list) {
            if (!item.is_string()) bad("sip.allowed_numbers", "must hold text");
            const std::string number = trim(item.get<std::string>());
            if (number.empty()) continue;
            if (!extensionText(number)) bad("sip.allowed_numbers", "\"" + number + "\" is not a number or SIP user");
            s.allowedNumbers.push_back(number);
        }
    }
    if (const json* list = member(sip, "codecs")) {
        if (!list->is_array()) bad("sip.codecs", "must be a list");
        s.codecs.clear();
        for (const auto& item : *list) {
            if (!item.is_string()) bad("sip.codecs", "must hold text");
            const std::string codec = item.get<std::string>();
            if (codec != "PCMA" && codec != "PCMU" && codec != "opus" && codec != "G722")
                bad("sip.codecs", "takes PCMA, PCMU, opus and G722");
            s.codecs.push_back(codec);
        }
        if (s.codecs.empty()) bad("sip.codecs", "needs at least one codec");
    }

    const json& alerts = section(document, "alerts");
    for (int i = 0; i < kAlertCount; ++i) {
        const std::string name = std::string("alerts.") + kAlertCodes[i];
        const json* one = member(alerts, kAlertCodes[i]);
        if (!one) continue;
        if (!one->is_object()) bad(name, "must be an object");
        readBool(*one, name.c_str(), "enabled", s.alerts[i].enabled);
        readString(*one, name.c_str(), "extension", s.alerts[i].extension, 64);
        s.alerts[i].extension = trim(s.alerts[i].extension);
        if (!s.alerts[i].extension.empty() && !extensionText(s.alerts[i].extension))
            bad(name + ".extension", "is not an extension or SIP user");
    }
    readInt(alerts, "alerts", "redial_seconds", s.redialSeconds, 5, 600);
    readInt(alerts, "alerts", "ring_timeout_seconds", s.ringTimeoutSeconds, 10, 300);

    if (const json* keys = member(document, "keys")) {
        if (!keys->is_object()) bad("keys", "must be an object: key code -> action");
        for (const auto& [code, value] : keys->items()) {
            int number = -1;
            try { size_t used = 0; number = std::stoi(code, &used); if (used != code.size()) number = -1; } catch (...) {}
            if (number < 1 || number > 767) bad("keys." + code, "is not a key code (1 to 767)");
            if (!value.is_string()) bad("keys." + code, "must be an action text");
            try { s.keys[number] = parseKeyAction(value.get<std::string>()); }
            catch (const std::invalid_argument& e) { bad("keys." + code, e.what()); }
        }
    }

    const json& menu = section(document, "menu");
    readInt(menu, "menu", "open_key", s.menuOpenKey, 1, 767);
    readInt(menu, "menu", "hold_seconds", s.menuHoldSeconds, 1, 10);
    readInt(menu, "menu", "details_key", s.detailsKey, 0, 767);
    if (const json* list = member(menu, "keys")) {
        if (!list->is_object()) bad("menu.keys", "must be an object: key code -> down, ok or back");
        s.menuKeys.clear();
        for (const auto& [code, value] : list->items()) {
            int number = -1;
            try { size_t used = 0; number = std::stoi(code, &used); if (used != code.size()) number = -1; } catch (...) {}
            if (number < 1 || number > 767) bad("menu.keys." + code, "is not a key code (1 to 767)");
            const std::string text = value.is_string() ? value.get<std::string>() : std::string();
            using T = KeyAction::Type;
            if (text == "down") s.menuKeys[number] = T::MenuDown;
            else if (text == "up") s.menuKeys[number] = T::MenuUp;
            else if (text == "ok") s.menuKeys[number] = T::MenuOk;
            else if (text == "back") s.menuKeys[number] = T::MenuBack;
            else bad("menu.keys." + code, "must be down, up, ok or back");
        }
    }

    const json& audio = section(document, "audio");
    readString(audio, "audio", "playback_device", s.playbackDevice, 64);
    readString(audio, "audio", "capture_device", s.captureDevice, 64);
    readString(audio, "audio", "mixer_card", s.mixerCard, 32);
    readString(audio, "audio", "playback_control", s.playbackControl, 64);
    readString(audio, "audio", "capture_control", s.captureControl, 64);
    readInt(audio, "audio", "speaker_volume", s.speakerVolume, 0, 100);
    readInt(audio, "audio", "mic_volume", s.micVolume, 0, 100);
    if (const json* list = member(audio, "mixer_init")) {
        if (!list->is_array() || list->size() > 32) bad("audio.mixer_init", "must be a list of at most 32 amixer commands");
        s.mixerInit.clear();
        for (const auto& command : *list) {
            if (!command.is_array() || command.empty() || command.size() > 8) bad("audio.mixer_init", "each command is a list of amixer arguments");
            std::vector<std::string> arguments;
            for (const auto& argument : command) {
                if (!argument.is_string() || argument.get<std::string>().size() > 128) bad("audio.mixer_init", "arguments are text");
                arguments.push_back(argument.get<std::string>());
            }
            s.mixerInit.push_back(arguments);
        }
    }

    const json& display = section(document, "display");
    readChoice(display, "display", "theme", s.theme, {"classic", "modern"});
    readInt(display, "display", "brightness", s.brightness, 5, 100);
    readInt(display, "display", "dim_after_seconds", s.dimAfterSeconds, 0, 86400);
    readInt(display, "display", "dim_brightness", s.dimBrightness, 0, 100);
    readBool(display, "display", "night_enabled", s.nightEnabled);
    readString(display, "display", "night_start", s.nightStart, 5);
    readString(display, "display", "night_end", s.nightEnd, 5);
    if (clockMinutes(s.nightStart) < 0) bad("display.night_start", "must be a time such as 22:00");
    if (clockMinutes(s.nightEnd) < 0) bad("display.night_end", "must be a time such as 06:00");
    readInt(display, "display", "night_brightness", s.nightBrightness, 0, 100);
    readInt(display, "display", "night_wake_seconds", s.nightWakeSeconds, 5, 600);
    if (display.contains("soft_keys")) {
        const json& list = display["soft_keys"];
        if (!list.is_array() || list.size() > 6) throw std::invalid_argument("display.soft_keys: a list of up to 6 key codes");
        s.softKeys.clear();
        for (const json& code : list) {
            if (!code.is_number_integer() || code.get<int>() < 1 || code.get<int>() > 767)
                throw std::invalid_argument("display.soft_keys: key codes are 1 to 767");
            s.softKeys.push_back(code.get<int>());
        }
    }

    const json& mqtt = section(document, "mqtt");
    readBool(mqtt, "mqtt", "enabled", s.mqttEnabled);
    readString(mqtt, "mqtt", "host", s.mqttHost, 128);
    readInt(mqtt, "mqtt", "port", s.mqttPort, 0, 65535);
    readBool(mqtt, "mqtt", "tls", s.mqttTls);
    readString(mqtt, "mqtt", "ca_file", s.mqttCaFile, 256);
    readString(mqtt, "mqtt", "username", s.mqttUsername, 128);
    readString(mqtt, "mqtt", "password", s.mqttPassword, 128);
    readString(mqtt, "mqtt", "topic", s.mqttTopic, 128);
    readString(mqtt, "mqtt", "status_topic", s.mqttStatusTopic, 128);
    readString(mqtt, "mqtt", "error_topic", s.mqttErrorTopic, 128);
    for (const std::string* t : {&s.mqttTopic, &s.mqttStatusTopic, &s.mqttErrorTopic})
        if (t->find_first_of("#+") != std::string::npos) bad("mqtt.topic", "must not have # or +");
    if (s.mqttTopic.empty()) bad("mqtt.topic", "must not be empty");


    const json& lamp = section(document, "lamp");
    readBool(lamp, "lamp", "enabled", s.lampEnabled);
    readString(lamp, "lamp", "chip", s.lampChip, 64);
    readInt(lamp, "lamp", "green_line", s.lampGreenLine, -1, 1023);
    readInt(lamp, "lamp", "yellow_line", s.lampYellowLine, -1, 1023);
    readInt(lamp, "lamp", "red_line", s.lampRedLine, -1, 1023);
    if ((s.lampGreenLine >= 0 && (s.lampGreenLine == s.lampYellowLine || s.lampGreenLine == s.lampRedLine)) ||
        (s.lampYellowLine >= 0 && s.lampYellowLine == s.lampRedLine))
        bad("lamp", "two colours on the same line");
    readBool(lamp, "lamp", "active_low", s.lampActiveLow);
    for (int i = 0; i < kAlertCount; ++i) {
        std::string text = lampLookText(s.lampLooks[i]);
        readString(lamp, "lamp", kAlertCodes[i], text, 16);
        try { s.lampLooks[i] = parseLampLook(text); }
        catch (const std::invalid_argument& e) { bad(std::string("lamp.") + kAlertCodes[i], e.what()); }
    }

    const json& input = section(document, "input");
    readString(input, "input", "device", s.inputDevice, 128);
    readInt(input, "input", "debounce_ms", s.debounceMs, 0, 500);
    readInt(input, "input", "settle_ms", s.settleMs, 0, 1000);

    const json& web = section(document, "web");
    readInt(web, "web", "port", s.webPort, 1, 65535);
    readString(web, "web", "password_hash", s.webPasswordHash, 128);
    readString(web, "web", "password_salt", s.webPasswordSalt, 128);
    return s;
}

json toJson(const Settings& s, bool withSecrets) {
    json alerts = json::object();
    for (int i = 0; i < kAlertCount; ++i)
        alerts[kAlertCodes[i]] = {{"enabled", s.alerts[i].enabled}, {"extension", s.alerts[i].extension}};
    alerts["redial_seconds"] = s.redialSeconds;
    alerts["ring_timeout_seconds"] = s.ringTimeoutSeconds;
    json keys = json::object();
    for (const auto& [code, action] : s.keys) keys[std::to_string(code)] = keyActionText(action);
    json menuKeys = json::object();
    for (const auto& [code, type] : s.menuKeys) {
        KeyAction action; action.type = type;
        menuKeys[std::to_string(code)] = keyActionText(action).substr(5);    // "menu:ok" -> "ok"
    }
    json sip = {
        {"enabled", s.sipEnabled}, {"server", s.server}, {"port", s.port}, {"transport", s.transport},
        {"username", s.username}, {"password", withSecrets ? s.password : std::string()},
        {"display_name", s.displayName}, {"register_expires", s.registerExpires},
        {"allow_all", s.allowAll}, {"allowed_numbers", s.allowedNumbers},
        {"callers_from_server_only", s.callersFromServerOnly},
        {"echo_cancellation", s.echoCancellation}, {"codecs", s.codecs},
    };
    if (!withSecrets) sip["has_password"] = !s.password.empty();
    json mqtt = {
        {"enabled", s.mqttEnabled}, {"host", s.mqttHost}, {"port", s.mqttPort}, {"tls", s.mqttTls},
        {"ca_file", s.mqttCaFile}, {"username", s.mqttUsername}, {"password", withSecrets ? s.mqttPassword : std::string()},
        {"topic", s.mqttTopic}, {"status_topic", s.mqttStatusTopic}, {"error_topic", s.mqttErrorTopic},
    };
    if (!withSecrets) mqtt["has_password"] = !s.mqttPassword.empty();
    json lamp = {{"enabled", s.lampEnabled}, {"chip", s.lampChip}, {"green_line", s.lampGreenLine},
                 {"yellow_line", s.lampYellowLine}, {"red_line", s.lampRedLine}, {"active_low", s.lampActiveLow}};
    for (int i = 0; i < kAlertCount; ++i) lamp[kAlertCodes[i]] = lampLookText(s.lampLooks[i]);
    json web = {{"port", s.webPort}};
    if (withSecrets) { web["password_hash"] = s.webPasswordHash; web["password_salt"] = s.webPasswordSalt; }
    return {
        {"version", 1},
        {"device", {{"name", s.deviceName}, {"language", s.language}}},
        {"sip", sip},
        {"mqtt", mqtt},
        {"alerts", alerts},
        {"keys", keys},
        {"menu", {{"open_key", s.menuOpenKey}, {"hold_seconds", s.menuHoldSeconds}, {"details_key", s.detailsKey}, {"keys", menuKeys}}},
        {"audio", {{"playback_device", s.playbackDevice}, {"capture_device", s.captureDevice},
                   {"mixer_card", s.mixerCard}, {"playback_control", s.playbackControl},
                   {"capture_control", s.captureControl}, {"speaker_volume", s.speakerVolume},
                   {"mic_volume", s.micVolume}, {"mixer_init", s.mixerInit}}},
        {"display", {{"theme", s.theme}, {"brightness", s.brightness},
                     {"dim_after_seconds", s.dimAfterSeconds}, {"dim_brightness", s.dimBrightness}, {"soft_keys", s.softKeys},
                     {"night_enabled", s.nightEnabled}, {"night_start", s.nightStart}, {"night_end", s.nightEnd},
                     {"night_brightness", s.nightBrightness}, {"night_wake_seconds", s.nightWakeSeconds}}},
        {"lamp", lamp},
        {"input", {{"device", s.inputDevice}, {"debounce_ms", s.debounceMs}, {"settle_ms", s.settleMs}}},
        {"web", web},
    };
}

Settings merged(const Settings& current, const json& document) {
    json full = toJson(current, true);
    if (!document.is_object()) bad("settings", "must be a JSON object");
    for (const auto& [name, value] : document.items()) {
        if (name == "web" || name == "version") continue;      // the web password goes through auth
        if (!full.contains(name)) bad(name, "is not a settings section");
        if (!value.is_object()) bad(name, "must be an object");
        if (name == "keys") { full["keys"] = value; continue; }   // the whole table
        if (name == "menu" && value.contains("keys")) full["menu"]["keys"] = json::object();
        for (const auto& [field, fieldValue] : value.items()) {
            if ((name == "sip" || name == "mqtt") && field == "has_password") continue;
            if ((name == "sip" || name == "mqtt") && field == "password" && fieldValue.is_string() &&
                fieldValue.get<std::string>().empty())
                continue;                                       // empty: keep the current password
            if (!full[name].contains(field)) bad(name + "." + field, "is not a setting");
            full[name][field] = fieldValue;
        }
    }
    Settings next = fromJson(full);
    next.webPasswordHash = current.webPasswordHash;
    next.webPasswordSalt = current.webPasswordSalt;
    next.webPort = current.webPort;
    return next;
}

bool writeFileAtomically(const std::string& path, const std::string& bytes, unsigned mode, std::string& error) {
    const auto slash = path.rfind('/');
    const std::string folder = slash == std::string::npos ? "." : path.substr(0, slash == 0 ? 1 : slash);
    const std::string temporary = path + ".new";
    const int fd = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
    if (fd < 0) { error = temporary + ": " + std::strerror(errno); return false; }
    size_t done = 0;
    while (done < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.data() + done, bytes.size() - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { error = temporary + ": " + std::strerror(errno); ::close(fd); ::unlink(temporary.c_str()); return false; }
        done += static_cast<size_t>(n);
    }
    if (::fchmod(fd, mode) != 0 || ::fsync(fd) != 0) {
        error = temporary + ": " + std::strerror(errno); ::close(fd); ::unlink(temporary.c_str()); return false;
    }
    ::close(fd);
    if (::rename(temporary.c_str(), path.c_str()) != 0) {
        error = path + ": " + std::strerror(errno); ::unlink(temporary.c_str()); return false;
    }
    const int dir = ::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir >= 0) { ::fsync(dir); ::close(dir); }
    return true;
}

Store::Store(std::string path) : path_(std::move(path)), settings_(defaults()) {}

void Store::load() {
    std::lock_guard<std::mutex> lock(mutex_);
    error_.clear();
    std::ifstream in(path_);
    if (!in) {
        settings_ = defaults();
        std::string why;
        if (!writeFileAtomically(path_, toJson(settings_, true).dump(2) + "\n", 0600, why))
            error_ = "cannot write the default settings: " + why;
        return;
    }
    std::stringstream bytes;
    bytes << in.rdbuf();
    const json document = json::parse(bytes.str(), nullptr, false);
    try {
        if (document.is_discarded()) throw std::invalid_argument("the file is not valid JSON");
        settings_ = fromJson(document);
    } catch (const std::exception& e) {
        settings_ = defaults();
        error_ = path_ + ": " + e.what();
    }
}

Settings Store::get() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return settings_;
}

bool Store::save(const Settings& settings) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string why;
    if (!writeFileAtomically(path_, toJson(settings, true).dump(2) + "\n", 0600, why)) {
        error_ = why;
        return false;
    }
    settings_ = settings;
    error_.clear();
    return true;
}

bool Store::update(const std::function<bool(Settings&)>& change) {
    std::lock_guard<std::mutex> lock(mutex_);
    Settings next = settings_;
    if (!change(next)) return false;
    std::string why;
    if (!writeFileAtomically(path_, toJson(next, true).dump(2) + "\n", 0600, why)) {
        error_ = why;
        return false;
    }
    settings_ = next;
    error_.clear();
    return true;
}

std::string Store::error() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return error_;
}
}

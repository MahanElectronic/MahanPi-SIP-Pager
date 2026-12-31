#pragma once
// The SIP Pager's settings: one JSON file (/etc/sippager/config.json, mode
// 0600, it holds the SIP password and the web password's hash). Missing fields
// take the defaults below, so an old or partial file still loads; a field of
// the wrong type or out of range is an error that names the field, and the
// file is then not used (the defaults are, and the screen says so).
//
// The web panel and the screen's menu change it through Store, which writes a
// new file next to the old one and renames it over (never half a file).
#include "json.hpp"
#include <functional>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace config {
using json = nlohmann::json;

// The four nurse calls, lowest priority first (nurse_call.hpp ranks them).
enum class Alert { Call = 0, Pillow = 1, Wc = 2, Cpr = 3 };
constexpr int kAlertCount = 4;
const char* alertCode(Alert alert);                 // "call", "pillow", "wc", "cpr"
bool alertFromCode(const std::string& code, Alert& out);

// What one key does (the "keys" table: key code -> action text).
struct KeyAction {
    enum class Type { None, Raise, Clear, MenuOk, MenuUp, MenuDown, MenuBack, VolumeUp, VolumeDown };
    Type type = Type::None;
    Alert alert = Alert::Call;          // Raise
    std::vector<Alert> clears;          // Clear
};
// "raise:call", "clear:call,pillow", "menu:ok|up|down|back", "volume:up|down", "none".
KeyAction parseKeyAction(const std::string& text);   // throws std::invalid_argument
std::string keyActionText(const KeyAction& action);

// The door lamp: one colour and pattern for each call (lamp section).
enum class LampColor { None, Green, Yellow, Red };
enum class LampPattern { Steady, Slow, Fast };
struct LampLook {
    LampColor color = LampColor::None;
    LampPattern pattern = LampPattern::Steady;
};
// "red:fast", "yellow:slow", "green:steady", "none".
LampLook parseLampLook(const std::string& text);    // throws std::invalid_argument
std::string lampLookText(const LampLook& look);
// "22:00" -> minutes after midnight; -1 when it is not such a time.
int clockMinutes(const std::string& text);

struct AlertSettings {
    bool enabled = true;
    std::string extension;              // empty: Pillow uses Call's; others: not set up
};

struct Settings {
    // device
    std::string deviceName = "SIP Pager";
    std::string language = "fa";        // fa | en
    // sip
    bool sipEnabled = true;
    std::string server;
    int port = 5060;
    std::string transport = "udp";      // udp | tcp | tls
    std::string username, password, displayName;
    int registerExpires = 600;
    // A page (incoming call) is answered at once, with the amplifier on, when
    // its caller is allowed; any other call is declined.
    bool allowAll = false;
    std::vector<std::string> allowedNumbers;
    // The caller's domain must be the SIP server (not a phone on the LAN
    // calling the pager's address directly).
    bool callersFromServerOnly = true;
    bool echoCancellation = true;
    std::vector<std::string> codecs = {"PCMA", "PCMU", "opus"};
    // alerts
    AlertSettings alerts[kAlertCount];
    int redialSeconds = 30;
    int ringTimeoutSeconds = 45;
    // keys
    std::map<int, KeyAction> keys;
    // The screen's menu. Holding menuOpenKey for menuHoldSeconds opens it;
    // while it is open, the keys of menuKeys move in it (MenuDown, MenuUp,
    // MenuOk, MenuBack) instead of their own action. The call keys (Raise)
    // still raise their call and close the menu.
    int menuOpenKey = 353;              // Done
    int menuHoldSeconds = 5;            // the user's choice, 2026-12-31
    // Held as long, detailsKey shows the patient's details (patient.json);
    // a short press does its own action, and when that clears a call that is
    // on it acts at once. 0: no details key.
    int detailsKey = 352;               // CPR Done
    std::map<int, KeyAction::Type> menuKeys;
    // audio
    std::string playbackDevice, captureDevice;          // Linphone's sound card; empty: the board's codec
    // MQTT: the patient from the nurse call server (mqtt.hpp). The broker is
    // the SIP server's host unless mqttHost names another; port 0 is 1883, or
    // 8883 with TLS. {extension} and {serial} are put into the topics.
    bool mqttEnabled = true;
    std::string mqttHost;
    int mqttPort = 0;
    bool mqttTls = false;
    std::string mqttCaFile;                             // empty: the system's certificates
    std::string mqttUsername, mqttPassword;             // the password is a secret, like the SIP one
    std::string mqttTopic = "sippager/{extension}/patient";
    std::string mqttStatusTopic = "sippager/{extension}/status";
    std::string mqttErrorTopic = "sippager/{extension}/error";   // a refused or partly read patient
    std::string mixerCard = "hw:0";                     // amixer, ALSA mixer and the key tones (plughw)
    std::string playbackControl = "Headphone", captureControl = "Mic1 Boost";
    int speakerVolume = 80, micVolume = 60;
    std::vector<std::vector<std::string>> mixerInit;    // amixer arguments, run once at start
    // display
    std::string theme = "classic";      // classic | modern
    int brightness = 80;                // percent
    int dimAfterSeconds = 120;          // 0: never
    int dimBrightness = 20;
    // Night (the user, 2026-12-31): from nightStart to nightEnd (local time)
    // the backlight is nightBrightness, and only a key makes it bright, for
    // nightWakeSeconds; calls and pages do not. Not used while the clock is
    // not set (before 2025): the screen stays as by day.
    bool nightEnabled = true;
    std::string nightStart = "22:00", nightEnd = "06:00";
    int nightBrightness = 5;
    int nightWakeSeconds = 30;
    // The keys under the screen, left to right: the screen shows above each
    // what it does now. Empty: key names and their jobs in the footer instead.
    std::vector<int> softKeys = {115, 114, 353, 352};
    // The door lamp on the IO board's J6 (the user, 2026-12-31): T1 green
    // (P1, PB2 = line 34), T2 yellow (P2, PB5 = 37), T3 red (P3, PB3 = 35),
    // lit when the line is high. -1: that colour is not wired. Each colour
    // shows the pattern of the highest call on that uses it.
    bool lampEnabled = true;
    std::string lampChip = "1c20800.pinctrl";
    int lampGreenLine = 34, lampYellowLine = 37, lampRedLine = 35;
    bool lampActiveLow = false;
    LampLook lampLooks[kAlertCount] = {
        {LampColor::Red, LampPattern::Steady},      // call
        {LampColor::Red, LampPattern::Steady},      // pillow
        {LampColor::Yellow, LampPattern::Slow},     // wc
        {LampColor::Red, LampPattern::Fast},        // cpr
    };
    // input
    std::string inputDevice;            // empty: every device with keys
    int debounceMs = 50;                // a key counts once down this long
    int settleMs = 350;                 // a press ends after no key this long
    // web
    int webPort = 80;
    std::string webPasswordHash, webPasswordSalt;   // empty: the first password (screen, About)
};

Settings defaults();
// Reads every known field of `document` over the defaults. Throws
// std::invalid_argument naming the first bad field.
Settings fromJson(const json& document);
// `withSecrets`: the SIP password and the web password's hash and salt too
// (the file); without, the web panel's copy: "password" empty, "has_password".
json toJson(const Settings& settings, bool withSecrets);
// The web panel's change: `document` as toJson(false) gives it, with
// "sip.password" empty to keep the current one. The web password is not
// changed here (auth.hpp).
Settings merged(const Settings& current, const json& document);

class Store {
public:
    explicit Store(std::string path);
    // Loads the file; a missing file is written with the defaults. On a bad
    // file the defaults are used and error() says why (the file is kept).
    void load();
    Settings get() const;
    // Writes `settings` and keeps them; false and error() on failure.
    bool save(const Settings& settings);
    // Changes the settings under the store's lock (`change` returns false to
    // change nothing) and writes them: the web panel's thread and the screen's
    // menu can both change them.
    bool update(const std::function<bool(Settings&)>& change);
    std::string error() const;
    const std::string& path() const { return path_; }
private:
    std::string path_;
    mutable std::mutex mutex_;
    Settings settings_;
    std::string error_;
};

// Writes `bytes` to `path` through a temporary file in the same folder:
// fsync, rename, fsync of the folder. `mode` for a new file.
bool writeFileAtomically(const std::string& path, const std::string& bytes, unsigned mode, std::string& error);
}

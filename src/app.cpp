#include "app.hpp"
#include "backlight.hpp"
#include "system.hpp"
#include "texts.hpp"
#include <QFontDatabase>
#include <QGuiApplication>
#include <QPainter>
#include <QSocketNotifier>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <unistd.h>

using config::Alert;
using T = config::KeyAction::Type;

void ScreenWindow::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    if (draw) draw(painter);
}

App::App(Paths paths, std::string version)
    : paths_(std::move(paths)), version_(std::move(version)), store_(paths_.config),
      log_(paths_.state.empty() ? std::string() : paths_.state + "/calls.json"),
      patientFile_(paths_.state.empty() ? std::string() : paths_.state + "/patient.json") {}

App::~App() {
    iterateTimer_.stop();
    tickTimer_.stop();
    mqtt_.stop();                      // "offline"
    if (web_) web_->stop();
    phone_.stop();
    lamp_.close();                     // dark
}

bool App::start() {
    store_.load();
    notice_ = store_.error();
    if (!notice_.empty()) std::cerr << "settings: " << notice_ << std::endl;
    log_.load();
    serial_ = sys::serial();
    firstPassword_ = sys::firstWebPassword();
    kernel_ = sys::kernel();
    hostname_ = sys::hostname();
    network_ = sys::network();
    watchdogUsec_ = sys::watchdogMicroseconds();

    // The fonts of the panel: Vazir, as the network audio panel's LCD.
    for (const char* name : {"Vazir-Regular.ttf", "Vazir-Bold.ttf"})
        if (QFontDatabase::addApplicationFont(QString::fromStdString(paths_.fonts + "/" + name)) < 0)
            std::cerr << "font: cannot load " << paths_.fonts << "/" << name << std::endl;
    fonts_.regular = QFont("Vazir");
    fonts_.bold = QFont("Vazir");
    fonts_.bold.setBold(true);

    phone_.onEvent = [this](sip::Phone::Event event, const std::string& text) { onPhone(event, text); };
    applySettings(store_.get(), true);

    if (paths_.webPanel) {
        web::Hooks hooks;
        hooks.status = [this] {
            std::lock_guard<std::mutex> lock(statusMutex_);
            return status_;
        };
        hooks.settingsChanged = [this] { QMetaObject::invokeMethod(this, [this] { reloadSettings(); }, Qt::QueuedConnection); };
        hooks.action = [this](const std::string& action, const nlohmann::json& body) -> std::string {
            if (action == "test") {
                Alert alert;
                if (!body.value("alert", nlohmann::json()).is_string() || !config::alertFromCode(body["alert"].get<std::string>(), alert))
                    return "alert must be call, pillow, wc or cpr";
                QMetaObject::invokeMethod(this, [this, alert] { raise(alert, time(nullptr)); }, Qt::QueuedConnection);
                return {};
            }
            if (action == "clear") {
                QMetaObject::invokeMethod(this, [this] {
                    clear({Alert::Call, Alert::Pillow, Alert::Wc, Alert::Cpr}, time(nullptr));
                }, Qt::QueuedConnection);
                return {};
            }
            if (action == "reboot") {
                QMetaObject::invokeMethod(this, [this] {
                    message(texts::tr("Restarting…"));
                    QTimer::singleShot(1500, [] { sys::reboot(); });
                }, Qt::QueuedConnection);
                return {};
            }
            return "unknown action";
        };
        web_ = std::make_unique<web::Server>(store_, log_, hooks, paths_.web);
        std::string error;
        if (!web_->start(settings_.webPort, error)) {
            std::cerr << "web panel: " << error << std::endl;
            web_.reset();
        }
    }

    window_.draw = [this](QPainter& painter) { ui::paint(painter, screen::build(state(time(nullptr))), fonts_); };
    window_.resize(static_cast<int>(ui::kWidth), static_cast<int>(ui::kHeight));
    window_.showFullScreen();

    QObject::connect(&iterateTimer_, &QTimer::timeout, this, [this] { iterate(); });
    iterateTimer_.start(20);
    QObject::connect(&tickTimer_, &QTimer::timeout, this, [this] { tick(); });
    tickTimer_.start(250);
    holdTimer_.setSingleShot(true);
    QObject::connect(&holdTimer_, &QTimer::timeout, this, [this] {
        holdFired_ = true;
        const time_t now = time(nullptr);
        if (holdCode_ == settings_.detailsKey && holdCode_ != settings_.menuOpenKey) {
            // The patient's details, never over a call or a page.
            if (board_.any() || phone_.pageActive()) return;
            details_ = true;
            detailsUntil_ = now + 25;
        } else {
            menu_.open(settings_);
            menuActivity_ = now;
        }
        repaint();
    });

    readPatient();
    lastActivity_ = time(nullptr);
    updateStatus(lastActivity_);
    sys::notify("READY=1\nSTATUS=" + std::string(phone_.started() ? "SIP started" : "SIP off"));
    return true;
}

// ------------------------------------------------------------------ settings

void App::applySettings(const config::Settings& next, bool first) {
    const config::Settings old = settings_;
    settings_ = next;
    texts::setLanguage(next.language);
    ui::setStyle(next.theme == "modern" ? ui::Style::Modern : ui::Style::Classic);
    board_.configure(next);
    keyFilter_.configure(next.debounceMs, next.settleMs);
    menu_.updateSettings(next);
    applyAudio(next, first);
    updateBacklight(time(nullptr), true);
    applyLamp(old, next, first);
    if (first || old.inputDevice != next.inputDevice || old.keys.size() != next.keys.size() ||
        old.menuKeys.size() != next.menuKeys.size() ||
        !std::equal(old.keys.begin(), old.keys.end(), next.keys.begin(), [](const auto& a, const auto& b) { return a.first == b.first; }))
        openKeys();
    if (next.sipEnabled || phone_.started()) {
        if (!phone_.apply(next)) std::cerr << "SIP: " << phone_.error() << std::endl;
    }
    soundDevices_ = phone_.soundDevices();
    applyMqtt();
    if (!first && old.webPort != next.webPort) std::cerr << "web panel: the new port is used after a restart" << std::endl;
    repaint();
}

// ------------------------------------------------------------------ MQTT

void App::applyMqtt() {
    if (!mqtt_.onPatient) {
        // Paho's thread: over to the Qt thread.
        mqtt_.onPatient = [this](const std::string& payload) {
            QMetaObject::invokeMethod(this, [this, payload] { patientMessage(payload); }, Qt::QueuedConnection);
        };
        mqtt_.onState = [this] { QMetaObject::invokeMethod(this, [this] { mqttStateChanged(); }, Qt::QueuedConnection); };
    }
    const config::Settings& s = settings_;
    const std::string host = mqtt::brokerHost(s.mqttHost, s.server);
    mqtt::Client::Options options;
    options.uri = mqtt::uri(host, s.mqttPort, s.mqttTls);
    options.clientId = "sippager-" + (serial_.empty() ? hostname_ : serial_);
    options.username = s.mqttUsername;
    options.password = s.mqttPassword;
    options.caFile = s.mqttCaFile;
    options.topic = mqtt::topic(s.mqttTopic, s.username, serial_);
    options.statusTopic = mqtt::topic(s.mqttStatusTopic, s.username, serial_);
    options.errorTopic = mqtt::topic(s.mqttErrorTopic, s.username, serial_);
    std::string why;
    if (!s.mqttEnabled) why = "off in the settings";
    else if (host.empty()) why = "no broker (no SIP server and no mqtt.host)";
    else if (options.topic.empty()) why = "no extension for the topic yet";
    if (!why.empty()) {
        if (mqtt_.running()) mqtt_.stop();
        if (why != mqttWhy_) std::cerr << "mqtt: " << why << std::endl;
        mqttWhy_ = why;
        return;
    }
    mqttWhy_.clear();
    if (mqtt_.running() && mqtt_.options() == options) return;
    std::cerr << "mqtt: " << options.uri << " topic " << options.topic << std::endl;
    mqttBackoff_ = 5;
    mqtt_.start(options);
}

void App::mqttStateChanged() {
    const mqtt::Client::State state = mqtt_.state();
    using S = mqtt::Client::State;
    if (state == S::Failed) {
        mqttRetryAt_ = time(nullptr) + mqttBackoff_;
        std::cerr << "mqtt: " << mqtt_.error() << "; again in " << mqttBackoff_ << " s" << std::endl;
        mqttBackoff_ = std::min(mqttBackoff_ * 2, 60);
    } else if (state == S::Connected && mqttShown_ != S::Connected) {
        mqttBackoff_ = 5;
        std::cerr << "mqtt: connected" << std::endl;
    } else if (state == S::Connecting && mqttShown_ == S::Connected) {
        std::cerr << "mqtt: " << mqtt_.error() << std::endl;
    }
    mqttShown_ = state;
    updateStatus(time(nullptr));
}

// A patient from the server: checked, kept in patient.json (only when it
// differs: the retained message comes again at every reconnect), then shown.
// An empty message discharges the patient. Nothing of it goes to the log.
void App::patientMessage(const std::string& payload) {
    const std::string& path = patientFile_.path();
    if (path.empty()) return;
    patientReceivedAt_ = time(nullptr);
    const bool discharge = payload.find_first_not_of(" \t\r\n") == std::string::npos;
    if (discharge) {
        if (::unlink(path.c_str()) == 0) std::cerr << "mqtt: patient discharged" << std::endl;
        patientRefused_.clear();
        reportPatient(true, {}, nullptr);
    } else {
        // Refused only when it is not a patient at all; the last patient stays,
        // with a warning on the screen until a good message or a discharge.
        patient::Info info;
        try {
            if (payload.size() > 16384) throw std::invalid_argument("longer than 16384 bytes");
            info = patient::parse(payload);
        } catch (const std::exception& e) {
            std::cerr << "mqtt: patient message refused: " << e.what() << std::endl;
            patientRefused_ = e.what();
            reportPatient(false, e.what(), nullptr);
            updateStatus(time(nullptr));
            repaint();
            return;
        }
        patientRefused_.clear();
        if (!info.problems.empty() || !info.cut.empty()) {
            std::string names;
            for (const auto& n : info.problems) names += " " + n;
            std::string cut;
            for (const auto& n : info.cut) cut += " " + n;
            std::cerr << "mqtt: patient accepted;" << (names.empty() ? "" : " not read:" + names)
                      << (cut.empty() ? "" : " cut:" + cut) << std::endl;
        }
        reportPatient(true, {}, &info);
        std::ifstream in(path);
        std::stringstream current;
        if (in) current << in.rdbuf();
        if (!in || current.str() != payload) {
            std::string error;
            if (config::writeFileAtomically(path, payload, 0600, error)) std::cerr << "mqtt: new patient information saved" << std::endl;
            else std::cerr << "mqtt: cannot save " << path << ": " << error << std::endl;
        }
    }
    readPatient();
    updateStatus(time(nullptr));
}

void App::reportPatient(bool accepted, const std::string& reason, const patient::Info* info) {
    const std::string& topic = mqtt_.options().errorTopic;
    if (topic.empty()) return;
    std::string payload;   // empty: nothing wrong, the retained report is cleared
    if (!accepted) {
        payload = config::json{{"accepted", false}, {"reason", reason}, {"shown", patientFile_.info().any() ? "previous" : "none"},
                               {"time", static_cast<long long>(time(nullptr))}}.dump();
    } else if (info && (!info->problems.empty() || !info->cut.empty())) {
        config::json report{{"accepted", true}, {"time", static_cast<long long>(time(nullptr))}};
        if (!info->problems.empty()) {
            report["not_read"] = info->problems;
            report["reason"] = "wrong type; left out";
        }
        if (!info->cut.empty()) report["cut"] = info->cut;
        payload = report.dump();
    }
    mqtt_.publish(topic, payload, true);
}

std::string App::mqttText() const {
    if (!mqttWhy_.empty()) return texts::tr("Off");
    switch (mqtt_.state()) {
    case mqtt::Client::State::Connected: return texts::tr("Connected");
    case mqtt::Client::State::Connecting: return texts::tr("Connecting");
    case mqtt::Client::State::Failed: return texts::tr("Not connected");
    default: return texts::tr("Off");
    }
}

void App::reloadSettings() {
    notice_.clear();
    applySettings(store_.get(), false);
    updateStatus(time(nullptr));
}

void App::applyAudio(const config::Settings& s, bool init) {
    if (init) {
        for (const auto& command : s.mixerInit)
            if (!sys::mixer(s.mixerCard, command)) std::cerr << "mixer: a command of audio.mixer_init failed" << std::endl;
    }
    sys::mixer(s.mixerCard, {"sset", s.playbackControl, std::to_string(s.speakerVolume) + "%"});
    sys::mixer(s.mixerCard, {"sset", s.captureControl, std::to_string(s.micVolume) + "%"});
}

void App::openKeys() {
    for (QSocketNotifier* notifier : notifiers_) delete notifier;
    notifiers_.clear();
    std::set<int> codes;
    for (const auto& entry : settings_.keys) codes.insert(entry.first);
    for (const auto& entry : settings_.menuKeys) codes.insert(entry.first);
    codes.insert(settings_.menuOpenKey);
    if (settings_.detailsKey > 0) codes.insert(settings_.detailsKey);
    const int opened = keys_.open(settings_.inputDevice, codes);
    if (opened == 0) std::cerr << "keys: no input device with the pager's keys" << std::endl;
    for (size_t i = 0; i < keys_.descriptors().size(); ++i) {
        std::cerr << "keys: " << keys_.names()[i] << std::endl;
        const int fd = keys_.descriptors()[i];
        auto* notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        QObject::connect(notifier, &QSocketNotifier::activated, this, [this, fd] {
            keys_.read(fd, [this](const Keys::Event& event) { onRawKey(event.code, event.pressed); });
        });
        notifiers_.push_back(notifier);
    }
}

// ------------------------------------------------------------------ keys

namespace {
int64_t steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}

void App::onRawKey(int code, bool pressed) {
    std::vector<keys::Steady> steady;
    keyFilter_.raw(code, pressed, steadyMs(), steady);
    for (const keys::Steady& event : steady) onKey(event.code, event.pressed);
}

// Something happened: bright again by day (not at night: backlight.hpp).
void App::wake(time_t now) {
    lastActivity_ = now;
    updateBacklight(now);
}

void App::updateBacklight(time_t now, bool force) {
    const int level = backlight::level(settings_, backlight::localClock(now), now, lastActivity_, lastKey_);
    if (!force && level == backlightShown_) return;
    sys::setBacklight(level);
    backlightShown_ = level;
}

// ------------------------------------------------------------------ the door lamp

void App::applyLamp(const config::Settings& old, const config::Settings& next, bool first) {
    if (first || old.lampEnabled != next.lampEnabled || old.lampChip != next.lampChip ||
        old.lampGreenLine != next.lampGreenLine || old.lampYellowLine != next.lampYellowLine ||
        old.lampRedLine != next.lampRedLine || old.lampActiveLow != next.lampActiveLow) {
        lamp_.close();
        lampSet_ = false;
        lampLogged_.clear();
        if (next.lampEnabled &&
            !lamp_.open(next.lampChip, {next.lampGreenLine, next.lampYellowLine, next.lampRedLine}, next.lampActiveLow, "sippager-lamp"))
            std::cerr << "door lamp: " << lamp_.error() << std::endl;
    }
    updateLamp();
}

// Called on every tick (a quarter second) and when a call is raised or cleared.
void App::updateLamp() {
    bool on[config::kAlertCount];
    for (int i = 0; i < config::kAlertCount; ++i) on[i] = board_.on(static_cast<Alert>(i));
    const door_lamp::Plan plan = door_lamp::plan(on, settings_.lampLooks);
    if (plan != lampPlan_) { lampPlan_ = plan; lampSince_ = ticks_; }     // a new call lights at once
    const door_lamp::Lights lights = door_lamp::lights(plan, ticks_ - lampSince_);
    if (!lamp_.isOpen() || (lampSet_ && lights == lampShown_)) return;
    if (lamp_.set({lights.green, lights.yellow, lights.red})) {
        lampShown_ = lights;
        lampSet_ = true;
    } else if (lamp_.error() != lampLogged_) {
        lampLogged_ = lamp_.error();
        std::cerr << "door lamp: " << lampLogged_ << std::endl;
    }
}

void App::onKey(int code, bool pressed) {
    const time_t now = time(nullptr);
    // A key the pager does not know does nothing, not even brighten the
    // screen: KEY_UNKNOWN (240) is the device tree's guard voltages, where
    // the IO board's opto inputs put the key line (board-SIPPager-6.12.dts).
    if (!settings_.keys.count(code) && !settings_.menuKeys.count(code)) return;
    lastKey_ = now;
    wake(now);
    const auto found = settings_.keys.find(code);
    const config::KeyAction action = found == settings_.keys.end() ? config::KeyAction() : found->second;

    if (!pressed) {
        if (code == holdCode_) {
            holdCode_ = -1;
            if (holdTimer_.isActive()) {    // a short press: the key's own action
                holdTimer_.stop();
                act(code, action, now);
            }
            holdFired_ = false;
        }
        return;
    }
    if (details_) {
        // Any key closes the details; a call key also calls, at once.
        details_ = false;
        if (action.type == T::Raise) act(code, action, now);
        repaint();
        return;
    }
    if (menu_.isOpen()) {
        menuActivity_ = now;
        // The menu's keys first (Call is "back" there); any other call key
        // still raises its call and closes the menu (CPR always works).
        const auto menuEntry = settings_.menuKeys.find(code);
        if (menuEntry != settings_.menuKeys.end()) menuKey(menuEntry->second);
        else if (action.type == T::MenuDown || action.type == T::MenuUp || action.type == T::MenuOk || action.type == T::MenuBack)
            menuKey(action.type);
        else if (action.type == T::Raise) { menu_.close(); act(code, action, now); }
        return;
    }
    if (code == settings_.menuOpenKey || (settings_.detailsKey > 0 && code == settings_.detailsKey)) {
        // A call that is on and this key clears: at once, no hold.
        if (clearsActive(action)) { act(code, action, now); return; }
        // Held: the menu or the details; let go sooner: its own action (on release).
        holdCode_ = code;
        holdFired_ = false;
        holdTimer_.start(settings_.menuHoldSeconds * 1000);
        return;
    }
    act(code, action, now);
}

bool App::clearsActive(const config::KeyAction& action) const {
    if (action.type != T::Clear) return false;
    for (Alert alert : action.clears)
        if (board_.on(alert)) return true;
    return false;
}

// patient.json: read again when it changed. Only the error goes to the log
// (it names a field, never a value).
void App::readPatient() {
    if (!patientFile_.reload()) return;
    if (!patientFile_.error().empty()) std::cerr << "patient: " << patientFile_.path() << " " << patientFile_.error() << std::endl;
    else if (patientFile_.info().any()) std::cerr << "patient: read " << patientFile_.path() << std::endl;
    else std::cerr << "patient: no patient (" << patientFile_.path() << " missing or empty)" << std::endl;
    repaint();
}

void App::act(int code, const config::KeyAction& action, time_t now) {
    (void)code;
    switch (action.type) {
    case T::Raise: raise(action.alert, now); break;
    case T::Clear: clear(action.clears, now); break;
    case T::MenuDown: case T::MenuUp: case T::MenuOk: case T::MenuBack:
        menu_.open(settings_);
        menuActivity_ = now;
        repaint();
        break;
    case T::VolumeUp: case T::VolumeDown: {
        const int step = action.type == T::VolumeUp ? 10 : -10;
        store_.update([&](config::Settings& s) { s.speakerVolume = std::clamp(s.speakerVolume + step, 0, 100); return true; });
        settings_.speakerVolume = store_.get().speakerVolume;
        sys::mixer(settings_.mixerCard, {"sset", settings_.playbackControl, std::to_string(settings_.speakerVolume) + "%"});
        message(std::string(texts::tr("Speaker volume")) + " " + texts::digits(std::to_string(settings_.speakerVolume) + "%"),
                {}, false, 2);
        break;
    }
    default: break;
    }
}

void App::menuKey(T type) {
    const size_t infoRows = menu::Menu::isInfo(menu_.item()) ? screen::infoRows(state(time(nullptr)), menu_.item()).size() : 0;
    const menu::Effect effect = menu_.key(type, infoRows);
    using K = menu::Effect::Kind;
    const auto live = [&](menu::Item item, int value) {
        if (item == menu::Item::Speaker) sys::mixer(settings_.mixerCard, {"sset", settings_.playbackControl, std::to_string(value) + "%"});
        else if (item == menu::Item::Mic) sys::mixer(settings_.mixerCard, {"sset", settings_.captureControl, std::to_string(value) + "%"});
        else if (item == menu::Item::Brightness) { sys::setBacklight(value); backlightShown_ = value; }
    };
    switch (effect.kind) {
    case K::Preview: live(effect.item, effect.value); break;
    case K::Save: {
        const bool saved = store_.update([&](config::Settings& s) {
            switch (effect.item) {
            case menu::Item::Speaker: s.speakerVolume = effect.value; break;
            case menu::Item::Mic: s.micVolume = effect.value; break;
            case menu::Item::Brightness: s.brightness = effect.value; break;
            case menu::Item::Theme: s.theme = effect.text; break;
            case menu::Item::Language: s.language = effect.text; break;
            default: return false;
            }
            return true;
        });
        if (saved) applySettings(store_.get(), false);
        else message(texts::tr("Could not save"), store_.error(), true);
        break;
    }
    case K::Restart:
        menu_.close();
        message(texts::tr("Restarting…"), {}, false, 30);
        QTimer::singleShot(1500, [] { sys::reboot(); });
        break;
    case K::ShutDown:
        menu_.close();
        message(texts::tr("Shutting down…"), {}, false, 30);
        QTimer::singleShot(1500, [] { sys::powerOff(); });
        break;
    default: break;
    }
    repaint();
}

// ------------------------------------------------------------------ nurse calls

void App::raise(Alert alert, time_t now) {
    if (menu_.isOpen()) menu_.close();
    details_ = false;
    wake(now);
    if (!board_.raise(alert, now)) std::cerr << "call " << config::alertCode(alert) << " is switched off" << std::endl;
    updateLamp();
    iterate();
    updateStatus(now);
    repaint();
}

void App::clear(const std::vector<Alert>& alerts, time_t now) {
    std::vector<Alert> wereOn;
    for (Alert alert : alerts) if (board_.on(alert)) wereOn.push_back(alert);
    if (!board_.clear(alerts, now)) return;
    updateLamp();
    for (Alert alert : wereOn) {
        // A call placed for it gets its own entry when it ends.
        if (calling_ && callingAlert_ == alert) continue;
        log_.add({now, config::alertCode(alert), board_.extension(alert), "cleared", 0});
    }
    iterate();
    updateStatus(now);
    repaint();
}

void App::iterate() {
    if (keyFilter_.busy()) {
        std::vector<keys::Steady> steady;
        keyFilter_.tick(steadyMs(), steady);
        for (const keys::Steady& event : steady) onKey(event.code, event.pressed);
    }
    phone_.iterate();
    const time_t now = time(nullptr);
    const bool registered = phone_.registration() == sip::Registration::Ok;
    const nurse_call::Command command = board_.next(now, registered, phone_.pageActive());
    if (command.hangup) phone_.hangupOutgoing();
    if (command.hangupPage) phone_.hangupPage();
    if (!command.dial.empty()) {
        if (phone_.dial(command.dial)) {
            calling_ = true;
            callingAlert_ = command.alert;
            callingExtension_ = command.dial;
            callConnectedAt_ = 0;
        } else {
            board_.dialFailed(now);
            if (logAttempt({now, config::alertCode(command.alert), command.dial, "failed", 0}, command.alert))
                std::cerr << "SIP: " << phone_.error() << std::endl;
        }
        repaint();
    }
}

// CPR is dialled every 2 s until somebody answers: each result of it once.
bool App::logAttempt(const CallLog::Entry& entry, Alert alert) {
    if (alert == Alert::Cpr && (entry.result == "not answered" || entry.result == "failed"))
        return log_.addOnce(entry, board_.since(alert));
    log_.add(entry);
    return true;
}

void App::onPhone(sip::Phone::Event event, const std::string& text) {
    using E = sip::Phone::Event;
    const time_t now = time(nullptr);
    switch (event) {
    case E::OutgoingRinging: board_.ringing(); break;
    case E::OutgoingConnected:
        board_.connected(now);
        callConnectedAt_ = now;
        break;
    case E::OutgoingEnded: {
        if (calling_) {
            const bool answered = callConnectedAt_ != 0;
            std::string result = answered ? "answered" : "not answered";
            if (!answered && !board_.on(callingAlert_)) result = "cleared";
            else if (!answered && (text == "Not Found" || text == "Not Acceptable" || text == "Unauthorized" ||
                                   text == "Forbidden" || text == "IO Error" || text == "Unknown"))
                result = "failed";
            logAttempt({now, config::alertCode(callingAlert_), callingExtension_, result,
                        answered ? static_cast<long long>(now - callConnectedAt_) : 0}, callingAlert_);
        }
        calling_ = false;
        board_.ended(now);
        break;
    }
    case E::PageStarted:
        pageStartedAt_ = now;
        wake(now);
        break;
    case E::PageEnded:
        log_.add({now, "page", text, "page", pageStartedAt_ ? static_cast<long long>(now - pageStartedAt_) : 0});
        pageStartedAt_ = 0;
        break;
    case E::PageDeclined:
        log_.add({now, "declined", text, "declined", 0});
        break;
    case E::RegistrationChanged:
        break;
    }
    updateStatus(now);
    repaint();
}

// ------------------------------------------------------------------ the clock

void App::message(const std::string& title, const std::string& body, bool error, int seconds) {
    message_ = title;
    messageBody_ = body;
    messageError_ = error;
    messageUntil_ = time(nullptr) + seconds;
    repaint();
}

void App::tick() {
    const time_t now = time(nullptr);
    ++ticks_;
    bool changed = false;
    // CPR flashes twice a second; the rest of the screen moves once a second.
    if (board_.any() && board_.top() == Alert::Cpr && ticks_ % 2 == 0) { flash_ = !flash_; changed = true; }
    if (ticks_ % 4 == 0) changed = true;
    if (!message_.empty() && now >= messageUntil_) { message_.clear(); changed = true; }
    // Call is a menu key while the menu is open: it closes itself soon.
    if (menu_.isOpen() && now - menuActivity_ > 30) { menu_.close(); changed = true; }
    // The details close by themselves, and when a call or a page starts.
    if (details_ && (now >= detailsUntil_ || board_.any() || phone_.pageActive())) { details_ = false; changed = true; }
    if (ticks_ % 8 == 0) readPatient();
    // MQTT on but not connected: since when (the patient may grow old).
    const bool mqttUp = mqttWhy_.empty() && mqtt_.state() == mqtt::Client::State::Connected;
    if (!settings_.mqttEnabled || mqttUp) mqttDownSince_ = 0;
    else if (!mqttDownSince_) mqttDownSince_ = now;
    if (mqtt_.state() == mqtt::Client::State::Failed && mqttRetryAt_ && now >= mqttRetryAt_) {
        mqttRetryAt_ = 0;
        mqtt_.retry();
    }
    if (ticks_ % 20 == 0) network_ = sys::network();
    // By day the backlight dims when nothing happens and a call keeps it
    // bright; at night only a key does (backlight.hpp).
    const bool busy = board_.any() || phone_.pageActive() || phone_.outgoingActive() || menu_.isOpen() || details_;
    if (busy) lastActivity_ = now;
    updateBacklight(now);
    updateLamp();
    if (ticks_ % 4 == 0) updateStatus(now);
    if (watchdogUsec_ > 0 && ticks_ % 4 == 0) sys::notify("WATCHDOG=1");
    if (changed) repaint();
}

screen::State App::state(time_t now) const {
    screen::State st;
    st.settings = settings_;
    st.now = now;
    st.board = &board_;
    st.registration = phone_.registration();
    st.registrationMessage = phone_.registrationMessage();
    st.pageActive = phone_.pageActive();
    st.pagePeer = phone_.pagePeer();
    st.pageSince = phone_.pageSince();
    st.network = network_;
    st.callsToday = log_.today(now, "call") + log_.today(now, "pillow") + log_.today(now, "wc") + log_.today(now, "cpr");
    st.pagesToday = log_.today(now, "page");
    st.declinedToday = log_.today(now, "declined");
    st.uptime = sys::uptimeSeconds();
    st.notice = notice_;
    st.menu = &menu_;
    if (menu_.isOpen() && menu_.page() == menu::Page::Info && menu_.item() == menu::Item::Log) st.log = log_.entries();
    st.serial = serial_;
    st.firstPassword = firstPassword_;
    st.kernel = kernel_;
    st.version = version_;
    st.hostname = hostname_;
    st.passwordChanged = !settings_.webPasswordHash.empty();
    st.message = message_;
    st.messageBody = messageBody_;
    st.messageError = messageError_;
    st.flash = flash_;
    st.patient = patientFile_.info();
    st.patientRefused = !patientRefused_.empty();
    st.patientError = !patientFile_.error().empty();
    st.mqtt = mqttText();
    st.patientStale = mqttDownSince_ && now - mqttDownSince_ >= 120;
    st.details = details_;
    return st;
}

void App::updateStatus(time_t now) {
    using json = nlohmann::json;
    json alerts = json::array();
    const bool registered = phone_.registration() == sip::Registration::Ok;
    static const char* const phases[] = {"idle", "no_extension", "not_registered", "line_busy", "dialing",
                                         "ringing", "talking", "answered", "waiting_redial"};
    for (Alert alert : board_.active()) {
        json one = {{"code", config::alertCode(alert)}, {"since", board_.since(alert)}, {"extension", board_.extension(alert)}};
        if (alert == board_.top()) one["phase"] = phases[static_cast<int>(board_.phase(now, registered, phone_.pageActive()))];
        alerts.push_back(one);
    }
    static const char* const registrations[] = {"off", "progress", "ok", "failed"};
    static const char* const mqttStates[] = {"off", "connecting", "connected", "failed"};
    json status = {
        {"device", settings_.deviceName},
        {"version", version_},
        {"time", now},
        {"uptime", sys::uptimeSeconds()},
        {"kernel", kernel_},
        {"serial", serial_},
        {"sip", {{"state", registrations[static_cast<int>(phone_.registration())]},
                 {"message", phone_.registrationMessage()},
                 {"server", settings_.server}, {"username", settings_.username}}},
        {"alerts", alerts},
        {"page", {{"active", phone_.pageActive()}, {"peer", phone_.pagePeer()}, {"since", phone_.pageSince()}}},
        {"network", {{"interface", network_.interface}, {"address", network_.address}, {"netmask", network_.netmask},
                     {"gateway", network_.gateway}, {"mac", network_.mac}}},
        {"today", {{"calls", log_.today(now, "call") + log_.today(now, "pillow") + log_.today(now, "wc") + log_.today(now, "cpr")},
                   {"pages", log_.today(now, "page")}, {"declined", log_.today(now, "declined")}}},
        {"mqtt", {{"state", mqttWhy_.empty() ? mqttStates[static_cast<int>(mqtt_.state())] : "off"},
                  {"why", mqttWhy_}, {"error", mqtt_.error()}, {"broker", mqtt_.running() ? mqtt_.options().uri : std::string()},
                  {"topic", mqtt_.running() ? mqtt_.options().topic : std::string()}}},
        {"patient", {{"entered", patientFile_.info().any()}, {"error", patientFile_.error()}, {"received", patientReceivedAt_},
                     {"refused", patientRefused_}, {"not_read", patientFile_.info().problems}, {"cut", patientFile_.info().cut}}},
        {"lamp", {{"enabled", settings_.lampEnabled}, {"open", lamp_.isOpen()}, {"error", lamp_.error()},
                  {"green", lampShown_.green}, {"yellow", lampShown_.yellow}, {"red", lampShown_.red}}},
        {"backlight", {{"percent", backlightShown_}, {"night", backlight::night(settings_, backlight::localClock(now))},
                       {"clock_set", backlight::localClock(now).known}}},
        {"keys", keys_.names()},
        {"notice", notice_},
        {"sound_devices", soundDevices_},
    };
    std::lock_guard<std::mutex> lock(statusMutex_);
    status_ = std::move(status);
}

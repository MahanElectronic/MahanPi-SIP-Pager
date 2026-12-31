#pragma once
// The SIP Pager: one process on the board's Qt event loop.
//   keys (evdev) -> nurse calls (nurse_call.hpp) -> SIP calls (sip_phone.hpp)
//   pages (incoming SIP calls) -> the speaker, with the amplifier's relay on
//   the screen (480 x 272, linuxfb), the menu, the web panel (its own thread)
#include "call_log.hpp"
#include "config.hpp"
#include "key_filter.hpp"
#include "keys.hpp"
#include "menu.hpp"
#include "mqtt.hpp"
#include "patient.hpp"
#include "nurse_call.hpp"
#include "relay.hpp"
#include "screen_model.hpp"
#include "sip_phone.hpp"
#include "ui/views.hpp"
#include "web_server.hpp"
#include <QObject>
#include <QRasterWindow>
#include <QTimer>
#include <ctime>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class QSocketNotifier;

struct Paths {
    std::string config = "/etc/sippager/config.json";
    std::string state = "/var/lib/sippager";
    std::string web = "/opt/sippager/web";
    std::string fonts = "/opt/sippager/fonts";
    bool webPanel = true;
};

class ScreenWindow : public QRasterWindow {
public:
    std::function<void(QPainter&)> draw;
protected:
    void paintEvent(QPaintEvent*) override;
};

class App : public QObject {
public:
    App(Paths paths, std::string version);
    ~App() override;
    bool start();

private:
    void applySettings(const config::Settings& next, bool first);
    void reloadSettings();
    void applyAudio(const config::Settings& s, bool init);
    void openKeys();
    void onRawKey(int code, bool pressed);
    void onKey(int code, bool pressed);
    void act(int code, const config::KeyAction& action, time_t now);
    void menuKey(config::KeyAction::Type type);
    bool clearsActive(const config::KeyAction& action) const;
    void readPatient();
    void applyMqtt();
    void mqttStateChanged();
    void patientMessage(const std::string& payload);
    // Tells the server what was wrong with its last patient (field names and
    // the reason only), retained on mqtt.error_topic; a good one clears it.
    void reportPatient(bool accepted, const std::string& reason, const patient::Info* info);
    std::string mqttText() const;
    void raise(config::Alert alert, time_t now);
    void clear(const std::vector<config::Alert>& alerts, time_t now);
    void onPhone(sip::Phone::Event event, const std::string& text);
    void iterate();
    void tick();
    void message(const std::string& title, const std::string& body = std::string(), bool error = false, int seconds = 3);
    screen::State state(time_t now) const;
    void updateStatus(time_t now);
    void wake(time_t now);
    void repaint() { window_.update(); }

    Paths paths_;
    std::string version_;
    config::Store store_;
    config::Settings settings_;
    std::string notice_;
    CallLog log_;
    nurse_call::Board board_;
    sip::Phone phone_;
    Relay relay_;
    Keys keys_;
    keys::Filter keyFilter_;
    std::vector<QSocketNotifier*> notifiers_;
    menu::Menu menu_;
    std::unique_ptr<web::Server> web_;
    ScreenWindow window_;
    ui::Fonts fonts_;
    QTimer iterateTimer_, tickTimer_, holdTimer_, relayOffTimer_;

    // The call this pager placed: for its log entry.
    bool calling_ = false;
    config::Alert callingAlert_ = config::Alert::Call;
    std::string callingExtension_;
    time_t callConnectedAt_ = 0;
    time_t pageStartedAt_ = 0;
    // The key held to open the menu or the patient's details.
    int holdCode_ = -1;
    bool holdFired_ = false;
    patient::File patientFile_;
    // The patient from the nurse call server.
    mqtt::Client mqtt_;
    time_t mqttRetryAt_ = 0;
    int mqttBackoff_ = 5;
    mqtt::Client::State mqttShown_ = mqtt::Client::State::Off;
    std::string mqttWhy_;              // why it is off (no broker, no extension)
    time_t patientReceivedAt_ = 0;
    std::string patientRefused_;       // why the server's last patient was refused (empty: it was not)
    time_t mqttDownSince_ = 0;         // 0: connected (or MQTT off)
    bool details_ = false;
    time_t detailsUntil_ = 0;
    time_t lastActivity_ = 0;
    time_t menuActivity_ = 0;
    bool dimmed_ = false;
    bool flash_ = false;
    int ticks_ = 0;
    std::string message_, messageBody_;
    bool messageError_ = false;
    time_t messageUntil_ = 0;
    sys::Network network_;
    std::string serial_, firstPassword_, kernel_, hostname_;
    long long watchdogUsec_ = 0;
    std::vector<std::string> soundDevices_;

    mutable std::mutex statusMutex_;
    nlohmann::json status_;
};

#pragma once
// What the screen shows, from the pager's state: app.cpp fills a State on
// the board, tests/preview.cpp fills one by hand, and both get the same
// ui::Model (every text in the screen's language).
#include "call_log.hpp"
#include "config.hpp"
#include "menu.hpp"
#include "nurse_call.hpp"
#include "patient.hpp"
#include "sip_phone.hpp"
#include "system.hpp"
#include "ui/views.hpp"
#include <ctime>
#include <string>
#include <vector>

namespace screen {
struct State {
    config::Settings settings;
    time_t now = 0;
    const nurse_call::Board* board = nullptr;
    sip::Registration registration = sip::Registration::Off;
    std::string registrationMessage;
    bool pageActive = false;
    std::string pagePeer;
    time_t pageSince = 0;
    sys::Network network;
    int callsToday = 0, pagesToday = 0, declinedToday = 0;
    long long uptime = 0;
    std::string notice;                 // a bad settings file
    const menu::Menu* menu = nullptr;   // open or not
    std::vector<CallLog::Entry> log;    // newest first
    std::string serial, firstPassword, kernel, version, hostname;
    bool passwordChanged = false;
    std::string message, messageBody;   // a short message over everything ("Saved")
    bool messageError = false;
    bool flash = false;                 // CPR blinks
    patient::Info patient;              // patient.json (empty: none entered)
    bool details = false;               // the patient's details page is open
    std::string mqtt;                   // the nurse call server's MQTT: Connected ...
    bool patientStale = false;          // MQTT on but not connected for 2 minutes
    bool patientRefused = false;        // the server's last patient was refused (the previous one stays)
    bool patientError = false;          // patient.json could not be read
};

// The name of a key of the old device tree ("Done", "CPR Done", ...), in the
// screen's language.
std::string keyName(int code);
// The rows of an info page of the menu.
std::vector<ui::InfoRow> infoRows(const State& state, menu::Item item);
ui::Model build(const State& state);
// The alert's name ("CPR"), in the screen's language.
std::string alertName(config::Alert alert);
}

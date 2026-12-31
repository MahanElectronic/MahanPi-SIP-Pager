#pragma once
// The pager's SIP phone on liblinphone 5.2 (Ubuntu 24.04): one account on the
// SIP server, outgoing nurse calls, and pages (incoming calls) answered at
// once when the caller is allowed. Every call of it, and every callback, runs
// on the thread that calls iterate() (app.cpp's 20 ms timer).
#include "config.hpp"
#include <ctime>
#include <functional>
#include <string>
#include <vector>

struct _LinphoneCore;
struct _LinphoneCall;

namespace sip {
enum class Registration { Off, Progress, Ok, Failed };

// The calling rules of a page: an allowed caller, from the server when the
// setting asks so. `domain` is the caller's SIP domain. Pure, for tests/.
bool callerAllowed(const config::Settings& settings, const std::string& user, const std::string& domain);
// "102" -> "sip:102@server:port;transport=tcp"; "sip:..." and "a@b" as given.
std::string dialAddress(const config::Settings& settings, const std::string& extension);
// "pbx.local:5060" -> "pbx.local"; the registrar's address with port and transport.
std::string hostOf(const std::string& server);
std::string serverAddress(const config::Settings& settings);

class Phone {
public:
    enum class Event {
        OutgoingRinging,    // the nurse station rings
        OutgoingConnected,  // answered
        OutgoingEnded,      // ended or failed (`text`: the reason)
        PageStarted,        // a page was answered (`text`: the caller)
        PageEnded,
        PageDeclined,       // a call that was not allowed, or came while the line was busy (`text`: the caller)
        RegistrationChanged,
    };
    std::function<void(Event, const std::string& text)> onEvent;

    Phone();
    ~Phone();
    // Creates the core the first time and applies `settings` (audio, codecs,
    // the account: registered again only when the account changed).
    bool apply(const config::Settings& settings);
    void stop();
    void iterate();

    bool dial(const std::string& extension);    // false: no call placed (error())
    void hangupOutgoing();
    void hangupAll();

    bool started() const { return core_ != nullptr; }
    Registration registration() const { return registration_; }
    const std::string& registrationMessage() const { return registrationMessage_; }
    bool outgoingActive() const { return outgoing_ != nullptr; }
    bool pageActive() const { return page_ != nullptr; }
    const std::string& pagePeer() const { return pagePeer_; }
    time_t pageSince() const { return pageSince_; }
    // A call has its audio running (the amplifier's relay goes on).
    bool audioActive() const;
    std::vector<std::string> soundDevices() const;
    const std::string& error() const { return error_; }

    // linphone's callbacks (sip_phone.cpp), not for other callers.
    void handleCall(_LinphoneCall* call, int state);
    void handleRegistration(int state, const char* message);

private:
    void setupAccount(const config::Settings& settings);
    void setupAudio(const config::Settings& settings);
    void emit(Event event, const std::string& text = std::string());

    _LinphoneCore* core_ = nullptr;
    _LinphoneCall* outgoing_ = nullptr;     // referenced
    _LinphoneCall* page_ = nullptr;         // referenced
    _LinphoneCall* toAnswer_ = nullptr;     // referenced: answered at the next iterate()
    bool outgoingConnected_ = false;
    std::string pagePeer_;
    time_t pageSince_ = 0;
    Registration registration_ = Registration::Off;
    std::string registrationMessage_;
    std::string accountKey_;
    config::Settings settings_;
    std::string error_;
};
}

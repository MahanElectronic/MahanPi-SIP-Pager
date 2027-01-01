#pragma once
// The nurse calls of one bed: which are on, which one the phone calls, and
// when it calls again. Pure logic with the time passed in, so tests/ can run
// every case on a PC; app.cpp turns its commands into SIP calls.
//
// - A key raises a call (Call, Pillow, WC, CPR). The highest one on is
//   called: CPR over WC over Call and Pillow (those two rank the same; the
//   one raised first stays first).
// - Its extension is dialled. If nobody answers within the ring timeout, or
//   the call fails, it is dialled again after the redial time, until the call
//   is cleared.
// - Once somebody answered, the call stays on the screen ("answered") but is
//   not dialled again: the nurse is coming. Pressing its key again dials it
//   again at once.
// - A higher call raised during a call ends that call and dials the higher
//   one. Clearing the call being dialled ends it, and the next one on (if
//   any) is dialled.
// - CPR waits for nothing: a page on the line is ended for it, and it is
//   dialled again after 2 s, not the redial time, until somebody answers.
//   Once it is answered a page stays: that may be the team.
// - Clear keys (Done, CPR Done, WC cancel) clear their calls.
#include "config.hpp"
#include <algorithm>
#include <array>
#include <ctime>
#include <string>
#include <vector>

namespace nurse_call {
using config::Alert;
constexpr int kCount = config::kAlertCount;
constexpr int kCprRedialSeconds = 2;

enum class Phase {
    Idle,           // no call on
    NoExtension,    // on, but its extension is not set
    NotRegistered,  // on, the phone is not registered yet
    LineBusy,       // on, a page (an incoming call) has the line
    Dialing,        // the call is placed
    Ringing,        // the other side rings
    Talking,        // answered, in conversation
    Answered,       // answered earlier; waiting for the nurse
    WaitingRedial,  // not answered: dials again at redialAt()
};

// What the SIP side must do now (one of them, or nothing).
struct Command {
    bool hangup = false;        // the call this board placed
    bool hangupPage = false;    // the page on the line, for CPR
    std::string dial;           // the extension or SIP user to call
    Alert alert = Alert::Call;  // the call it is for
    bool any() const { return hangup || hangupPage || !dial.empty(); }
};

class Board {
public:
    void configure(const config::Settings& settings) {
        for (int i = 0; i < kCount; ++i) {
            enabled_[i] = settings.alerts[i].enabled;
            extension_[i] = settings.alerts[i].extension;
        }
        if (extension_[index(Alert::Pillow)].empty()) extension_[index(Alert::Pillow)] = extension_[index(Alert::Call)];
        redialSeconds_ = settings.redialSeconds;
        ringTimeoutSeconds_ = settings.ringTimeoutSeconds;
        for (int i = 0; i < kCount; ++i) if (!enabled_[i]) on_[i] = false;
    }

    // A key raised `alert`. False when it is switched off in the settings.
    bool raise(Alert alert, time_t now) {
        const int i = index(alert);
        if (!enabled_[i]) return false;
        if (on_[i]) {
            // Pressed again: call again now, unless it is being called.
            answered_[i] = false;
            if (!(call_ != CallState::None && calling_ == alert)) retryAt_ = now;
            return true;
        }
        on_[i] = true;
        answered_[i] = false;
        since_[i] = now;
        order_[i] = ++sequence_;
        if (top() == alert) retryAt_ = now;
        return true;
    }

    // A clear key. True when one of `alerts` was on.
    bool clear(const std::vector<Alert>& alerts, time_t now) {
        bool any = false;
        const bool hadTop = this->any();
        const Alert before = hadTop ? top() : Alert::Call;
        for (Alert alert : alerts) {
            const int i = index(alert);
            any = any || on_[i];
            on_[i] = false;
            answered_[i] = false;
        }
        if (this->any() && (!hadTop || top() != before)) retryAt_ = now;
        return any;
    }
    void clearAll() { for (int i = 0; i < kCount; ++i) { on_[i] = false; answered_[i] = false; } }

    // The SIP side's news of the call this board placed.
    void ringing() { if (call_ == CallState::Dialing) call_ = CallState::Ringing; }
    void connected(time_t now) {
        if (call_ == CallState::None) return;
        call_ = CallState::Talking;
        talkSince_ = now;
        answered_[index(calling_)] = true;
    }
    void ended(time_t now) {
        if (call_ == CallState::None) return;
        const bool talked = call_ == CallState::Talking;
        call_ = CallState::None;
        // A higher call, or the next one: at once. Also when it was raised while
        // this call was ending by itself.
        if (hangingUpForSwitch_ || (any() && top() != calling_)) retryAt_ = now;
        else if (!talked) retryAt_ = now + redialAfter(calling_);   // not answered: later
        hangingUpForSwitch_ = false;
    }

    // What to do now. `registered`: the phone can call; `lineBusy`: another
    // call (a page) has the line.
    Command next(time_t now, bool registered, bool lineBusy) {
        Command command;
        if (!lineBusy) pageHangupSent_ = false;
        if (call_ != CallState::None) {
            if (!any() || top() != calling_) {
                if (!hangupSent_) { command.hangup = true; hangupSent_ = true; hangingUpForSwitch_ = true; }
                return command;
            }
            if ((call_ == CallState::Dialing || call_ == CallState::Ringing) &&
                now - callSince_ >= ringTimeoutSeconds_ && !hangupSent_) {
                command.hangup = true;
                hangupSent_ = true;
            }
            return command;
        }
        if (!any()) return command;
        const Alert alert = top();
        const int i = index(alert);
        if (answered_[i] || extension_[i].empty() || !registered || now < retryAt_) return command;
        if (lineBusy) {
            // Dialled when the page is gone: a few ms after this.
            if (alert == Alert::Cpr && !pageHangupSent_) command.hangupPage = pageHangupSent_ = true;
            return command;
        }
        command.dial = extension_[i];
        command.alert = alert;
        calling_ = alert;
        call_ = CallState::Dialing;
        callSince_ = now;
        hangupSent_ = false;
        hangingUpForSwitch_ = false;
        ++attempts_;
        return command;
    }
    // The dial of next() could not start (no SIP, bad address): try later.
    void dialFailed(time_t now) {
        call_ = CallState::None;
        retryAt_ = now + redialAfter(calling_);
    }

    // --- for the screen and the web panel ---
    bool any() const { for (bool on : on_) if (on) return true; return false; }
    bool on(Alert alert) const { return on_[index(alert)]; }
    // The highest call on (any() first).
    Alert top() const {
        int best = -1;
        for (int i = 0; i < kCount; ++i) {
            if (!on_[i]) continue;
            if (best < 0 || rank(i) > rank(best) || (rank(i) == rank(best) && order_[i] < order_[best])) best = i;
        }
        return static_cast<Alert>(best < 0 ? 0 : best);
    }
    // The calls on, highest first.
    std::vector<Alert> active() const {
        std::vector<Alert> list;
        for (int i = 0; i < kCount; ++i) if (on_[i]) list.push_back(static_cast<Alert>(i));
        std::sort(list.begin(), list.end(), [&](Alert a, Alert b) {
            const int x = index(a), y = index(b);
            return rank(x) != rank(y) ? rank(x) > rank(y) : order_[x] < order_[y];
        });
        return list;
    }
    time_t since(Alert alert) const { return since_[index(alert)]; }
    std::string extension(Alert alert) const { return extension_[index(alert)]; }
    Phase phase(time_t now, bool registered, bool lineBusy) const {
        if (!any()) return Phase::Idle;
        // A call placed for another alert is being ended: the top one is next.
        if (call_ != CallState::None && calling_ != top()) return Phase::Dialing;
        switch (call_) {
        case CallState::Dialing: return Phase::Dialing;
        case CallState::Ringing: return Phase::Ringing;
        case CallState::Talking: return Phase::Talking;
        default: break;
        }
        const int i = index(top());
        if (answered_[i]) return Phase::Answered;
        if (extension_[i].empty()) return Phase::NoExtension;
        if (!registered) return Phase::NotRegistered;
        if (lineBusy) return Phase::LineBusy;
        return now < retryAt_ ? Phase::WaitingRedial : Phase::Dialing;
    }
    time_t redialAt() const { return retryAt_; }
    time_t talkingSince() const { return talkSince_; }
    bool callPlaced() const { return call_ != CallState::None; }
    Alert calling() const { return calling_; }
    unsigned attempts() const { return attempts_; }

private:
    enum class CallState { None, Dialing, Ringing, Talking };
    static int index(Alert alert) { return static_cast<int>(alert); }
    // Call and Pillow rank the same.
    static int rank(int i) { return i == index(Alert::Pillow) ? index(Alert::Call) : i; }
    int redialAfter(Alert alert) const {
        return alert == Alert::Cpr ? std::min(redialSeconds_, kCprRedialSeconds) : redialSeconds_;
    }

    bool enabled_[kCount] = {true, true, true, true};
    std::string extension_[kCount];
    int redialSeconds_ = 30, ringTimeoutSeconds_ = 45;
    bool on_[kCount] = {};
    bool answered_[kCount] = {};
    time_t since_[kCount] = {};
    unsigned long long order_[kCount] = {};
    unsigned long long sequence_ = 0;
    CallState call_ = CallState::None;
    Alert calling_ = Alert::Call;
    time_t callSince_ = 0, talkSince_ = 0, retryAt_ = 0;
    bool hangupSent_ = false, hangingUpForSwitch_ = false, pageHangupSent_ = false;
    unsigned attempts_ = 0;
};
}

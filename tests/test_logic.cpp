// The pager's logic on a PC: settings, key actions, nurse calls, the menu,
// SIP rules, Jalali dates, passwords and the call log.
//   make test
#include "auth.hpp"
#include "call_log.hpp"
#include "backlight.hpp"
#include "config.hpp"
#include "door_lamp.hpp"
#include "jalali.hpp"
#include "key_filter.hpp"
#include "menu.hpp"
#include "mqtt.hpp"
#include "nurse_call.hpp"
#include "patient.hpp"
#include "sip_phone.hpp"
#include "texts.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace {
int failures = 0, checks = 0;
#define CHECK(condition) do { ++checks; if (!(condition)) { ++failures; \
    std::cerr << __FILE__ << ":" << __LINE__ << ": failed: " #condition << std::endl; } } while (0)
#define CHECK_EQ(a, b) do { ++checks; const auto va = (a); const auto vb = (b); if (!(va == vb)) { ++failures; \
    std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " == " #b ": got " << va << ", wanted " << vb << std::endl; } } while (0)

using config::Alert;
using T = config::KeyAction::Type;

void testJalali() {
    const auto check = [](int y, int m, int d, int jy, int jm, int jd) {
        const jalali::Date date = jalali::fromGregorian(y, m, d);
        CHECK_EQ(date.year, jy); CHECK_EQ(date.month, jm); CHECK_EQ(date.day, jd);
    };
    check(2026, 12, 31, 1405, 10, 10);   // today
    check(2026, 3, 21, 1405, 1, 1);      // Nowruz 1405
    check(2026, 3, 20, 1404, 12, 29);
    check(2024, 3, 20, 1403, 1, 1);      // Nowruz 1403
    check(2025, 3, 20, 1403, 12, 30);    // 1403 is a leap year
    check(2025, 3, 21, 1404, 1, 1);
    check(1979, 2, 11, 1357, 11, 22);
    check(2000, 1, 1, 1378, 10, 11);
    CHECK(jalali::leapYear(1403));
    CHECK(!jalali::leapYear(1404));
    texts::setLanguage("fa");
    CHECK_EQ(texts::jalaliDate(2026, 12, 31, 4), std::string("پنجشنبه ۱۰ دی ۱۴۰۵"));
    CHECK_EQ(texts::clock(9, 5), std::string("۰۹:۰۵"));
    CHECK_EQ(texts::duration(3725), std::string("۱:۰۲:۰۵"));
    texts::setLanguage("en");
    CHECK_EQ(texts::jalaliDate(2026, 12, 31, 4), std::string("Thursday 10 Dey 1405"));
    CHECK_EQ(texts::duration(75), std::string("01:15"));
    texts::setLanguage("fa");
}

void testSettings() {
    config::Settings d = config::defaults();
    // The keys of the old device tree.
    CHECK(d.keys.at(115).type == T::Raise && d.keys.at(115).alert == Alert::Call);
    CHECK(d.keys.at(28).type == T::Raise && d.keys.at(28).alert == Alert::Pillow);
    CHECK(d.keys.at(1).type == T::Raise && d.keys.at(1).alert == Alert::Wc);
    CHECK(d.keys.at(114).type == T::Raise && d.keys.at(114).alert == Alert::Cpr);
    CHECK(d.keys.at(353).type == T::Clear && d.keys.at(353).clears.size() == 2);
    CHECK(d.keys.at(352).type == T::Clear && d.keys.at(352).clears.size() == 1 && d.keys.at(352).clears[0] == Alert::Cpr);
    CHECK(d.keys.at(103).type == T::Clear && d.keys.at(103).clears[0] == Alert::Wc);
    CHECK_EQ(d.keys.size(), 7u);      // 130-136 are out of the device tree
    CHECK(!d.keys.count(130) && !d.menuKeys.count(130));
    CHECK_EQ(d.menuOpenKey, 353);
    CHECK(d.menuKeys.at(353) == T::MenuDown && d.menuKeys.at(352) == T::MenuOk && d.menuKeys.at(115) == T::MenuBack);
    CHECK(d.menuKeys.at(103) == T::MenuBack);
    CHECK(!d.menuKeys.count(114));   // CPR is never a menu key
    CHECK_EQ(d.debounceMs, 50);

    // A round trip keeps everything; without secrets the password is gone.
    d.password = "secret";
    d.server = "pbx.local";
    d.allowedNumbers = {"101", "102"};
    const config::Settings back = config::fromJson(config::toJson(d, true));
    CHECK_EQ(back.password, std::string("secret"));
    CHECK_EQ(back.allowedNumbers.size(), 2u);
    CHECK_EQ(config::keyActionText(back.keys.at(353)), std::string("clear:call,pillow"));
    CHECK_EQ(config::keyActionText(back.keys.at(352)), std::string("clear:cpr"));
    CHECK_EQ(back.settleMs, 350);
    CHECK(back.menuKeys == d.menuKeys);
    const auto web = config::toJson(d, false);
    CHECK_EQ(web["sip"]["password"].get<std::string>(), std::string());
    CHECK(web["sip"]["has_password"].get<bool>());
    CHECK(!web["web"].contains("password_hash"));

    // Bad fields name themselves.
    const auto error = [](const char* text) {
        try { config::fromJson(nlohmann::json::parse(text)); return std::string(); }
        catch (const std::invalid_argument& e) { return std::string(e.what()); }
    };
    CHECK(error(R"({"sip":{"port":70000}})").rfind("sip.port", 0) == 0);
    CHECK(error(R"({"sip":{"server":"a b"}})").rfind("sip.server", 0) == 0);
    CHECK(error(R"({"keys":{"115":"raise:fire"}})").rfind("keys.115", 0) == 0);
    CHECK(error(R"({"display":{"theme":"pink"}})").rfind("display.theme", 0) == 0);
    CHECK(error(R"({"alerts":{"cpr":{"extension":"10 2"}}})").rfind("alerts.cpr.extension", 0) == 0);
    CHECK(error(R"({"menu":{"keys":{"130":"left"}}})").rfind("menu.keys.130", 0) == 0);
    CHECK(error(R"({"sip":{"display_name":"a\nb"}})").rfind("sip.display_name", 0) == 0);
    CHECK(error(R"({"version":1})").empty());

    // The web panel's change: an empty password keeps the old one, the web
    // password is not touched, unknown fields are refused.
    config::Settings current = d;
    current.webPasswordHash = "h";
    current.webPasswordSalt = "s";
    auto change = config::toJson(current, false);
    change["sip"]["username"] = "205";
    change["web"]["password_hash"] = "other";
    const config::Settings merged = config::merged(current, change);
    CHECK_EQ(merged.username, std::string("205"));
    CHECK_EQ(merged.password, std::string("secret"));
    CHECK_EQ(merged.webPasswordHash, std::string("h"));
    bool refused = false;
    try { config::merged(current, nlohmann::json::parse(R"({"sip":{"colour":"red"}})")); } catch (const std::invalid_argument&) { refused = true; }
    CHECK(refused);
    // The keys table is replaced whole.
    const config::Settings fewer = config::merged(current, nlohmann::json::parse(R"({"keys":{"115":"raise:cpr"}})"));
    CHECK(fewer.keys.at(115).alert == Alert::Cpr);

    // The store writes the defaults when there is no file, mode 0600.
    char folder[] = "/tmp/sippager-test-XXXXXX";
    CHECK(mkdtemp(folder) != nullptr);
    const std::string path = std::string(folder) + "/config.json";
    config::Store store(path);
    store.load();
    CHECK(store.error().empty());
    struct stat info{};
    CHECK(stat(path.c_str(), &info) == 0 && (info.st_mode & 0777) == 0600);
    CHECK(store.update([](config::Settings& s) { s.speakerVolume = 30; return true; }));
    config::Store again(path);
    again.load();
    CHECK_EQ(again.get().speakerVolume, 30);
    // A broken file: the defaults, an error, the file kept.
    FILE* out = fopen(path.c_str(), "w");
    fputs("{ not json", out);
    fclose(out);
    again.load();
    CHECK(!again.error().empty());
    CHECK_EQ(again.get().speakerVolume, config::defaults().speakerVolume);
    unlink(path.c_str());
    rmdir(folder);
}

config::Settings nurseSettings() {
    config::Settings s = config::defaults();
    s.alerts[0].extension = "100";      // call
    s.alerts[2].extension = "200";      // WC
    s.alerts[3].extension = "300";      // CPR
    s.redialSeconds = 30;
    s.ringTimeoutSeconds = 45;
    return s;
}

void testNurseCall() {
    using nurse_call::Phase;
    nurse_call::Board b;
    b.configure(nurseSettings());
    CHECK_EQ(b.extension(Alert::Pillow), std::string("100"));   // Pillow uses Call's extension

    // Nothing happens before registration; then the call is dialled.
    CHECK(b.raise(Alert::Call, 1000));
    CHECK(!b.next(1000, false, false).any());
    CHECK(b.phase(1000, false, false) == Phase::NotRegistered);
    nurse_call::Command c = b.next(1001, true, false);
    CHECK_EQ(c.dial, std::string("100"));
    CHECK(b.phase(1001, true, false) == Phase::Dialing);
    b.ringing();
    CHECK(b.phase(1002, true, false) == Phase::Ringing);
    // Not answered within 45 s: hung up, dialled again 30 s after it ended.
    CHECK(!b.next(1040, true, false).any());
    c = b.next(1046, true, false);
    CHECK(c.hangup);
    CHECK(!b.next(1047, true, false).any());   // the hangup is asked once
    b.ended(1047);
    CHECK(b.phase(1050, true, false) == Phase::WaitingRedial);
    CHECK_EQ(b.redialAt(), 1077);
    CHECK(!b.next(1076, true, false).any());
    c = b.next(1077, true, false);
    CHECK_EQ(c.dial, std::string("100"));
    // Answered: talking, then not dialled again.
    b.connected(1080);
    CHECK(b.phase(1081, true, false) == Phase::Talking);
    b.ended(1100);
    CHECK(b.phase(1101, true, false) == Phase::Answered);
    CHECK(!b.next(1200, true, false).any());
    // Pressed again: dialled again at once.
    b.raise(Alert::Call, 1300);
    CHECK_EQ(b.next(1300, true, false).dial, std::string("100"));

    // A higher call during a call: the call ends, CPR is dialled.
    CHECK(b.raise(Alert::Cpr, 1301));
    CHECK(b.top() == Alert::Cpr);
    c = b.next(1301, true, false);
    CHECK(c.hangup);
    b.ended(1302);
    c = b.next(1302, true, false);
    CHECK_EQ(c.dial, std::string("300"));
    CHECK(c.alert == Alert::Cpr);
    // CPR Done clears CPR: its call ends and Call is dialled again.
    CHECK(b.clear({Alert::Cpr}, 1310));
    CHECK(b.next(1310, true, false).hangup);
    b.ended(1311);
    CHECK_EQ(b.next(1311, true, false).dial, std::string("100"));
    // Done clears Call and Pillow: nothing is left.
    CHECK(b.clear({Alert::Call, Alert::Pillow}, 1320));
    CHECK(b.next(1320, true, false).hangup);
    b.ended(1321);
    CHECK(!b.any());
    CHECK(!b.next(1400, true, false).any());
    CHECK(!b.clear({Alert::Wc}, 1401));    // nothing was on

    // No extension: shown, never dialled. A page holds the line.
    nurse_call::Board p;
    config::Settings s = nurseSettings();
    s.alerts[0].extension.clear();
    p.configure(s);
    p.raise(Alert::Pillow, 10);
    CHECK(p.phase(10, true, false) == Phase::NoExtension);
    CHECK(!p.next(10, true, false).any());
    p.raise(Alert::Wc, 11);
    CHECK(p.phase(11, true, true) == Phase::LineBusy);
    CHECK(!p.next(11, true, true).any());
    CHECK_EQ(p.next(12, true, false).dial, std::string("200"));
    // A dial that cannot start waits the redial time.
    p.dialFailed(12);
    CHECK(!p.next(20, true, false).any());
    CHECK_EQ(p.next(42, true, false).dial, std::string("200"));
    // The order on the screen: CPR, WC, then Call and Pillow by time.
    p.raise(Alert::Call, 50);
    p.raise(Alert::Cpr, 51);
    const auto list = p.active();
    CHECK_EQ(list.size(), 4u);
    CHECK(list[0] == Alert::Cpr && list[1] == Alert::Wc && list[2] == Alert::Pillow && list[3] == Alert::Call);

    // A call switched off is not raised.
    s.alerts[1].enabled = false;
    nurse_call::Board off;
    off.configure(s);
    CHECK(!off.raise(Alert::Pillow, 1));
    CHECK(!off.any());
}

// CPR while another call has the line, or nobody takes it.
void testCprDuringACall() {
    using nurse_call::Phase;
    const config::Settings s = nurseSettings();

    // A page is ended for CPR, once, and CPR is dialled as soon as it is gone.
    nurse_call::Board b;
    b.configure(s);
    b.raise(Alert::Cpr, 10);
    nurse_call::Command c = b.next(10, true, true);
    CHECK(c.hangupPage && !c.hangup && c.dial.empty() && c.any());
    CHECK(!b.next(10, true, true).any());
    c = b.next(10, true, false);
    CHECK_EQ(c.dial, std::string("300"));
    CHECK(!c.hangupPage);
    // Answered: the page that follows stays. It may be the team.
    b.connected(12);
    b.ended(20);
    CHECK(!b.next(21, true, true).any());
    CHECK(b.phase(21, true, true) == Phase::Answered);
    // Pressed again during that page: ended for it too.
    b.raise(Alert::Cpr, 30);
    CHECK(b.next(30, true, true).hangupPage);

    // A page is not ended for a CPR that cannot be dialled, nor for other calls.
    nurse_call::Board n;
    n.configure(s);
    n.raise(Alert::Cpr, 10);
    CHECK(!n.next(10, false, true).any());
    config::Settings none = s;
    none.alerts[3].extension.clear();
    nurse_call::Board e;
    e.configure(none);
    e.raise(Alert::Cpr, 10);
    CHECK(!e.next(10, true, true).any());
    for (Alert alert : {Alert::Call, Alert::Pillow, Alert::Wc}) {
        nurse_call::Board o;
        o.configure(s);
        o.raise(alert, 10);
        CHECK(!o.next(10, true, true).any());
    }

    // Refused (the team's phones are busy), not answered, or not placed: again after 2 s.
    nurse_call::Board r;
    r.configure(s);
    r.raise(Alert::Cpr, 10);
    CHECK(!r.next(10, true, false).dial.empty());
    r.ended(11);
    CHECK_EQ(r.redialAt(), 13);
    CHECK(r.phase(12, true, false) == Phase::WaitingRedial);
    CHECK(!r.next(12, true, false).any());
    CHECK_EQ(r.next(13, true, false).dial, std::string("300"));
    CHECK(r.next(58, true, false).hangup);      // 45 s without an answer
    r.ended(58);
    CHECK_EQ(r.next(60, true, false).dial, std::string("300"));
    r.dialFailed(60);
    CHECK_EQ(r.redialAt(), 62);

    // CPR raised while a lower call is ending by itself: no redial time first.
    nurse_call::Board w;
    w.configure(s);
    w.raise(Alert::Call, 10);
    CHECK(!w.next(10, true, false).dial.empty());
    CHECK(w.next(55, true, false).hangup);      // its ring timeout
    w.raise(Alert::Cpr, 55);
    w.ended(56);
    CHECK_EQ(w.next(56, true, false).dial, std::string("300"));
    nurse_call::Board v;                        // refused in the same moment
    v.configure(s);
    v.raise(Alert::Call, 10);
    v.next(10, true, false);
    v.raise(Alert::Cpr, 11);
    v.ended(11);
    CHECK_EQ(v.next(11, true, false).dial, std::string("300"));
}

void testMenu() {
    menu::Menu m;
    config::Settings s = config::defaults();
    s.speakerVolume = 80;
    m.open(s);
    CHECK(m.isOpen());
    CHECK(m.item() == menu::Item::Speaker);
    // OK edits the volume; Down steps +10 and wraps to 0; OK saves.
    CHECK(m.key(T::MenuOk).kind == menu::Effect::Kind::None);
    CHECK(m.page() == menu::Page::Edit);
    menu::Effect e = m.key(T::MenuDown);
    CHECK(e.kind == menu::Effect::Kind::Preview && e.value == 90);
    m.key(T::MenuDown);
    e = m.key(T::MenuDown);
    CHECK_EQ(e.value, 0);
    e = m.key(T::MenuOk);
    CHECK(e.kind == menu::Effect::Kind::Save && e.item == menu::Item::Speaker && e.value == 0);
    CHECK(m.page() == menu::Page::Main);
    // Back in an editor goes back to the saved value.
    m.key(T::MenuOk);
    m.key(T::MenuDown);
    e = m.key(T::MenuBack);
    CHECK(e.kind == menu::Effect::Kind::Preview && e.value == 0);
    // Theme toggles at once.
    m.key(T::MenuDown); m.key(T::MenuDown); m.key(T::MenuDown);
    CHECK(m.item() == menu::Item::Theme);
    e = m.key(T::MenuOk);
    CHECK(e.kind == menu::Effect::Kind::Save && e.text == "modern");
    // Restart asks first; Back cancels.
    while (m.item() != menu::Item::Restart) m.key(T::MenuDown);
    m.key(T::MenuOk);
    CHECK(m.page() == menu::Page::Confirm);
    CHECK(m.key(T::MenuBack).kind == menu::Effect::Kind::None);
    m.key(T::MenuOk);
    CHECK(m.key(T::MenuOk).kind == menu::Effect::Kind::Restart);
    // Exit and Back close the menu; Down wraps round the list.
    m.open(s);
    for (size_t i = 0; i < menu::Menu::items().size(); ++i) m.key(T::MenuDown);
    CHECK(m.item() == menu::Item::Speaker);
    CHECK(m.key(T::MenuBack).kind == menu::Effect::Kind::Close);
    CHECK(!m.isOpen());
    // Info pages scroll and wrap.
    m.open(s);
    while (m.item() != menu::Item::Log) m.key(T::MenuDown);
    m.key(T::MenuOk);
    CHECK(m.page() == menu::Page::Info);
    m.key(T::MenuDown, 7);
    m.key(T::MenuDown, 7);
    CHECK_EQ(m.scroll(), 2u);
    m.key(T::MenuDown, 7);
    CHECK_EQ(m.scroll(), 0u);
}

void testSip() {
    config::Settings s = config::defaults();
    s.server = "pbx.local";
    s.allowedNumbers = {"101"};
    CHECK(sip::callerAllowed(s, "101", "pbx.local"));
    CHECK(sip::callerAllowed(s, "101", "PBX.local"));
    CHECK(!sip::callerAllowed(s, "102", "pbx.local"));
    CHECK(!sip::callerAllowed(s, "101", "192.168.1.66"));   // a phone calling the pager directly
    s.callersFromServerOnly = false;
    CHECK(sip::callerAllowed(s, "101", "192.168.1.66"));
    s.allowAll = true;
    CHECK(sip::callerAllowed(s, "999", "anything"));
    s.allowAll = false;
    s.allowedNumbers.clear();
    CHECK(!sip::callerAllowed(s, "101", "pbx.local"));

    s.server = "pbx.local";
    s.port = 5060;
    CHECK_EQ(sip::dialAddress(s, "102"), std::string("sip:102@pbx.local"));
    s.port = 5080;
    s.transport = "tcp";
    CHECK_EQ(sip::dialAddress(s, "102"), std::string("sip:102@pbx.local:5080;transport=tcp"));
    CHECK_EQ(sip::serverAddress(s), std::string("sip:pbx.local:5080;transport=tcp"));
    CHECK_EQ(sip::dialAddress(s, "nurse@other.local"), std::string("sip:nurse@other.local"));
    CHECK_EQ(sip::dialAddress(s, "sip:7@x"), std::string("sip:7@x"));
    s.server = "10.0.0.5:5070";
    CHECK_EQ(sip::hostOf(s.server), std::string("10.0.0.5"));
    CHECK_EQ(sip::serverAddress(s), std::string("sip:10.0.0.5:5070;transport=tcp"));
}

void testAuth() {
    const auth::Hash h = auth::hashPassword("nurse-2027");
    CHECK_EQ(h.salt.size(), 32u);
    CHECK_EQ(h.hash.size(), 64u);
    CHECK(auth::verify("nurse-2027", h.hash, h.salt));
    CHECK(!auth::verify("nurse-2028", h.hash, h.salt));
    CHECK(auth::hashPassword("nurse-2027").hash != h.hash);   // a new salt each time

    auth::Sessions sessions;
    int retry = 0;
    const std::string token = sessions.login(true, 100, retry);
    CHECK_EQ(token.size(), 64u);
    CHECK(sessions.valid(token, 101));
    CHECK(!sessions.valid(token, 100 + 12 * 3600 + 1));   // 12 hours
    // Five wrong passwords lock the login for a minute, the right one too.
    for (int i = 0; i < 5; ++i) sessions.login(false, 200, retry);
    CHECK_EQ(retry, 60);
    CHECK(sessions.login(true, 230, retry).empty());
    CHECK(retry > 0);
    CHECK(!sessions.login(true, 261, retry).empty());
    sessions.logout(token);
    CHECK(!sessions.valid(token, 300));
}

void testKeyFilter() {
    using Out = std::vector<keys::Steady>;
    const auto text = [](const Out& out) {
        std::string s;
        for (const auto& e : out) s += std::to_string(e.code) + (e.pressed ? "+ " : "- ");
        return s;
    };
    keys::Filter f;
    f.configure(50, 350);
    Out out;
    // Pressing WC passes through WC cancel's range first: only WC counts.
    f.raw(103, true, 0, out); f.raw(103, false, 4, out); f.raw(1, true, 4, out);
    f.tick(40, out);
    CHECK_EQ(text(out), std::string());
    f.tick(60, out);
    CHECK_EQ(text(out), std::string("1+ "));
    // The code changes in the middle of the press, and a short code comes
    // after the key is let go (both seen on the test bench): ignored.
    f.raw(1, false, 1000, out); f.raw(352, true, 1000, out); f.raw(352, false, 2000, out);
    f.raw(1, true, 2030, out); f.raw(1, false, 2050, out);
    f.tick(2390, out);
    CHECK_EQ(text(out), std::string("1+ "));
    f.tick(2400, out);
    CHECK_EQ(text(out), std::string("1+ 1- "));
    CHECK(!f.busy());
    // One press of Call that comes as three: one press.
    out.clear();
    f.raw(115, true, 5000, out); f.tick(5060, out);
    f.raw(115, false, 5200, out); f.raw(115, true, 5260, out);
    f.raw(115, false, 5400, out); f.raw(115, true, 5420, out);
    f.raw(115, false, 5600, out); f.raw(115, true, 5900, out); f.raw(115, false, 6000, out);
    f.tick(6300, out); f.tick(6360, out);
    CHECK_EQ(text(out), std::string("115+ 115- "));
    // A 70 ms tap counts even with no tick in between; a 20 ms blip does not.
    out.clear();
    f.raw(114, true, 9000, out); f.raw(114, false, 9070, out); f.tick(9500, out);
    CHECK_EQ(text(out), std::string("114+ 114- "));
    out.clear();
    f.raw(114, true, 10000, out); f.raw(114, false, 10020, out); f.tick(10500, out);
    CHECK_EQ(text(out), std::string());
    // Two presses 400 ms apart are two presses.
    f.raw(115, true, 11000, out); f.raw(115, false, 11100, out); f.raw(115, true, 11500, out); f.raw(115, false, 11600, out);
    f.tick(12000, out);
    CHECK_EQ(text(out), std::string("115+ 115- 115+ 115- "));
    // Done held 3 s on a weak contact, gaps up to 300 ms: one long press.
    out.clear();
    f.raw(353, true, 20000, out);
    for (int t = 20400; t < 23000; t += 400) { f.raw(353, false, t, out); f.raw(353, true, t + 300, out); }
    f.tick(23050, out);
    CHECK_EQ(text(out), std::string("353+ "));
    f.raw(353, false, 23100, out); f.tick(23500, out);
    CHECK_EQ(text(out), std::string("353+ 353- "));
    out.clear();
    f.raw(115, true, 30000, out); f.raw(115, false, 30100, out); f.raw(115, true, 30500, out); f.raw(115, false, 30600, out);
    f.tick(31000, out);
    CHECK_EQ(text(out), std::string("115+ 115- 115+ 115- "));
    // Off (0, 0): events pass through at once.
    out.clear();
    f.configure(0, 0);
    f.raw(352, true, 0, out); f.raw(352, false, 1, out);
    CHECK_EQ(text(out), std::string("352+ 352- "));
}

void testLog() {
    char folder[] = "/tmp/sippager-log-XXXXXX";
    CHECK(mkdtemp(folder) != nullptr);
    const std::string path = std::string(folder) + "/calls.json";
    const time_t now = time(nullptr);
    {
        CallLog log(path, 3);
        log.add({now - 86400 * 2, "call", "100", "answered", 12});
        log.add({now, "cpr", "300", "not answered", 0});
        log.add({now, "page", "101", "page", 30});
        log.add({now, "call", "100", "cleared", 0});
        CHECK_EQ(log.entries().size(), 3u);   // the oldest is gone
        CHECK_EQ(log.entries().front().result, std::string("cleared"));
    }
    CallLog again(path, 3);
    again.load();
    CHECK_EQ(again.entries().size(), 3u);
    CHECK_EQ(again.today(now, "page"), 1);
    CHECK_EQ(again.today(now, ""), 3);
    CHECK_EQ(again.today(now, "call", "cleared"), 1);
    // An unanswered CPR, dialled every 2 s: each result once since it was raised.
    CallLog cpr("");
    cpr.add({now - 60, "cpr", "300", "not answered", 0});      // an earlier CPR
    CHECK(cpr.addOnce({now, "cpr", "300", "not answered", 0}, now));
    CHECK(!cpr.addOnce({now + 2, "cpr", "300", "not answered", 0}, now));
    CHECK(cpr.addOnce({now + 4, "cpr", "300", "failed", 0}, now));
    CHECK(!cpr.addOnce({now + 6, "cpr", "300", "not answered", 0}, now));
    CHECK(cpr.addOnce({now + 60, "cpr", "300", "not answered", 0}, now + 50));      // raised again
    CHECK_EQ(cpr.entries().size(), 4u);
    unlink(path.c_str());
    rmdir(folder);
}

void testPatient() {
    // The menu and the details: Done and CPR Done, held 5 s (the user's choice).
    const config::Settings d = config::defaults();
    CHECK_EQ(d.menuOpenKey, 353);
    CHECK_EQ(d.detailsKey, 352);
    CHECK_EQ(d.menuHoldSeconds, 5);
    {
        config::json doc = config::toJson(d, true);
        doc["menu"]["details_key"] = 0;
        CHECK_EQ(config::fromJson(doc).detailsKey, 0);
        doc["menu"]["details_key"] = 900;
        bool refused = false;
        try { config::fromJson(doc); } catch (const std::exception&) { refused = true; }
        CHECK(refused);
    }

    // parse(): every field, unknown fields ignored, errors name the field only.
    const patient::Info p = patient::parse(
        R"({"room":"214","bed":"3","name":"Test Patient","doctor":"Dr Test","admitted":"1405/10/08",)"
        R"("allergies":"latex","fall_risk":"high","diet":"low salt","note":"test","ward_id":7})");
    CHECK_EQ(p.room, std::string("214"));
    CHECK_EQ(p.bed, std::string("3"));
    CHECK_EQ(p.name, std::string("Test Patient"));
    CHECK_EQ(p.doctor, std::string("Dr Test"));
    CHECK_EQ(p.admitted, std::string("1405/10/08"));
    CHECK_EQ(p.allergies, std::string("latex"));
    CHECK(p.fallRisk == patient::FallRisk::High);
    CHECK_EQ(p.diet, std::string("low salt"));
    CHECK(p.any() && p.details());
    CHECK(!patient::parse("{}").any());
    CHECK(patient::parse(R"({"fall_risk":"low"})").fallRisk == patient::FallRisk::Low);
    CHECK(patient::parse(R"({"fall_risk":""})").fallRisk == patient::FallRisk::None);
    CHECK(!patient::parse(R"({"name":"A","room":"1"})").details());
    // blood_sugar: a text or true; either is a risk shown on the home screen.
    CHECK(!p.bloodSugarRisk);
    const patient::Info sugarText = patient::parse(R"({"blood_sugar":"diabetic, insulin"})");
    CHECK(sugarText.bloodSugarRisk && sugarText.bloodSugar == "diabetic, insulin" && sugarText.details());
    const patient::Info sugarTrue = patient::parse(R"({"blood_sugar":true})");
    CHECK(sugarTrue.bloodSugarRisk && sugarTrue.bloodSugar.empty() && sugarTrue.any());
    CHECK(!patient::parse(R"({"blood_sugar":false})").bloodSugarRisk);
    CHECK(!patient::parse(R"({"blood_sugar":""})").bloodSugarRisk);
    const auto refuses = [](const std::string& text, const std::string& secret) {
        try { patient::parse(text); } catch (const std::invalid_argument& e) {
            return std::string(e.what()).find(secret) == std::string::npos;   // the value never shows
        }
        return false;
    };
    // Only a text that is not a JSON object is refused as a whole.
    CHECK(refuses("not json", "not json"));
    CHECK(refuses("[1,2]", "1,2"));
    // One bad field never throws the patient away (the test bench, 2026-12-31:
    // a long allergy list made the pager show "no allergies").
    const patient::Info wrongType = patient::parse(R"({"name":"A","allergies":{"x":1},"blood_sugar":[1],"fall_risk":"extreme"})");
    CHECK_EQ(wrongType.name, std::string("A"));
    CHECK(wrongType.allergies.empty() && !wrongType.allergiesNone && wrongType.problem("allergies"));
    CHECK(!wrongType.bloodSugarRisk && !wrongType.bloodSugarNone && wrongType.problem("blood_sugar"));
    CHECK(wrongType.problem("fall_risk") && wrongType.problems.size() == 3);
    CHECK_EQ(patient::parse(R"({"room":214})").room, std::string("214"));        // numbers as text
    CHECK_EQ(patient::parse("{\"name\":\"Two\\nLines\"}").name, std::string("Two Lines"));
    // Eighteen allergies (350 bytes): all kept.
    std::string eighteen;
    for (int i = 0; i < 18; ++i) eighteen += std::string(i ? "، " : "") + "حساسیت" + std::to_string(i);
    const patient::Info many = patient::parse(config::json{{"allergies", eighteen}}.dump());
    CHECK_EQ(many.allergies, eighteen);
    CHECK(!many.allergiesCut && many.cut.empty() && many.problems.empty());
    // Longer than 1000 bytes: cut on a character boundary and marked.
    std::string huge;
    while (huge.size() < 1500) huge += "پنی‌سیلین، ";
    const patient::Info cut = patient::parse(config::json{{"allergies", huge}}.dump());
    CHECK(cut.allergiesCut && cut.allergies.size() <= 1000 && cut.allergies.size() > 990);
    CHECK(config::json::parse(config::json{{"a", cut.allergies}}.dump()).is_object());   // still valid UTF-8
    CHECK(cut.cut.size() == 1 && cut.cut[0] == "allergies");
    CHECK(patient::parse(R"({"name":")" + std::string(200, 'x') + R"("})").cut.size() == 1);
    // A list of allergies; none said in so many words.
    CHECK_EQ(patient::parse(R"({"allergies":["latex","iodine"]})").allergies, std::string("latex, iodine"));
    CHECK_EQ(patient::parse(R"({"allergies":["لاتکس","ید"]})").allergies, std::string("لاتکس، ید"));
    for (const char* none : {R"({"allergies":false})", R"({"allergies":[]})", R"({"allergies":"None"})", R"({"allergies":"ندارد"})"}) {
        const patient::Info n = patient::parse(none);
        CHECK(n.allergies.empty() && n.allergiesNone && n.problems.empty());
    }
    CHECK(patient::parse(R"({"allergies":true})").problem("allergies"));       // true says nothing about what
    CHECK(patient::parse(R"({"blood_sugar":false})").bloodSugarNone);
    CHECK(patient::parse(R"({"blood_sugar":"no"})").bloodSugarNone);
    CHECK(!patient::parse(R"({"blood_sugar":"no"})").bloodSugarRisk);
    CHECK(patient::parse(R"({"fall_risk":"HIGH"})").fallRisk == patient::FallRisk::High);

    // File: read again only when it changes; missing or bad: no patient.
    char folder[] = "/tmp/sippager-patient-XXXXXX";
    CHECK(mkdtemp(folder) != nullptr);
    const std::string path = std::string(folder) + "/patient.json";
    patient::File file(path);
    CHECK(file.reload());                       // first read: missing
    CHECK(!file.info().any() && file.error().empty());
    CHECK(!file.reload());                      // unchanged
    { std::ofstream(path) << R"({"name":"One","room":"5"})"; }
    CHECK(file.reload());
    CHECK_EQ(file.info().name, std::string("One"));
    CHECK(!file.reload());
    { std::ofstream(path) << R"({"name":"Two, longer"})"; }
    CHECK(file.reload());
    CHECK_EQ(file.info().name, std::string("Two, longer"));
    CHECK(file.info().room.empty());
    { std::ofstream(path) << R"({"name":"Broken")"; }
    CHECK(file.reload());
    CHECK(!file.info().any());
    CHECK(!file.error().empty());
    unlink(path.c_str());
    CHECK(file.reload());
    CHECK(!file.info().any() && file.error().empty());
    rmdir(folder);
}
}

void testMqtt() {
    // The broker: mqtt.host, or the SIP server's host.
    CHECK_EQ(mqtt::brokerHost("broker.local", "192.168.1.10"), std::string("broker.local"));
    CHECK_EQ(mqtt::brokerHost("", "192.168.1.10"), std::string("192.168.1.10"));
    CHECK_EQ(mqtt::brokerHost("", "192.168.1.10:5060"), std::string("192.168.1.10"));
    CHECK_EQ(mqtt::brokerHost("", "sip:pbx.local:5080;transport=udp"), std::string("pbx.local"));
    CHECK_EQ(mqtt::brokerHost("", "sips:312@pbx.local"), std::string("pbx.local"));
    CHECK_EQ(mqtt::brokerHost("", "[fd00::1]:5060"), std::string("fd00::1"));
    CHECK_EQ(mqtt::brokerHost("", "fd00::1"), std::string("fd00::1"));
    CHECK_EQ(mqtt::brokerHost("", ""), std::string());
    // Topics: {extension} and {serial}; empty when one is needed and unknown.
    CHECK_EQ(mqtt::topic("sippager/{extension}/patient", "312", "abc"), std::string("sippager/312/patient"));
    CHECK_EQ(mqtt::topic("ward/{serial}/{extension}", "312", "abc"), std::string("ward/abc/312"));
    CHECK_EQ(mqtt::topic("sippager/{extension}/patient", "", "abc"), std::string());
    CHECK_EQ(mqtt::topic("fixed/topic", "", ""), std::string("fixed/topic"));
    CHECK_EQ(mqtt::uri("10.0.0.5", 0, false), std::string("tcp://10.0.0.5:1883"));
    CHECK_EQ(mqtt::uri("broker", 0, true), std::string("ssl://broker:8883"));
    CHECK_EQ(mqtt::uri("fd00::1", 1884, false), std::string("tcp://[fd00::1]:1884"));
    CHECK_EQ(mqtt::uri("", 0, false), std::string());
    // Settings: on by default; the password is a secret like the SIP one.
    config::Settings s = config::defaults();
    CHECK(s.mqttEnabled);
    CHECK_EQ(s.mqttTopic, std::string("sippager/{extension}/patient"));
    s.mqttPassword = "hidden";
    const config::json shown = config::toJson(s, false);
    CHECK(shown["mqtt"]["password"].get<std::string>().empty());
    CHECK(shown["mqtt"]["has_password"].get<bool>());
    CHECK_EQ(config::fromJson(config::toJson(s, true)).mqttPassword, std::string("hidden"));
    // The web panel sends an empty password: the current one stays.
    const config::Settings kept = config::merged(s, config::json{{"mqtt", {{"password", ""}, {"has_password", true}, {"host", "b.local"}}}});
    CHECK_EQ(kept.mqttPassword, std::string("hidden"));
    CHECK_EQ(kept.mqttHost, std::string("b.local"));
    config::json wildcard = config::toJson(s, true);
    wildcard["mqtt"]["topic"] = "sippager/+/patient";
    bool refused = false;
    try { config::fromJson(wildcard); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
}

void testDoorLamp() {
    using config::LampColor;
    using config::LampPattern;
    const config::Settings s = config::defaults();
    // The defaults: the IO board's J6 T1 green (PB2), T2 yellow (PB5), T3 red (PB3).
    CHECK(s.lampEnabled);
    CHECK_EQ(s.lampGreenLine, 34); CHECK_EQ(s.lampYellowLine, 37); CHECK_EQ(s.lampRedLine, 35);
    CHECK(!s.lampActiveLow);
    CHECK_EQ(config::lampLookText(s.lampLooks[static_cast<int>(Alert::Cpr)]), std::string("red:fast"));
    CHECK_EQ(config::lampLookText(s.lampLooks[static_cast<int>(Alert::Wc)]), std::string("yellow:slow"));
    CHECK_EQ(config::lampLookText(s.lampLooks[static_cast<int>(Alert::Call)]), std::string("red:steady"));

    const auto lightsFor = [&](std::initializer_list<Alert> alerts, long quarter, const config::Settings& settings) {
        bool on[config::kAlertCount] = {};
        for (Alert a : alerts) on[static_cast<int>(a)] = true;
        return door_lamp::lights(door_lamp::plan(on, settings.lampLooks), quarter);
    };
    // Nothing on: dark.
    door_lamp::Lights l = lightsFor({}, 0, s);
    CHECK(!l.green && !l.yellow && !l.red);
    // A bed call: red, steady.
    for (long q : {0L, 1L, 5L}) { l = lightsFor({Alert::Call}, q, s); CHECK(l.red && !l.yellow && !l.green); }
    // CPR: red, fast (a quarter second on, a quarter off), lit at once.
    CHECK(lightsFor({Alert::Cpr}, 0, s).red);
    CHECK(!lightsFor({Alert::Cpr}, 1, s).red);
    CHECK(lightsFor({Alert::Cpr}, 2, s).red);
    // CPR wins red over a bed call.
    CHECK(!lightsFor({Alert::Cpr, Alert::Call}, 1, s).red);
    // WC: yellow, slow (1 s on, 1 s off).
    CHECK(lightsFor({Alert::Wc}, 0, s).yellow);
    CHECK(lightsFor({Alert::Wc}, 3, s).yellow);
    CHECK(!lightsFor({Alert::Wc}, 4, s).yellow);
    CHECK(lightsFor({Alert::Wc}, 8, s).yellow);
    // WC and a bed call: both shown.
    l = lightsFor({Alert::Wc, Alert::Call}, 4, s);
    CHECK(l.red && !l.yellow);
    // The plan changes when a call is raised (the app restarts the pattern then).
    bool on1[config::kAlertCount] = {}, on2[config::kAlertCount] = {};
    on1[static_cast<int>(Alert::Call)] = true;
    on2[static_cast<int>(Alert::Call)] = true; on2[static_cast<int>(Alert::Pillow)] = true;
    CHECK(door_lamp::plan(on1, s.lampLooks) == door_lamp::plan(on2, s.lampLooks));     // same look: no restart
    on2[static_cast<int>(Alert::Cpr)] = true;
    CHECK(door_lamp::plan(on1, s.lampLooks) != door_lamp::plan(on2, s.lampLooks));

    // Settings: looks and lines from the file, and their errors.
    config::Settings t = config::fromJson(config::json::parse(
        R"({"lamp": {"call": "green", "wc": "none", "cpr": "yellow:slow", "red_line": -1, "active_low": true}})"));
    CHECK_EQ(config::lampLookText(t.lampLooks[static_cast<int>(Alert::Call)]), std::string("green:steady"));
    CHECK_EQ(config::lampLookText(t.lampLooks[static_cast<int>(Alert::Wc)]), std::string("none"));
    CHECK_EQ(t.lampRedLine, -1);
    CHECK(t.lampActiveLow);
    CHECK(!lightsFor({Alert::Wc}, 0, t).yellow);
    CHECK(lightsFor({Alert::Call}, 0, t).green);
    const auto refused = [](const char* text) {
        try { config::fromJson(config::json::parse(text)); return false; }
        catch (const std::invalid_argument&) { return true; }
    };
    CHECK(refused(R"({"lamp": {"cpr": "blue:fast"}})"));
    CHECK(refused(R"({"lamp": {"cpr": "red:blink"}})"));
    CHECK(refused(R"({"lamp": {"green_line": 35}})"));                 // red's line
    CHECK(!refused(R"({"lamp": {"green_line": -1, "yellow_line": -1}})"));
    // Round trip through the file.
    const config::Settings back = config::fromJson(config::toJson(t, true));
    CHECK_EQ(config::lampLookText(back.lampLooks[static_cast<int>(Alert::Cpr)]), std::string("yellow:slow"));
    CHECK_EQ(back.lampRedLine, -1);
}

void testBacklight() {
    config::Settings s = config::defaults();
    CHECK(s.nightEnabled);
    CHECK_EQ(s.nightStart, std::string("22:00")); CHECK_EQ(s.nightEnd, std::string("06:00"));
    CHECK_EQ(config::clockMinutes("22:00"), 22 * 60);
    CHECK_EQ(config::clockMinutes("06:05"), 6 * 60 + 5);
    CHECK_EQ(config::clockMinutes("24:00"), -1);
    CHECK_EQ(config::clockMinutes("6:00"), -1);
    // The span passes midnight.
    CHECK(backlight::inSpan(22 * 60, 22 * 60, 6 * 60));
    CHECK(backlight::inSpan(3 * 60, 22 * 60, 6 * 60));
    CHECK(!backlight::inSpan(6 * 60, 22 * 60, 6 * 60));
    CHECK(!backlight::inSpan(21 * 60 + 59, 22 * 60, 6 * 60));
    CHECK(backlight::inSpan(13 * 60, 13 * 60, 14 * 60));
    CHECK(!backlight::inSpan(13 * 60, 13 * 60, 13 * 60));

    const time_t now = 1'000'000;
    backlight::Clock day{true, 10 * 60}, night{true, 23 * 60}, unset{false, 23 * 60};
    // Day: bright, dim after 120 s with nothing going on.
    CHECK_EQ(backlight::level(s, day, now, now - 10, 0), s.brightness);
    CHECK_EQ(backlight::level(s, day, now, now - 200, 0), s.dimBrightness);
    // Night: low, even with a call or a page going on (lastActivity now)...
    CHECK_EQ(backlight::level(s, night, now, now, 0), s.nightBrightness);
    CHECK_EQ(backlight::level(s, night, now, now, now - 31), s.nightBrightness);
    // ...bright for 30 s after a key.
    CHECK_EQ(backlight::level(s, night, now, now, now), s.brightness);
    CHECK_EQ(backlight::level(s, night, now, now, now - 29), s.brightness);
    // The clock is not set yet: day.
    CHECK_EQ(backlight::level(s, unset, now, now, 0), s.brightness);
    // Night switched off.
    s.nightEnabled = false;
    CHECK_EQ(backlight::level(s, night, now, now, 0), s.brightness);
    // Settings from the file.
    const config::Settings t = config::fromJson(config::json::parse(
        R"({"display": {"night_start": "23:30", "night_end": "05:00", "night_brightness": 0, "night_wake_seconds": 60}})"));
    CHECK_EQ(t.nightStart, std::string("23:30"));
    CHECK_EQ(t.nightBrightness, 0);
    CHECK_EQ(t.nightWakeSeconds, 60);
    const auto refused = [](const char* text) {
        try { config::fromJson(config::json::parse(text)); return false; }
        catch (const std::invalid_argument&) { return true; }
    };
    CHECK(refused(R"({"display": {"night_start": "10 pm"}})"));
    CHECK(refused(R"({"display": {"night_wake_seconds": 1}})"));
    const config::Settings back = config::fromJson(config::toJson(t, true));
    CHECK_EQ(back.nightEnd, std::string("05:00"));
    CHECK_EQ(back.nightWakeSeconds, 60);
}

int main() {
    testJalali();
    testMqtt();
    testPatient();
    testSettings();
    testNurseCall();
    testCprDuringACall();
    testMenu();
    testSip();
    testAuth();
    testLog();
    testKeyFilter();
    testDoorLamp();
    testBacklight();
    std::cout << checks - failures << "/" << checks << " checks passed" << std::endl;
    return failures ? 1 : 0;
}

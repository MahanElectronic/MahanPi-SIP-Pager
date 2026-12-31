#include "screen_model.hpp"
#include "texts.hpp"
#include <algorithm>

namespace screen {
namespace {
using config::Alert;
using T = config::KeyAction::Type;
const char* tr(const char* english) { return texts::tr(english); }

// The menu key of `type` shown on the screen: the pager's own four keys
// first (Call, CPR, Done, CPR Done), then the other named keys, then 130-136.
int menuKey(const config::Settings& s, T type) {
    const auto rank = [](int code) {
        if (code == 115 || code == 114 || code == 353 || code == 352) return 0;
        return code >= 130 && code <= 136 ? 2 : 1;
    };
    int best = -1;
    for (const auto& [code, keyType] : s.menuKeys)
        if (keyType == type && (best < 0 || rank(code) < rank(best))) best = code;
    return best;
}
// The key shown for ending `alert`: of the keys that end it, the one that
// ends the most calls (the staff's reset key, which every board has).
int clearKey(const config::Settings& s, Alert alert) {
    int best = -1;
    size_t most = 0;
    for (const auto& [code, action] : s.keys)
        if (action.type == T::Clear && std::find(action.clears.begin(), action.clears.end(), alert) != action.clears.end() &&
            action.clears.size() > most) {
            best = code;
            most = action.clears.size();
        }
    return best;
}
enum class Keys { Normal, Main, Edit, Info, Confirm, Details };

std::string clearWord(const std::vector<Alert>& clears) {
    const auto has = [&](Alert a) { return std::find(clears.begin(), clears.end(), a) != clears.end(); };
    if (has(Alert::Call) && has(Alert::Wc) && has(Alert::Cpr)) return tr("Cancel all");
    if (has(Alert::Call) || has(Alert::Pillow)) return tr("Cancel call");
    if (has(Alert::Cpr)) return tr("CPR done");
    if (has(Alert::Wc)) return tr("Cancel WC");
    return tr("Cancel");
}

// What each key under the screen does now, left to right.
void softKeys(ui::Model& m, const State& st, Keys page, const char* okWord = "OK") {
    const config::Settings& s = st.settings;
    const bool alertOn = page == Keys::Normal && st.board && st.board->any() && !(st.menu && st.menu->isOpen());
    for (int code : s.softKeys) {
        ui::Model::SoftKey k;
        const auto found = s.keys.find(code);
        const config::KeyAction action = found == s.keys.end() ? config::KeyAction() : found->second;
        const bool menuType = action.type == T::MenuDown || action.type == T::MenuUp || action.type == T::MenuOk ||
                              action.type == T::MenuBack;
        if (page == Keys::Details) {
            // The call keys call at once; any other key closes the page.
            if (action.type == T::Raise) { k.label = alertName(action.alert); k.alert = static_cast<int>(action.alert); }
            else k.label = tr("Close");
        } else if (page != Keys::Normal) {
            const auto entry = s.menuKeys.find(code);
            const T type = entry != s.menuKeys.end() ? entry->second : menuType ? action.type : T::None;
            switch (type) {
            case T::MenuDown:
                if (page != Keys::Confirm) k.label = page == Keys::Edit ? texts::digits("+10") : tr("Next");
                break;
            case T::MenuUp:
                if (page != Keys::Confirm) k.label = page == Keys::Edit ? texts::digits("−10") : tr("Previous");
                break;
            case T::MenuOk: k.label = tr(okWord); k.strong = true; break;
            case T::MenuBack: k.label = tr("Back"); break;
            default:
                // A call key that is no menu key still calls (CPR always does).
                if (action.type == T::Raise) { k.label = alertName(action.alert); k.alert = static_cast<int>(action.alert); }
                break;
            }
        } else {
            switch (action.type) {
            case T::Raise: k.label = alertName(action.alert); k.alert = static_cast<int>(action.alert); break;
            case T::Clear:
                k.label = clearWord(action.clears);
                if (alertOn) {
                    const Alert top = st.board->top();
                    if (std::find(action.clears.begin(), action.clears.end(), top) != action.clears.end()) {
                        k.strong = true;
                        k.alert = static_cast<int>(top);
                    }
                }
                break;
            case T::VolumeUp: k.label = tr("Volume +"); break;
            case T::VolumeDown: k.label = tr("Volume −"); break;
            default:
                if (menuType) k.label = tr("Menu");
                break;
            }
            if (code == s.menuOpenKey)
                k.sub = texts::persian() ? "نگه دارید: منو" : "Hold: menu";
            else if (code == s.detailsKey && !alertOn)   // no details over a call
                k.sub = texts::persian() ? "نگه دارید: جزئیات" : "Hold: details";
        }
        m.softKeys.push_back(k);
    }
}

std::string percent(int value) { return texts::digits(std::to_string(value) + "%"); }

std::string registrationText(const State& st) {
    if (!st.settings.sipEnabled) return tr("SIP off");
    if (st.settings.server.empty() || st.settings.username.empty()) return tr("Not set up");
    switch (st.registration) {
    case sip::Registration::Ok: return tr("Registered");
    case sip::Registration::Progress: return tr("Registering");
    default: return tr("Not registered");
    }
}
ui::Tone registrationTone(const State& st) {
    if (!st.settings.sipEnabled) return ui::Tone::Dim;
    switch (st.registration) {
    case sip::Registration::Ok: return ui::Tone::Success;
    case sip::Registration::Progress: return ui::Tone::Warning;
    default: return ui::Tone::Error;
    }
}
std::string timeOf(time_t at) {
    tm local{};
    localtime_r(&at, &local);
    return texts::clock(local.tm_hour, local.tm_min);
}
std::string kindName(const std::string& kind) {
    Alert alert;
    if (config::alertFromCode(kind, alert)) return alertName(alert);
    if (kind == "page") return tr("Page");
    if (kind == "declined") return tr("Declined");
    return kind;
}
}

std::string alertName(Alert alert) {
    switch (alert) {
    case Alert::Call: return tr("Nurse call");
    case Alert::Pillow: return tr("Under pillow");
    case Alert::Wc: return tr("WC");
    default: return tr("CPR");
    }
}

std::string keyName(int code) {
    switch (code) {
    case 115: return tr("Call");
    case 114: return tr("CPR");
    case 353: return tr("Done");
    case 352: return tr("CPR Done");
    case 1: return tr("WC");
    case 28: return tr("Pillow");
    case 103: return tr("WC cancel");
    default:
        if (code >= 130 && code <= 136) return "K" + texts::number(code - 129);
        return texts::number(code);
    }
}

std::vector<ui::InfoRow> infoRows(const State& st, menu::Item item) {
    std::vector<ui::InfoRow> rows;
    const config::Settings& s = st.settings;
    switch (item) {
    case menu::Item::Network:
        rows.push_back({tr("Address"), st.network.address.empty() ? tr("No network") : st.network.address, true, "network"});
        rows.push_back({tr("Gateway"), st.network.gateway, true, "globe"});
        rows.push_back({tr("MAC"), st.network.mac, true, "ethernet"});
        if (!st.mqtt.empty()) rows.push_back({"MQTT", st.mqtt, false, "satellite"});
        rows.push_back({tr("Web panel"), st.network.address.empty() ? "-" : "http://" + st.network.address +
                        (s.webPort == 80 ? "" : ":" + std::to_string(s.webPort)), true, "globe"});
        rows.push_back({tr("First web password"), st.passwordChanged ? tr("Changed on the web panel") : st.firstPassword,
                        !st.passwordChanged, "gear"});
        break;
    case menu::Item::Sip: {
        rows.push_back({tr("State"), registrationText(st), false, "phone"});
        rows.push_back({tr("Server"), s.server.empty() ? "-" : s.server, true, "network"});
        rows.push_back({tr("Extension"), s.username.empty() ? "-" : s.username, true, "phone"});
        std::string allowed = s.allowAll ? tr("Anyone") : s.allowedNumbers.empty() ? tr("None") : std::string();
        for (size_t i = 0; i < s.allowedNumbers.size() && !s.allowAll; ++i) allowed += (i ? ", " : "") + s.allowedNumbers[i];
        rows.push_back({tr("Allowed callers"), allowed, !s.allowAll && !s.allowedNumbers.empty(), "speaker"});
        if (!st.registrationMessage.empty() && st.registration != sip::Registration::Ok)
            rows.push_back({tr("Last error"), st.registrationMessage, true, "warning"});
        for (int i = 0; i < config::kAlertCount; ++i) {
            const Alert alert = static_cast<Alert>(i);
            std::string extension = s.alerts[i].extension;
            if (extension.empty() && alert == Alert::Pillow) extension = s.alerts[0].extension;
            rows.push_back({alertName(alert), extension.empty() ? tr("Not set up") : extension, !extension.empty(), ui::alertIcon(i)});
        }
        break;
    }
    case menu::Item::Log:
        for (const auto& e : st.log) {
            if (rows.size() >= 50) break;
            std::string value = timeOf(e.at) + "  " + (e.peer.empty() ? "" : texts::digits(e.peer) + "  ") + tr(e.result.c_str());
            Alert alert;
            const char* iconName = config::alertFromCode(e.kind, alert) ? ui::alertIcon(static_cast<int>(alert))
                                 : e.kind == "page" ? "speaker" : "cancel";
            rows.push_back({kindName(e.kind), value, false, iconName});
        }
        break;
    case menu::Item::About:
        rows.push_back({tr("Device"), s.deviceName, false, "info"});
        rows.push_back({tr("Version"), st.version, true, "info"});
        rows.push_back({tr("Kernel"), st.kernel, true, "gear"});
        rows.push_back({tr("Serial"), st.serial, true, "info"});
        rows.push_back({tr("Up"), texts::duration(st.uptime), true, "clock"});
        rows.push_back({tr("First web password"), st.passwordChanged ? tr("Changed on the web panel") : st.firstPassword,
                        !st.passwordChanged, "gear"});
        break;
    default:
        break;
    }
    return rows;
}

// The patient's name, room, bed and doctor (home and the details page).
static void patientFields(ui::Model& m, const patient::Info& p) {
    m.patientLabel = tr("Patient");
    m.patientName = p.name;
    m.patientMissing = tr("No patient entered");
    m.roomLabel = tr("Room");
    m.room = texts::digits(p.room);
    m.bedLabel = tr("Bed");
    m.bed = texts::digits(p.bed);
    m.doctorLabel = tr("Doctor");
    m.doctor = p.doctor;
    // An allergy or a blood sugar risk: badges anyone sees at a glance. A
    // field the server sent but the pager could not read gets an amber badge
    // too, so that no badge never stands for "unknown".
    if (p.problem("allergies")) {
        m.allergyBadge = m.allergyShort = std::string(tr("Allergy")) + ": " + tr("Could not be read");
        m.allergyUnread = true;
    } else if (!p.allergies.empty()) {
        m.allergyShort = tr("Allergy");
        m.allergyBadge = m.allergyShort + ": " + p.allergies;
    }
    if (p.problem("blood_sugar")) {
        m.sugarBadge = m.sugarShort = std::string(tr("Sugar")) + ": " + tr("Could not be read");
        m.sugarUnread = true;
    } else if (p.bloodSugarRisk) {
        m.sugarShort = tr("Sugar risk");
        m.sugarBadge = p.bloodSugar.empty() ? m.sugarShort : m.sugarShort + ": " + texts::digits(p.bloodSugar);
    }
}

// What is wrong with the patient shown, if anything.
static std::string patientWarning(const State& st) {
    if (st.patientRefused) return st.patient.any() ? tr("Update refused: old patient information") : tr("Patient information refused");
    if (st.patientError) return tr("Patient information refused");
    if (!st.patient.problems.empty()) return tr("Patient information partly unreadable");
    return {};
}

ui::Model build(const State& st) {
    ui::Model m;
    const config::Settings& s = st.settings;
    m.rtl = texts::persian();
    m.title = s.deviceName;
    m.status = registrationText(st);
    m.statusTone = registrationTone(st);
    m.notice = st.notice.empty() ? std::string() : std::string(tr("Settings file:")) + " " + st.notice;

    const int down = menuKey(s, T::MenuDown), ok = menuKey(s, T::MenuOk), back = menuKey(s, T::MenuBack);
    const auto menuHints = [&](const char* okDoes) {
        m.keys.clear();
        if (down >= 0) m.keys.push_back({keyName(down), tr("Next")});
        if (ok >= 0) m.keys.push_back({keyName(ok), tr(okDoes)});
        if (back >= 0) m.keys.push_back({keyName(back), tr("Back")});
    };

    // A short message (saved, restarting) over everything.
    if (!st.message.empty()) {
        m.screen = ui::Model::Screen::Message;
        m.dialogIcon = st.messageError ? "warning" : "check";
        m.dialogTone = st.messageError ? ui::Tone::Error : ui::Tone::Success;
        m.dialogTitle = st.message;
        m.dialogBody = st.messageBody;
        softKeys(m, st, Keys::Normal);
        return m;
    }

    // The menu, when open (a call raised closes it first: app.cpp).
    if (st.menu && st.menu->isOpen()) {
        const menu::Menu& menu = *st.menu;
        const auto label = [](menu::Item item) -> std::string {
            switch (item) {
            case menu::Item::Speaker: return tr("Speaker volume");
            case menu::Item::Mic: return tr("Microphone");
            case menu::Item::Brightness: return tr("Brightness");
            case menu::Item::Theme: return tr("Theme");
            case menu::Item::Language: return tr("Language");
            case menu::Item::Network: return tr("Network");
            case menu::Item::Sip: return tr("SIP status");
            case menu::Item::Log: return tr("Call log");
            case menu::Item::About: return tr("About");
            case menu::Item::Restart: return tr("Restart");
            case menu::Item::ShutDown: return tr("Shut down");
            default: return tr("Exit");
            }
        };
        const auto iconOf = [](menu::Item item) -> const char* {
            switch (item) {
            case menu::Item::Speaker: return "speaker";
            case menu::Item::Mic: return "mic";
            case menu::Item::Brightness: return "sun";
            case menu::Item::Theme: return "palette";
            case menu::Item::Language: return "globe";
            case menu::Item::Network: return "network";
            case menu::Item::Sip: return "phone";
            case menu::Item::Log: return "log";
            case menu::Item::About: return "info";
            case menu::Item::Restart: return "refresh";
            case menu::Item::ShutDown: return "power";
            default: return "exit";
            }
        };
        const menu::Item item = menu.item();
        switch (menu.page()) {
        case menu::Page::Main: {
            m.screen = ui::Model::Screen::Menu;
            m.title = tr("Menu");
            const config::Settings& shown = menu.settings();
            for (menu::Item each : menu::Menu::items()) {
                std::string value;
                if (menu::Menu::isNumber(each)) value = percent(menu.value(each));
                else if (each == menu::Item::Theme) value = shown.theme == "classic" ? tr("Classic") : tr("Modern");
                else if (each == menu::Item::Language) value = shown.language == "fa" ? "فارسی" : "English";
                m.rows.push_back({iconOf(each), label(each), value});
            }
            m.selected = menu.row();
            menuHints(menu::Menu::isNumber(item) || menu::Menu::isInfo(item) ? "OK" : "Change");
            softKeys(m, st, Keys::Main, menu::Menu::isNumber(item) || menu::Menu::isInfo(item) ? "OK" : "Change");
            break;
        }
        case menu::Page::Edit:
            m.screen = ui::Model::Screen::Edit;
            m.title = label(item);
            m.editIcon = iconOf(item);
            m.editLabel = label(item);
            m.editValue = menu.editValue();
            m.editText = percent(menu.editValue());
            m.keys.clear();
            if (down >= 0) m.keys.push_back({keyName(down), texts::digits("+10")});
            if (ok >= 0) m.keys.push_back({keyName(ok), tr("Save")});
            if (back >= 0) m.keys.push_back({keyName(back), tr("Back")});
            softKeys(m, st, Keys::Edit, "Save");
            break;
        case menu::Page::Info:
            m.screen = ui::Model::Screen::Info;
            m.title = label(item);
            m.info = infoRows(st, item);
            m.scroll = std::min(menu.scroll(), m.info.empty() ? 0 : m.info.size() - 1);
            m.empty = tr("No calls yet");
            menuHints("Back");
            m.keys.pop_back();
            softKeys(m, st, Keys::Info, "Back");
            break;
        case menu::Page::Confirm:
            m.screen = ui::Model::Screen::Confirm;
            m.title = label(item);
            m.dialogIcon = item == menu::Item::Restart ? "refresh" : "power";
            m.dialogTone = ui::Tone::Warning;
            m.dialogTitle = label(item);
            m.dialogBody = item == menu::Item::Restart ? tr("Restart the pager?") : tr("Shut the pager down?");
            m.keys.clear();
            if (ok >= 0) m.keys.push_back({keyName(ok), tr("OK")});
            if (back >= 0) m.keys.push_back({keyName(back), tr("Back")});
            softKeys(m, st, Keys::Confirm);
            break;
        }
        return m;
    }

    // A nurse call that is on.
    if (st.board && st.board->any()) {
        const nurse_call::Board& board = *st.board;
        const Alert top = board.top();
        m.screen = ui::Model::Screen::Alert;
        m.alert = static_cast<int>(top);
        m.alertTitle = alertName(top);
        m.flash = top == Alert::Cpr && st.flash;
        const bool registered = st.registration == sip::Registration::Ok;
        const std::string extension = board.extension(top);
        switch (board.phase(st.now, registered, st.pageActive)) {
        case nurse_call::Phase::Dialing: m.phase = tr("Calling"); break;
        case nurse_call::Phase::Ringing: m.phase = tr("Ringing"); break;
        case nurse_call::Phase::Talking:
            m.phase = std::string(tr("Talking")) + "  " + texts::duration(st.now - board.talkingSince());
            break;
        case nurse_call::Phase::Answered: m.phase = tr("Answered: the nurse is coming"); break;
        case nurse_call::Phase::WaitingRedial:
            m.phase = std::string(tr("Calling again in")) + " " + texts::number(std::max<long long>(0, board.redialAt() - st.now)) +
                      " " + tr("seconds");
            break;
        case nurse_call::Phase::NoExtension: m.phase = tr("No extension is set for this call"); break;
        case nurse_call::Phase::NotRegistered: m.phase = tr("Waiting for the SIP server"); break;
        case nurse_call::Phase::LineBusy: m.phase = tr("The line has a page"); break;
        default: break;
        }
        m.detail = extension.empty() ? std::string() : std::string(tr("Extension")) + " " + texts::digits(extension);
        m.elapsed = texts::duration(st.now - board.since(top));
        for (Alert other : board.active()) {
            if (other == top) continue;
            m.others.push_back(static_cast<int>(other));
            m.otherNames.push_back(alertName(other));
        }
        const int cancel = clearKey(s, top);
        if (cancel >= 0) m.keys.push_back({keyName(cancel), tr("Cancel")});
        softKeys(m, st, Keys::Normal);
        return m;
    }

    // A page on the speaker.
    if (st.pageActive) {
        m.screen = ui::Model::Screen::Page;
        m.pageTitle = tr("Page");
        m.pageFrom = st.pagePeer.empty() ? std::string() : std::string(tr("From")) + " " + texts::digits(st.pagePeer);
        m.pageTime = texts::duration(st.now - st.pageSince);
        m.pageNote = tr("Speaker on");
        softKeys(m, st, Keys::Normal);
        return m;
    }

    // The patient's details (held CPR Done; never over a call or a page).
    if (st.details) {
        m.screen = ui::Model::Screen::Patient;
        m.title = tr("Patient details");
        patientFields(m, st.patient);
        m.patientWarning = patientWarning(st);
        if (!m.patientWarning.empty()) m.title = m.patientWarning;
        const patient::Info& p = st.patient;
        m.admittedLabel = tr("Admitted");
        m.admitted = texts::digits(p.admitted);
        // Allergies and blood sugar: the risk; "No risk reported" only when the
        // server sent a patient without one; "—" with no patient; "Could not
        // be read" when the field was there but unreadable.
        const bool entered = p.any();
        m.allergiesLabel = tr("Allergies");
        m.allergiesMore = tr("Continued: see the patient's record");
        if (!entered) m.allergies = "—";
        else if (p.problem("allergies")) { m.allergies = tr("Could not be read"); m.allergiesTone = 2; }
        else if (!p.allergies.empty()) { m.allergies = p.allergies; m.allergiesTone = 1; m.allergiesCut = p.allergiesCut; }
        else m.allergies = tr("No risk reported");
        m.sugarLabel = tr("Sugar");
        if (!entered) m.sugar = "—";
        else if (p.problem("blood_sugar")) { m.sugar = tr("Could not be read"); m.sugarTone = 2; }
        else if (p.bloodSugarRisk) { m.sugar = p.bloodSugar.empty() ? tr("At risk") : texts::digits(p.bloodSugar); m.sugarTone = 1; }
        else m.sugar = tr("No risk reported");
        m.fallLabel = tr("Fall risk");
        switch (p.fallRisk) {
        case patient::FallRisk::High: m.fall = tr("High"); m.fallLevel = 3; break;
        case patient::FallRisk::Medium: m.fall = tr("Medium"); m.fallLevel = 2; break;
        case patient::FallRisk::Low: m.fall = tr("Low"); m.fallLevel = 1; break;
        default: break;
        }
        m.dietLabel = tr("Diet");
        m.diet = p.diet;
        m.noteLabel = tr("Note");
        m.note = p.note;
        softKeys(m, st, Keys::Details);
        return m;
    }

    // Home.
    m.screen = ui::Model::Screen::Home;
    tm local{};
    localtime_r(&st.now, &local);
    m.clock = texts::clock(local.tm_hour, local.tm_min);
    m.jalali = texts::jalaliDate(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_wday);
    m.gregorian = texts::gregorianDate(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    // The patient instead of the extension and address (they are in the
    // menu: Network, SIP status), as the user asked on 2026-12-31.
    m.patientLabel = tr("Patient");
    patientFields(m, st.patient);
    // A nurse call device must not stop working unseen: SIP or the network
    // down is a red line on the clock card (the header's badge stays too).
    const bool configured = !s.server.empty() && !s.username.empty();
    if (st.network.address.empty()) m.warning = tr("No network: nurse calls cannot go out");
    else if (!s.sipEnabled) m.warning = tr("SIP is off: nurse calls cannot go out");
    else if (!configured) m.warning = tr("SIP is not set up: nurse calls cannot go out");
    else if (st.registration == sip::Registration::Failed || st.registration == sip::Registration::Off)
        m.warning = tr("SIP not registered: nurse calls cannot go out");
    else if (!patientWarning(st).empty()) m.warning = patientWarning(st);
    else if (!st.notice.empty()) m.warning = std::string(tr("Settings file")) + ": " + st.notice;
    // The server cannot update the patient: what is shown may be old.
    if (st.patientStale && st.patient.any()) m.staleNote = tr("Patient information is not being updated");
    const int open = s.menuOpenKey;
    m.hint = texts::persian() ? "برای منو، «" + keyName(open) + "» را " + texts::number(s.menuHoldSeconds) + " ثانیه نگه دارید"
                              : "Hold " + keyName(open) + " " + std::to_string(s.menuHoldSeconds) + " s for the menu";
    softKeys(m, st, Keys::Normal);
    return m;
}
}

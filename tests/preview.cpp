// Every screen of the pager as PNG pictures, drawn on a PC by the same code
// as the board (screen_model.cpp, ui/views.cpp):
//   make preview      -> build/preview/<theme>-<language>-<screen>.png
#include "screen_model.hpp"
#include "texts.hpp"
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <iostream>

namespace {
ui::Fonts gFonts;

void save(const screen::State& state, const std::string& folder, const std::string& name) {
    QImage image(static_cast<int>(ui::kWidth), static_cast<int>(ui::kHeight), QImage::Format_RGB32);
    QPainter painter(&image);
    ui::paint(painter, screen::build(state), gFonts);
    painter.end();
    const std::string path = folder + "/" + name + ".png";
    if (!image.save(QString::fromStdString(path))) std::cerr << "cannot write " << path << std::endl;
}

screen::State sample(time_t now) {
    screen::State st;
    st.settings = config::defaults();
    st.settings.deviceName = "Ward 3 · Bed 12";
    st.settings.server = "192.168.1.10";
    st.settings.username = "312";
    st.settings.allowedNumbers = {"100", "101"};
    st.settings.alerts[0].extension = "100";
    st.settings.alerts[2].extension = "120";
    st.settings.alerts[3].extension = "199";
    st.mqtt = texts::tr("Connected");
    st.patient.room = "214";
    st.patient.bed = "3";
    st.now = now;
    st.registration = sip::Registration::Ok;
    st.network.interface = "eth0";
    st.network.address = "192.168.1.52";
    st.network.gateway = "192.168.1.1";
    st.network.mac = "02:c1:3a:55:10:9e";
    st.callsToday = 4;
    st.pagesToday = 2;
    st.uptime = 3 * 86400 + 4 * 3600 + 12 * 60;
    st.serial = "02c00081a4b3c2d1";
    st.firstPassword = "A4B3C2D1";
    st.kernel = "6.12.121-MahanPi";
    st.version = "2.0.0";
    st.hostname = "SIPPager";
    st.log = {
        {now - 300, "cpr", "199", "answered", 95},
        {now - 1800, "page", "101", "page", 42},
        {now - 4000, "call", "100", "not answered", 0},
        {now - 5000, "wc", "120", "cleared", 0},
        {now - 7000, "declined", "555", "declined", 0},
        {now - 9000, "pillow", "100", "answered", 30},
    };
    return st;
}
}

int main(int argc, char** argv) {
    QGuiApplication application(argc, argv);
    const std::string fonts = argc > 1 ? argv[1] : "assets/fonts";
    const std::string folder = argc > 2 ? argv[2] : "build/preview";
    for (const char* name : {"Vazir-Regular.ttf", "Vazir-Bold.ttf"})
        if (QFontDatabase::addApplicationFont(QString::fromStdString(fonts + "/" + name)) < 0)
            std::cerr << "cannot load " << fonts << "/" << name << std::endl;
    gFonts.regular = QFont("Vazir");
    gFonts.bold = QFont("Vazir");
    gFonts.bold.setBold(true);

    // Thursday 31 December 2026, 14:35 local time.
    tm when{};
    when.tm_year = 126; when.tm_mon = 11; when.tm_mday = 31; when.tm_hour = 14; when.tm_min = 35;
    when.tm_isdst = -1;
    const time_t now = mktime(&when);

    for (const char* theme : {"classic", "modern"}) {
        for (const char* language : {"fa", "en"}) {
            ui::setStyle(std::string(theme) == "modern" ? ui::Style::Modern : ui::Style::Classic);
            texts::setLanguage(language);
            const std::string prefix = std::string(theme) + "-" + language + "-";

            screen::State st = sample(now);
            st.settings.theme = theme;
            st.settings.language = language;
            {
                // A made-up patient (patient.json).
                screen::State patient = st;
                const bool fa = std::string(language) == "fa";
                patient.patient.name = fa ? "زهرا محمدی" : "Zahra Mohammadi";
                patient.patient.doctor = fa ? "دکتر رضا کریمی" : "Dr Reza Karimi";
                save(patient, folder, prefix + "home");
                screen::State risk = patient;
                risk.patient.allergies = fa ? "پنی‌سیلین، لاتکس" : "Penicillin, latex";
                save(risk, folder, prefix + "home-allergy");
                risk.patient.bloodSugar = fa ? "دیابتی، انسولین" : "Diabetic, insulin";
                risk.patient.bloodSugarRisk = true;
                save(risk, folder, prefix + "home-allergy-sugar");
                risk.patient.allergies.clear();
                save(risk, folder, prefix + "home-sugar");
                risk.patientStale = true;
                save(risk, folder, prefix + "home-stale");
                // Long texts: the allergies wrap and are never cut.
                screen::State longer = patient;
                longer.patient.allergies = fa ? "پنی‌سیلین، سفالوسپورین‌ها، لاتکس، ید و مواد حاجب، آسپرین و داروهای ضد التهاب غیر استروئیدی، بادام‌زمینی"
                                              : "Penicillin, cephalosporins, latex, iodine contrast, aspirin and other NSAIDs, peanuts, shellfish";
                longer.patient.note = fa ? "هر چهار ساعت قند خون گرفته شود؛ پیش از هر دارو با پزشک کشیک هماهنگ شود؛ همراه بیمار ناشنواست"
                                         : "Check blood sugar every four hours; ask the doctor on duty before any drug; the companion is deaf";
                longer.patient.diet = fa ? "کم‌نمک" : "Low salt";
                save(longer, folder, prefix + "home-long");
                longer.details = true;
                save(longer, folder, prefix + "details-long");
                // Eighteen allergies, and more than the pager keeps.
                screen::State many = longer;
                many.patient.allergies.clear();
                for (int i = 1; i <= 18; ++i)
                    many.patient.allergies += std::string(i > 1 ? (fa ? "، " : ", ") : "") + (fa ? "دارو " : "Drug ") + std::to_string(i);
                save(many, folder, prefix + "details-18");
                for (int i = 19; i <= 40; ++i)
                    many.patient.allergies += std::string(fa ? "، " : ", ") + (fa ? "داروی آزمایشی " : "Test drug ") + std::to_string(i);
                save(many, folder, prefix + "details-40");
                many.patient.allergies = fa ? "پنی‌سیلین، لاتکس" : "Penicillin, latex";
                many.patient.allergiesCut = true;
                save(many, folder, prefix + "details-cut");
                // Nothing reported; a field unreadable; the server's update refused.
                screen::State plain = longer;
                plain.patient.allergies.clear();
                plain.patient.bloodSugar.clear();
                plain.patient.bloodSugarRisk = false;
                save(plain, folder, prefix + "details-none");
                plain.patient.problems = {"allergies"};
                save(plain, folder, prefix + "details-unread");
                plain.details = false;
                save(plain, folder, prefix + "home-unread");
                plain.patient.problems = {"allergies", "blood_sugar"};
                save(plain, folder, prefix + "home-unread-both");
                plain.patient.problems = {"allergies"};
                plain.patient.bloodSugar = fa ? "دیابتی" : "Diabetic";
                plain.patient.bloodSugarRisk = true;
                save(plain, folder, prefix + "home-unread-sugar");
                plain.patient.bloodSugar.clear();
                plain.patient.bloodSugarRisk = false;
                plain.patient.problems = {"blood_sugar"};
                plain.patient.allergies = fa ? "پنی‌سیلین" : "Penicillin";
                save(plain, folder, prefix + "home-sugar-unread");
                plain.patient.allergies.clear();
                plain.patient.problems.clear();
                plain.patientRefused = true;
                save(plain, folder, prefix + "home-refused");
                plain.details = true;
                save(plain, folder, prefix + "details-refused");
                patient.details = true;
                save(patient, folder, prefix + "details-empty");
                patient.patient.admitted = "1405/10/08";
                patient.patient.allergies = fa ? "پنی‌سیلین، لاتکس" : "Penicillin, latex";
                patient.patient.fallRisk = patient::FallRisk::High;
                patient.patient.bloodSugar = fa ? "دیابتی، انسولین" : "Diabetic, insulin";
                patient.patient.bloodSugarRisk = true;
                patient.patient.diet = fa ? "کم‌نمک، دیابتی" : "Low salt, diabetic";
                patient.patient.note = fa ? "بیمار ساختگی، فقط برای آزمایش" : "A made-up patient, for testing only";
                save(patient, folder, prefix + "details");
                patient.patient.fallRisk = patient::FallRisk::Medium;
                patient.patient.allergies.clear();
                patient.patient.bloodSugar.clear();
                patient.patient.bloodSugarRisk = false;
                save(patient, folder, prefix + "details-medium");
            }
            save(st, folder, prefix + "home-empty");

            // Alerts: CPR (flashing and not), WC with others on, a call waiting to redial.
            nurse_call::Board board;
            board.configure(st.settings);
            board.raise(config::Alert::Call, now - 95);
            board.next(now - 95, true, false);
            board.ringing();
            screen::State alert = st;
            alert.board = &board;
            save(alert, folder, prefix + "alert-call-ringing");
            board.ended(now - 12);
            save(alert, folder, prefix + "alert-call-redial");
            board.raise(config::Alert::Wc, now - 40);
            board.next(now - 40, true, false);
            board.connected(now - 20);
            save(alert, folder, prefix + "alert-wc-talking");
            board.raise(config::Alert::Cpr, now - 12);
            alert.flash = true;
            save(alert, folder, prefix + "alert-cpr");
            alert.flash = false;
            save(alert, folder, prefix + "alert-cpr-dark");

            nurse_call::Board pillow;
            config::Settings noExtension = st.settings;
            noExtension.alerts[0].extension.clear();
            pillow.configure(noExtension);
            pillow.raise(config::Alert::Pillow, now - 8);
            screen::State bare = st;
            bare.settings = noExtension;
            bare.board = &pillow;
            save(bare, folder, prefix + "alert-pillow-no-extension");

            screen::State page = st;
            page.pageActive = true;
            page.pagePeer = "101";
            page.pageSince = now - 17;
            save(page, folder, prefix + "page");

            // The menu and its pages.
            menu::Menu m;
            m.open(st.settings);
            screen::State menuState = st;
            menuState.menu = &m;
            save(menuState, folder, prefix + "menu");
            for (int i = 0; i < 6; ++i) m.key(config::KeyAction::Type::MenuDown);
            save(menuState, folder, prefix + "menu-scrolled");
            m.open(st.settings);
            m.key(config::KeyAction::Type::MenuOk);
            m.key(config::KeyAction::Type::MenuDown);
            save(menuState, folder, prefix + "menu-edit");
            for (menu::Item item : {menu::Item::Network, menu::Item::Sip, menu::Item::Log, menu::Item::About}) {
                m.open(st.settings);
                while (m.item() != item) m.key(config::KeyAction::Type::MenuDown);
                m.key(config::KeyAction::Type::MenuOk);
                static const char* const names[] = {"", "", "", "", "", "network", "sip", "log", "about"};
                save(menuState, folder, prefix + "menu-" + names[static_cast<int>(item)]);
            }
            m.open(st.settings);
            while (m.item() != menu::Item::Restart) m.key(config::KeyAction::Type::MenuDown);
            m.key(config::KeyAction::Type::MenuOk);
            save(menuState, folder, prefix + "menu-restart");

            screen::State notice = st;
            notice.registration = sip::Registration::Failed;
            save(notice, folder, prefix + "home-unregistered");
            notice.network = sys::Network();
            notice.notice = "sip.port: must be from 1 to 65535";
            save(notice, folder, prefix + "home-problems");
        }
    }
    std::cout << "pictures in " << folder << std::endl;
    return 0;
}

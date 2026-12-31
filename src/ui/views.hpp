#pragma once
// The pager's screens, drawn from a Model alone: app.cpp fills the model
// (every text already in the screen's language), and the widget on the board
// and tests/preview.cpp on a PC draw the same pixels.
//
//   Home     clock, Jalali and Gregorian date, extension, address, today's calls
//   Alert    the nurse call that is on: its colour, the call's state, the time
//   Page     a page (an answered incoming call) on the speaker
//   Menu     the menu's rows; Edit a number; Info a list; Confirm; Message
#include "draw.hpp"
#include <string>
#include <utility>
#include <vector>

namespace ui {
enum class Tone { Accent, Success, Warning, Error, Dim };
QColor toneColour(Tone tone);
// The colour of each nurse call, the same in both themes so staff learn it:
// call blue, pillow violet, WC amber, CPR red.
QColor alertColour(int alert);
const char* alertIcon(int alert);

struct InfoRow {
    std::string label, value;
    bool ltrValue = false;   // addresses, numbers in Latin
    std::string icon;
};

struct Model {
    enum class Screen { Home, Alert, Page, Menu, Edit, Info, Confirm, Message, Patient };
    Screen screen = Screen::Home;
    bool rtl = true;
    std::string title;                 // the header
    std::string status;                // the SIP pill
    Tone statusTone = Tone::Dim;
    std::vector<std::pair<std::string, std::string>> keys;   // footer: key name, what it does
    // The keys under the screen, left to right: what each does now. When
    // there are any, they take the footer's place (`keys` is not drawn).
    struct SoftKey {
        std::string label, sub;        // sub: a second, small line ("hold: menu")
        int alert = -1;                // tinted in this call's colour
        bool strong = false;           // filled: the key to press now
    };
    std::vector<SoftKey> softKeys;
    std::string notice;                // footer, in warning colour (a bad settings file)

    // Home: the patient's card at the start edge, the clock at the end.
    std::string clock, jalali, gregorian;
    std::vector<InfoRow> cards;        // unused on the home screen since the patient card
    std::string hint;
    std::string patientLabel, patientName;   // name empty: patientMissing is shown
    std::string patientMissing;
    std::string roomLabel, room, bedLabel, bed, doctorLabel, doctor;
    std::string warning;               // SIP or network down: a red line on the clock card
    std::string staleNote;             // else: the patient may be out of date (amber)
    std::string patientWarning;        // the server's patient refused or partly read (details: the title)
    // An allergy and a blood sugar risk: badges on the patient card (empty: none).
    std::string allergyBadge, sugarBadge;      // with the detail: "Allergy: latex"
    std::string allergyShort, sugarShort;      // when both are shown: "Allergy"
    bool allergyUnread = false, sugarUnread = false;   // the badge says "could not be read" (amber)
    // Patient (the details page): the rows under the name, room, bed and doctor.
    std::string admittedLabel, admitted;
    // Tone: 0 nothing reported or no patient (dim), 1 a risk, 2 could not be read.
    std::string allergiesLabel, allergies;
    int allergiesTone = 0;
    bool allergiesCut = false;               // longer than the pager keeps: allergiesMore under them
    std::string allergiesMore;               // "Continued: see the patient's record"
    std::string sugarLabel, sugar;
    int sugarTone = 0;
    std::string fallLabel, fall;
    int fallLevel = 0;                       // 0 unknown, 1 low, 2 medium, 3 high
    std::string dietLabel, diet, noteLabel, note;

    // Alert
    int alert = 0;                     // config::Alert
    std::string alertTitle, phase, detail, elapsed;
    std::vector<int> others;           // other calls on
    std::vector<std::string> otherNames;
    bool flash = false;

    // Page
    std::string pageTitle, pageFrom, pageTime, pageNote;

    // Menu
    struct Row { std::string icon, label, value; };
    std::vector<Row> rows;
    size_t selected = 0;
    std::string counter;

    // Edit
    std::string editIcon, editLabel;
    int editValue = 0;
    std::string editText;              // "۹۰٪"

    // Info
    std::vector<InfoRow> info;
    size_t scroll = 0;
    std::string empty;                 // shown when `info` is empty

    // Confirm and Message
    std::string dialogIcon, dialogTitle, dialogBody;
    Tone dialogTone = Tone::Accent;
};

void paint(QPainter& painter, const Model& model, const Fonts& fonts);
}

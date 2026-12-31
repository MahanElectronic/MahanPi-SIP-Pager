#pragma once
// The patient of the pager's bed: one JSON object, sent by the nurse call
// server by MQTT (mqtt.hpp) and kept in /var/lib/sippager/patient.json (mode
// 600), apart from config.json. The pager reads the file again whenever it
// changes, without a restart; it can also be written by hand for a test.
// Nothing of a patient goes to the log.
//
//   {
//     "room": "214", "bed": "3",
//     "name": "...", "doctor": "...",
//     "admitted": "1405/10/08",
//     "allergies": "..." | ["...", "..."] | false,
//     "blood_sugar": "..." | true | false,
//     "fall_risk": "low" | "medium" | "high",
//     "diet": "...", "note": "..."
//   }
//
// Unknown is not none. "No known allergies" is shown only when the server says
// so: allergies false, [] or "none" / "no" / "nkda" / "ندارد"; the same for
// blood_sugar (false or one of those words). A field left out, empty or
// unreadable is "unknown". An allergy or a blood sugar risk is shown on the
// home screen.
//
// One bad field never throws the patient away: a field of the wrong type is
// left unknown and named in `problems`; text longer than the pager keeps is
// cut and marked (the allergies say the rest is in the patient's record);
// control characters become spaces; numbers are read as text. Only a text
// that is not a JSON object is refused as a whole. Fields the pager does not
// know are ignored.
#include "json.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace patient {

enum class FallRisk { None, Low, Medium, High };

struct Info {
    std::string room, bed, name, doctor, admitted, allergies, bloodSugar, diet, note;
    bool allergiesNone = false;         // the server said: no known allergies
    bool allergiesCut = false;          // longer than the pager keeps: more in the record
    bool bloodSugarRisk = false;        // bloodSugar not empty, or true
    bool bloodSugarNone = false;        // the server said: no blood sugar risk
    FallRisk fallRisk = FallRisk::None;
    std::vector<std::string> problems;  // fields that could not be read (names only)
    std::vector<std::string> cut;       // fields longer than the pager keeps (names only)
    bool any() const {
        return !(room.empty() && bed.empty() && name.empty() && doctor.empty() && admitted.empty() && allergies.empty() &&
                 diet.empty() && note.empty()) || allergiesNone || bloodSugarRisk || bloodSugarNone ||
               fallRisk != FallRisk::None || !problems.empty();
    }
    bool problem(const char* field) const { return std::find(problems.begin(), problems.end(), field) != problems.end(); }
    // Anything for the details page, past what the home screen shows.
    bool details() const {
        return !admitted.empty() || !allergies.empty() || allergiesNone || bloodSugarRisk || bloodSugarNone || !diet.empty() ||
               !note.empty() || fallRisk != FallRisk::None;
    }
};

namespace detail {
// At most `bytes` bytes, cut on a UTF-8 character boundary.
inline std::string cutUtf8(const std::string& text, size_t bytes) {
    if (text.size() <= bytes) return text;
    size_t end = bytes;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
    return text.substr(0, end);
}
inline std::string clean(std::string text) {
    for (char& c : text)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) c = ' ';
    const size_t first = text.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
}
// "none", "no", "nkda", "ندارد", "false": the server says there is none.
inline bool saysNone(const std::string& text) {
    std::string lower = text;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower == "none" || lower == "no" || lower == "nkda" || lower == "nka" || lower == "false" || lower == "-" ||
           text == "ندارد" || text == "ندارد." || text == "خیر";
}
inline bool arabicScript(const std::string& text) {
    for (unsigned char c : text)
        if (c == 0xD8 || c == 0xD9 || c == 0xDA || c == 0xDB) return true;
    return false;
}
}

// Parses a patient. Throws std::invalid_argument only when the text is not a
// JSON object; the message never holds a value.
inline Info parse(const std::string& text) {
    nlohmann::json document;
    try {
        document = nlohmann::json::parse(text);
    } catch (const std::exception&) {
        throw std::invalid_argument("not valid JSON");
    }
    if (!document.is_object()) throw std::invalid_argument("must be a JSON object");
    Info info;
    // A value as text: text, or a number. Empty when left out; false (and a
    // problem) for any other type.
    const auto textOf = [&](const nlohmann::json& value, const char* name, std::string& out) {
        if (value.is_null()) return true;
        if (value.is_string()) { out = detail::clean(value.get<std::string>()); return true; }
        if (value.is_number_integer()) { out = std::to_string(value.get<long long>()); return true; }
        if (value.is_number()) { std::ostringstream s; s << value.get<double>(); out = s.str(); return true; }
        info.problems.push_back(name);
        return false;
    };
    // Cut when longer than the pager keeps (named in `cut`); true when it was.
    const auto limit = [&](const char* name, std::string& value, size_t bytes, bool mark) {
        if (value.size() <= bytes) return false;
        value = detail::cutUtf8(value, bytes);
        if (mark) value += "…";
        info.cut.push_back(name);
        return true;
    };
    const auto read = [&](const char* name, std::string& out, size_t bytes) {
        const auto it = document.find(name);
        if (it == document.end()) return;
        if (textOf(*it, name, out)) limit(name, out, bytes, true);
    };
    read("room", info.room, 32);
    read("bed", info.bed, 32);
    read("name", info.name, 128);
    read("doctor", info.doctor, 128);
    read("admitted", info.admitted, 48);
    read("diet", info.diet, 256);
    read("note", info.note, 1000);

    // Allergies: text, a list of texts, or false / [] / "none" for none known.
    const auto allergies = document.find("allergies");
    if (allergies != document.end()) {
        if (allergies->is_boolean()) {
            if (allergies->get<bool>()) info.problems.push_back("allergies");   // true says nothing about what
            else info.allergiesNone = true;
        } else if (allergies->is_array()) {
            std::vector<std::string> items;
            bool readable = true;
            for (const auto& item : *allergies) {
                std::string one;
                if (!item.is_string() && !item.is_number()) { readable = false; break; }
                textOf(item, "allergies", one);
                if (!one.empty()) items.push_back(one);
            }
            if (!readable) info.problems.push_back("allergies");
            else if (items.empty()) info.allergiesNone = true;
            else {
                bool persian = false;
                for (const auto& one : items) persian = persian || detail::arabicScript(one);
                for (size_t i = 0; i < items.size(); ++i) info.allergies += (i ? (persian ? "، " : ", ") : "") + items[i];
            }
        } else if (textOf(*allergies, "allergies", info.allergies)) {
            if (detail::saysNone(info.allergies)) { info.allergies.clear(); info.allergiesNone = true; }
        }
        info.allergiesCut = limit("allergies", info.allergies, 1000, false);
    }

    // Blood sugar: a text or true for a risk; false or "none" for none.
    const auto sugar = document.find("blood_sugar");
    if (sugar != document.end()) {
        if (sugar->is_boolean()) {
            info.bloodSugarRisk = sugar->get<bool>();
            info.bloodSugarNone = !info.bloodSugarRisk;
        } else if (textOf(*sugar, "blood_sugar", info.bloodSugar)) {
            if (detail::saysNone(info.bloodSugar)) { info.bloodSugar.clear(); info.bloodSugarNone = true; }
            limit("blood_sugar", info.bloodSugar, 256, true);
            info.bloodSugarRisk = !info.bloodSugar.empty();
        }
    }

    std::string risk;
    const auto fall = document.find("fall_risk");
    if (fall != document.end() && textOf(*fall, "fall_risk", risk)) {
        std::transform(risk.begin(), risk.end(), risk.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (risk == "low") info.fallRisk = FallRisk::Low;
        else if (risk == "medium") info.fallRisk = FallRisk::Medium;
        else if (risk == "high") info.fallRisk = FallRisk::High;
        else if (!risk.empty() && !detail::saysNone(risk)) info.problems.push_back("fall_risk");
    }
    return info;
}

// The file, watched: reload() reads it again only when it changed (time,
// size or inode), and keeps the last result.
class File {
public:
    explicit File(std::string path = {}) : path_(std::move(path)) {}
    const std::string& path() const { return path_; }
    // True when the file changed since the last call (the first call reads it).
    bool reload() {
        struct stat st {};
        const bool exists = !path_.empty() && stat(path_.c_str(), &st) == 0;
        const Stamp stamp = exists ? Stamp{true, st.st_mtim.tv_sec, st.st_mtim.tv_nsec, st.st_size, st.st_ino} : Stamp{};
        if (read_ && stamp == stamp_) return false;
        read_ = true;
        stamp_ = stamp;
        info_ = Info();
        error_.clear();
        if (!exists) return true;
        std::ifstream in(path_);
        if (!in) { error_ = "cannot be read"; return true; }
        std::stringstream text;
        text << in.rdbuf();
        try {
            info_ = parse(text.str());
        } catch (const std::exception& e) {
            error_ = e.what();
        }
        return true;
    }
    const Info& info() const { return info_; }
    const std::string& error() const { return error_; }   // empty when missing or good
private:
    struct Stamp {
        bool exists = false;
        long long sec = 0, nsec = 0, size = 0;
        unsigned long long inode = 0;
        bool operator==(const Stamp& o) const { return exists == o.exists && sec == o.sec && nsec == o.nsec && size == o.size && inode == o.inode; }
    };
    std::string path_;
    bool read_ = false;
    Stamp stamp_;
    Info info_;
    std::string error_;
};

}

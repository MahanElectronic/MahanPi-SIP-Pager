#pragma once
// The patient of the pager's bed: one JSON file, /var/lib/sippager/patient.json
// (mode 600), apart from config.json. Reception or the nurse call server's
// API will write it; until then it is written by hand for testing. The pager
// reads it again whenever it changes, without a restart. A missing or bad
// file shows "No patient entered"; nothing of its contents goes to the log.
//
//   {
//     "room": "214", "bed": "3",
//     "name": "...", "doctor": "...",
//     "admitted": "1405/10/08",
//     "allergies": "...", "blood_sugar": "...",
//     "fall_risk": "high", "diet": "...", "note": "..."
//   }
//
// Every field is text and may be left out; fall_risk is "", "low", "medium"
// or "high"; blood_sugar is a text (the risk: "diabetic, insulin") or true.
// An allergy or a blood sugar risk is shown on the home screen. Fields the
// pager does not know are ignored. The nurse call server sends the same JSON
// by MQTT (mqtt.hpp); the pager keeps the last one in this file.
#include "json.hpp"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>

namespace patient {

enum class FallRisk { None, Low, Medium, High };

struct Info {
    std::string room, bed, name, doctor, admitted, allergies, bloodSugar, diet, note;
    bool bloodSugarRisk = false;        // bloodSugar not empty, or true
    FallRisk fallRisk = FallRisk::None;
    bool any() const {
        return !(room.empty() && bed.empty() && name.empty() && doctor.empty() && admitted.empty() && allergies.empty() &&
                 diet.empty() && note.empty()) || bloodSugarRisk || fallRisk != FallRisk::None;
    }
    // Anything for the details page, past what the home screen shows.
    bool details() const {
        return !admitted.empty() || !allergies.empty() || bloodSugarRisk || !diet.empty() || !note.empty() || fallRisk != FallRisk::None;
    }
};

// Parses the file's text. Throws std::invalid_argument naming the field (never
// its value) when the text is not a valid patient.
inline Info parse(const std::string& text) {
    nlohmann::json document;
    try {
        document = nlohmann::json::parse(text);
    } catch (const std::exception&) {
        throw std::invalid_argument("not valid JSON");
    }
    if (!document.is_object()) throw std::invalid_argument("must be a JSON object");
    Info info;
    const auto read = [&](const char* name, std::string& out, size_t maxLength) {
        const auto it = document.find(name);
        if (it == document.end() || it->is_null()) return;
        if (!it->is_string()) throw std::invalid_argument(std::string(name) + " must be text");
        std::string value = it->get<std::string>();
        if (value.size() > maxLength) throw std::invalid_argument(std::string(name) + " is longer than " + std::to_string(maxLength) + " bytes");
        for (unsigned char c : value)
            if (c < 0x20) throw std::invalid_argument(std::string(name) + " has a control character");
        out = value;
    };
    read("room", info.room, 32);
    read("bed", info.bed, 32);
    read("name", info.name, 96);
    read("doctor", info.doctor, 96);
    read("admitted", info.admitted, 32);
    read("allergies", info.allergies, 160);
    read("diet", info.diet, 96);
    const auto sugar = document.find("blood_sugar");
    if (sugar != document.end() && sugar->is_boolean()) info.bloodSugarRisk = sugar->get<bool>();
    else read("blood_sugar", info.bloodSugar, 96);
    if (!info.bloodSugar.empty()) info.bloodSugarRisk = true;
    read("note", info.note, 160);
    std::string risk;
    read("fall_risk", risk, 16);
    if (risk == "low") info.fallRisk = FallRisk::Low;
    else if (risk == "medium") info.fallRisk = FallRisk::Medium;
    else if (risk == "high") info.fallRisk = FallRisk::High;
    else if (!risk.empty()) throw std::invalid_argument("fall_risk must be low, medium or high");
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

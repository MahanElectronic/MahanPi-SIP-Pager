#pragma once
// The last 200 calls of the pager: nurse calls placed, pages answered and
// calls declined, kept in a JSON file (/var/lib/sippager/calls.json) so a
// restart keeps them. Thread-safe: the web panel reads it.
#include "json.hpp"
#include <ctime>
#include <mutex>
#include <string>
#include <vector>

class CallLog {
public:
    struct Entry {
        time_t at = 0;
        std::string kind;       // call, pillow, wc, cpr, page, declined
        std::string peer;       // the extension called, or the caller
        std::string result;     // answered, not answered, failed, cleared, page, declined
        long long seconds = 0;  // of conversation
    };
    explicit CallLog(std::string path, size_t keep = 200) : path_(std::move(path)), keep_(keep) {}
    void load();
    void add(const Entry& entry);
    // For a call dialled every 2 s: false, and nothing added, when the same
    // kind, peer and result is there already since `since`. Otherwise one CPR
    // nobody answers would push every other call out of the log, and wear
    // the memory card.
    bool addOnce(const Entry& entry, time_t since);
    std::vector<Entry> entries() const;           // newest first
    // How many entries of `kind` (empty: any) since local midnight of `now`.
    int today(time_t now, const std::string& kind, const std::string& result = std::string()) const;
    nlohmann::json toJson(size_t limit) const;
private:
    void save() const;
    std::string path_;
    size_t keep_;
    mutable std::mutex mutex_;
    std::vector<Entry> entries_;                   // oldest first
};

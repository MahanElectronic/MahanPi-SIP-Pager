#include "call_log.hpp"
#include "config.hpp"
#include <fstream>
#include <iostream>
#include <sstream>

void CallLog::load() {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
    std::ifstream in(path_);
    if (!in) return;
    std::stringstream bytes;
    bytes << in.rdbuf();
    const auto document = nlohmann::json::parse(bytes.str(), nullptr, false);
    if (!document.is_array()) return;
    for (const auto& item : document) {
        if (!item.is_object()) continue;
        Entry entry;
        entry.at = item.value("at", 0LL);
        entry.kind = item.value("kind", "");
        entry.peer = item.value("peer", "");
        entry.result = item.value("result", "");
        entry.seconds = item.value("seconds", 0LL);
        entries_.push_back(entry);
    }
    if (entries_.size() > keep_) entries_.erase(entries_.begin(), entries_.end() - static_cast<long>(keep_));
}

void CallLog::add(const Entry& entry) {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.push_back(entry);
    if (entries_.size() > keep_) entries_.erase(entries_.begin());
    save();
}

bool CallLog::addOnce(const Entry& entry, time_t since) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = entries_.rbegin(); it != entries_.rend() && it->at >= since; ++it)
            if (it->kind == entry.kind && it->peer == entry.peer && it->result == entry.result) return false;
    }
    add(entry);
    return true;
}

void CallLog::save() const {
    if (path_.empty()) return;
    nlohmann::json list = nlohmann::json::array();
    for (const auto& e : entries_)
        list.push_back({{"at", e.at}, {"kind", e.kind}, {"peer", e.peer}, {"result", e.result}, {"seconds", e.seconds}});
    std::string error;
    if (!config::writeFileAtomically(path_, list.dump() + "\n", 0644, error)) std::cerr << "call log: " << error << std::endl;
}

std::vector<CallLog::Entry> CallLog::entries() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::vector<Entry>(entries_.rbegin(), entries_.rend());
}

int CallLog::today(time_t now, const std::string& kind, const std::string& result) const {
    tm local{};
    localtime_r(&now, &local);
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    const time_t midnight = mktime(&local);
    std::lock_guard<std::mutex> lock(mutex_);
    int count = 0;
    for (const auto& e : entries_)
        if (e.at >= midnight && (kind.empty() || e.kind == kind) && (result.empty() || e.result == result)) ++count;
    return count;
}

nlohmann::json CallLog::toJson(size_t limit) const {
    nlohmann::json list = nlohmann::json::array();
    for (const auto& e : entries()) {
        if (list.size() >= limit) break;
        list.push_back({{"at", e.at}, {"kind", e.kind}, {"peer", e.peer}, {"result", e.result}, {"seconds", e.seconds}});
    }
    return list;
}

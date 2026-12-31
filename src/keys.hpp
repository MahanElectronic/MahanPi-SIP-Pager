#pragma once
// The pager's keys: the LRADC resistor ladder of the old device tree comes as
// one evdev device (sun4i-lradc-keys), each key a key code. Opens every
// /dev/input/event* that can send one of the wanted codes (or the named
// device), non-blocking; app.cpp watches the descriptors and calls read().
#include <functional>
#include <set>
#include <string>
#include <vector>

class Keys {
public:
    struct Event { int code; bool pressed; };
    ~Keys();
    // `device`: a /dev/input path, or empty for every device with one of
    // `codes`. Returns the number of devices opened.
    int open(const std::string& device, const std::set<int>& codes);
    void close();
    const std::vector<int>& descriptors() const { return fds_; }
    const std::vector<std::string>& names() const { return names_; }
    // Reads what `fd` has; key repeats (value 2) are dropped.
    void read(int fd, const std::function<void(const Event&)>& handle);
private:
    std::vector<int> fds_;
    std::vector<std::string> names_;
};

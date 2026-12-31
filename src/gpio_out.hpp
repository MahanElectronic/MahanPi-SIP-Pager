#pragma once
// Output lines of one GPIO chip, through the GPIO character device (the
// kernel's sysfs GPIO is deprecated): the door lamp's three colours. The
// lines are held by this process, off from the first moment; they go back to
// inputs (off: the IO board's optos then get no current) when it ends.
#include <string>
#include <vector>

class GpioOut {
public:
    ~GpioOut();
    // `chip`: a /dev path, a gpiochipN name, or the chip's label
    // ("1c20800.pinctrl"). A line of -1 is not wired: it is skipped and
    // set() ignores its value. False and error() when they cannot be held.
    bool open(const std::string& chip, const std::vector<int>& lines, bool activeLow, const char* consumer);
    void close();
    // One value for each line given to open().
    bool set(const std::vector<bool>& values);
    bool isOpen() const { return fd_ >= 0; }
    const std::vector<bool>& values() const { return values_; }
    const std::string& error() const { return error_; }
private:
    int fd_ = -1;
    std::vector<int> index_;        // open()'s position -> bit in the request, -1: not wired
    std::vector<bool> values_;
    std::string error_;
};

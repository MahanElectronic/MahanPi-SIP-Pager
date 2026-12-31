#pragma once
// The amplifier's relay on a GPIO line (PB3 = line 35 of the V3s's pin
// controller, hardware.conf Relay_GPIO=35 of the old pager), through the GPIO
// character device (the kernel's sysfs GPIO is deprecated). The line is held
// by this process: it goes back to an input (off) when the process ends.
#include <string>

class Relay {
public:
    ~Relay();
    // `chip`: a /dev path, a gpiochipN name, or the chip's label
    // ("1c20800.pinctrl"). False and error() when it cannot be held.
    bool open(const std::string& chip, int line, bool activeLow);
    void close();
    bool set(bool on);
    bool isOpen() const { return fd_ >= 0; }
    bool on() const { return on_; }
    const std::string& error() const { return error_; }
private:
    int fd_ = -1;
    bool on_ = false;
    std::string error_;
};

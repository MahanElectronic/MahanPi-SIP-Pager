#include "relay.hpp"
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
std::string chipPath(const std::string& chip, std::string& error) {
    if (chip.rfind("/dev/", 0) == 0) return chip;
    if (chip.rfind("gpiochip", 0) == 0) return "/dev/" + chip;
    DIR* folder = opendir("/dev");
    if (!folder) { error = "/dev: " + std::string(std::strerror(errno)); return {}; }
    std::string found;
    while (dirent* entry = readdir(folder)) {
        if (std::strncmp(entry->d_name, "gpiochip", 8) != 0) continue;
        const std::string path = std::string("/dev/") + entry->d_name;
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        gpiochip_info info{};
        const bool match = ioctl(fd, GPIO_GET_CHIPINFO_IOCTL, &info) == 0 && chip == info.label;
        ::close(fd);
        if (match) { found = path; break; }
    }
    closedir(folder);
    if (found.empty()) error = "no GPIO chip labelled " + chip;
    return found;
}
}

Relay::~Relay() { close(); }

bool Relay::open(const std::string& chip, int line, bool activeLow) {
    close();
    error_.clear();
    const std::string path = chipPath(chip, error_);
    if (path.empty()) return false;
    const int chipFd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
    if (chipFd < 0) { error_ = path + ": " + std::strerror(errno); return false; }
    gpio_v2_line_request request{};
    request.offsets[0] = static_cast<__u32>(line);
    request.num_lines = 1;
    std::strncpy(request.consumer, "sippager-relay", sizeof request.consumer - 1);
    request.config.flags = GPIO_V2_LINE_FLAG_OUTPUT | (activeLow ? GPIO_V2_LINE_FLAG_ACTIVE_LOW : 0);
    // Off from the first moment: an output value of 0 (logical, so the
    // active-low flag applies).
    request.config.num_attrs = 1;
    request.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
    request.config.attrs[0].attr.values = 0;
    request.config.attrs[0].mask = 1;
    const int result = ioctl(chipFd, GPIO_V2_GET_LINE_IOCTL, &request);
    const int saved = errno;
    ::close(chipFd);
    if (result < 0) {
        error_ = path + " line " + std::to_string(line) + ": " + std::strerror(saved);
        return false;
    }
    fd_ = request.fd;
    on_ = false;
    return true;
}

void Relay::close() {
    if (fd_ >= 0) {
        set(false);
        ::close(fd_);
    }
    fd_ = -1;
    on_ = false;
}

bool Relay::set(bool on) {
    if (fd_ < 0) return false;
    gpio_v2_line_values values{};
    values.mask = 1;
    values.bits = on ? 1 : 0;
    if (ioctl(fd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &values) < 0) {
        error_ = std::string("set: ") + std::strerror(errno);
        return false;
    }
    on_ = on;
    return true;
}

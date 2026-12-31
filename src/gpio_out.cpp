#include "gpio_out.hpp"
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

GpioOut::~GpioOut() { close(); }

bool GpioOut::open(const std::string& chip, const std::vector<int>& lines, bool activeLow, const char* consumer) {
    close();
    error_.clear();
    index_.assign(lines.size(), -1);
    values_.assign(lines.size(), false);
    gpio_v2_line_request request{};
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i] < 0) continue;
        if (request.num_lines >= GPIO_V2_LINES_MAX) { error_ = "too many lines"; return false; }
        index_[i] = static_cast<int>(request.num_lines);
        request.offsets[request.num_lines++] = static_cast<__u32>(lines[i]);
    }
    if (request.num_lines == 0) { error_ = "no line is wired"; return false; }
    const std::string path = chipPath(chip, error_);
    if (path.empty()) return false;
    const int chipFd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
    if (chipFd < 0) { error_ = path + ": " + std::strerror(errno); return false; }
    std::strncpy(request.consumer, consumer, sizeof request.consumer - 1);
    request.config.flags = GPIO_V2_LINE_FLAG_OUTPUT | (activeLow ? GPIO_V2_LINE_FLAG_ACTIVE_LOW : 0);
    // Off from the first moment: output values of 0 (logical, so the
    // active-low flag applies).
    request.config.num_attrs = 1;
    request.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
    request.config.attrs[0].attr.values = 0;
    request.config.attrs[0].mask = (request.num_lines >= 64 ? ~0ULL : (1ULL << request.num_lines) - 1);
    const int result = ioctl(chipFd, GPIO_V2_GET_LINE_IOCTL, &request);
    const int saved = errno;
    ::close(chipFd);
    if (result < 0) {
        std::string list;
        for (int line : lines) if (line >= 0) list += (list.empty() ? "" : ",") + std::to_string(line);
        error_ = path + " lines " + list + ": " + std::strerror(saved);
        return false;
    }
    fd_ = request.fd;
    return true;
}

void GpioOut::close() {
    if (fd_ >= 0) {
        set(std::vector<bool>(values_.size(), false));
        ::close(fd_);
    }
    fd_ = -1;
}

bool GpioOut::set(const std::vector<bool>& values) {
    if (fd_ < 0) return false;
    gpio_v2_line_values request{};
    for (size_t i = 0; i < values.size() && i < index_.size(); ++i) {
        if (index_[i] < 0) continue;
        request.mask |= 1ULL << index_[i];
        if (values[i]) request.bits |= 1ULL << index_[i];
    }
    if (ioctl(fd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &request) < 0) {
        error_ = std::string("set: ") + std::strerror(errno);
        return false;
    }
    for (size_t i = 0; i < values.size() && i < values_.size(); ++i) values_[i] = values[i];
    return true;
}

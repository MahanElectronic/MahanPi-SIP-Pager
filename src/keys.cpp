#include "keys.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
bool canSend(int fd, const std::set<int>& codes) {
    unsigned char bits[KEY_MAX / 8 + 1] = {};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof bits), bits) < 0) return false;
    for (int code : codes)
        if (code >= 0 && code <= KEY_MAX && (bits[code / 8] & (1 << (code % 8)))) return true;
    return false;
}
}

Keys::~Keys() { close(); }

void Keys::close() {
    for (int fd : fds_) ::close(fd);
    fds_.clear();
    names_.clear();
}

int Keys::open(const std::string& device, const std::set<int>& codes) {
    close();
    std::vector<std::string> paths;
    if (!device.empty()) {
        paths.push_back(device);
    } else if (DIR* folder = opendir("/dev/input")) {
        while (dirent* entry = readdir(folder))
            if (std::strncmp(entry->d_name, "event", 5) == 0) paths.push_back(std::string("/dev/input/") + entry->d_name);
        closedir(folder);
        std::sort(paths.begin(), paths.end());
    }
    for (const auto& path : paths) {
        const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (device.empty() && !canSend(fd, codes)) { ::close(fd); continue; }
        char name[128] = {};
        ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
        fds_.push_back(fd);
        names_.push_back(path + " (" + name + ")");
    }
    return static_cast<int>(fds_.size());
}

void Keys::read(int fd, const std::function<void(const Event&)>& handle) {
    input_event events[16];
    for (;;) {
        const ssize_t n = ::read(fd, events, sizeof events);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return;
        const size_t count = static_cast<size_t>(n) / sizeof(input_event);
        for (size_t i = 0; i < count; ++i) {
            if (events[i].type != EV_KEY || events[i].value == 2) continue;
            handle({static_cast<int>(events[i].code), events[i].value == 1});
        }
    }
}

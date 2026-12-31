#include "system.hpp"
#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <ifaddrs.h>
#include <iostream>
#include <net/if.h>
#include <netpacket/packet.h>
#include <signal.h>
#include <spawn.h>
#include <sstream>
#include <sys/socket.h>
#include <sys/sysinfo.h>
#include <sys/un.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

namespace sys {
namespace {
std::string readFile(const std::string& path, size_t limit = 4096) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::string bytes(limit, '\0');
    in.read(&bytes[0], static_cast<std::streamsize>(limit));
    bytes.resize(static_cast<size_t>(in.gcount()));
    return bytes;
}
std::string trim(std::string value) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    size_t first = 0;
    while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first]))) ++first;
    return value.substr(first);
}
std::string defaultGateway(const std::string& interface) {
    std::ifstream routes("/proc/net/route");
    std::string line;
    std::getline(routes, line);   // header
    while (std::getline(routes, line)) {
        std::istringstream fields(line);
        std::string name, destination, gateway;
        fields >> name >> destination >> gateway;
        if (name != interface || destination != "00000000") continue;
        const unsigned long value = std::strtoul(gateway.c_str(), nullptr, 16);
        in_addr address{};
        address.s_addr = static_cast<in_addr_t>(value);   // the file is in network order, read as host order
        char text[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &address, text, sizeof text);
        return text;
    }
    return {};
}
}

Network network() {
    Network best;
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return best;
    int bestRank = -1;
    for (ifaddrs* item = list; item; item = item->ifa_next) {
        if (!item->ifa_addr || item->ifa_addr->sa_family != AF_INET) continue;
        if (item->ifa_flags & IFF_LOOPBACK) continue;
        const std::string name = item->ifa_name;
        const int rank = name == "eth0" ? 3 : name.rfind("eth", 0) == 0 || name.rfind("en", 0) == 0 ? 2 : 1;
        if (rank <= bestRank) continue;
        bestRank = rank;
        Network found;
        found.interface = name;
        found.up = (item->ifa_flags & IFF_UP) && (item->ifa_flags & IFF_RUNNING);
        char text[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(item->ifa_addr)->sin_addr, text, sizeof text);
        found.address = text;
        if (item->ifa_netmask) {
            inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(item->ifa_netmask)->sin_addr, text, sizeof text);
            found.netmask = text;
        }
        best = found;
    }
    if (!best.interface.empty()) {
        for (ifaddrs* item = list; item; item = item->ifa_next) {
            if (!item->ifa_addr || item->ifa_addr->sa_family != AF_PACKET || best.interface != item->ifa_name) continue;
            const auto* link = reinterpret_cast<sockaddr_ll*>(item->ifa_addr);
            char text[32] = {};
            if (link->sll_halen == 6)
                std::snprintf(text, sizeof text, "%02x:%02x:%02x:%02x:%02x:%02x", link->sll_addr[0], link->sll_addr[1],
                              link->sll_addr[2], link->sll_addr[3], link->sll_addr[4], link->sll_addr[5]);
            best.mac = text;
        }
        best.gateway = defaultGateway(best.interface);
    }
    freeifaddrs(list);
    return best;
}

std::string hostname() {
    char name[256] = {};
    if (gethostname(name, sizeof name - 1) != 0) return {};
    return name;
}

std::string kernel() {
    utsname info{};
    if (uname(&info) != 0) return {};
    return info.release;
}

long long uptimeSeconds() {
    struct sysinfo info{};
    if (::sysinfo(&info) != 0) return 0;
    return info.uptime;
}

std::string serial() {
    std::istringstream cpu(readFile("/proc/cpuinfo", 16384));
    std::string line;
    while (std::getline(cpu, line)) {
        if (line.rfind("Serial", 0) != 0) continue;
        const auto colon = line.find(':');
        const std::string value = colon == std::string::npos ? std::string() : trim(line.substr(colon + 1));
        if (!value.empty() && value.find_first_not_of('0') != std::string::npos) return value;
    }
    // The V3s's security ID (SID): its first 16 bytes are the chip's serial.
    for (const char* path : {"/sys/bus/nvmem/devices/sunxi-sid0/nvmem", "/sys/bus/nvmem/devices/sunxi-sid/nvmem"}) {
        const std::string sid = readFile(path, 16);
        if (sid.size() == 16 && sid.find_first_not_of('\0') != std::string::npos) {
            std::string hex;
            char pair[3];
            for (unsigned char c : sid) { std::snprintf(pair, sizeof pair, "%02x", c); hex += pair; }
            return hex;
        }
    }
    return trim(readFile("/etc/machine-id", 64));
}

std::string firstWebPassword() {
    std::string value = serial();
    value.erase(std::remove_if(value.begin(), value.end(), [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); }), value.end());
    if (value.size() > 8) value = value.substr(value.size() - 8);
    for (char& c : value) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return value.empty() ? "SIPPAGER" : value;
}

bool setBacklight(int percent) {
    DIR* folder = opendir("/sys/class/backlight");
    if (!folder) return false;
    std::string device;
    while (dirent* entry = readdir(folder)) {
        if (entry->d_name[0] == '.') continue;
        device = std::string("/sys/class/backlight/") + entry->d_name;
        break;
    }
    closedir(folder);
    if (device.empty()) return false;
    const int maximum = std::atoi(readFile(device + "/max_brightness", 32).c_str());
    if (maximum <= 0) return false;
    percent = std::clamp(percent, 0, 100);
    int level = (percent * maximum + 50) / 100;
    if (percent > 0 && level == 0) level = 1;
    std::ofstream out(device + "/brightness");
    out << level;
    return static_cast<bool>(out);
}

bool run(const std::vector<std::string>& arguments, int seconds) {
    if (arguments.empty()) return false;
    std::vector<char*> argv;
    for (const auto& argument : arguments) argv.push_back(const_cast<char*>(argument.c_str()));
    argv.push_back(nullptr);
    pid_t child = 0;
    if (posix_spawnp(&child, argv[0], nullptr, nullptr, argv.data(), environ) != 0) {
        std::cerr << "cannot start " << arguments[0] << ": " << std::strerror(errno) << std::endl;
        return false;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    int status = 0;
    for (;;) {
        const pid_t done = waitpid(child, &status, WNOHANG);
        if (done == child) break;
        if (done < 0 && errno != EINTR) return false;
        if (std::chrono::steady_clock::now() > deadline) {
            kill(child, SIGKILL);
            waitpid(child, &status, 0);
            std::cerr << arguments[0] << " took longer than " << seconds << " s" << std::endl;
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool mixer(const std::string& card, const std::vector<std::string>& arguments) {
    std::vector<std::string> command = {"amixer", "-q", "-D", card};
    command.insert(command.end(), arguments.begin(), arguments.end());
    return run(command);
}

void notify(const std::string& message) {
    const char* path = std::getenv("NOTIFY_SOCKET");
    if (!path || !*path) return;
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const size_t length = std::strlen(path);
    if (length >= sizeof address.sun_path) return;
    std::memcpy(address.sun_path, path, length);
    if (address.sun_path[0] == '@') address.sun_path[0] = '\0';   // an abstract socket
    const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    sendto(fd, message.data(), message.size(), MSG_NOSIGNAL, reinterpret_cast<sockaddr*>(&address),
           static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + length));
    close(fd);
}

long long watchdogMicroseconds() {
    const char* value = std::getenv("WATCHDOG_USEC");
    return value ? std::atoll(value) : 0;
}

void reboot() { run({"systemctl", "reboot"}, 10); }
void powerOff() { run({"systemctl", "poweroff"}, 10); }
}

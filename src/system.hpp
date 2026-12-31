#pragma once
// What the pager reads from and does to the board: the network, the serial
// number, the backlight, the mixer (amixer), systemd's watchdog, restart and
// shut down. No Qt: tests/ build it on a PC.
#include <string>
#include <vector>

namespace sys {
struct Network {
    std::string interface, address, netmask, mac, gateway;
    bool up = false;
};
// The first interface with an IPv4 address that is not the loopback
// (eth0 before others).
Network network();
std::string hostname();
std::string kernel();
long long uptimeSeconds();
// The CPU's serial (/proc/cpuinfo, else the sunxi SID, else machine-id).
std::string serial();
// The web panel's first password: the serial's last 8 characters, upper case.
std::string firstWebPassword();

// /sys/class/backlight/<first>: 0 to 100 percent of max_brightness.
// False when there is no backlight (a PC).
bool setBacklight(int percent);

// Runs a program (found on PATH) with `arguments`, waits at most `seconds`.
// Its output goes to the journal. True on exit code 0.
bool run(const std::vector<std::string>& arguments, int seconds = 5);
// amixer -q -D <card> sset <control> <value>
bool mixer(const std::string& card, const std::vector<std::string>& arguments);

// systemd: READY=1, WATCHDOG=1 and STATUS=... on $NOTIFY_SOCKET (nothing
// when it is not set). watchdogMicroseconds(): $WATCHDOG_USEC, 0 when none.
void notify(const std::string& message);
long long watchdogMicroseconds();

void reboot();
void powerOff();
}

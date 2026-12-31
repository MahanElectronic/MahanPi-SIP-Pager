#pragma once
// The web panel's password and its sessions.
// - The password is kept as PBKDF2-HMAC-SHA256 (OpenSSL), 20 000 rounds and
//   a 16-byte random salt, in the settings file (web.password_hash, _salt).
// - Before the first change it is the device's first password: the last 8
//   characters of the CPU serial, which the screen shows (menu, About). Only
//   who stands at the pager can read it.
// - A login gives a random 32-byte session token (cookie "sid", HttpOnly,
//   SameSite=Strict), valid 12 hours, at most 8 at a time.
// - Five wrong passwords in a row lock the login for 60 seconds.
#include <ctime>
#include <map>
#include <mutex>
#include <string>

namespace auth {
struct Hash { std::string hash, salt; };
Hash hashPassword(const std::string& password);
bool verify(const std::string& password, const std::string& hash, const std::string& salt);
std::string randomHex(size_t bytes);

class Sessions {
public:
    // A new session, or empty while the login is locked (`retryAfter`
    // seconds). `ok`: whether the password was right.
    std::string login(bool ok, time_t now, int& retryAfter);
    bool valid(const std::string& token, time_t now);
    void logout(const std::string& token);
    void clear();
private:
    std::mutex mutex_;
    std::map<std::string, time_t> sessions_;   // token -> expiry
    int failures_ = 0;
    time_t lockedUntil_ = 0;
};
}

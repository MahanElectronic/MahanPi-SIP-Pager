#include "auth.hpp"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdexcept>
#include <vector>

namespace auth {
namespace {
constexpr int kRounds = 20000;
constexpr time_t kSessionSeconds = 12 * 3600;
constexpr size_t kMaxSessions = 8;

std::string hex(const unsigned char* bytes, size_t length) {
    static const char digits[] = "0123456789abcdef";
    std::string text;
    for (size_t i = 0; i < length; ++i) { text += digits[bytes[i] >> 4]; text += digits[bytes[i] & 15]; }
    return text;
}
std::string derive(const std::string& password, const std::string& salt) {
    unsigned char out[32];
    if (PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()),
                          reinterpret_cast<const unsigned char*>(salt.data()), static_cast<int>(salt.size()),
                          kRounds, EVP_sha256(), sizeof out, out) != 1)
        return {};
    return hex(out, sizeof out);
}
}

std::string randomHex(size_t bytes) {
    std::vector<unsigned char> buffer(bytes);
    if (RAND_bytes(buffer.data(), static_cast<int>(bytes)) != 1) throw std::runtime_error("no random bytes");
    return hex(buffer.data(), bytes);
}

Hash hashPassword(const std::string& password) {
    Hash result;
    result.salt = randomHex(16);
    result.hash = derive(password, result.salt);
    return result;
}

bool verify(const std::string& password, const std::string& hash, const std::string& salt) {
    const std::string derived = derive(password, salt);
    return !derived.empty() && derived.size() == hash.size() &&
           CRYPTO_memcmp(derived.data(), hash.data(), hash.size()) == 0;
}

std::string Sessions::login(bool ok, time_t now, int& retryAfter) {
    std::lock_guard<std::mutex> lock(mutex_);
    retryAfter = 0;
    if (now < lockedUntil_) { retryAfter = static_cast<int>(lockedUntil_ - now); return {}; }
    if (!ok) {
        if (++failures_ >= 5) { failures_ = 0; lockedUntil_ = now + 60; retryAfter = 60; }
        return {};
    }
    failures_ = 0;
    for (auto it = sessions_.begin(); it != sessions_.end();) it = it->second <= now ? sessions_.erase(it) : std::next(it);
    while (sessions_.size() >= kMaxSessions) {   // the one that ends first goes
        auto oldest = sessions_.begin();
        for (auto it = sessions_.begin(); it != sessions_.end(); ++it) if (it->second < oldest->second) oldest = it;
        sessions_.erase(oldest);
    }
    const std::string token = randomHex(32);
    sessions_[token] = now + kSessionSeconds;
    return token;
}

bool Sessions::valid(const std::string& token, time_t now) {
    if (token.size() != 64) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = sessions_.find(token);
    if (it == sessions_.end()) return false;
    if (it->second <= now) { sessions_.erase(it); return false; }
    return true;
}

void Sessions::logout(const std::string& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    sessions_.erase(token);
}

void Sessions::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    sessions_.clear();
}
}

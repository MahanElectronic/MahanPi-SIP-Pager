#include "web_server.hpp"
#include "system.hpp"
#include <cstring>
#include <event2/buffer.h>
#include <event2/event.h>
#include <event2/http.h>
#include <event2/keyvalq_struct.h>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <openssl/crypto.h>
#include <sstream>
#include <unistd.h>

namespace web {
namespace {
using json = nlohmann::json;

void headers(evhttp_request* request, const char* type, bool cache) {
    evkeyvalq* out = evhttp_request_get_output_headers(request);
    evhttp_add_header(out, "Content-Type", type);
    evhttp_add_header(out, "X-Content-Type-Options", "nosniff");
    evhttp_add_header(out, "X-Frame-Options", "DENY");
    evhttp_add_header(out, "Referrer-Policy", "no-referrer");
    evhttp_add_header(out, "Content-Security-Policy",
                      "default-src 'self'; img-src 'self' data:; style-src 'self'; script-src 'self'; frame-ancestors 'none'");
    evhttp_add_header(out, "Cache-Control", cache ? "max-age=3600" : "no-store");
}
void reply(evhttp_request* request, int code, const json& body) {
    headers(request, "application/json; charset=utf-8", false);
    evbuffer* buffer = evbuffer_new();
    const std::string text = body.dump();
    evbuffer_add(buffer, text.data(), text.size());
    evhttp_send_reply(request, code, code == 200 ? "OK" : "Error", buffer);
    evbuffer_free(buffer);
}
void fail(evhttp_request* request, int code, const std::string& message) { reply(request, code, {{"error", message}}); }

std::string header(evhttp_request* request, const char* name) {
    const char* value = evhttp_find_header(evhttp_request_get_input_headers(request), name);
    return value ? value : "";
}
std::string cookie(evhttp_request* request, const std::string& name) {
    const std::string all = header(request, "Cookie");
    size_t at = 0;
    while (at < all.size()) {
        while (at < all.size() && (all[at] == ' ' || all[at] == ';')) ++at;
        const size_t end = all.find(';', at);
        const std::string pair = all.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (pair.rfind(name + "=", 0) == 0) return pair.substr(name.size() + 1);
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return {};
}
bool body(evhttp_request* request, json& out) {
    evbuffer* in = evhttp_request_get_input_buffer(request);
    const size_t length = evbuffer_get_length(in);
    std::string text(length, '\0');
    evbuffer_copyout(in, &text[0], length);
    out = json::parse(text, nullptr, false);
    return !out.is_discarded() && out.is_object();
}
bool sameText(const std::string& a, const std::string& b) {
    return a.size() == b.size() && CRYPTO_memcmp(a.data(), b.data(), a.size()) == 0;
}
}

Server::Server(config::Store& store, CallLog& log, Hooks hooks, std::string root)
    : store_(store), log_(log), hooks_(std::move(hooks)), root_(std::move(root)) {}

Server::~Server() { stop(); }

bool Server::start(int port, std::string& error) {
    base_ = event_base_new();
    if (!base_) { error = "no event base"; return false; }
    http_ = evhttp_new(base_);
    evhttp_set_max_body_size(http_, 64 * 1024);
    evhttp_set_max_headers_size(http_, 8 * 1024);
    evhttp_set_timeout(http_, 15);
    evhttp_set_allowed_methods(http_, EVHTTP_REQ_GET | EVHTTP_REQ_POST | EVHTTP_REQ_HEAD);
    evhttp_set_gencb(http_, &Server::handle, this);
    if (evhttp_bind_socket(http_, "0.0.0.0", static_cast<ev_uint16_t>(port)) != 0) {
        error = "cannot listen on port " + std::to_string(port);
        evhttp_free(http_); http_ = nullptr;
        event_base_free(base_); base_ = nullptr;
        return false;
    }
    // stop() writes a byte here: the loop ends on its own thread (libevent's
    // loopbreak is not safe from another thread without its locks).
    if (pipe2(wakePipe_, O_CLOEXEC | O_NONBLOCK) != 0) { error = "no pipe"; return false; }
    wakeEvent_ = event_new(base_, wakePipe_[0], EV_READ, &Server::wake, this);
    event_add(wakeEvent_, nullptr);
    thread_ = std::thread([this] { event_base_dispatch(base_); });
    return true;
}

void Server::wake(int, short, void* self) { event_base_loopbreak(static_cast<Server*>(self)->base_); }

void Server::stop() {
    if (thread_.joinable()) {
        const char byte = 1;
        if (::write(wakePipe_[1], &byte, 1) != 1) std::cerr << "web: cannot stop the server thread" << std::endl;
        thread_.join();
    }
    if (wakeEvent_) { event_free(wakeEvent_); wakeEvent_ = nullptr; }
    for (int& fd : wakePipe_) if (fd >= 0) { ::close(fd); fd = -1; }
    if (http_) { evhttp_free(http_); http_ = nullptr; }
    if (base_) { event_base_free(base_); base_ = nullptr; }
}

void Server::handle(evhttp_request* request, void* self) {
    try {
        static_cast<Server*>(self)->route(request);
    } catch (const std::exception& e) {
        std::cerr << "web: " << e.what() << std::endl;
        fail(request, 500, "internal error");
    }
}

bool Server::loggedIn(evhttp_request* request) { return sessions_.valid(cookie(request, "sid"), time(nullptr)); }

void Server::file(evhttp_request* request, const std::string& name, const char* type) {
    std::ifstream in(root_ + "/" + name, std::ios::binary);
    if (!in) { fail(request, 404, "not found"); return; }
    std::stringstream bytes;
    bytes << in.rdbuf();
    const std::string data = bytes.str();
    headers(request, type, name.rfind("fonts/", 0) == 0);
    evbuffer* buffer = evbuffer_new();
    evbuffer_add(buffer, data.data(), data.size());
    evhttp_send_reply(request, 200, "OK", buffer);
    evbuffer_free(buffer);
}

void Server::route(evhttp_request* request) {
    const evhttp_uri* uri = evhttp_request_get_evhttp_uri(request);
    const char* rawPath = uri ? evhttp_uri_get_path(uri) : nullptr;
    const std::string path = rawPath && *rawPath ? rawPath : "/";
    const bool post = evhttp_request_get_command(request) == EVHTTP_REQ_POST;

    if (!post) {
        // The panel's own files: these names only.
        static const std::pair<const char*, std::pair<const char*, const char*>> files[] = {
            {"/", {"index.html", "text/html; charset=utf-8"}},
            {"/index.html", {"index.html", "text/html; charset=utf-8"}},
            {"/app.js", {"app.js", "text/javascript; charset=utf-8"}},
            {"/style.css", {"style.css", "text/css; charset=utf-8"}},
            {"/fonts/Vazir-Regular.ttf", {"fonts/Vazir-Regular.ttf", "font/ttf"}},
            {"/fonts/Vazir-Bold.ttf", {"fonts/Vazir-Bold.ttf", "font/ttf"}},
        };
        for (const auto& [served, entry] : files)
            if (path == served) { file(request, entry.first, entry.second); return; }
    }
    if (path.rfind("/api/", 0) != 0) { fail(request, 404, "not found"); return; }

    if (post) {
        if (header(request, "X-Pager") != "1" || header(request, "Content-Type").rfind("application/json", 0) != 0) {
            fail(request, 403, "bad request");
            return;
        }
    }
    const time_t now = time(nullptr);
    if (path == "/api/session" && !post) { reply(request, 200, {{"logged_in", loggedIn(request)}}); return; }
    if (path == "/api/login" && post) {
        json in;
        if (!body(request, in) || !in.contains("password") || !in["password"].is_string()) { fail(request, 400, "password missing"); return; }
        const std::string password = in["password"].get<std::string>();
        const config::Settings settings = store_.get();
        const bool ok = settings.webPasswordHash.empty() ? sameText(password, sys::firstWebPassword())
                                                         : auth::verify(password, settings.webPasswordHash, settings.webPasswordSalt);
        int retryAfter = 0;
        const std::string token = sessions_.login(ok, now, retryAfter);
        if (token.empty()) {
            if (retryAfter > 0) reply(request, 429, {{"error", "locked"}, {"retry_after", retryAfter}});
            else fail(request, 401, "wrong password");
            return;
        }
        evhttp_add_header(evhttp_request_get_output_headers(request), "Set-Cookie",
                          ("sid=" + token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=43200").c_str());
        reply(request, 200, {{"ok", true}, {"first_password", settings.webPasswordHash.empty()}});
        return;
    }
    if (!loggedIn(request)) { fail(request, 401, "login needed"); return; }

    if (path == "/api/logout" && post) {
        sessions_.logout(cookie(request, "sid"));
        evhttp_add_header(evhttp_request_get_output_headers(request), "Set-Cookie", "sid=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
        reply(request, 200, {{"ok", true}});
        return;
    }
    if (path == "/api/status" && !post) { reply(request, 200, hooks_.status ? hooks_.status() : json::object()); return; }
    if (path == "/api/log" && !post) { reply(request, 200, log_.toJson(200)); return; }
    if (path == "/api/settings" && !post) {
        json out = config::toJson(store_.get(), false);
        out["web"]["first_password"] = store_.get().webPasswordHash.empty();
        reply(request, 200, out);
        return;
    }
    if (path == "/api/settings" && post) {
        json in;
        if (!body(request, in)) { fail(request, 400, "not a JSON object"); return; }
        std::string problem;
        const bool saved = store_.update([&](config::Settings& settings) {
            try { settings = config::merged(settings, in); return true; }
            catch (const std::invalid_argument& e) { problem = e.what(); return false; }
        });
        if (!saved) { fail(request, 400, problem.empty() ? store_.error() : problem); return; }
        if (hooks_.settingsChanged) hooks_.settingsChanged();
        reply(request, 200, config::toJson(store_.get(), false));
        return;
    }
    if (path == "/api/password" && post) {
        json in;
        if (!body(request, in) || !in.value("current", json()).is_string() || !in.value("new", json()).is_string()) {
            fail(request, 400, "current and new are needed");
            return;
        }
        const std::string current = in["current"], next = in["new"];
        if (next.size() < 6 || next.size() > 64) { fail(request, 400, "the new password needs 6 to 64 characters"); return; }
        bool wrong = false;
        const bool saved = store_.update([&](config::Settings& settings) {
            const bool ok = settings.webPasswordHash.empty() ? sameText(current, sys::firstWebPassword())
                                                             : auth::verify(current, settings.webPasswordHash, settings.webPasswordSalt);
            if (!ok) { wrong = true; return false; }
            const auth::Hash hash = auth::hashPassword(next);
            settings.webPasswordHash = hash.hash;
            settings.webPasswordSalt = hash.salt;
            return true;
        });
        if (wrong) { fail(request, 403, "the current password is wrong"); return; }
        if (!saved) { fail(request, 500, store_.error()); return; }
        // Every other session ends; this one logs in again.
        sessions_.clear();
        int retryAfter = 0;
        const std::string token = sessions_.login(true, now, retryAfter);
        evhttp_add_header(evhttp_request_get_output_headers(request), "Set-Cookie",
                          ("sid=" + token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=43200").c_str());
        if (hooks_.settingsChanged) hooks_.settingsChanged();
        reply(request, 200, {{"ok", true}});
        return;
    }
    if (path == "/api/action" && post) {
        json in;
        if (!body(request, in) || !in.value("action", json()).is_string()) { fail(request, 400, "action missing"); return; }
        const std::string problem = hooks_.action ? hooks_.action(in["action"].get<std::string>(), in) : "not available";
        if (!problem.empty()) { fail(request, 400, problem); return; }
        reply(request, 200, {{"ok", true}});
        return;
    }
    fail(request, 404, "not found");
}
}

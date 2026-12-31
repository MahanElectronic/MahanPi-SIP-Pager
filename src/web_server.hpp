#pragma once
// The small web panel: libevent's HTTP server on its own thread, the page from
// /opt/sippager/web, and a JSON API behind the login (auth.hpp).
//
//   POST /api/login {password}        POST /api/logout       GET /api/session
//   GET  /api/status                  GET  /api/log
//   GET  /api/settings                POST /api/settings {sections to change}
//   POST /api/password {current, new}
//   POST /api/action {action: test|clear|register|reboot, alert}
//
// Every POST needs "Content-Type: application/json" and "X-Pager: 1": a page
// of another site cannot send those without the browser asking first, and
// this server never says yes, so another site cannot act with the cookie.
#include "auth.hpp"
#include "call_log.hpp"
#include "config.hpp"
#include <atomic>
#include <functional>
#include <string>
#include <thread>

struct event_base;
struct evhttp;
struct evhttp_request;
struct event;

namespace web {
struct Hooks {
    std::function<nlohmann::json()> status;                       // any thread
    std::function<void()> settingsChanged;                        // the store has new settings
    // An action of the panel; returns an error text, empty when done.
    std::function<std::string(const std::string& action, const nlohmann::json& body)> action;
};

class Server {
public:
    Server(config::Store& store, CallLog& log, Hooks hooks, std::string root);
    ~Server();
    bool start(int port, std::string& error);
    void stop();
private:
    static void handle(evhttp_request* request, void* self);
    static void wake(int fd, short what, void* self);
    void route(evhttp_request* request);
    void file(evhttp_request* request, const std::string& name, const char* type);
    bool loggedIn(evhttp_request* request);

    config::Store& store_;
    CallLog& log_;
    Hooks hooks_;
    std::string root_;
    auth::Sessions sessions_;
    event_base* base_ = nullptr;
    evhttp* http_ = nullptr;
    event* wakeEvent_ = nullptr;
    int wakePipe_[2] = {-1, -1};
    std::thread thread_;
};
}

#include "mqtt.hpp"
#include <MQTTAsync.h>
#include <chrono>
#include <condition_variable>
#include <cstring>

namespace mqtt {

namespace {
const char* orNull(const std::string& text) { return text.empty() ? nullptr : text.c_str(); }
// A disconnect that finished (or failed): stop() stops waiting.
struct Done {
    std::mutex mutex;
    std::condition_variable cv;
    bool done = false;
};
void finish(void* context) {
    auto* d = static_cast<Done*>(context);
    std::lock_guard<std::mutex> lock(d->mutex);
    d->done = true;
    d->cv.notify_all();
}
std::string reason(int code, const char* message) {
    if (message && *message) return message;
    const char* text = MQTTAsync_strerror(code);
    return text ? text : "error " + std::to_string(code);
}
}

// The library's callbacks, with the exact types it calls.
struct Callbacks {
    static Client* self(void* context) { return static_cast<Client*>(context); }

    static void connected(void* context, char* cause) {
        (void)cause;
        Client* c = self(context);
        if (c->stopping_) return;
        // On every connect and reconnect: subscribe (the retained patient comes
        // at once) and say "online".
        MQTTAsync_responseOptions subscribe = MQTTAsync_responseOptions_initializer;
        subscribe.context = c;
        subscribe.onFailure = subscribeFailed;
        MQTTAsync_subscribe(c->handle_, c->options_.topic.c_str(), 1, &subscribe);
        if (!c->options_.statusTopic.empty()) {
            MQTTAsync_responseOptions send = MQTTAsync_responseOptions_initializer;
            MQTTAsync_send(c->handle_, c->options_.statusTopic.c_str(), 6, "online", 1, 1, &send);
        }
        c->setState(Client::State::Connected);
    }
    static void connectFailed(void* context, MQTTAsync_failureData* response) {
        Client* c = self(context);
        if (c->stopping_) return;
        c->setState(Client::State::Failed, response ? reason(response->code, response->message) : "connect failed");
    }
    static void subscribeFailed(void* context, MQTTAsync_failureData* response) {
        Client* c = self(context);
        if (c->stopping_) return;
        c->setState(Client::State::Failed, "subscribe: " + (response ? reason(response->code, response->message) : std::string("refused")));
    }
    static void connectionLost(void* context, char* cause) {
        Client* c = self(context);
        if (c->stopping_) return;
        // automaticReconnect: the library connects again by itself.
        c->setState(Client::State::Connecting, cause && *cause ? cause : "connection lost");
    }
    static int messageArrived(void* context, char* topicName, int topicLen, MQTTAsync_message* message) {
        Client* c = self(context);
        const std::string topic = topicLen > 0 ? std::string(topicName, static_cast<size_t>(topicLen)) : std::string(topicName);
        const std::string payload(static_cast<const char*>(message->payload), static_cast<size_t>(message->payloadlen));
        MQTTAsync_freeMessage(&message);
        MQTTAsync_free(topicName);
        if (!c->stopping_ && topic == c->options_.topic && c->onPatient) c->onPatient(payload);
        return 1;
    }
};

Client::~Client() { stop(); }

bool Client::publish(const std::string& topic, const std::string& payload, bool retained) {
    if (!handle_ || topic.empty() || state_.load() != State::Connected) return false;
    MQTTAsync_responseOptions send = MQTTAsync_responseOptions_initializer;
    return MQTTAsync_send(handle_, topic.c_str(), static_cast<int>(payload.size()), payload.empty() ? nullptr : payload.data(), 1,
                          retained ? 1 : 0, &send) == MQTTASYNC_SUCCESS;
}

std::string Client::error() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return error_;
}

void Client::setState(State state, const std::string& error) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        error_ = error;
    }
    state_ = state;
    if (onState) onState();
}

bool Client::start(const Options& options) {
    stop();
    options_ = options;
    stopping_ = false;
    MQTTAsync_createOptions create = MQTTAsync_createOptions_initializer;
    create.MQTTVersion = MQTTVERSION_3_1_1;
    MQTTAsync handle = nullptr;
    const int rc = MQTTAsync_createWithOptions(&handle, options_.uri.c_str(), options_.clientId.c_str(),
                                               MQTTCLIENT_PERSISTENCE_NONE, nullptr, &create);
    if (rc != MQTTASYNC_SUCCESS) {
        setState(State::Failed, reason(rc, nullptr));
        return false;
    }
    handle_ = handle;
    MQTTAsync_setCallbacks(handle, this, Callbacks::connectionLost, Callbacks::messageArrived, nullptr);
    MQTTAsync_setConnected(handle, this, Callbacks::connected);
    connect();
    return true;
}

void Client::connect() {
    if (!handle_) return;
    MQTTAsync_connectOptions connect = MQTTAsync_connectOptions_initializer;
    connect.keepAliveInterval = 30;
    connect.cleansession = 1;
    connect.connectTimeout = 10;
    connect.automaticReconnect = 1;
    connect.minRetryInterval = 2;
    connect.maxRetryInterval = 60;
    connect.username = orNull(options_.username);
    connect.password = orNull(options_.password);
    connect.context = this;
    connect.onFailure = Callbacks::connectFailed;
    MQTTAsync_willOptions will = MQTTAsync_willOptions_initializer;
    if (!options_.statusTopic.empty()) {
        will.topicName = options_.statusTopic.c_str();
        will.message = "offline";
        will.retained = 1;
        will.qos = 1;
        connect.will = &will;
    }
    MQTTAsync_SSLOptions ssl = MQTTAsync_SSLOptions_initializer;
    if (options_.uri.compare(0, 6, "ssl://") == 0) {
        ssl.trustStore = orNull(options_.caFile);   // none: the system's certificates
        ssl.enableServerCertAuth = 1;
        ssl.verify = 1;                             // the certificate must name the host
        connect.ssl = &ssl;
    }
    setState(State::Connecting);
    const int rc = MQTTAsync_connect(static_cast<MQTTAsync>(handle_), &connect);
    if (rc != MQTTASYNC_SUCCESS) setState(State::Failed, reason(rc, nullptr));
}

void Client::retry() {
    if (handle_ && state_ == State::Failed && !MQTTAsync_isConnected(static_cast<MQTTAsync>(handle_))) connect();
}

void Client::stop() {
    if (!handle_) return;
    MQTTAsync handle = static_cast<MQTTAsync>(handle_);
    stopping_ = true;
    if (MQTTAsync_isConnected(handle)) {
        if (!options_.statusTopic.empty()) {
            MQTTAsync_responseOptions send = MQTTAsync_responseOptions_initializer;
            MQTTAsync_send(handle, options_.statusTopic.c_str(), 7, "offline", 1, 1, &send);
        }
        // Wait for the disconnect (it sends "offline" first) for up to 2 s.
        Done done;
        MQTTAsync_disconnectOptions disconnect = MQTTAsync_disconnectOptions_initializer;
        disconnect.timeout = 1500;
        disconnect.context = &done;
        disconnect.onSuccess = [](void* context, MQTTAsync_successData*) { finish(context); };
        disconnect.onFailure = [](void* context, MQTTAsync_failureData*) { finish(context); };
        if (MQTTAsync_disconnect(handle, &disconnect) == MQTTASYNC_SUCCESS) {
            std::unique_lock<std::mutex> lock(done.mutex);
            done.cv.wait_for(lock, std::chrono::milliseconds(2000), [&] { return done.done; });
        }
    }
    MQTTAsync_destroy(&handle);
    handle_ = nullptr;
    state_ = State::Off;
    std::lock_guard<std::mutex> lock(mutex_);
    error_.clear();
}

}

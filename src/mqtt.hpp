#pragma once
// The patient from the nurse call server, by MQTT: nobody types anything on
// the pager. The server publishes the patient of each bed, retained, on
//   sippager/<extension>/patient        (mqtt.topic)
// as the JSON of patient.hpp; an empty message discharges the patient. The
// pager keeps the last one in patient.json, so it is shown after a restart
// even before the broker answers. The broker is the SIP server's host unless
// mqtt.host names another, so a pager that calls already finds it. The pager
// publishes "online" (retained) on sippager/<extension>/status, and the
// broker publishes "offline" for it when it goes away (its will).
// What was wrong with the last patient (field names and the reason, never
// a value) is retained on sippager/<extension>/error; a good one clears it.
//
// Paho MQTT C (libpaho-mqtt3as), as in the network audio panel. Its
// callbacks run on the library's thread: onPatient and onState must hand
// over to the Qt thread.
#include <atomic>
#include <functional>
#include <mutex>
#include <string>

namespace mqtt {

// The broker's host: mqttHost, or else the host of the SIP server
// ("sip:pbx.local:5060;transport=udp" gives "pbx.local", "[fd00::1]:5060"
// gives "fd00::1").
inline std::string brokerHost(const std::string& mqttHost, const std::string& sipServer) {
    if (!mqttHost.empty()) return mqttHost;
    std::string host = sipServer;
    for (const char* scheme : {"sips:", "sip:"})
        if (host.compare(0, std::string(scheme).size(), scheme) == 0) host.erase(0, std::string(scheme).size());
    const size_t at = host.rfind('@');
    if (at != std::string::npos) host.erase(0, at + 1);
    const size_t params = host.find_first_of(";?");
    if (params != std::string::npos) host.erase(params);
    if (!host.empty() && host[0] == '[') {
        const size_t close = host.find(']');
        return close == std::string::npos ? std::string() : host.substr(1, close - 1);
    }
    const size_t colon = host.find(':');
    if (colon != std::string::npos && host.find(':', colon + 1) == std::string::npos) host.erase(colon);
    return host;
}

// The topic with {extension} and {serial} put in; empty when one of them is
// needed and not known yet.
inline std::string topic(std::string pattern, const std::string& extension, const std::string& serial) {
    const std::pair<const char*, const std::string*> fields[] = {{"{extension}", &extension}, {"{serial}", &serial}};
    for (const auto& [name, value] : fields) {
        for (size_t at = pattern.find(name); at != std::string::npos; at = pattern.find(name, at)) {
            if (value->empty()) return {};
            pattern.replace(at, std::string(name).size(), *value);
            at += value->size();
        }
    }
    return pattern;
}

// "tcp://host:1883" or "ssl://host:8883"; port 0 is the usual one.
inline std::string uri(const std::string& host, int port, bool tls) {
    if (host.empty()) return {};
    const std::string shown = host.find(':') != std::string::npos ? "[" + host + "]" : host;
    return std::string(tls ? "ssl://" : "tcp://") + shown + ":" + std::to_string(port > 0 ? port : tls ? 8883 : 1883);
}

class Client {
public:
    struct Options {
        std::string uri, clientId, username, password, caFile;
        std::string topic;         // the patient
        std::string statusTopic;   // "online" / "offline"; empty: none
        std::string errorTopic;    // what was wrong with the last patient; empty: none
        bool operator==(const Options& o) const {
            return uri == o.uri && clientId == o.clientId && username == o.username && password == o.password &&
                   caFile == o.caFile && topic == o.topic && statusTopic == o.statusTopic && errorTopic == o.errorTopic;
        }
        bool operator!=(const Options& o) const { return !(*this == o); }
    };
    enum class State { Off, Connecting, Connected, Failed };

    // On the library's thread.
    std::function<void(const std::string& payload)> onPatient;
    std::function<void()> onState;

    Client() = default;
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // Connects with these options (stop() first when running). False when
    // the library refused them (error() says why).
    bool start(const Options& options);
    // "offline", then disconnects. Waits at most about 2 s.
    void stop();
    // After a failed first connect: try again (a lost connection is tried
    // again by the library itself).
    void retry();
    // Sends a message (QoS 1) when connected; an empty retained message
    // clears the topic's retained one. False when not sent.
    bool publish(const std::string& topic, const std::string& payload, bool retained);
    bool running() const { return handle_ != nullptr; }
    const Options& options() const { return options_; }
    State state() const { return state_.load(); }
    std::string error() const;

private:
    friend struct Callbacks;
    void setState(State state, const std::string& error = {});
    void connect();
    void* handle_ = nullptr;
    Options options_;
    std::atomic<State> state_{State::Off};
    std::atomic<bool> stopping_{false};
    mutable std::mutex mutex_;
    std::string error_;
};

}

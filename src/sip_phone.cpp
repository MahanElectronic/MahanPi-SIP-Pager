#include "sip_phone.hpp"
#include <algorithm>
#include <filesystem>
#include <bctoolbox/list.h>
#include <bctoolbox/port.h>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <linphone/core.h>
#include <linphone/factory.h>
#include <thread>

namespace sip {
namespace {
Phone* gPhone = nullptr;   // the one phone: linphone's callbacks find it here

std::string lower(std::string value) {
    for (char& ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return value;
}
void onCallState(LinphoneCore*, LinphoneCall* call, LinphoneCallState state, const char*) {
    if (gPhone && call) gPhone->handleCall(call, state);
}
void onRegistration(LinphoneCore*, LinphoneProxyConfig*, LinphoneRegistrationState state, const char* message) {
    if (gPhone) gPhone->handleRegistration(state, message);
}
bool keepsAudio(LinphoneCallState state) {
    return state == LinphoneCallConnected || state == LinphoneCallStreamsRunning ||
           state == LinphoneCallUpdating || state == LinphoneCallUpdatedByRemote ||
           state == LinphoneCallEarlyUpdating || state == LinphoneCallEarlyUpdatedByRemote;
}
}

Phone::Phone() { gPhone = this; }
Phone::~Phone() {
    stop();
    if (gPhone == this) gPhone = nullptr;
}

void Phone::emit(Event event, const std::string& text) {
    if (onEvent) onEvent(event, text);
}

bool Phone::apply(const config::Settings& settings) {
    settings_ = settings;
    if (!core_) {
        // Linphone must not look for PulseAudio: ALSA straight to the codec.
        setenv("PULSE_RUNTIME_PATH", "/nonexistent", 1);
        setenv("PULSE_CLIENTCONFIG", "/nonexistent", 1);
        linphone_logging_service_set_log_level(linphone_logging_service_get(), LinphoneLogLevelWarning);
        LinphoneFactory* factory = linphone_factory_get();
        LinphoneCoreCbs* callbacks = linphone_factory_create_core_cbs(factory);
        linphone_core_cbs_set_call_state_changed(callbacks, onCallState);
        linphone_core_cbs_set_registration_state_changed(callbacks, onRegistration);
        // No configuration file: nothing (the password included) is written by linphone.
        // linphone keeps its database in $HOME/.local/share/linphone and does not
        // start its core without that folder (sippager.service sets HOME).
        if (const char* home = getenv("HOME")) {
            std::error_code ignored;
            std::filesystem::create_directories(std::string(home) + "/.local/share/linphone", ignored);
        }
        core_ = linphone_factory_create_core_3(factory, nullptr, nullptr, nullptr);
        if (!core_) {
            linphone_core_cbs_unref(callbacks);
            error_ = "linphone could not start";
            return false;
        }
        linphone_core_add_callbacks(core_, callbacks);
        linphone_core_cbs_unref(callbacks);
        linphone_core_set_user_agent(core_, "MahanPi-SIP-Pager", "2.0");
        linphone_core_enable_video_capture(core_, FALSE);
        linphone_core_enable_video_display(core_, FALSE);
        linphone_core_set_max_calls(core_, 2);
        linphone_core_set_nortp_timeout(core_, 30);
        linphone_core_set_audio_port_range(core_, 7078, 7128);
        linphone_core_enable_adaptive_rate_control(core_, TRUE);
        linphone_core_set_audio_jittcomp(core_, 120);
        linphone_core_enable_audio_adaptive_jittcomp(core_, TRUE);
        // The board's kernel has no IPv6: with it on, no SIP socket opened
        // ("Address family not supported", test bench 2026-12-31).
        linphone_core_enable_ipv6(core_, FALSE);
        LinphoneTransports* transports = linphone_factory_create_transports(factory);
        linphone_transports_set_udp_port(transports, 5060);
        linphone_transports_set_tcp_port(transports, 5060);
        linphone_transports_set_tls_port(transports, LC_SIP_TRANSPORT_RANDOM);
        linphone_core_set_transports(core_, transports);
        linphone_transports_unref(transports);
        if (linphone_core_start(core_) != 0) {
            linphone_core_unref(core_);
            core_ = nullptr;
            error_ = "linphone could not start its core";
            return false;
        }
    }
    setupAudio(settings);
    setupAccount(settings);
    return true;
}

void Phone::setupAudio(const config::Settings& s) {
    // The sound card: the setting, else the board's codec ("ALSA: V3s Audio
    // Codec"), else linphone's own choice.
    std::string playback = s.playbackDevice, capture = s.captureDevice;
    if (playback.empty() || capture.empty()) {
        std::string codec;
        for (const std::string& device : soundDevices()) {
            if (device.rfind("ALSA", 0) != 0) continue;
            if (codec.empty() || device.find("Codec") != std::string::npos || device.find("V3s") != std::string::npos) codec = device;
        }
        if (playback.empty()) playback = codec;
        if (capture.empty()) capture = codec;
    }
    if (!playback.empty() && linphone_core_set_playback_device(core_, playback.c_str()) != 0)
        std::cerr << "SIP: no playback device " << playback << std::endl;
    if (!playback.empty()) linphone_core_set_ringer_device(core_, playback.c_str());
    if (!capture.empty() && linphone_core_set_capture_device(core_, capture.c_str()) != 0)
        std::cerr << "SIP: no capture device " << capture << std::endl;
    // Loudness is the codec's mixer (audio.speaker_volume, mic_volume).
    linphone_core_set_playback_gain_db(core_, 0);
    linphone_core_set_mic_gain_db(core_, 0);
    linphone_core_enable_echo_cancellation(core_, s.echoCancellation ? TRUE : FALSE);

    bctbx_list_t* types = linphone_core_get_audio_payload_types(core_);
    for (bctbx_list_t* item = types; item; item = bctbx_list_next(item)) {
        auto* type = static_cast<LinphonePayloadType*>(bctbx_list_get_data(item));
        const std::string mime = linphone_payload_type_get_mime_type(type);
        bool wanted = false;
        for (const auto& codec : s.codecs) wanted = wanted || lower(codec) == lower(mime);
        linphone_payload_type_enable(type, wanted ? TRUE : FALSE);
    }
    // Each call hands out new payload type objects: unref them with the list.
    bctbx_list_free_with_data(types, [](void* type) { linphone_payload_type_unref(static_cast<LinphonePayloadType*>(type)); });
}

void Phone::setupAccount(const config::Settings& s) {
    const bool wanted = s.sipEnabled && !s.server.empty() && !s.username.empty();
    const std::string key = wanted ? s.server + "|" + std::to_string(s.port) + "|" + s.transport + "|" + s.username + "|" +
                                         s.password + "|" + s.displayName + "|" + std::to_string(s.registerExpires)
                                   : std::string();
    if (key == accountKey_) return;
    accountKey_ = key;
    linphone_core_clear_proxy_config(core_);
    linphone_core_clear_all_auth_info(core_);
    registration_ = Registration::Off;
    registrationMessage_.clear();
    if (!wanted) { emit(Event::RegistrationChanged); return; }

    LinphoneAuthInfo* auth = linphone_auth_info_new(s.username.c_str(), nullptr, s.password.c_str(), nullptr, nullptr, nullptr);
    linphone_core_add_auth_info(core_, auth);
    linphone_auth_info_unref(auth);

    LinphoneProxyConfig* proxy = linphone_core_create_proxy_config(core_);
    LinphoneAddress* identity = linphone_address_new(("sip:" + s.username + "@" + hostOf(s.server)).c_str());
    if (!identity) {
        linphone_proxy_config_unref(proxy);
        registration_ = Registration::Failed;
        registrationMessage_ = "bad SIP identity";
        emit(Event::RegistrationChanged);
        return;
    }
    if (!s.displayName.empty()) linphone_address_set_display_name(identity, s.displayName.c_str());
    linphone_proxy_config_set_identity_address(proxy, identity);
    linphone_address_unref(identity);
    linphone_proxy_config_set_server_addr(proxy, serverAddress(s).c_str());
    linphone_proxy_config_set_expires(proxy, s.registerExpires);
    linphone_proxy_config_enable_register(proxy, TRUE);
    if (linphone_core_add_proxy_config(core_, proxy) == 0) {
        linphone_core_set_default_proxy_config(core_, proxy);
        registration_ = Registration::Progress;
    } else {
        registration_ = Registration::Failed;
        registrationMessage_ = "the SIP account was refused";
    }
    linphone_proxy_config_unref(proxy);
    emit(Event::RegistrationChanged);
}

void Phone::iterate() {
    if (!core_) return;
    if (toAnswer_) {
        LinphoneCall* call = toAnswer_;
        toAnswer_ = nullptr;
        if (linphone_call_get_state(call) != LinphoneCallIncomingReceived) {
            // The caller gave up.
        } else if (outgoing_) {
            // A nurse call was dialled in the meantime: it has the line.
            linphone_call_decline(call, LinphoneReasonBusy);
            emit(Event::PageDeclined, pagePeer_);
        } else {
            if (linphone_call_accept(call) == 0) {
                page_ = linphone_call_ref(call);
                pageSince_ = time(nullptr);
                emit(Event::PageStarted, pagePeer_);
            }
        }
        linphone_call_unref(call);
    }
    linphone_core_iterate(core_);
}

void Phone::stop() {
    if (!core_) return;
    linphone_core_terminate_all_calls(core_);
    for (const bctbx_list_t* item = linphone_core_get_proxy_config_list(core_); item; item = bctbx_list_next(item)) {
        auto* proxy = static_cast<LinphoneProxyConfig*>(bctbx_list_get_data(item));
        linphone_proxy_config_edit(proxy);
        linphone_proxy_config_enable_register(proxy, FALSE);
        linphone_proxy_config_done(proxy);
    }
    for (int i = 0; i < 25; ++i) {    // half a second for the BYEs and the unregister
        linphone_core_iterate(core_);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    for (LinphoneCall** call : {&outgoing_, &page_, &toAnswer_})
        if (*call) { linphone_call_unref(*call); *call = nullptr; }
    linphone_core_stop(core_);
    linphone_core_unref(core_);
    core_ = nullptr;
    accountKey_.clear();
    registration_ = Registration::Off;
}

bool Phone::dial(const std::string& extension) {
    error_.clear();
    if (!core_) { error_ = "SIP is not running"; return false; }
    if (outgoing_) { error_ = "a call is already placed"; return false; }
    const std::string address = dialAddress(settings_, extension);
    LinphoneCall* call = linphone_core_invite(core_, address.c_str());
    if (!call) { error_ = "cannot call " + address; return false; }
    outgoing_ = linphone_call_ref(call);
    outgoingConnected_ = false;
    return true;
}

void Phone::hangupOutgoing() {
    if (outgoing_) linphone_call_terminate(outgoing_);
}

void Phone::hangupPage() {
    if (page_) linphone_call_terminate(page_);
}

void Phone::hangupAll() {
    if (core_) linphone_core_terminate_all_calls(core_);
}

bool Phone::audioActive() const {
    if (!core_) return false;
    for (const bctbx_list_t* item = linphone_core_get_calls(core_); item; item = bctbx_list_next(item)) {
        auto* call = static_cast<LinphoneCall*>(bctbx_list_get_data(item));
        if (keepsAudio(linphone_call_get_state(call))) return true;
    }
    return false;
}

std::vector<std::string> Phone::soundDevices() const {
    std::vector<std::string> names;
    if (!core_) return names;
    bctbx_list_t* list = linphone_core_get_sound_devices_list(core_);
    for (bctbx_list_t* item = list; item; item = bctbx_list_next(item))
        if (const char* name = static_cast<const char*>(bctbx_list_get_data(item))) names.push_back(name);
    // The list only: the names stay linphone's (the same pointers on every
    // call; freeing them was a double free at each start on the pager).
    bctbx_list_free(list);
    return names;
}

void Phone::handleCall(_LinphoneCall* call, int stateValue) {
    const auto state = static_cast<LinphoneCallState>(stateValue);
    if (call == outgoing_) {
        if (state == LinphoneCallOutgoingRinging || state == LinphoneCallOutgoingEarlyMedia) {
            emit(Event::OutgoingRinging);
        } else if ((state == LinphoneCallConnected || state == LinphoneCallStreamsRunning) && !outgoingConnected_) {
            outgoingConnected_ = true;
            emit(Event::OutgoingConnected);
        } else if (state == LinphoneCallEnd || state == LinphoneCallError || state == LinphoneCallReleased) {
            const std::string reason = linphone_reason_to_string(linphone_call_get_reason(call));
            linphone_call_unref(outgoing_);
            outgoing_ = nullptr;
            emit(Event::OutgoingEnded, reason);
        }
        return;
    }
    if (call == page_) {
        if (state == LinphoneCallEnd || state == LinphoneCallError || state == LinphoneCallReleased) {
            linphone_call_unref(page_);
            page_ = nullptr;
            emit(Event::PageEnded, pagePeer_);
        }
        return;
    }
    if (state != LinphoneCallIncomingReceived) return;
    const LinphoneAddress* remote = linphone_call_get_remote_address(call);
    const char* user = remote ? linphone_address_get_username(remote) : nullptr;
    const char* domain = remote ? linphone_address_get_domain(remote) : nullptr;
    const std::string caller = user ? user : "";
    const bool busy = outgoing_ || page_ || toAnswer_;
    if (busy || !callerAllowed(settings_, caller, domain ? domain : "")) {
        linphone_call_decline(call, busy ? LinphoneReasonBusy : LinphoneReasonDeclined);
        emit(Event::PageDeclined, caller);
        return;
    }
    // Answered on the next iterate(), outside linphone's own callback.
    toAnswer_ = linphone_call_ref(call);
    pagePeer_ = caller;
}

void Phone::handleRegistration(int stateValue, const char* message) {
    switch (static_cast<LinphoneRegistrationState>(stateValue)) {
    case LinphoneRegistrationOk: registration_ = Registration::Ok; break;
    case LinphoneRegistrationProgress: registration_ = Registration::Progress; break;
    case LinphoneRegistrationFailed: registration_ = Registration::Failed; break;
    default: registration_ = Registration::Off; break;
    }
    registrationMessage_ = message ? message : "";
    emit(Event::RegistrationChanged);
}
}

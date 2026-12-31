#pragma once
// The door lamp over the room's door: green, yellow and red, each lit or
// dark (the IO board's J6 T1-T3, open collector; the user, 2026-12-31). Pure
// logic with the time passed in, so tests/ can check every case on a PC;
// app.cpp sets the GPIO lines (gpio_out.hpp).
//
// Each call has a colour and a pattern (settings, lamp section). Each colour
// shows the pattern of the highest call on that uses it (CPR, WC, Pillow,
// Call): CPR and a bed call both red: red blinks fast; a WC call and a bed
// call: yellow blinks and red is steady, so the corridor sees both.
//
// The lamp does not need the network: a call lights it even when SIP is down.
#include "config.hpp"

namespace door_lamp {
using config::Alert;
using config::LampColor;
using config::LampPattern;

struct Lights {
    bool green = false, yellow = false, red = false;
    bool operator==(const Lights& o) const { return green == o.green && yellow == o.yellow && red == o.red; }
    bool operator!=(const Lights& o) const { return !(*this == o); }
};

// `quarter`: quarter seconds since the lamp's pattern last changed, so a new
// call lights at once. Slow: 1 s on, 1 s off. Fast: 0.25 s on, 0.25 s off.
inline bool lit(LampPattern pattern, long quarter) {
    switch (pattern) {
    case LampPattern::Steady: return true;
    case LampPattern::Slow: return (quarter / 4) % 2 == 0;
    case LampPattern::Fast: return quarter % 2 == 0;
    }
    return true;
}

// The pattern each colour shows for the calls that are on; a colour no call
// uses is dark (`used` false).
struct Plan {
    bool used[4] = {false, false, false, false};        // by LampColor
    LampPattern pattern[4] = {};
    bool operator==(const Plan& o) const {
        for (int c = 0; c < 4; ++c)
            if (used[c] != o.used[c] || (used[c] && pattern[c] != o.pattern[c])) return false;
        return true;
    }
    bool operator!=(const Plan& o) const { return !(*this == o); }
};

inline Plan plan(const bool on[config::kAlertCount], const config::LampLook looks[config::kAlertCount]) {
    Plan p;
    for (int i = config::kAlertCount - 1; i >= 0; --i) {     // the highest call first
        if (!on[i]) continue;
        const int c = static_cast<int>(looks[i].color);
        if (looks[i].color == LampColor::None || p.used[c]) continue;
        p.used[c] = true;
        p.pattern[c] = looks[i].pattern;
    }
    return p;
}

inline Lights lights(const Plan& p, long quarter) {
    const auto one = [&](LampColor color) {
        const int c = static_cast<int>(color);
        return p.used[c] && lit(p.pattern[c], quarter);
    };
    Lights l;
    l.green = one(LampColor::Green);
    l.yellow = one(LampColor::Yellow);
    l.red = one(LampColor::Red);
    return l;
}
}

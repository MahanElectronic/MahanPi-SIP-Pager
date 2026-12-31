#pragma once
// How bright the screen is now. Pure logic with the time passed in, so
// tests/ can check every case on a PC; app.cpp sets /sys/class/backlight.
//
// By day: full, and dimBrightness after dimAfterSeconds with nothing going on
// (a call, a page, the menu or the details keep it bright).
// At night (the user, 2026-12-31: 22:00 to 06:00): nightBrightness, and only
// a key makes it bright, for nightWakeSeconds after the last key; a call or a
// page does not, so the patient can sleep. While the clock is not set (before
// 2025, no RTC time and no network yet) it is day.
#include "config.hpp"
#include <ctime>

namespace backlight {

// Minute of the day `minute` (0-1439) is in [start, end); the span may pass
// midnight. start == end: never.
inline bool inSpan(int minute, int start, int end) {
    if (start == end) return false;
    if (start < end) return minute >= start && minute < end;
    return minute >= start || minute < end;
}

struct Clock {
    bool known = false;     // the year is 2025 or later
    int minute = 0;         // local time, minutes after midnight
};

inline Clock localClock(time_t now) {
    Clock clock;
    struct tm local {};
    if (!localtime_r(&now, &local)) return clock;
    clock.known = local.tm_year + 1900 >= 2025;
    clock.minute = local.tm_hour * 60 + local.tm_min;
    return clock;
}

inline bool night(const config::Settings& s, const Clock& clock) {
    return s.nightEnabled && clock.known &&
           inSpan(clock.minute, config::clockMinutes(s.nightStart), config::clockMinutes(s.nightEnd));
}

// `lastActivity`: the last key, call, page or menu use; `lastKey`: the last key.
inline int level(const config::Settings& s, const Clock& clock, time_t now, time_t lastActivity, time_t lastKey) {
    if (night(s, clock))
        return lastKey && now - lastKey < s.nightWakeSeconds ? s.brightness : s.nightBrightness;
    if (s.dimAfterSeconds > 0 && now - lastActivity >= s.dimAfterSeconds) return s.dimBrightness;
    return s.brightness;
}
}

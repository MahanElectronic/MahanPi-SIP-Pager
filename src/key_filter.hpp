#pragma once
// Steadies the pager's keys. They are a resistor ladder on the V3s LRADC (one
// ADC): pressing a key moves the voltage through the other keys' ranges, and
// a worn key or two keys pressed together can change the code in the middle
// of a press, and a weak key opens for a moment while it is held (test
// bench, 6.12, 2026-12-31: Done held gave 0.54 to 0.95 V; three presses of
// Call came as six, with gaps of 40 to 300 ms; a 7 ms code 103 came after
// Done was let go).
//
// One press is everything from the first key down until no key has been down
// for `settle` ms. Its key is the first code that stays down `debounce` ms;
// any other code in the same press is ignored, and short gaps do not end it.
//   raw events -> raw(); every 20 ms -> tick(); both hand out steady events.
#include <cstdint>
#include <vector>

namespace keys {

struct Steady {
    int code;
    bool pressed;
};

class Filter {
public:
    void configure(int debounceMs, int settleMs) {
        debounce_ = debounceMs < 0 ? 0 : debounceMs;
        settle_ = settleMs < 0 ? 0 : settleMs;
    }

    // A key event from the kernel at `now` (steady clock, ms).
    void raw(int code, bool pressed, int64_t now, std::vector<Steady>& out) {
        tick(now, out);
        if (pressed) {
            down_ = code;
            releasedAt_ = -1;
            active_ = true;
            if (accepted_ < 0) {        // still choosing this press's key
                candidate_ = code;
                candidateAt_ = now;
            }
        } else if (code == down_) {
            down_ = -1;
            releasedAt_ = now;
            if (accepted_ < 0) candidate_ = -1;   // too short to be a press
        }
        tick(now, out);
    }

    void tick(int64_t now, std::vector<Steady>& out) {
        if (accepted_ < 0 && candidate_ >= 0 && down_ == candidate_ && now - candidateAt_ >= debounce_) {
            accepted_ = candidate_;
            candidate_ = -1;
            out.push_back({accepted_, true});
        }
        if (active_ && down_ < 0 && releasedAt_ >= 0 && now - releasedAt_ >= settle_) {
            if (accepted_ >= 0) out.push_back({accepted_, false});
            accepted_ = candidate_ = -1;
            releasedAt_ = -1;
            active_ = false;
        }
    }

    bool busy() const { return active_; }

private:
    int debounce_ = 50, settle_ = 350;
    int down_ = -1;             // the raw key down now
    int candidate_ = -1;        // the key that may become this press's key
    int64_t candidateAt_ = 0;
    int accepted_ = -1;         // this press's key, once steady
    int64_t releasedAt_ = -1;   // when the last raw key went up
    bool active_ = false;       // a press is going on
};

}

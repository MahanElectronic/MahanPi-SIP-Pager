#pragma once
// Gregorian to Jalali (Solar Hijri) dates, exact for the years 1 to 3177 AP:
// the 33-year cycle with its break years (the jalaali-js algorithm of Behrooz
// Daneshvar, MIT licence). The old pager's own sum of days was a day off in
// some years.
namespace jalali {
struct Date { int year, month, day; };

namespace detail {
// JavaScript's ~~(a / b) and a - ~~(a / b) * b: C++ divides the same way.
inline int div(int a, int b) { return a / b; }
inline int mod(int a, int b) { return a - a / b * b; }

struct Year { int leap, gy, march; };
inline Year cal(int jy) {
    static const int breaks[] = {-61, 9, 38, 199, 426, 686, 756, 818, 1111, 1181, 1210,
                                 1635, 2060, 2097, 2192, 2262, 2324, 2394, 2456, 3178};
    const int count = sizeof(breaks) / sizeof(breaks[0]);
    const int gy = jy + 621;
    int leapJ = -14, jp = breaks[0], jump = 0;
    for (int i = 1; i < count; ++i) {
        const int jm = breaks[i];
        jump = jm - jp;
        if (jy < jm) break;
        leapJ = leapJ + div(jump, 33) * 8 + div(mod(jump, 33), 4);
        jp = jm;
    }
    int n = jy - jp;
    leapJ = leapJ + div(n, 33) * 8 + div(mod(n, 33) + 3, 4);
    if (mod(jump, 33) == 4 && jump - n == 4) leapJ += 1;
    const int leapG = div(gy, 4) - div((div(gy, 100) + 1) * 3, 4) - 150;
    const int march = 20 + leapJ - leapG;
    if (jump - n < 6) n = n - jump + div(jump + 4, 33) * 33;
    int leap = mod(mod(n + 1, 33) - 1, 4);
    if (leap == -1) leap = 4;
    return {leap, gy, march};
}
// Day numbers (Julian day) of Gregorian dates, both ways.
inline int g2d(int gy, int gm, int gd) {
    int d = div((gy + div(gm - 8, 6) + 100100) * 1461, 4) + div(153 * mod(gm + 9, 12) + 2, 5) + gd - 34840408;
    d = d - div(div(gy + 100100 + div(gm - 8, 6), 100) * 3, 4) + 752;
    return d;
}
inline int d2gy(int jdn) {
    int j = 4 * jdn + 139361631;
    j = j + div(div(4 * jdn + 183187720, 146097) * 3, 4) * 4 - 3908;
    const int i = div(mod(j, 1461), 4) * 5 + 308;
    const int gm = mod(div(i, 153), 12) + 1;
    return div(j, 1461) - 100100 + div(8 - gm, 6);
}
}

inline Date fromGregorian(int year, int month, int day) {
    using namespace detail;
    const int jdn = g2d(year, month, day);
    const int gy = d2gy(jdn);
    int jy = gy - 621;
    const Year r = cal(jy);
    int k = jdn - g2d(gy, 3, r.march);
    if (k >= 0) {
        if (k <= 185) return {jy, 1 + div(k, 31), mod(k, 31) + 1};
        k -= 186;
    } else {
        jy -= 1;
        k += 179;
        if (r.leap == 1) k += 1;
    }
    return {jy, 7 + div(k, 30), mod(k, 30) + 1};
}

inline bool leapYear(int jy) { return detail::cal(jy).leap == 0; }
}

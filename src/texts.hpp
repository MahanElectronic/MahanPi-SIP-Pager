#pragma once
// The words of the screen in Persian and English (device.language). Every
// text is written in English in the code; tr() gives its Persian when the
// language is "fa", and the English itself otherwise (and for a text the
// table does not have yet).
#include <string>

namespace texts {
void setLanguage(const std::string& code);   // "fa" or "en"
bool persian();
const char* tr(const char* english);
// Persian digits (and the Persian comma and percent sign) when persian().
std::string digits(const std::string& value);
std::string number(long long value);
// "14:05", "02:15", "1:02:15".
std::string clock(int hours, int minutes);
std::string duration(long long seconds);
// "چهارشنبه ۱۰ دی ۱۴۰۵" or "Wednesday 10 Dey 1405"; the Gregorian date.
std::string jalaliDate(int year, int month, int day, int weekday);
std::string gregorianDate(int year, int month, int day);
const char* weekdayName(int weekday);         // 0 = Sunday, as struct tm
}

#include "texts.hpp"
#include "jalali.hpp"
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace texts {
namespace {
bool gPersian = true;

const std::unordered_map<std::string, const char*>& table() {
    static const std::unordered_map<std::string, const char*> words = {
        // nurse calls
        {"Nurse call", "تماس پرستار"},
        {"Under pillow", "زیر بالشی"},
        {"WC", "سرویس بهداشتی"},
        {"CPR", "کد احیا"},
        {"Call", "تماس"},
        {"Pillow", "بالشی"},
        // call phases
        {"Calling", "در حال شماره‌گیری"},
        {"Ringing", "زنگ می‌خورد"},
        {"Talking", "در حال مکالمه"},
        {"Answered: the nurse is coming", "پاسخ داده شد؛ پرستار در راه است"},
        {"Calling again in", "تماس دوباره تا"},
        {"No extension is set for this call", "برای این تماس داخلی تنظیم نشده"},
        {"Waiting for the SIP server", "در انتظار سرور SIP"},
        {"The line has a page", "خط در حال پیج است"},
        {"To cancel:", "برای لغو:"},
        {"Cancel", "لغو تماس"},
        {"Also on:", "فعال دیگر:"},
        {"seconds", "ثانیه"},
        // keys
        {"Done", "انجام شد"},
        {"CPR Done", "پایان احیا"},
        {"WC cancel", "لغو سرویس"},
        // home
        {"Registered", "ثبت شده"},
        {"Registering", "در حال ثبت"},
        {"Not registered", "ثبت نشده"},
        {"SIP off", "SIP خاموش"},
        {"No network", "بدون شبکه"},
        {"Extension", "داخلی"},
        {"Server", "سرور"},
        {"Address", "نشانی"},
        {"Pages today", "پیج امروز"},
        {"Today", "امروز"},
        {"calls", "تماس"},
        {"pages", "پیج"},
        {"Calls today", "تماس امروز"},
        {"Declined", "رد شده"},
        {"Up", "روشن از"},
        {"Settings file:", "فایل تنظیمات:"},
        {"Not set up", "تنظیم نشده"},
        // paging
        {"Page", "پیج"},
        {"From", "از"},
        {"Speaker on", "بلندگو روشن"},
        // menu
        {"Menu", "منو"},
        {"Speaker volume", "بلندی صدا"},
        {"Microphone", "حساسیت میکروفون"},
        {"Brightness", "روشنایی"},
        {"Theme", "پوسته"},
        {"Classic", "کلاسیک"},
        {"Modern", "مدرن"},
        {"Language", "زبان"},
        {"Network", "شبکه"},
        {"SIP status", "وضعیت SIP"},
        {"Call log", "گزارش تماس‌ها"},
        {"About", "درباره دستگاه"},
        {"Restart", "راه‌اندازی دوباره"},
        {"Shut down", "خاموش کردن"},
        {"Exit", "خروج"},
        {"Next", "بعدی"},
        {"Previous", "قبلی"},
        {"Cancel all", "لغو همه"},
        {"Cancel call", "لغو تماس"},
        {"CPR done", "پایان احیا"},
        {"Cancel WC", "لغو سرویس"},
        {"Volume +", "صدا +"},
        {"Volume −", "صدا −"},
        {"Settings file", "فایل تنظیمات"},
        {"Patient", "بیمار"},
        {"Patient details", "اطلاعات بیمار"},
        {"Admitted", "پذیرش"},
        {"Allergies", "آلرژی"},
        {"Allergy", "آلرژی"},
        {"Sugar", "قند خون"},
        {"Sugar risk", "ریسک قند"},
        {"At risk", "دارد"},
        {"No risk reported", "فاقد گزارش ریسک"},
        {"Could not be read", "خوانده نشد"},
        {"Continued: see the patient's record", "ادامه دارد؛ پروندهٔ بیمار را ببینید"},
        {"Update refused: old patient information", "اطلاعات تازهٔ بیمار رد شد؛ این اطلاعات قبلی است"},
        {"Patient information refused", "اطلاعات بیمار از سرور رد شد"},
        {"Patient information partly unreadable", "بخشی از اطلاعات بیمار خوانده نشد"},
        {"Fall risk", "خطر سقوط"},
        {"High", "زیاد"},
        {"Medium", "متوسط"},
        {"Low", "کم"},
        {"Diet", "رژیم غذایی"},
        {"Note", "توضیح"},
        {"Close", "بستن"},
        {"Patient information is not being updated", "اطلاعات بیمار به‌روز نمی‌شود"},
        {"Connected", "وصل"},
        {"Connecting", "در حال اتصال"},
        {"Not connected", "وصل نیست"},
        {"Off", "خاموش"},
        {"No patient entered", "بیماری ثبت نشده"},
        {"Room", "اتاق"},
        {"Bed", "تخت"},
        {"Doctor", "پزشک"},
        {"No network: nurse calls cannot go out", "شبکه وصل نیست؛ تماس پرستار برقرار نمی‌شود"},
        {"SIP is off: nurse calls cannot go out", "SIP خاموش است؛ تماس پرستار برقرار نمی‌شود"},
        {"SIP is not set up: nurse calls cannot go out", "SIP تنظیم نشده؛ تماس پرستار برقرار نمی‌شود"},
        {"SIP not registered: nurse calls cannot go out", "SIP ثبت نشده؛ تماس پرستار برقرار نمی‌شود"},
        {"OK", "تأیید"},
        {"Back", "بازگشت"},
        {"Change", "تغییر"},
        {"Save", "ذخیره"},
        {"Restart the pager?", "دستگاه دوباره راه‌اندازی شود؟"},
        {"Shut the pager down?", "دستگاه خاموش شود؟"},
        {"Restarting…", "در حال راه‌اندازی دوباره…"},
        {"Shutting down…", "در حال خاموش شدن…"},
        {"Saved", "ذخیره شد"},
        {"Could not save", "ذخیره نشد"},
        {"No calls yet", "هنوز تماسی نیست"},
        {"Web panel", "پنل وب"},
        {"First web password", "رمز اول پنل وب"},
        {"Changed on the web panel", "در پنل وب عوض شده"},
        {"MAC", "MAC"},
        {"Gateway", "دروازه"},
        {"Device", "دستگاه"},
        {"Version", "نسخه"},
        {"Kernel", "کرنل"},
        {"Serial", "سریال"},
        {"User", "کاربر"},
        {"State", "وضعیت"},
        {"Last error", "آخرین خطا"},
        {"Allowed callers", "شماره‌های مجاز پیج"},
        {"Anyone", "همه"},
        {"None", "هیچ‌کدام"},
        // log
        {"answered", "پاسخ داده شد"},
        {"not answered", "بی‌پاسخ"},
        {"failed", "ناموفق"},
        {"cleared", "لغو شد"},
        {"page", "پیج"},
        {"declined", "رد شد"},
    };
    return words;
}
const char* const kWeekdaysFa[] = {"یکشنبه", "دوشنبه", "سه‌شنبه", "چهارشنبه", "پنجشنبه", "جمعه", "شنبه"};
const char* const kWeekdaysEn[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char* const kMonthsFa[] = {"فروردین", "اردیبهشت", "خرداد", "تیر", "مرداد", "شهریور",
                                 "مهر", "آبان", "آذر", "دی", "بهمن", "اسفند"};
const char* const kMonthsEn[] = {"Farvardin", "Ordibehesht", "Khordad", "Tir", "Mordad", "Shahrivar",
                                 "Mehr", "Aban", "Azar", "Dey", "Bahman", "Esfand"};
const char* const kGregorianFa[] = {"ژانویه", "فوریه", "مارس", "آوریل", "مه", "ژوئن",
                                    "ژوئیه", "اوت", "سپتامبر", "اکتبر", "نوامبر", "دسامبر"};
const char* const kGregorianEn[] = {"January", "February", "March", "April", "May", "June",
                                    "July", "August", "September", "October", "November", "December"};
}

void setLanguage(const std::string& code) { gPersian = code != "en"; }
bool persian() { return gPersian; }

const char* tr(const char* english) {
    if (!gPersian) return english;
    const auto& words = table();
    const auto it = words.find(english);
    return it == words.end() ? english : it->second;
}

std::string digits(const std::string& value) {
    if (!gPersian) return value;
    static const char* const persianDigits[] = {"۰", "۱", "۲", "۳", "۴", "۵", "۶", "۷", "۸", "۹"};
    std::string out;
    out.reserve(value.size() * 2);
    for (char c : value) {
        if (c >= '0' && c <= '9') out += persianDigits[c - '0'];
        else if (c == '%') out += "٪";
        else out += c;
    }
    return out;
}

std::string number(long long value) { return digits(std::to_string(value)); }

std::string clock(int hours, int minutes) {
    char text[16];
    std::snprintf(text, sizeof text, "%02d:%02d", hours, minutes);
    return digits(text);
}

std::string duration(long long seconds) {
    if (seconds < 0) seconds = 0;
    char text[32];
    if (seconds >= 3600)
        std::snprintf(text, sizeof text, "%lld:%02lld:%02lld", seconds / 3600, seconds / 60 % 60, seconds % 60);
    else
        std::snprintf(text, sizeof text, "%02lld:%02lld", seconds / 60, seconds % 60);
    return digits(text);
}

const char* weekdayName(int weekday) {
    weekday = ((weekday % 7) + 7) % 7;
    return gPersian ? kWeekdaysFa[weekday] : kWeekdaysEn[weekday];
}

std::string jalaliDate(int year, int month, int day, int weekday) {
    const jalali::Date date = jalali::fromGregorian(year, month, day);
    const char* name = gPersian ? kMonthsFa[date.month - 1] : kMonthsEn[date.month - 1];
    return std::string(weekdayName(weekday)) + " " + number(date.day) + " " + name + " " + number(date.year);
}

std::string gregorianDate(int year, int month, int day) {
    const char* name = gPersian ? kGregorianFa[month - 1] : kGregorianEn[month - 1];
    return number(day) + " " + name + " " + number(year);
}
}

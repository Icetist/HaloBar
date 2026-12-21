// The days the calendar lights up and names: fixed dates, those that follow easter or a weekday, and the moon-led ones from a table.
#include "holidays.h"

namespace {

constexpr int kMay = 5, kJune = 6, kSunday = 0;

int Weekday(int y, int m, int d) { // 0 sunday .. 6 saturday
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

long DayIndex(int y, int m, int d) { // days since a fixed point, to count from easter across a month's end
    if (m < 3) y -= 1, m += 12;
    return 365L * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d;
}

int NthWeekday(int y, int m, int wd, int n) { // the nth given weekday of a month, e.g. the second sunday of may
    int first = 1 + (wd - Weekday(y, m, 1) + 7) % 7;
    return first + (n - 1) * 7;
}

void Easter(int y, int& m, int& d) { // anonymous gregorian computus
    int a = y % 19, b = y / 100, c = y % 100, e = b / 4, f = b % 4, g = (b + 8) / 25, h = (b - g + 1) / 3;
    int i = (19 * a + b - e - h + 15) % 30, k = c / 4, l = c % 4, n = (32 + 2 * f + 2 * k - i - l) % 7, q = (a + 11 * i + 22 * n) / 451;
    m = (i + n - 7 * q + 114) / 31;
    d = (i + n - 7 * q + 114) % 31 + 1;
}

struct Fixed {
    int m, d;
    const wchar_t* name;
};

struct Moon {
    int y, m, d;
    const wchar_t* name;
};

constexpr wchar_t kLunar[] = L"Lunar New Year", kFitr[] = L"Eid al-Fitr", kAdha[] = L"Eid al-Adha", kDiwali[] = L"Diwali";

const Fixed kFixed[] = {{1, 1, L"New Year's Day"}, {2, 14, L"Valentine's Day"}, {2, 21, L"Mother Language Day"}, {3, 8, L"Women's Day"}, {3, 17, L"St Patrick's Day"},
                        {4, 22, L"Earth Day"}, {5, 1, L"Workers' Day"}, {10, 31, L"Halloween"}, {12, 24, L"Christmas Eve"}, {12, 25, L"Christmas Day"},
                        {12, 31, L"New Year's Eve"}};

const Moon kMoon[] = { // can differ by a day where you are; ends with 2030
    {2025, 1, 29, kLunar}, {2026, 2, 17, kLunar}, {2027, 2, 6, kLunar}, {2028, 1, 26, kLunar}, {2029, 2, 13, kLunar}, {2030, 2, 3, kLunar},
    {2025, 3, 31, kFitr}, {2026, 3, 20, kFitr}, {2027, 3, 10, kFitr}, {2028, 2, 27, kFitr}, {2029, 2, 14, kFitr}, {2030, 2, 4, kFitr},
    {2025, 6, 7, kAdha}, {2026, 5, 27, kAdha}, {2027, 5, 17, kAdha}, {2028, 5, 5, kAdha}, {2029, 4, 24, kAdha}, {2030, 4, 13, kAdha},
    {2025, 10, 20, kDiwali}, {2026, 11, 8, kDiwali}, {2027, 10, 29, kDiwali}, {2028, 10, 17, kDiwali}, {2029, 11, 5, kDiwali}, {2030, 10, 26, kDiwali}};

}

const wchar_t* Holiday(int y, int m, int d) {
    for (const Fixed& f : kFixed)
        if (f.m == m && f.d == d) return f.name;
    int em = 0, ed = 0;
    Easter(y, em, ed);
    long easter = DayIndex(y, em, ed), day = DayIndex(y, m, d);
    if (day == easter) return L"Easter Sunday";
    if (day == easter - 2) return L"Good Friday";
    if (m == kMay && d == NthWeekday(y, kMay, kSunday, 2)) return L"Mother's Day";
    if (m == kJune && d == NthWeekday(y, kJune, kSunday, 3)) return L"Father's Day";
    for (const Moon& x : kMoon)
        if (x.y == y && x.m == m && x.d == d) return x.name;
    return nullptr;
}

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace yubi {

// Exact O(1) civil calendar arithmetic (Howard Hinnant algorithm).
// Serial day 0 == 1970-01-01 (Thursday). Free of timezone/DST/locale drift.
struct Date {
    int32_t serial;

    constexpr Date() noexcept = default;
    explicit constexpr Date(int32_t serial_days) noexcept : serial(serial_days) {}

    constexpr Date(int year, int month, int day) noexcept
        : serial(days_from_civil(year, month, day)) {}

    static constexpr bool is_leap_year(int y) noexcept {
        return (y % 4 == 0) && ((y % 100 != 0) || (y % 400 == 0));
    }

    static constexpr int days_in_month(int y, int m) noexcept {
        constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (m < 1 || m > 12) return 30;
        if (m == 2 && is_leap_year(y)) return 29;
        return kDays[m - 1];
    }

    static constexpr bool is_valid_ymd(int y, int m, int d) noexcept {
        return y >= 1 && y <= 9999 && m >= 1 && m <= 12 && d >= 1 && d <= days_in_month(y, m);
    }

    static constexpr int32_t days_from_civil(int y, int m, int d) noexcept {
        y -= (m <= 2) ? 1 : 0;
        const int era = (y >= 0 ? y : y - 399) / 400;
        const unsigned yoe = static_cast<unsigned>(y - era * 400);
        const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2u) / 5u +
                             static_cast<unsigned>(d) - 1u;
        const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
        return static_cast<int32_t>(era * 146097 + static_cast<int>(doe) - 719468);
    }

    constexpr void to_ymd(int& y, int& m, int& d) const noexcept {
        const int z = serial + 719468;
        const int era = (z >= 0 ? z : z - 146096) / 146097;
        const unsigned doe = static_cast<unsigned>(z - era * 146097);
        const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
        y = static_cast<int>(yoe) + era * 400;
        const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
        const unsigned mp = (5u * doy + 2u) / 153u;
        d = static_cast<int>(doy - (153u * mp + 2u) / 5u + 1u);
        m = static_cast<int>(mp < 10u ? mp + 3u : mp - 9u);
        y += (m <= 2) ? 1 : 0;
    }

    constexpr int year() const noexcept {
        int y = 0, m = 0, d = 0;
        to_ymd(y, m, d);
        return y;
    }

    constexpr int month() const noexcept {
        int y = 0, m = 0, d = 0;
        to_ymd(y, m, d);
        return m;
    }

    constexpr int day() const noexcept {
        int y = 0, m = 0, d = 0;
        to_ymd(y, m, d);
        return d;
    }

    // 0 = Sunday, 1 = Monday, ..., 6 = Saturday
    constexpr int weekday() const noexcept {
        int r = static_cast<int>((serial + 4) % 7);
        return (r < 0) ? (r + 7) : r;
    }

    constexpr bool is_weekend() const noexcept {
        const int wd = weekday();
        return wd == 0 || wd == 6;
    }

    constexpr bool is_end_of_month() const noexcept {
        int y = 0, m = 0, d = 0;
        to_ymd(y, m, d);
        return d == days_in_month(y, m);
    }

    constexpr Date add_days(int32_t delta) const noexcept {
        return Date(serial + delta);
    }

    constexpr Date add_months(int months, bool preserve_eom = false) const noexcept {
        int y = 0, m = 0, d = 0;
        to_ymd(y, m, d);
        const bool orig_eom = (d == days_in_month(y, m));
        const int total = y * 12 + (m - 1) + months;
        const int ny = (total >= 0) ? (total / 12) : ((total - 11) / 12);
        const int nm = total - ny * 12 + 1;
        const int dim = days_in_month(ny, nm);
        const int nd = (preserve_eom && orig_eom) ? dim : (d < dim ? d : dim);
        return Date(ny, nm, nd);
    }

    std::string to_iso() const {
        int y = 0, m = 0, d = 0;
        to_ymd(y, m, d);
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
        return std::string(buf);
    }

    static bool parse_iso(const char* s, Date& out) noexcept {
        if (!s) return false;
        int y = 0, m = 0, d = 0;
        if (std::sscanf(s, "%d-%d-%d", &y, &m, &d) != 3) return false;
        if (!is_valid_ymd(y, m, d)) return false;
        out = Date(y, m, d);
        return true;
    }

    constexpr bool operator==(const Date& o) const noexcept { return serial == o.serial; }
    constexpr bool operator!=(const Date& o) const noexcept { return serial != o.serial; }
    constexpr bool operator<(const Date& o) const noexcept { return serial < o.serial; }
    constexpr bool operator<=(const Date& o) const noexcept { return serial <= o.serial; }
    constexpr bool operator>(const Date& o) const noexcept { return serial > o.serial; }
    constexpr bool operator>=(const Date& o) const noexcept { return serial >= o.serial; }
};

inline constexpr int32_t days_between(Date start, Date end) noexcept {
    return end.serial - start.serial;
}

}  // namespace yubi

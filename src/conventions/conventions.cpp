#include "conventions/calendar.hpp"
#include "conventions/day_count.hpp"

#include <algorithm>
#include <cmath>

namespace yubi {
namespace {

// Anonymous Gregorian algorithm (Meeus/Jones/Butcher) for Easter Sunday.
constexpr Date easter_sunday(int year) noexcept {
    const int a = year % 19;
    const int b = year / 100;
    const int c = year % 100;
    const int d = b / 4;
    const int e = b % 4;
    const int f = (b + 8) / 25;
    const int g = (b - f + 1) / 3;
    const int h = (19 * a + b - d - g + 15) % 30;
    const int i = c / 4;
    const int k = c % 4;
    const int l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    const int month = (h + l - 7 * m + 114) / 31;
    const int day = ((h + l - 7 * m + 114) % 31) + 1;
    return Date(year, month, day);
}

// N-th weekday of a month (n >= 1, target_wd in [0=Sun..6=Sat]).
constexpr Date nth_weekday_of_month(int year, int month, int target_wd, int n) noexcept {
    const Date first(year, month, 1);
    const int first_wd = first.weekday();
    const int offset = (target_wd - first_wd + 7) % 7;
    return Date(year, month, 1 + offset + (n - 1) * 7);
}

// Last weekday of a month (target_wd in [0=Sun..6=Sat]).
constexpr Date last_weekday_of_month(int year, int month, int target_wd) noexcept {
    const int dim = Date::days_in_month(year, month);
    const Date last(year, month, dim);
    const int last_wd = last.weekday();
    const int back = (last_wd - target_wd + 7) % 7;
    return Date(year, month, dim - back);
}

void mark_sifma_observed(HolidayCalendar& cal, Date fixed) noexcept {
    const int wd = fixed.weekday();
    if (wd == 6) {  // Saturday -> observed Friday
        cal.mark_holiday(fixed.add_days(-1));
    } else if (wd == 0) {  // Sunday -> observed Monday
        cal.mark_holiday(fixed.add_days(1));
    } else {
        cal.mark_holiday(fixed);
    }
}

double act_act_isda(Date d1, Date d2) noexcept {
    if (d1 == d2) return 0.0;
    int y1 = 0, m1 = 0, day1 = 0;
    int y2 = 0, m2 = 0, day2 = 0;
    d1.to_ymd(y1, m1, day1);
    d2.to_ymd(y2, m2, day2);

    if (y1 == y2) {
        const double denom = Date::is_leap_year(y1) ? 366.0 : 365.0;
        return static_cast<double>(d2.serial - d1.serial) / denom;
    }

    const Date next_jan1(y1 + 1, 1, 1);
    const Date end_jan1(y2, 1, 1);
    const double first_leg = static_cast<double>(next_jan1.serial - d1.serial) /
                             (Date::is_leap_year(y1) ? 366.0 : 365.0);
    const double middle_years = static_cast<double>(y2 - y1 - 1);
    const double last_leg = static_cast<double>(d2.serial - end_jan1.serial) /
                            (Date::is_leap_year(y2) ? 366.0 : 365.0);
    return first_leg + middle_years + last_leg;
}

double thirty_360_us(Date d1, Date d2) noexcept {
    int y1 = 0, m1 = 0, day1 = 0;
    int y2 = 0, m2 = 0, day2 = 0;
    d1.to_ymd(y1, m1, day1);
    d2.to_ymd(y2, m2, day2);

    const bool d1_feb_eom = (m1 == 2 && day1 == Date::days_in_month(y1, 2));
    const bool d2_feb_eom = (m2 == 2 && day2 == Date::days_in_month(y2, 2));

    if (d1_feb_eom && d2_feb_eom) {
        day2 = 30;
    }
    if (d1_feb_eom) {
        day1 = 30;
    }
    if (day2 == 31 && day1 >= 30) {
        day2 = 30;
    }
    if (day1 == 31) {
        day1 = 30;
    }

    const int32_t days360 = 360 * (y2 - y1) + 30 * (m2 - m1) + (day2 - day1);
    return static_cast<double>(days360) / 360.0;
}

double thirty_e_360(Date d1, Date d2) noexcept {
    int y1 = 0, m1 = 0, day1 = 0;
    int y2 = 0, m2 = 0, day2 = 0;
    d1.to_ymd(y1, m1, day1);
    d2.to_ymd(y2, m2, day2);

    if (day1 == 31) day1 = 30;
    if (day2 == 31) day2 = 30;

    const int32_t days360 = 360 * (y2 - y1) + 30 * (m2 - m1) + (day2 - day1);
    return static_cast<double>(days360) / 360.0;
}

double act_act_icma(
    Date d1,
    Date d2,
    Date ref_start,
    Date ref_end,
    int frequency,
    bool is_front_stub) noexcept {
    if (d1 == d2) return 0.0;
    if (frequency <= 0 || ref_end <= ref_start) {
        return act_act_isda(d1, d2);
    }

    const int months_per_period = 12 / std::max(1, frequency);
    const int32_t ref_days = ref_end.serial - ref_start.serial;
    const Date regular_fwd = ref_start.add_months(months_per_period, ref_start.is_end_of_month());
    const int32_t expected_regular_days = regular_fwd.serial - ref_start.serial;

    // Regular coupon period (or within 4-day roll tolerance when exact quasi-dates match)
    if (std::abs(ref_days - expected_regular_days) <= 3) {
        return static_cast<double>(d2.serial - d1.serial) /
               (static_cast<double>(frequency) * static_cast<double>(ref_days));
    }

    // Short stub: construct single notional quasi-coupon period per ICMA Rule 251.1(ii)
    if (ref_days < expected_regular_days) {
        Date q_start = ref_start;
        Date q_end = ref_end;
        if (is_front_stub) {
            q_start = ref_end.add_months(-months_per_period, ref_end.is_end_of_month());
        } else {
            q_end = ref_start.add_months(months_per_period, ref_start.is_end_of_month());
        }
        const int32_t notional_days = std::max<int32_t>(1, q_end.serial - q_start.serial);
        return static_cast<double>(d2.serial - d1.serial) /
               (static_cast<double>(frequency) * static_cast<double>(notional_days));
    }

    // Long stub: decompose into notional quasi-coupon sub-periods per ICMA Rule 251.1(iii)
    double total = 0.0;
    if (is_front_stub) {
        Date sub_end = ref_end;
        int step = 1;
        while (sub_end > ref_start && step <= 24) {
            Date sub_start = ref_end.add_months(-step * months_per_period, ref_end.is_end_of_month());
            const int32_t notional_days = std::max<int32_t>(1, sub_end.serial - sub_start.serial);
            const Date clip_start = (d1 > sub_start) ? d1 : sub_start;
            const Date clip_end = (d2 < sub_end) ? d2 : sub_end;
            if (clip_end > clip_start) {
                total += static_cast<double>(clip_end.serial - clip_start.serial) /
                         (static_cast<double>(frequency) * static_cast<double>(notional_days));
            }
            sub_end = sub_start;
            ++step;
        }
    } else {
        Date sub_start = ref_start;
        int step = 1;
        while (sub_start < ref_end && step <= 24) {
            Date sub_end = ref_start.add_months(step * months_per_period, ref_start.is_end_of_month());
            const int32_t notional_days = std::max<int32_t>(1, sub_end.serial - sub_start.serial);
            const Date clip_start = (d1 > sub_start) ? d1 : sub_start;
            const Date clip_end = (d2 < sub_end) ? d2 : sub_end;
            if (clip_end > clip_start) {
                total += static_cast<double>(clip_end.serial - clip_start.serial) /
                         (static_cast<double>(frequency) * static_cast<double>(notional_days));
            }
            sub_start = sub_end;
            ++step;
        }
    }
    return total;
}

}  // namespace

HolidayCalendar::HolidayCalendar() noexcept : HolidayCalendar(CalendarId::WeekendOnly) {}

HolidayCalendar::HolidayCalendar(CalendarId id) noexcept : id_(id) {
    non_business_bits_.fill(0ull);

    // Pre-mark all Saturdays and Sundays in [1970-01-01, 2200-12-31]
    for (int32_t s = kMinSerial; s <= kMaxSerial; ++s) {
        const Date d(s);
        if (d.is_weekend()) {
            mark_holiday(d);
        }
    }

    if (id == CalendarId::WeekendOnly) {
        return;
    }

    for (int year = 1970; year <= 2200; ++year) {
        if (id == CalendarId::IndiaRbiNse) {
            // Fixed statutory RBI / NSE / FIMMDA debt market holidays
            mark_holiday(Date(year, 1, 26));   // Republic Day
            mark_holiday(Date(year, 4, 1));    // Annual Bank Closing (RBI)
            mark_holiday(Date(year, 5, 1));    // Maharashtra / May Day
            mark_holiday(Date(year, 8, 15));   // Independence Day
            mark_holiday(Date(year, 10, 2));   // Mahatma Gandhi Jayanti
            mark_holiday(Date(year, 12, 25));  // Christmas
            const Date easter = easter_sunday(year);
            mark_holiday(easter.add_days(-2)); // Good Friday
        } else if (id == CalendarId::UsSifma) {
            mark_sifma_observed(*this, Date(year, 1, 1));   // New Year's Day
            mark_holiday(nth_weekday_of_month(year, 1, 1, 3));  // MLK Day (3rd Mon Jan)
            mark_holiday(nth_weekday_of_month(year, 2, 1, 3));  // Presidents' Day (3rd Mon Feb)
            const Date easter = easter_sunday(year);
            mark_holiday(easter.add_days(-2));                  // Good Friday (SIFMA)
            mark_holiday(last_weekday_of_month(year, 5, 1));    // Memorial Day (last Mon May)
            if (year >= 2021) {
                mark_sifma_observed(*this, Date(year, 6, 19));  // Juneteenth
            }
            mark_sifma_observed(*this, Date(year, 7, 4));       // Independence Day
            mark_holiday(nth_weekday_of_month(year, 9, 1, 1));  // Labor Day (1st Mon Sep)
            mark_holiday(nth_weekday_of_month(year, 10, 1, 2)); // Columbus Day (2nd Mon Oct)
            mark_sifma_observed(*this, Date(year, 11, 11));     // Veterans Day
            mark_holiday(nth_weekday_of_month(year, 11, 4, 4)); // Thanksgiving (4th Thu Nov)
            mark_sifma_observed(*this, Date(year, 12, 25));     // Christmas
        } else if (id == CalendarId::Target2) {
            mark_holiday(Date(year, 1, 1));    // New Year's Day
            const Date easter = easter_sunday(year);
            mark_holiday(easter.add_days(-2)); // Good Friday
            mark_holiday(easter.add_days(1));  // Easter Monday
            mark_holiday(Date(year, 5, 1));    // Labour Day
            mark_holiday(Date(year, 12, 25));  // Christmas Day
            mark_holiday(Date(year, 12, 26));  // Boxing / St Stephen's Day
        }
    }
}

Date HolidayCalendar::adjust(Date d, BusinessDayConvention bdc) const noexcept {
    if (bdc == BusinessDayConvention::Unadjusted || is_business_day(d)) {
        return d;
    }

    switch (bdc) {
        case BusinessDayConvention::Following: {
            Date cur = d;
            while (!is_business_day(cur)) {
                cur = cur.add_days(1);
            }
            return cur;
        }
        case BusinessDayConvention::ModifiedFollowing: {
            Date cur = d;
            while (!is_business_day(cur)) {
                cur = cur.add_days(1);
            }
            if (cur.month() != d.month()) {
                cur = d;
                while (!is_business_day(cur)) {
                    cur = cur.add_days(-1);
                }
            }
            return cur;
        }
        case BusinessDayConvention::Preceding: {
            Date cur = d;
            while (!is_business_day(cur)) {
                cur = cur.add_days(-1);
            }
            return cur;
        }
        case BusinessDayConvention::ModifiedPreceding: {
            Date cur = d;
            while (!is_business_day(cur)) {
                cur = cur.add_days(-1);
            }
            if (cur.month() != d.month()) {
                cur = d;
                while (!is_business_day(cur)) {
                    cur = cur.add_days(1);
                }
            }
            return cur;
        }
        case BusinessDayConvention::Unadjusted:
        default:
            return d;
    }
}

const HolidayCalendar& HolidayCalendar::get(CalendarId id) noexcept {
    static const HolidayCalendar kWeekend(CalendarId::WeekendOnly);
    static const HolidayCalendar kIndia(CalendarId::IndiaRbiNse);
    static const HolidayCalendar kUs(CalendarId::UsSifma);
    static const HolidayCalendar kTarget(CalendarId::Target2);

    switch (id) {
        case CalendarId::IndiaRbiNse:
            return kIndia;
        case CalendarId::UsSifma:
            return kUs;
        case CalendarId::Target2:
            return kTarget;
        case CalendarId::WeekendOnly:
        default:
            return kWeekend;
    }
}

double year_fraction(
    Date d1,
    Date d2,
    DayCountConvention dcc,
    Date ref_start,
    Date ref_end,
    int frequency,
    bool is_front_stub) noexcept {
    if (d1 == d2) return 0.0;
    if (d2 < d1) {
        return -year_fraction(d2, d1, dcc, ref_start, ref_end, frequency, is_front_stub);
    }

    switch (dcc) {
        case DayCountConvention::Act360:
            return static_cast<double>(d2.serial - d1.serial) / 360.0;
        case DayCountConvention::Act365F:
            return static_cast<double>(d2.serial - d1.serial) / 365.0;
        case DayCountConvention::Thirty360Us:
            return thirty_360_us(d1, d2);
        case DayCountConvention::ThirtyE360:
            return thirty_e_360(d1, d2);
        case DayCountConvention::ActActIsda:
            return act_act_isda(d1, d2);
        case DayCountConvention::ActActIcma:
        default:
            return act_act_icma(d1, d2, ref_start, ref_end, frequency, is_front_stub);
    }
}

const char* day_count_name(DayCountConvention dcc) noexcept {
    switch (dcc) {
        case DayCountConvention::ActActIcma:
            return "ACT/ACT (ICMA)";
        case DayCountConvention::ActActIsda:
            return "ACT/ACT (ISDA)";
        case DayCountConvention::Thirty360Us:
            return "30/360 (US)";
        case DayCountConvention::ThirtyE360:
            return "30E/360 (EU/IND)";
        case DayCountConvention::Act360:
            return "ACT/360";
        case DayCountConvention::Act365F:
            return "ACT/365F";
        default:
            return "UNKNOWN";
    }
}

const char* bdc_name(int32_t bdc) noexcept {
    switch (static_cast<BusinessDayConvention>(bdc)) {
        case BusinessDayConvention::Unadjusted:
            return "Unadjusted";
        case BusinessDayConvention::Following:
            return "Following";
        case BusinessDayConvention::ModifiedFollowing:
            return "Modified Following";
        case BusinessDayConvention::Preceding:
            return "Preceding";
        case BusinessDayConvention::ModifiedPreceding:
            return "Modified Preceding";
        default:
            return "Unknown";
    }
}

const char* calendar_name(int32_t cal) noexcept {
    switch (static_cast<CalendarId>(cal)) {
        case CalendarId::IndiaRbiNse:
            return "INDIA_RBI_NSE";
        case CalendarId::UsSifma:
            return "US_SIFMA";
        case CalendarId::Target2:
            return "TARGET2";
        case CalendarId::WeekendOnly:
        default:
            return "WEEKEND_ONLY";
    }
}

}  // namespace yubi

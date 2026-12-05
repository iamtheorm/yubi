#pragma once

#include <cstdint>

#include "conventions/date.hpp"

namespace yubi {

enum class DayCountConvention : int32_t {
    ActActIcma = 0,
    ActActIsda = 1,
    Thirty360Us = 2,
    ThirtyE360 = 3,
    Act360 = 4,
    Act365F = 5,
};

// Computes exact year fraction alpha(d1, d2).
// For ACT/ACT (ICMA), ref_start and ref_end denote the regular/notional reference
// coupon boundaries and frequency is the number of coupon periods per year.
double year_fraction(
    Date d1,
    Date d2,
    DayCountConvention dcc,
    Date ref_start = Date(0),
    Date ref_end = Date(0),
    int frequency = 2,
    bool is_front_stub = true) noexcept;

const char* day_count_name(DayCountConvention dcc) noexcept;
const char* bdc_name(int32_t bdc) noexcept;
const char* calendar_name(int32_t cal) noexcept;

}  // namespace yubi

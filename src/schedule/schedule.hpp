#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "conventions/calendar.hpp"
#include "conventions/date.hpp"
#include "conventions/day_count.hpp"
#include "market_data/yield_curve.hpp"

namespace yubi {

enum class StubRule : int32_t {
    ShortFront = 0,
    LongFront = 1,
    ShortBack = 2,
    LongBack = 3,
};

struct CouponStep {
    Date effective_date{};
    double coupon_rate{0.0};
};

// Complete Fixed-Income Term-Sheet Specification (stack-only POD layout).
struct BondTermSheet {
    double face_value{100.0};
    double coupon_rate{0.0718};  // Annualized decimal coupon rate
    int32_t frequency{2};        // 0 = Zero-Coupon, 1 = Annual, 2 = Semi, 4 = Quarterly, 12 = Monthly
    Date issue_date{Date(2023, 8, 14)};
    Date settlement_date{Date(2026, 12, 4)};
    Date maturity_date{Date(2033, 8, 14)};
    DayCountConvention day_count{DayCountConvention::ActActIcma};
    BusinessDayConvention bdc{BusinessDayConvention::ModifiedFollowing};
    CalendarId calendar{CalendarId::IndiaRbiNse};
    StubRule stub_rule{StubRule::ShortFront};
    bool end_of_month{false};
    bool adjust_accrual_dates{false};

    // Optional structured cash-flow extensions
    bool is_floating{false};
    double floating_spread{0.0};        // Spread over forward curve for FRNs
    double amortizing_per_period{0.0};  // Fraction of face_value amortized each coupon period (0 = bullet)
    uint32_t step_count{0};
    std::array<CouponStep, 8> steps{};
};

struct CashFlowPeriod {
    Date accrual_start;
    Date accrual_end;
    Date payment_date;
    Date ref_start;
    Date ref_end;
    double accrual_factor;
    double coupon_rate;
    double remaining_notional;
    double coupon_amount;
    double principal_payment;
    double total_cash_flow;
    bool is_stub;
    bool is_front_stub;
};

// Fixed-capacity stack schedule (zero heap allocations up to 100Y monthly tenors).
// Active elements [0, count) are initialized deterministically by generate_schedule;
// trailing capacity is left uninitialized to avoid ~97 KB dead memset per bond.
struct StackSchedule {
    static constexpr size_t kMaxPeriods = 1216;

    size_t count{0};
    std::array<CashFlowPeriod, kMaxPeriods> periods;

    const CashFlowPeriod* begin() const noexcept { return periods.data(); }
    const CashFlowPeriod* end() const noexcept { return periods.data() + count; }
};

bool generate_schedule(
    const BondTermSheet& spec,
    StackSchedule& out_schedule,
    const YieldCurve* forward_curve = nullptr) noexcept;

}  // namespace yubi

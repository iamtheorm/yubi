#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "conventions/calendar.hpp"
#include "conventions/date.hpp"
#include "conventions/day_count.hpp"

namespace yubi {

enum class InterpMode : int32_t {
    LogLinearDF = 0,
    MonotoneCubicZero = 1,
};

enum class CurveInstrumentType : int32_t {
    Deposit = 0,
    ZeroRate = 1,
    ParBond = 2,
};

struct CurveInstrument {
    CurveInstrumentType type{CurveInstrumentType::ParBond};
    Date maturity_date{};
    double quote_rate{0.05};  // Annualized decimal rate (e.g. 0.0710 for 7.10%)
    int32_t frequency{2};     // Coupon payments per year for ParBond
    DayCountConvention day_count{DayCountConvention::ActActIcma};
    BusinessDayConvention bdc{BusinessDayConvention::ModifiedFollowing};
    CalendarId calendar{CalendarId::IndiaRbiNse};
};

// Zero-allocation stack-resident Yield Curve (supports up to 64 tenors).
class YieldCurve {
public:
    static constexpr size_t kMaxNodes = 64;

    YieldCurve() noexcept = default;

    static YieldCurve flat(Date ref_date, double continuous_zero_rate) noexcept;

    static YieldCurve from_zero_nodes(
        Date ref_date,
        const double* times,
        const double* zero_rates,
        size_t count,
        InterpMode mode = InterpMode::LogLinearDF) noexcept;

    static bool bootstrap(
        Date ref_date,
        const CurveInstrument* instruments,
        size_t count,
        InterpMode mode,
        YieldCurve& out_curve) noexcept;

    // Default sovereign/institutional curve preset (India G-Sec / USD Treasury style)
    static YieldCurve default_india_gsec(Date ref_date) noexcept;

    Date reference_date() const noexcept { return ref_date_; }
    size_t size() const noexcept { return count_; }
    InterpMode interp_mode() const noexcept { return mode_; }

    double node_time(size_t i) const noexcept { return times_[i]; }
    double node_zero_rate(size_t i) const noexcept { return zero_rates_[i]; }
    double node_df(size_t i) const noexcept { return log_dfs_[i]; }

    // Continuously compounded zero rate z(t) at year fraction t >= 0 (ACT/365F)
    double zero_rate(double t) const noexcept;

    // Discount factor D(t) = exp(-z(t) * t), optionally with continuous/periodic spread
    double discount_factor(double t) const noexcept;
    double discount_factor_date(Date d) const noexcept;

    // Simply-compounded forward rate between [d1, d2] with given day-count convention
    double forward_rate(Date d1, Date d2, DayCountConvention dcc) const noexcept;

    // Returns a shocked copy (parallel shift in bps + 2s10s steepener/flattener twist in bps)
    YieldCurve apply_shock(double parallel_bps, double twist_2s10s_bps = 0.0) const noexcept;

private:
    void recompute_tangents() noexcept;

    Date ref_date_{Date(2026, 1, 1)};
    InterpMode mode_{InterpMode::LogLinearDF};
    size_t count_{0};
    std::array<double, kMaxNodes> times_{};
    std::array<double, kMaxNodes> zero_rates_{};
    std::array<double, kMaxNodes> log_dfs_{};
    std::array<double, kMaxNodes> tangents_{};  // Fritsch-Carlson monotone cubic slopes
};

}  // namespace yubi

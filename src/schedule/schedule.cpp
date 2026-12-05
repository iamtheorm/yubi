#include "schedule/schedule.hpp"

#include <algorithm>
#include <cmath>

namespace yubi {
namespace {

double resolve_coupon_rate(
    const BondTermSheet& spec,
    Date accrual_start,
    Date accrual_end,
    const YieldCurve* forward_curve) noexcept {
    if (spec.is_floating && forward_curve != nullptr) {
        return forward_curve->forward_rate(accrual_start, accrual_end, spec.day_count) +
               spec.floating_spread;
    }

    double rate = spec.coupon_rate;
    const uint32_t n_steps = std::min<uint32_t>(spec.step_count, static_cast<uint32_t>(spec.steps.size()));
    for (uint32_t i = 0; i < n_steps; ++i) {
        if (accrual_start >= spec.steps[i].effective_date) {
            rate = spec.steps[i].coupon_rate;
        }
    }
    return rate;
}

}  // namespace

bool generate_schedule(
    const BondTermSheet& spec,
    StackSchedule& out_schedule,
    const YieldCurve* forward_curve) noexcept {
    out_schedule.count = 0;
    if (spec.face_value <= 0.0 || spec.maturity_date <= spec.issue_date) {
        return false;
    }

    const HolidayCalendar& cal = HolidayCalendar::get(spec.calendar);

    // Zero-coupon bond: single redemption cash flow at maturity
    if (spec.frequency <= 0) {
        CashFlowPeriod& p = out_schedule.periods[0];
        p.accrual_start = spec.adjust_accrual_dates ? cal.adjust(spec.issue_date, spec.bdc) : spec.issue_date;
        p.accrual_end = spec.adjust_accrual_dates ? cal.adjust(spec.maturity_date, spec.bdc) : spec.maturity_date;
        p.payment_date = cal.adjust(spec.maturity_date, spec.bdc);
        p.ref_start = p.accrual_start;
        p.ref_end = p.accrual_end;
        p.accrual_factor = year_fraction(p.accrual_start, p.accrual_end, spec.day_count, p.ref_start, p.ref_end, 2);
        p.coupon_rate = 0.0;
        p.remaining_notional = spec.face_value;
        p.coupon_amount = 0.0;
        p.principal_payment = spec.face_value;
        p.total_cash_flow = spec.face_value;
        p.is_stub = false;
        p.is_front_stub = false;
        out_schedule.count = 1;
        return true;
    }

    const int freq = spec.frequency;
    if (12 % freq != 0 && freq != 52 && freq != 365) {
        return false;
    }
    const int step_months = (12 % freq == 0) ? (12 / freq) : 0;

    // Unadjusted boundary dates in chronological order (only [0, n_bounds) accessed)
    std::array<Date, StackSchedule::kMaxPeriods + 2> bounds;
    size_t n_bounds = 0;
    bool has_front_stub = false;
    bool has_back_stub = false;

    const bool front_generation =
        (spec.stub_rule == StubRule::ShortBack || spec.stub_rule == StubRule::LongBack);

    if (!front_generation) {
        // Generate backward from maturity_date to issue_date
        const bool preserve_eom = spec.end_of_month && spec.maturity_date.is_end_of_month();
        std::array<Date, StackSchedule::kMaxPeriods + 2> rev;
        size_t n_rev = 0;

        Date cur = spec.maturity_date;
        int step = 0;
        while (cur > spec.issue_date) {
            if (n_rev + 1 >= rev.size()) return false;
            rev[n_rev++] = cur;
            ++step;
            cur = (step_months > 0)
                      ? spec.maturity_date.add_months(-step * step_months, preserve_eom)
                      : spec.maturity_date.add_days(-step * (365 / freq));
        }

        if (cur == spec.issue_date) {
            rev[n_rev++] = spec.issue_date;
        } else {
            // Front stub detected (cur < issue_date < rev[n_rev - 1])
            has_front_stub = true;
            if (spec.stub_rule == StubRule::LongFront && n_rev >= 2) {
                // Merge short front stub with the adjacent regular period
                rev[n_rev - 1] = spec.issue_date;
            } else {
                rev[n_rev++] = spec.issue_date;
            }
        }

        for (size_t i = 0; i < n_rev; ++i) {
            bounds[n_bounds++] = rev[n_rev - 1 - i];
        }
    } else {
        // Generate forward from issue_date to maturity_date
        const bool preserve_eom = spec.end_of_month && spec.issue_date.is_end_of_month();
        Date cur = spec.issue_date;
        int step = 0;
        while (cur < spec.maturity_date) {
            if (n_bounds + 1 >= bounds.size()) return false;
            bounds[n_bounds++] = cur;
            ++step;
            cur = (step_months > 0)
                      ? spec.issue_date.add_months(step * step_months, preserve_eom)
                      : spec.issue_date.add_days(step * (365 / freq));
        }

        if (cur == spec.maturity_date) {
            bounds[n_bounds++] = spec.maturity_date;
        } else {
            has_back_stub = true;
            if (spec.stub_rule == StubRule::LongBack && n_bounds >= 2) {
                bounds[n_bounds - 1] = spec.maturity_date;
            } else {
                bounds[n_bounds++] = spec.maturity_date;
            }
        }
    }

    if (n_bounds < 2 || n_bounds - 1 > StackSchedule::kMaxPeriods) {
        return false;
    }

    const size_t n_periods = n_bounds - 1;
    out_schedule.count = n_periods;

    double notional = spec.face_value;
    const double amort_step = std::clamp(spec.amortizing_per_period, 0.0, 1.0) * spec.face_value;

    for (size_t i = 0; i < n_periods; ++i) {
        CashFlowPeriod& p = out_schedule.periods[i];
        const Date u_start = bounds[i];
        const Date u_end = bounds[i + 1];

        p.accrual_start = spec.adjust_accrual_dates ? cal.adjust(u_start, spec.bdc) : u_start;
        p.accrual_end = spec.adjust_accrual_dates ? cal.adjust(u_end, spec.bdc) : u_end;
        p.payment_date = cal.adjust(u_end, spec.bdc);
        p.ref_start = u_start;
        p.ref_end = u_end;

        p.is_front_stub = (i == 0 && has_front_stub);
        p.is_stub = p.is_front_stub || (i + 1 == n_periods && has_back_stub);

        p.accrual_factor = year_fraction(
            p.accrual_start,
            p.accrual_end,
            spec.day_count,
            p.ref_start,
            p.ref_end,
            freq,
            p.is_front_stub);

        p.coupon_rate = resolve_coupon_rate(spec, p.accrual_start, p.accrual_end, forward_curve);
        p.remaining_notional = notional;
        p.coupon_amount = notional * p.coupon_rate * p.accrual_factor;

        if (i + 1 == n_periods) {
            p.principal_payment = notional;
            notional = 0.0;
        } else if (amort_step > 0.0) {
            const double pay_prin = std::min(notional, amort_step);
            p.principal_payment = pay_prin;
            notional = std::max(0.0, notional - pay_prin);
        } else {
            p.principal_payment = 0.0;
        }

        p.total_cash_flow = p.coupon_amount + p.principal_payment;
    }

    return true;
}

}  // namespace yubi

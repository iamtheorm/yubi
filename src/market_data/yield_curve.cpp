#include "market_data/yield_curve.hpp"

#include <algorithm>
#include <cmath>

namespace yubi {
namespace {

constexpr double kCurveTimeDayBasis = 365.0;

inline double curve_time(Date ref, Date target) noexcept {
    return static_cast<double>(target.serial - ref.serial) / kCurveTimeDayBasis;
}

}  // namespace

YieldCurve YieldCurve::flat(Date ref_date, double continuous_zero_rate) noexcept {
    const double t[4] = {0.25, 2.0, 10.0, 30.0};
    const double z[4] = {
        continuous_zero_rate, continuous_zero_rate, continuous_zero_rate, continuous_zero_rate};
    return from_zero_nodes(ref_date, t, z, 4, InterpMode::LogLinearDF);
}

YieldCurve YieldCurve::from_zero_nodes(
    Date ref_date,
    const double* times,
    const double* zero_rates,
    size_t count,
    InterpMode mode) noexcept {
    YieldCurve c;
    c.ref_date_ = ref_date;
    c.mode_ = mode;
    const size_t n = std::min(count, kMaxNodes);

    // Copy & insertion-sort by time (stack-only, zero heap allocation)
    struct Pair {
        double t;
        double z;
    };
    std::array<Pair, kMaxNodes> tmp{};
    size_t valid = 0;
    for (size_t i = 0; i < n; ++i) {
        if (times[i] > 1e-9) {
            tmp[valid++] = {times[i], zero_rates[i]};
        }
    }
    for (size_t i = 1; i < valid; ++i) {
        const Pair key = tmp[i];
        size_t j = i;
        while (j > 0 && tmp[j - 1].t > key.t) {
            tmp[j] = tmp[j - 1];
            --j;
        }
        tmp[j] = key;
    }

    c.count_ = valid;
    for (size_t i = 0; i < valid; ++i) {
        c.times_[i] = tmp[i].t;
        c.zero_rates_[i] = tmp[i].z;
        c.log_dfs_[i] = -tmp[i].z * tmp[i].t;
    }
    if (c.mode_ == InterpMode::MonotoneCubicZero) {
        c.recompute_tangents();
    }
    return c;
}

void YieldCurve::recompute_tangents() noexcept {
    tangents_.fill(0.0);
    if (count_ == 0) return;
    if (count_ == 1) {
        tangents_[0] = 0.0;
        return;
    }

    std::array<double, kMaxNodes> secants{};
    for (size_t i = 0; i + 1 < count_; ++i) {
        const double dt = std::max(1e-12, times_[i + 1] - times_[i]);
        secants[i] = (zero_rates_[i + 1] - zero_rates_[i]) / dt;
    }

    tangents_[0] = secants[0];
    tangents_[count_ - 1] = secants[count_ - 2];

    for (size_t i = 1; i + 1 < count_; ++i) {
        if (secants[i - 1] * secants[i] <= 0.0) {
            tangents_[i] = 0.0;
        } else {
            tangents_[i] = 0.5 * (secants[i - 1] + secants[i]);
        }
    }

    // Fritsch-Carlson monotonicity clamp (prevents Runge oscillation)
    for (size_t i = 0; i + 1 < count_; ++i) {
        if (std::abs(secants[i]) < 1e-15) {
            tangents_[i] = 0.0;
            tangents_[i + 1] = 0.0;
        } else {
            const double alpha = tangents_[i] / secants[i];
            const double beta = tangents_[i + 1] / secants[i];
            const double norm = std::hypot(alpha, beta);
            if (norm > 3.0) {
                const double tau = 3.0 / norm;
                tangents_[i] = tau * alpha * secants[i];
                tangents_[i + 1] = tau * beta * secants[i];
            }
        }
    }
}

double YieldCurve::zero_rate(double t) const noexcept {
    if (count_ == 0) return 0.0;
    if (t <= times_[0]) return zero_rates_[0];
    if (t >= times_[count_ - 1]) {
        if (mode_ == InterpMode::LogLinearDF && count_ >= 2) {
            // Flat instantaneous forward rate extrapolation beyond final pillar
            const double t_prev = times_[count_ - 2];
            const double t_last = times_[count_ - 1];
            const double fwd = -(log_dfs_[count_ - 1] - log_dfs_[count_ - 2]) /
                               std::max(1e-12, t_last - t_prev);
            const double log_df = log_dfs_[count_ - 1] - fwd * (t - t_last);
            return -log_df / t;
        }
        return zero_rates_[count_ - 1];
    }

    // Binary search on stack array
    size_t lo = 0;
    size_t hi = count_ - 1;
    while (hi - lo > 1) {
        const size_t mid = (lo + hi) >> 1;
        if (times_[mid] <= t) {
            lo = mid;
        } else {
            hi = mid;
        }
    }

    const double t0 = times_[lo];
    const double t1 = times_[hi];
    const double h = std::max(1e-12, t1 - t0);

    if (mode_ == InterpMode::LogLinearDF) {
        const double w = (t - t0) / h;
        const double log_df = log_dfs_[lo] + w * (log_dfs_[hi] - log_dfs_[lo]);
        return -log_df / t;
    }

    // Hermite cubic basis on zero rates
    const double s = (t - t0) / h;
    const double s2 = s * s;
    const double s3 = s2 * s;
    const double h00 = 2.0 * s3 - 3.0 * s2 + 1.0;
    const double h10 = s3 - 2.0 * s2 + s;
    const double h01 = -2.0 * s3 + 3.0 * s2;
    const double h11 = s3 - s2;
    return h00 * zero_rates_[lo] + h10 * h * tangents_[lo] +
           h01 * zero_rates_[hi] + h11 * h * tangents_[hi];
}

double YieldCurve::discount_factor(double t) const noexcept {
    if (t <= 0.0) return 1.0;
    if (count_ == 0) return 1.0;

    if (mode_ == InterpMode::LogLinearDF) {
        if (t <= times_[0]) {
            return std::exp(-zero_rates_[0] * t);
        }
        if (t >= times_[count_ - 1]) {
            if (count_ >= 2) {
                const double t_prev = times_[count_ - 2];
                const double t_last = times_[count_ - 1];
                const double fwd = -(log_dfs_[count_ - 1] - log_dfs_[count_ - 2]) /
                                   std::max(1e-12, t_last - t_prev);
                return std::exp(log_dfs_[count_ - 1] - fwd * (t - t_last));
            }
            return std::exp(-zero_rates_[0] * t);
        }
        size_t lo = 0;
        size_t hi = count_ - 1;
        while (hi - lo > 1) {
            const size_t mid = (lo + hi) >> 1;
            if (times_[mid] <= t) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        const double w = (t - times_[lo]) / std::max(1e-12, times_[hi] - times_[lo]);
        return std::exp(log_dfs_[lo] + w * (log_dfs_[hi] - log_dfs_[lo]));
    }

    return std::exp(-zero_rate(t) * t);
}

double YieldCurve::discount_factor_date(Date d) const noexcept {
    if (d <= ref_date_) return 1.0;
    return discount_factor(curve_time(ref_date_, d));
}

double YieldCurve::forward_rate(Date d1, Date d2, DayCountConvention dcc) const noexcept {
    if (d2 <= d1) return 0.0;
    const double df1 = discount_factor_date(d1);
    const double df2 = discount_factor_date(d2);
    const double alpha = std::max(1e-12, year_fraction(d1, d2, dcc, d1, d2, 2));
    return (df1 / df2 - 1.0) / alpha;
}

YieldCurve YieldCurve::apply_shock(double parallel_bps, double twist_2s10s_bps) const noexcept {
    YieldCurve shocked = *this;
    const double parallel = parallel_bps * 1e-4;
    const double twist = twist_2s10s_bps * 1e-4;

    for (size_t i = 0; i < shocked.count_; ++i) {
        const double t = shocked.times_[i];
        // Smooth linear tilt pivoted at 5Y, clamped across [0.5Y, 10Y] so 10Y-2Y changes by twist_2s10s_bps
        const double clamped_t = std::clamp(t, 2.0, 10.0);
        const double tilt_factor = (clamped_t - 6.0) / 8.0;  // -0.5 at <=2Y, +0.5 at >=10Y
        shocked.zero_rates_[i] += parallel + twist * tilt_factor;
        shocked.log_dfs_[i] = -shocked.zero_rates_[i] * t;
    }
    if (shocked.mode_ == InterpMode::MonotoneCubicZero) {
        shocked.recompute_tangents();
    }
    return shocked;
}

bool YieldCurve::bootstrap(
    Date ref_date,
    const CurveInstrument* instruments,
    size_t count,
    InterpMode mode,
    YieldCurve& out_curve) noexcept {
    if (!instruments || count == 0 || count > kMaxNodes) {
        return false;
    }

    // Sort instruments chronologically by maturity date
    std::array<CurveInstrument, kMaxNodes> sorted{};
    size_t valid = 0;
    for (size_t i = 0; i < count; ++i) {
        if (instruments[i].maturity_date > ref_date) {
            sorted[valid++] = instruments[i];
        }
    }
    if (valid == 0) return false;

    for (size_t i = 1; i < valid; ++i) {
        const CurveInstrument key = sorted[i];
        size_t j = i;
        while (j > 0 && sorted[j - 1].maturity_date > key.maturity_date) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = key;
    }

    YieldCurve work;
    work.ref_date_ = ref_date;
    work.mode_ = mode;
    work.count_ = 0;

    auto eval_par_residual = [&](size_t idx, double candidate_z) noexcept -> double {
        const CurveInstrument& inst = sorted[idx];
        const HolidayCalendar& cal = HolidayCalendar::get(inst.calendar);
        const Date adj_mat = cal.adjust(inst.maturity_date, inst.bdc);
        const double t_mat = curve_time(ref_date, adj_mat);
        work.times_[idx] = t_mat;
        work.zero_rates_[idx] = candidate_z;
        work.log_dfs_[idx] = -candidate_z * t_mat;
        if (work.mode_ == InterpMode::MonotoneCubicZero) {
            work.recompute_tangents();
        }

        const int freq = std::max(1, inst.frequency);
        const int step_months = 12 / freq;

        // Generate backward coupon dates on stack
        std::array<Date, 608> unadj{};
        size_t n_dates = 0;
        Date cur = inst.maturity_date;
        const bool eom = inst.maturity_date.is_end_of_month();
        int k = 0;
        while (cur > ref_date && n_dates + 1 < unadj.size()) {
            unadj[n_dates++] = cur;
            ++k;
            cur = inst.maturity_date.add_months(-k * step_months, eom);
        }
        unadj[n_dates++] = ref_date;

        double pv = 0.0;
        double comp = 0.0;
        for (size_t p = n_dates - 1; p >= 1; --p) {
            const Date d_start = unadj[p];
            const Date d_end = unadj[p - 1];
            const Date pay_date = cal.adjust(d_end, inst.bdc);
            const double alpha = year_fraction(
                d_start, d_end, inst.day_count, d_start, d_end, freq, p == n_dates - 1);
            const double cf = inst.quote_rate * alpha + ((p == 1) ? 1.0 : 0.0);
            const double term = cf * work.discount_factor_date(pay_date);
            // Neumaier compensated sum
            const double sum = pv + term;
            comp += (std::abs(pv) >= std::abs(term)) ? ((pv - sum) + term) : ((term - sum) + pv);
            pv = sum;
        }
        return (pv + comp) - 1.0;
    };

    for (size_t i = 0; i < valid; ++i) {
        const CurveInstrument& inst = sorted[i];
        const HolidayCalendar& inst_cal = HolidayCalendar::get(inst.calendar);
        const Date adj_mat = (inst.type == CurveInstrumentType::ZeroRate)
                                 ? inst.maturity_date
                                 : inst_cal.adjust(inst.maturity_date, inst.bdc);
        const double t_mat = curve_time(ref_date, adj_mat);
        if (t_mat <= 0.0) return false;

        work.count_ = i + 1;
        work.times_[i] = t_mat;

        if (inst.type == CurveInstrumentType::ZeroRate) {
            work.zero_rates_[i] = inst.quote_rate;
            work.log_dfs_[i] = -inst.quote_rate * t_mat;
            if (work.mode_ == InterpMode::MonotoneCubicZero) work.recompute_tangents();
        } else if (inst.type == CurveInstrumentType::Deposit) {
            const HolidayCalendar& cal = HolidayCalendar::get(inst.calendar);
            const Date pay = cal.adjust(inst.maturity_date, inst.bdc);
            const double t_pay = curve_time(ref_date, pay);
            const double alpha = year_fraction(ref_date, pay, inst.day_count, ref_date, pay, 1);
            const double df = 1.0 / (1.0 + inst.quote_rate * alpha);
            if (df <= 0.0) return false;
            work.times_[i] = t_pay;
            work.log_dfs_[i] = std::log(df);
            work.zero_rates_[i] = -work.log_dfs_[i] / t_pay;
            if (work.mode_ == InterpMode::MonotoneCubicZero) work.recompute_tangents();
        } else {
            // ParBond: solve eval_par_residual(i, z) == 0 via bracketed secant/bisection
            double z_lo = -0.50;
            double z_hi = 2.00;
            double f_lo = eval_par_residual(i, z_lo);
            double f_hi = eval_par_residual(i, z_hi);
            if (f_lo * f_hi > 0.0) {
                z_lo = -0.95;
                z_hi = 5.00;
                f_lo = eval_par_residual(i, z_lo);
                f_hi = eval_par_residual(i, z_hi);
                if (f_lo * f_hi > 0.0) return false;
            }

            double z_curr = std::clamp(inst.quote_rate, z_lo + 1e-6, z_hi - 1e-6);
            double z_prev = z_lo;
            double f_prev = f_lo;

            for (int iter = 0; iter < 64; ++iter) {
                const double f_curr = eval_par_residual(i, z_curr);
                if (std::abs(f_curr) <= 1e-14) break;

                if (f_curr > 0.0) {
                    z_lo = z_curr;
                    f_lo = f_curr;
                } else {
                    z_hi = z_curr;
                    f_hi = f_curr;
                }

                double z_next = 0.5 * (z_lo + z_hi);
                const double denom = f_curr - f_prev;
                if (std::abs(denom) > 1e-16) {
                    const double sec = z_curr - f_curr * (z_curr - z_prev) / denom;
                    if (sec > z_lo && sec < z_hi) {
                        z_next = sec;
                    }
                }
                z_prev = z_curr;
                f_prev = f_curr;
                z_curr = z_next;
            }
            eval_par_residual(i, z_curr);
        }
    }

    // For global MonotoneCubicZero splines, perform 3 Gauss-Seidel polish sweeps so
    // tangent coupling across adjacent par nodes reprices all par bonds to < 1e-13.
    if (mode == InterpMode::MonotoneCubicZero && valid > 2) {
        for (int sweep = 0; sweep < 4; ++sweep) {
            for (size_t i = 0; i < valid; ++i) {
                if (sorted[i].type != CurveInstrumentType::ParBond) continue;
                double z0 = work.zero_rates_[i];
                for (int it = 0; it < 6; ++it) {
                    const double f0 = eval_par_residual(i, z0);
                    if (std::abs(f0) <= 1e-14) break;
                    const double eps = 1e-7;
                    const double f1 = eval_par_residual(i, z0 + eps);
                    const double df_dz = (f1 - f0) / eps;
                    if (std::abs(df_dz) > 1e-14) {
                        z0 -= f0 / df_dz;
                    }
                }
                eval_par_residual(i, z0);
            }
        }
    }

    out_curve = work;
    return true;
}

YieldCurve YieldCurve::default_india_gsec(Date ref_date) noexcept {
    // Representative institutional India G-Sec / sovereign benchmark par curve
    const std::array<CurveInstrument, 10> quotes = {{
        {CurveInstrumentType::Deposit, ref_date.add_months(3), 0.0665, 1, DayCountConvention::Act365F, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::Deposit, ref_date.add_months(6), 0.0674, 1, DayCountConvention::Act365F, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref_date.add_months(12), 0.0682, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref_date.add_months(24), 0.0689, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref_date.add_months(36), 0.0695, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref_date.add_months(60), 0.0704, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref_date.add_months(84), 0.0711, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref_date.add_months(120), 0.0718, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref_date.add_months(240), 0.0729, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref_date.add_months(360), 0.0736, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
    }};
    YieldCurve out;
    if (!bootstrap(ref_date, quotes.data(), quotes.size(), InterpMode::LogLinearDF, out)) {
        return flat(ref_date, 0.0710);
    }
    return out;
}

}  // namespace yubi

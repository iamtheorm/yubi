#include "pricing/pricer.hpp"

#include <algorithm>
#include <cmath>

namespace yubi {
namespace {

// Neumaier compensated summation accumulator (prevents mantissa drift on 100Y schedules).
struct NeumaierSum {
    double sum{0.0};
    double comp{0.0};

    inline void add(double val) noexcept {
        const double t = sum + val;
        if (std::abs(sum) >= std::abs(val)) {
            comp += (sum - t) + val;
        } else {
            comp += (val - t) + sum;
        }
        sum = t;
    }

    inline double result() const noexcept { return sum + comp; }
};

YtmJet eval_z_spread_jet(const PreparedBond& prep, double z_spread) noexcept {
    YtmJet jet{};
    if (!prep.valid || prep.count == 0) return jet;

    const double m = static_cast<double>(prep.comp_freq);
    const double one_plus = 1.0 + z_spread / m;
    if (one_plus <= 1e-9) {
        jet.dirty_price = 1e30;
        jet.d_price_dy = -1e30;
        return jet;
    }

    const double inv_one_plus = 1.0 / one_plus;
    NeumaierSum pv_sum{};
    NeumaierSum d1_sum{};
    NeumaierSum d2_sum{};

    double spread_df = std::pow(inv_one_plus, prep.flows[0].tau);
    for (size_t i = 0; i < prep.count; ++i) {
        const PreparedFlow& f = prep.flows[i];
        if (i > 0) {
            if (f.unit_step && ((i & 63u) != 0u)) {
                spread_df *= inv_one_plus;
            } else if ((i & 63u) == 0u) {
                spread_df = std::pow(inv_one_plus, f.tau);
            } else {
                spread_df *= std::pow(inv_one_plus, f.delta_tau);
            }
        }
        const double disc_cf = f.cash_flow * f.curve_df * spread_df;
        pv_sum.add(disc_cf);
        d1_sum.add(f.tau * disc_cf);
        d2_sum.add(f.tau * (f.tau + 1.0) * disc_cf);
    }

    jet.dirty_price = pv_sum.result();
    const double scale1 = 1.0 / (m * one_plus);
    jet.d_price_dy = -scale1 * d1_sum.result();
    jet.d2_price_dy2 = (scale1 * scale1) * d2_sum.result();
    return jet;
}

void populate_risk_metrics(
    const PreparedBond& prep,
    const YtmJet& jet,
    PricingResult& res) noexcept {
    res.dirty_price = jet.dirty_price;
    res.accrued_interest = prep.accrued_interest;
    res.clean_price = jet.dirty_price - prep.accrued_interest;
    res.cashflow_count = static_cast<uint32_t>(prep.count);

    if (jet.dirty_price > 1e-14) {
        const double m = static_cast<double>(prep.comp_freq);
        res.modified_duration = -jet.d_price_dy / jet.dirty_price;
        res.macaulay_duration = res.modified_duration * (1.0 + res.ytm / m);
        res.convexity = jet.d2_price_dy2 / jet.dirty_price;
        res.dv01 = -jet.d_price_dy * 1e-4;
    }
}

}  // namespace

bool prepare_bond(
    const BondTermSheet& spec,
    const StackSchedule& schedule,
    PreparedBond& out_prep,
    const YieldCurve* curve) noexcept {
    out_prep.valid = false;
    out_prep.count = 0;
    out_prep.accrued_interest = 0.0;

    if (schedule.count == 0 || spec.settlement_date >= spec.maturity_date) {
        return false;
    }

    const int32_t m = (spec.frequency > 0) ? spec.frequency : 2;
    out_prep.comp_freq = m;

    // Identify first period whose accrual_end is strictly after settlement_date
    size_t first_idx = schedule.count;
    for (size_t i = 0; i < schedule.count; ++i) {
        if (schedule.periods[i].accrual_end > spec.settlement_date) {
            first_idx = i;
            break;
        }
    }
    if (first_idx >= schedule.count) {
        return false;
    }

    const CashFlowPeriod& p0 = schedule.periods[first_idx];
    double tau_0 = 0.0;

    if (spec.settlement_date < p0.accrual_start) {
        // Forward / when-issued settlement prior to dated/issue date
        out_prep.accrued_interest = 0.0;
        const double pre_alpha = year_fraction(
            spec.settlement_date, p0.accrual_start, DayCountConvention::ActActIsda);
        tau_0 = static_cast<double>(m) * (pre_alpha + p0.accrual_factor);
    } else {
        // Active coupon period: accrual_start <= settlement_date < accrual_end
        double alpha_accrued = 0.0;
        if (spec.frequency > 0 && spec.settlement_date > p0.accrual_start) {
            alpha_accrued = year_fraction(
                p0.accrual_start,
                spec.settlement_date,
                spec.day_count,
                p0.ref_start,
                p0.ref_end,
                m,
                p0.is_front_stub);
            alpha_accrued = std::clamp(alpha_accrued, 0.0, p0.accrual_factor);
            out_prep.accrued_interest = p0.remaining_notional * p0.coupon_rate * alpha_accrued;
        }

        double rem_alpha = std::max(0.0, p0.accrual_factor - alpha_accrued);
        // Guard 30/360 30th-to-31st boundary so 1-day-to-coupon retains strictly positive time-value
        if (rem_alpha <= 1e-12 && spec.settlement_date < p0.accrual_end) {
            const int32_t rem_days = p0.accrual_end.serial - spec.settlement_date.serial;
            rem_alpha = static_cast<double>(rem_days) / 365.0;
        }
        tau_0 = static_cast<double>(m) * rem_alpha;
    }

    double running_tau = tau_0;
    size_t out_i = 0;

    for (size_t i = first_idx; i < schedule.count; ++i) {
        const CashFlowPeriod& p = schedule.periods[i];
        PreparedFlow& pf = out_prep.flows[out_i];
        pf.cash_flow = p.total_cash_flow;

        if (out_i == 0) {
            pf.tau = tau_0;
            pf.delta_tau = tau_0;
            pf.unit_step = false;
        } else {
            // Regular Street-Convention coupon periods step by 1.0 period unless stub or irregular
            double step_tau = static_cast<double>(m) * p.accrual_factor;
            if (!p.is_stub && spec.frequency > 0 &&
                (spec.day_count == DayCountConvention::ActActIcma ||
                 spec.day_count == DayCountConvention::Thirty360Us ||
                 spec.day_count == DayCountConvention::ThirtyE360)) {
                step_tau = 1.0;
            }
            running_tau += step_tau;
            pf.tau = running_tau;
            pf.delta_tau = step_tau;
            pf.unit_step = (std::abs(step_tau - 1.0) <= 1e-12);
        }

        if (curve != nullptr) {
            const double t_pay =
                static_cast<double>(std::max<int32_t>(0, p.payment_date.serial - spec.settlement_date.serial)) /
                365.0;
            pf.curve_df = curve->discount_factor(t_pay);
        } else {
            pf.curve_df = 1.0;
        }

        ++out_i;
    }

    out_prep.count = out_i;
    out_prep.valid = (out_i > 0);
    return out_prep.valid;
}

YtmJet eval_ytm_jet(const PreparedBond& prep, double ytm) noexcept {
    YtmJet jet{};
    if (!prep.valid || prep.count == 0) return jet;

    const double m = static_cast<double>(prep.comp_freq);
    const double one_plus = 1.0 + ytm / m;
    if (one_plus <= 1e-9) {
        jet.dirty_price = 1e30;
        jet.d_price_dy = -1e30;
        return jet;
    }

    const double inv_one_plus = 1.0 / one_plus;
    NeumaierSum pv_sum{};
    NeumaierSum d1_sum{};
    NeumaierSum d2_sum{};

    double df = std::pow(inv_one_plus, prep.flows[0].tau);
    for (size_t i = 0; i < prep.count; ++i) {
        const PreparedFlow& f = prep.flows[i];
        if (i > 0) {
            if (f.unit_step && ((i & 63u) != 0u)) {
                df *= inv_one_plus;
            } else if ((i & 63u) == 0u) {
                df = std::pow(inv_one_plus, f.tau);
            } else {
                df *= std::pow(inv_one_plus, f.delta_tau);
            }
        }
        const double pv_i = f.cash_flow * df;
        pv_sum.add(pv_i);
        d1_sum.add(f.tau * pv_i);
        d2_sum.add(f.tau * (f.tau + 1.0) * pv_i);
    }

    jet.dirty_price = pv_sum.result();
    const double scale1 = 1.0 / (m * one_plus);
    jet.d_price_dy = -scale1 * d1_sum.result();
    jet.d2_price_dy2 = (scale1 * scale1) * d2_sum.result();
    return jet;
}

bool solve_ytm_from_dirty(
    const PreparedBond& prep,
    double target_dirty_price,
    double initial_guess,
    double& out_ytm,
    uint32_t& out_iterations) noexcept {
    out_iterations = 0;
    if (!prep.valid || prep.count == 0 || target_dirty_price <= 0.0 || !std::isfinite(target_dirty_price)) {
        return false;
    }

    const double m = static_cast<double>(prep.comp_freq);
    const double domain_min = -m + 1e-6;
    const double tol = 1e-14 * std::max(1.0, target_dirty_price);

    // Fast path: damped/contracting Newton-Raphson from initial_guess before bracket evals
    if (std::isfinite(initial_guess) && initial_guess > domain_min + 1e-4 && initial_guess < 5.0) {
        double y_fast = initial_guess;
        double prev_err = 1e300;
        for (uint32_t it = 1; it <= 8; ++it) {
            const YtmJet jet = eval_ytm_jet(prep, y_fast);
            const double g = jet.dirty_price - target_dirty_price;
            const double abs_g = std::abs(g);
            if (abs_g <= tol) {
                out_iterations = it;
                out_ytm = y_fast;
                return true;
            }
            if (abs_g > prev_err || jet.d_price_dy >= -1e-18) {
                break;  // Non-monotone step: hand off to guaranteed bracketed hybrid solver
            }
            const double nr = y_fast - g / jet.d_price_dy;
            if (nr <= domain_min + 1e-5 || nr >= 10.0) {
                break;
            }
            prev_err = abs_g;
            y_fast = nr;
        }
    }

    // Establish guaranteed sign-change bracket [y_lo, y_hi] with g(y_lo) >= 0 >= g(y_hi)
    double y_lo = std::max(domain_min, -0.80);
    double y_hi = 1.50;

    double g_lo = eval_ytm_jet(prep, y_lo).dirty_price - target_dirty_price;
    int expand = 0;
    while (g_lo < 0.0 && expand < 32) {
        y_hi = y_lo;
        // Move halfway toward -m asymptote where P_dirty -> +infinity
        y_lo = 0.5 * (y_lo + (-m)) + 1e-8;
        if (y_lo <= domain_min) {
            y_lo = domain_min;
            g_lo = eval_ytm_jet(prep, y_lo).dirty_price - target_dirty_price;
            break;
        }
        g_lo = eval_ytm_jet(prep, y_lo).dirty_price - target_dirty_price;
        ++expand;
    }

    double g_hi = eval_ytm_jet(prep, y_hi).dirty_price - target_dirty_price;
    expand = 0;
    while (g_hi > 0.0 && expand < 40) {
        y_lo = y_hi;
        g_lo = g_hi;
        y_hi *= 2.0;
        g_hi = eval_ytm_jet(prep, y_hi).dirty_price - target_dirty_price;
        ++expand;
    }

    if (g_lo < 0.0 || g_hi > 0.0) {
        return false;
    }

    double y = std::clamp(initial_guess, y_lo + 1e-9, y_hi - 1e-9);
    if (!std::isfinite(y) || y <= y_lo || y >= y_hi) {
        y = 0.5 * (y_lo + y_hi);
    }

    double prev_abs_g = 1e300;
    for (uint32_t iter = 1; iter <= 64; ++iter) {
        out_iterations = iter;
        const YtmJet jet = eval_ytm_jet(prep, y);
        const double g = jet.dirty_price - target_dirty_price;
        const double abs_g = std::abs(g);

        if (abs_g <= tol || (y_hi - y_lo) <= 1e-15 * std::max(1.0, std::abs(y))) {
            out_ytm = y;
            return true;
        }

        if (g > 0.0) {
            y_lo = y;
        } else {
            y_hi = y;
        }

        // Safeguarded Newton-Raphson step with strict interior bracket + contraction check
        double y_next = 0.5 * (y_lo + y_hi);
        if (jet.d_price_dy < -1e-18) {
            const double nr = y - g / jet.d_price_dy;
            if (nr > y_lo && nr < y_hi && abs_g <= 0.95 * prev_abs_g) {
                y_next = nr;
            }
        }

        prev_abs_g = abs_g;
        y = y_next;
    }

    out_ytm = y;
    const double final_err = std::abs(eval_ytm_jet(prep, y).dirty_price - target_dirty_price);
    return final_err <= 1e-10 * std::max(1.0, target_dirty_price);
}

bool solve_z_spread_from_dirty(
    const PreparedBond& prep,
    double target_dirty_price,
    double& out_z_spread,
    uint32_t& out_iterations) noexcept {
    out_iterations = 0;
    if (!prep.valid || prep.count == 0 || target_dirty_price <= 0.0) return false;

    const double m = static_cast<double>(prep.comp_freq);
    const double domain_min = -m + 1e-6;
    const double tol = 1e-14 * std::max(1.0, target_dirty_price);

    // Fast path: Newton-Raphson from z = 0.0 (typical institutional Z-spreads are within +-500 bps)
    {
        double z_fast = 0.0;
        double prev_err = 1e300;
        for (uint32_t it = 1; it <= 8; ++it) {
            const YtmJet jet = eval_z_spread_jet(prep, z_fast);
            const double g = jet.dirty_price - target_dirty_price;
            const double abs_g = std::abs(g);
            if (abs_g <= tol) {
                out_iterations = it;
                out_z_spread = z_fast;
                return true;
            }
            if (abs_g > prev_err || jet.d_price_dy >= -1e-18) {
                break;
            }
            const double nr = z_fast - g / jet.d_price_dy;
            if (nr <= domain_min + 1e-5 || nr >= 5.0) {
                break;
            }
            prev_err = abs_g;
            z_fast = nr;
        }
    }

    double z_lo = std::max(domain_min, -0.50);
    double z_hi = 1.00;

    double g_lo = eval_z_spread_jet(prep, z_lo).dirty_price - target_dirty_price;
    int expand = 0;
    while (g_lo < 0.0 && expand < 32) {
        z_hi = z_lo;
        z_lo = std::max(domain_min, 0.5 * (z_lo - m));
        g_lo = eval_z_spread_jet(prep, z_lo).dirty_price - target_dirty_price;
        if (z_lo <= domain_min) break;
        ++expand;
    }

    double g_hi = eval_z_spread_jet(prep, z_hi).dirty_price - target_dirty_price;
    expand = 0;
    while (g_hi > 0.0 && expand < 32) {
        z_lo = z_hi;
        z_hi *= 2.0;
        g_hi = eval_z_spread_jet(prep, z_hi).dirty_price - target_dirty_price;
        ++expand;
    }

    if (g_lo < 0.0 || g_hi > 0.0) return false;

    double z = std::clamp(0.0, z_lo + 1e-9, z_hi - 1e-9);
    double prev_abs_g = 1e300;

    for (uint32_t iter = 1; iter <= 64; ++iter) {
        out_iterations = iter;
        const YtmJet jet = eval_z_spread_jet(prep, z);
        const double g = jet.dirty_price - target_dirty_price;
        const double abs_g = std::abs(g);

        if (abs_g <= tol || (z_hi - z_lo) <= 1e-15) {
            out_z_spread = z;
            return true;
        }

        if (g > 0.0) {
            z_lo = z;
        } else {
            z_hi = z;
        }

        double z_next = 0.5 * (z_lo + z_hi);
        if (jet.d_price_dy < -1e-18) {
            const double nr = z - g / jet.d_price_dy;
            if (nr > z_lo && nr < z_hi && abs_g <= 0.95 * prev_abs_g) {
                z_next = nr;
            }
        }
        prev_abs_g = abs_g;
        z = z_next;
    }

    out_z_spread = z;
    return std::abs(eval_z_spread_jet(prep, z).dirty_price - target_dirty_price) <=
           1e-10 * std::max(1.0, target_dirty_price);
}

PricingResult price_from_ytm(
    const BondTermSheet& spec,
    double ytm,
    const YieldCurve* curve) noexcept {
    PricingResult res{};
    StackSchedule sched;
    if (!generate_schedule(spec, sched, curve)) return res;

    PreparedBond prep;
    if (!prepare_bond(spec, sched, prep, curve)) return res;

    const YtmJet jet = eval_ytm_jet(prep, ytm);
    if (!std::isfinite(jet.dirty_price) || jet.dirty_price <= 0.0 || jet.dirty_price >= 1e29) {
        return res;
    }

    res.ok = true;
    res.ytm = ytm;
    res.solver_iterations = 0;
    populate_risk_metrics(prep, jet, res);

    if (curve != nullptr) {
        uint32_t z_iters = 0;
        double z = 0.0;
        if (solve_z_spread_from_dirty(prep, res.dirty_price, z, z_iters)) {
            res.z_spread = z;
        }
    }
    return res;
}

PricingResult price_from_clean(
    const BondTermSheet& spec,
    double target_clean_price,
    const YieldCurve* curve) noexcept {
    PricingResult res{};
    if (target_clean_price <= 0.0 || !std::isfinite(target_clean_price)) return res;

    StackSchedule sched;
    if (!generate_schedule(spec, sched, curve)) return res;

    PreparedBond prep;
    if (!prepare_bond(spec, sched, prep, curve)) return res;

    const double target_dirty = target_clean_price + prep.accrued_interest;
    const double years_rem = std::max(
        0.1, static_cast<double>(spec.maturity_date.serial - spec.settlement_date.serial) / 365.0);
    const double approx_ytm =
        (spec.coupon_rate * spec.face_value + (spec.face_value - target_clean_price) / years_rem) /
        (0.5 * (spec.face_value + target_clean_price));

    double solved_ytm = 0.0;
    uint32_t iters = 0;
    if (!solve_ytm_from_dirty(prep, target_dirty, approx_ytm, solved_ytm, iters)) {
        return res;
    }

    const YtmJet jet = eval_ytm_jet(prep, solved_ytm);
    res.ok = true;
    res.ytm = solved_ytm;
    res.solver_iterations = iters;
    populate_risk_metrics(prep, jet, res);

    if (curve != nullptr) {
        uint32_t z_iters = 0;
        double z = 0.0;
        if (solve_z_spread_from_dirty(prep, res.dirty_price, z, z_iters)) {
            res.z_spread = z;
        }
    }
    return res;
}

PricingResult price_from_curve(
    const BondTermSheet& spec,
    const YieldCurve& curve,
    double z_spread) noexcept {
    PricingResult res{};
    StackSchedule sched;
    if (!generate_schedule(spec, sched, &curve)) return res;

    PreparedBond prep;
    if (!prepare_bond(spec, sched, prep, &curve)) return res;

    const YtmJet curve_jet = eval_z_spread_jet(prep, z_spread);
    if (!std::isfinite(curve_jet.dirty_price) || curve_jet.dirty_price <= 0.0 ||
        curve_jet.dirty_price >= 1e29) {
        return res;
    }

    double solved_ytm = 0.0;
    uint32_t iters = 0;
    if (!solve_ytm_from_dirty(prep, curve_jet.dirty_price, spec.coupon_rate, solved_ytm, iters)) {
        return res;
    }

    const YtmJet ytm_jet = eval_ytm_jet(prep, solved_ytm);
    res.ok = true;
    res.ytm = solved_ytm;
    res.z_spread = z_spread;
    res.solver_iterations = iters;
    populate_risk_metrics(prep, ytm_jet, res);
    // Preserve exact curve dirty/clean price parity
    res.dirty_price = curve_jet.dirty_price;
    res.clean_price = curve_jet.dirty_price - prep.accrued_interest;
    return res;
}

}  // namespace yubi

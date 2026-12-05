#include "pricing/elasticity.hpp"

#include <algorithm>
#include <cmath>

namespace yubi {

ElasticityResult evaluate_elasticity(
    const BondTermSheet& bond,
    const PricingResult& base_pricing,
    const ElasticitySpec& espec,
    const YieldCurve* curve) noexcept {
    ElasticityResult res{};
    if (!base_pricing.ok || base_pricing.clean_price <= 0.0 || base_pricing.dirty_price <= 0.0 ||
        base_pricing.modified_duration <= 0.0 || espec.base_demand <= 0.0 ||
        espec.issue_supply <= 0.0 || espec.ref_clean_price <= 0.0 || espec.price_elasticity_eta < 0.0 ||
        espec.yield_sensitivity_beta < 0.0) {
        return res;
    }

    StackSchedule sched;
    if (!generate_schedule(bond, sched, curve)) return res;

    PreparedBond prep;
    if (!prepare_bond(bond, sched, prep, curve)) return res;

    const double P = base_pricing.clean_price;
    const double P_dirty = base_pricing.dirty_price;
    const double D_mod = base_pricing.modified_duration;
    const double y = base_pricing.ytm;

    // Q(P) = Q0 * (P / P_ref)^(-eta) * exp(beta * (y(P) - y_ref))
    const double log_q = std::log(espec.base_demand) -
                         espec.price_elasticity_eta * std::log(P / espec.ref_clean_price) +
                         espec.yield_sensitivity_beta * (y - espec.ref_yield);
    const double q = std::exp(std::clamp(log_q, -80.0, 80.0));

    // Exact analytical chain rule:
    // d(ln Q)/dP = -eta / P + beta * dy/dP, where dy/dP = -1 / (P_dirty * D_mod)
    // => epsilon_d = P * d(ln Q)/dP = -eta - (beta * P) / (P_dirty * D_mod)
    const double d_price_dy_abs = P_dirty * D_mod;
    const double eps_d =
        -espec.price_elasticity_eta - (espec.yield_sensitivity_beta * P) / d_price_dy_abs;

    // Yield semi-elasticity: (1/Q) * dQ/dy = (1/Q) * dQ/dP * dP/dy = -eps_d * (P_dirty * D_mod) / P
    const double yield_semi = -eps_d * (d_price_dy_abs / P);

    res.ok = true;
    res.quantity_demanded = q;
    res.subscription_ratio = q / espec.issue_supply;
    res.point_price_elasticity = eps_d;
    res.yield_semi_elasticity = yield_semi;
    res.marginal_revenue = (std::abs(eps_d) > 1e-12) ? (P * (1.0 + 1.0 / eps_d)) : 0.0;

    // Solve for market-clearing clean price P* where ln Q(P*) == ln(issue_supply)
    // Let h(P_cand) = ln Q(P_cand) - ln(issue_supply). Since d(ln Q)/dP < 0, h is strictly decreasing!
    if (espec.price_elasticity_eta + espec.yield_sensitivity_beta <= 1e-12) {
        res.clearing_clean_price = P;
        res.clearing_ytm = y;
        res.clearing_spread_bps = (y - espec.ref_yield) * 1e4;
        return res;
    }

    const double target_log_q = std::log(espec.issue_supply);

    auto eval_h = [&](double p_clean_cand, double y_guess, double& out_y, double& out_dh_dp) noexcept -> double {
        uint32_t iters = 0;
        const double p_dirty_cand = p_clean_cand + prep.accrued_interest;
        if (!solve_ytm_from_dirty(prep, p_dirty_cand, y_guess, out_y, iters)) {
            out_y = y_guess;
            out_dh_dp = -1.0;
            return 0.0;
        }
        const YtmJet jet = eval_ytm_jet(prep, out_y);
        const double dp_dy_abs = std::max(1e-12, -jet.d_price_dy);
        out_dh_dp = -espec.price_elasticity_eta / p_clean_cand -
                    espec.yield_sensitivity_beta / dp_dy_abs;
        const double lq = std::log(espec.base_demand) -
                          espec.price_elasticity_eta * std::log(p_clean_cand / espec.ref_clean_price) +
                          espec.yield_sensitivity_beta * (out_y - espec.ref_yield);
        return lq - target_log_q;
    };

    double p_lo = std::max(1.0, 0.25 * espec.ref_clean_price);
    double p_hi = 3.00 * espec.ref_clean_price;
    double y_tmp = y;
    double dh_tmp = -1.0;

    double h_lo = eval_h(p_lo, y, y_tmp, dh_tmp);
    int expand = 0;
    while (h_lo < 0.0 && expand < 16) {
        p_hi = p_lo;
        p_lo *= 0.5;
        h_lo = eval_h(p_lo, y_tmp, y_tmp, dh_tmp);
        ++expand;
    }

    double h_hi = eval_h(p_hi, y, y_tmp, dh_tmp);
    expand = 0;
    while (h_hi > 0.0 && expand < 16) {
        p_lo = p_hi;
        p_hi *= 1.8;
        h_hi = eval_h(p_hi, y_tmp, y_tmp, dh_tmp);
        ++expand;
    }

    double p_curr = std::clamp(P, p_lo + 1e-6, p_hi - 1e-6);
    double y_curr = y;
    for (int iter = 0; iter < 48; ++iter) {
        double dh_dp = -1.0;
        const double h = eval_h(p_curr, y_curr, y_curr, dh_dp);
        if (std::abs(h) <= 1e-12 || (p_hi - p_lo) <= 1e-12) {
            break;
        }
        if (h > 0.0) {
            p_lo = p_curr;
        } else {
            p_hi = p_curr;
        }
        double p_next = 0.5 * (p_lo + p_hi);
        if (dh_dp < -1e-15) {
            const double nr = p_curr - h / dh_dp;
            if (nr > p_lo && nr < p_hi) {
                p_next = nr;
            }
        }
        p_curr = p_next;
    }

    res.clearing_clean_price = p_curr;
    res.clearing_ytm = y_curr;
    res.clearing_spread_bps = (y_curr - espec.ref_yield) * 1e4;
    return res;
}

size_t sample_demand_curve(
    const BondTermSheet& bond,
    const ElasticitySpec& espec,
    double min_clean_price,
    double max_clean_price,
    DemandCurvePoint* out_points,
    size_t num_points) noexcept {
    if (!out_points || num_points == 0 || min_clean_price <= 0.0 || max_clean_price <= min_clean_price) {
        return 0;
    }

    StackSchedule sched;
    if (!generate_schedule(bond, sched, nullptr)) return 0;

    PreparedBond prep;
    if (!prepare_bond(bond, sched, prep, nullptr)) return 0;

    size_t written = 0;
    double y_guess = bond.coupon_rate;

    for (size_t i = 0; i < num_points; ++i) {
        const double frac = (num_points == 1)
                                ? 0.5
                                : (static_cast<double>(i) / static_cast<double>(num_points - 1));
        const double p_clean = min_clean_price + frac * (max_clean_price - min_clean_price);
        const double p_dirty = p_clean + prep.accrued_interest;

        double y_val = 0.0;
        uint32_t iters = 0;
        if (!solve_ytm_from_dirty(prep, p_dirty, y_guess, y_val, iters)) {
            continue;
        }
        y_guess = y_val;

        const YtmJet jet = eval_ytm_jet(prep, y_val);
        const double dp_dy_abs = std::max(1e-12, -jet.d_price_dy);
        const double log_q = std::log(espec.base_demand) -
                             espec.price_elasticity_eta * std::log(p_clean / espec.ref_clean_price) +
                             espec.yield_sensitivity_beta * (y_val - espec.ref_yield);
        const double q = std::exp(std::clamp(log_q, -80.0, 80.0));
        const double eps_d =
            -espec.price_elasticity_eta - (espec.yield_sensitivity_beta * p_clean) / dp_dy_abs;

        out_points[written++] = {p_clean, y_val, q, eps_d};
    }
    return written;
}

}  // namespace yubi

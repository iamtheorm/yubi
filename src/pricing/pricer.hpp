#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "market_data/yield_curve.hpp"
#include "schedule/schedule.hpp"

namespace yubi {

struct PreparedFlow {
    double cash_flow;
    double tau;         // Compounding periods from settlement
    double delta_tau;   // tau_k - tau_{k-1}
    double curve_df;    // Pre-evaluated base curve discount factor D(t_pay)
    bool unit_step;
};

struct PreparedBond {
    bool valid{false};
    int32_t comp_freq{2};
    double accrued_interest{0.0};
    size_t count{0};
    std::array<PreparedFlow, StackSchedule::kMaxPeriods> flows;
};

struct PricingResult {
    bool ok{false};
    double clean_price{0.0};
    double dirty_price{0.0};
    double accrued_interest{0.0};
    double ytm{0.0};
    double z_spread{0.0};
    double macaulay_duration{0.0};
    double modified_duration{0.0};
    double convexity{0.0};
    double dv01{0.0};
    uint32_t solver_iterations{0};
    uint32_t cashflow_count{0};
};

struct YtmJet {
    double dirty_price{0.0};
    double d_price_dy{0.0};
    double d2_price_dy2{0.0};
};

// Prepares future discounted periods and exact accrued interest on stack (zero heap alloc).
bool prepare_bond(
    const BondTermSheet& spec,
    const StackSchedule& schedule,
    PreparedBond& out_prep,
    const YieldCurve* curve = nullptr) noexcept;

// Single-pass compensated evaluation of Dirty Price, dP/dy, and d2P/dy2.
YtmJet eval_ytm_jet(const PreparedBond& prep, double ytm) noexcept;

// Safeguarded Newton-Raphson + Bisection/Secant fallback YTM solver.
// Guarantees |P(ytm(P)) - P| <= 1e-12 across negative, zero, and distressed yields.
bool solve_ytm_from_dirty(
    const PreparedBond& prep,
    double target_dirty_price,
    double initial_guess,
    double& out_ytm,
    uint32_t& out_iterations) noexcept;

// Safeguarded Newton-Raphson + Bisection Z-Spread solver over pre-evaluated curve DFs.
bool solve_z_spread_from_dirty(
    const PreparedBond& prep,
    double target_dirty_price,
    double& out_z_spread,
    uint32_t& out_iterations) noexcept;

// Full valuation given an explicit Yield-to-Maturity (and optional curve for Z-Spread).
PricingResult price_from_ytm(
    const BondTermSheet& spec,
    double ytm,
    const YieldCurve* curve = nullptr) noexcept;

// Full valuation given a Clean Price (solves YTM, risk metrics, and optional Z-Spread).
PricingResult price_from_clean(
    const BondTermSheet& spec,
    double target_clean_price,
    const YieldCurve* curve = nullptr) noexcept;

// Full valuation off a Bootstrapped Yield Curve + Z-Spread (solves implied YTM & risk).
PricingResult price_from_curve(
    const BondTermSheet& spec,
    const YieldCurve& curve,
    double z_spread = 0.0) noexcept;

}  // namespace yubi

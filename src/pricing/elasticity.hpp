#pragma once

#include <cstddef>
#include <cstdint>

#include "pricing/pricer.hpp"
#include "schedule/schedule.hpp"

namespace yubi {

// Institutional Book-Building & Order-Book Price Elasticity Specification.
// Models Q(P) = base_demand * (P / ref_clean_price)^(-price_elasticity_eta)
//                             * exp(yield_sensitivity_beta * (y(P) - ref_yield))
struct ElasticitySpec {
    double base_demand{100.0};            // Order demand at reference clean price & yield (e.g. Cr / $M)
    double issue_supply{75.0};            // Target issuance / auction supply size
    double ref_clean_price{100.0};        // Reference fair clean price
    double ref_yield{0.0718};             // Reference benchmark yield
    double price_elasticity_eta{1.85};    // Isoelastic direct price exponent (eta > 0)
    double yield_sensitivity_beta{12.0};  // Institutional yield-pickup sensitivity (beta >= 0)
};

struct ElasticityResult {
    bool ok{false};
    double quantity_demanded{0.0};        // Q(P_clean) at evaluated clean price
    double subscription_ratio{0.0};       // Q(P_clean) / issue_supply (book coverage ratio)
    double point_price_elasticity{0.0};   // epsilon_d = (P / Q) * (dQ / dP) < 0
    double yield_semi_elasticity{0.0};    // (1 / Q) * (dQ / dy) > 0
    double marginal_revenue{0.0};         // MR(P) = P * (1 + 1 / epsilon_d)
    double clearing_clean_price{0.0};     // P* such that Q(P*) == issue_supply
    double clearing_ytm{0.0};             // Implied YTM y(P*) at market-clearing price
    double clearing_spread_bps{0.0};      // (clearing_ytm - ref_yield) * 1e4
};

struct DemandCurvePoint {
    double clean_price{0.0};
    double ytm{0.0};
    double demand_qty{0.0};
    double point_elasticity{0.0};
};

// Evaluates exact analytical Price Elasticity of Demand and solves auction clearing price P*.
ElasticityResult evaluate_elasticity(
    const BondTermSheet& bond,
    const PricingResult& base_pricing,
    const ElasticitySpec& espec,
    const YieldCurve* curve = nullptr) noexcept;

// Generates stack-buffered demand-price-yield curve samples for sensitivity visualization.
size_t sample_demand_curve(
    const BondTermSheet& bond,
    const ElasticitySpec& espec,
    double min_clean_price,
    double max_clean_price,
    DemandCurvePoint* out_points,
    size_t num_points) noexcept;

}  // namespace yubi

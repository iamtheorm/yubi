#pragma once

#include <cstddef>
#include <cstdint>

#include "market_data/yield_curve.hpp"
#include "pricing/elasticity.hpp"
#include "pricing/pricer.hpp"
#include "schedule/schedule.hpp"

namespace yubi {

enum class ValuationMode : int32_t {
    FromYtm = 0,
    FromCleanPrice = 1,
    FromCurve = 2,
};

struct alignas(64) BatchBondRequest {
    BondTermSheet spec{};
    ValuationMode mode{ValuationMode::FromCleanPrice};
    double input_value{100.0};  // YTM, Clean Price, or Z-Spread depending on mode
    bool compute_elasticity{false};
    ElasticitySpec elasticity{};
};

struct alignas(64) BatchBondResponse {
    PricingResult pricing{};
    ElasticityResult elasticity{};
};

// Zero-allocation single-bond evaluation entry point.
void evaluate_single_bond(
    const BatchBondRequest& req,
    BatchBondResponse& resp,
    const YieldCurve* curve = nullptr) noexcept;

// Deterministic lock-free work-stealing parallel batch execution.
// Outputs at index i are strictly deterministic and bit-identical regardless of thread count.
void evaluate_batch_parallel(
    const BatchBondRequest* requests,
    BatchBondResponse* responses,
    size_t count,
    const YieldCurve* curve = nullptr,
    uint32_t num_threads = 0) noexcept;

uint32_t hardware_thread_count() noexcept;

}  // namespace yubi

#include "runner/batch_runner.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <thread>

namespace yubi {

void evaluate_single_bond(
    const BatchBondRequest& req,
    BatchBondResponse& resp,
    const YieldCurve* curve) noexcept {
    switch (req.mode) {
        case ValuationMode::FromYtm:
            resp.pricing = price_from_ytm(req.spec, req.input_value, curve);
            break;
        case ValuationMode::FromCleanPrice:
            resp.pricing = price_from_clean(req.spec, req.input_value, curve);
            break;
        case ValuationMode::FromCurve:
            if (curve != nullptr) {
                resp.pricing = price_from_curve(req.spec, *curve, req.input_value);
            } else {
                const YieldCurve fallback = YieldCurve::default_india_gsec(req.spec.settlement_date);
                resp.pricing = price_from_curve(req.spec, fallback, req.input_value);
            }
            break;
    }

    if (req.compute_elasticity && resp.pricing.ok) {
        resp.elasticity = evaluate_elasticity(req.spec, resp.pricing, req.elasticity, curve);
    } else {
        resp.elasticity = ElasticityResult{};
    }
}

uint32_t hardware_thread_count() noexcept {
    const unsigned hc = std::thread::hardware_concurrency();
    return (hc > 0u) ? static_cast<uint32_t>(hc) : 4u;
}

void evaluate_batch_parallel(
    const BatchBondRequest* requests,
    BatchBondResponse* responses,
    size_t count,
    const YieldCurve* curve,
    uint32_t num_threads) noexcept {
    if (!requests || !responses || count == 0) return;

    const uint32_t resolved_threads =
        (num_threads == 0) ? hardware_thread_count() : num_threads;
    const size_t workers = std::min<size_t>({static_cast<size_t>(resolved_threads), 64u, count});

    if (workers <= 1 || count < 64) {
        for (size_t i = 0; i < count; ++i) {
            evaluate_single_bond(requests[i], responses[i], curve);
        }
        return;
    }

    // Lock-free atomic chunking (cache-line friendly 128-bond granularity)
    constexpr size_t kChunkSize = 128;
    std::atomic<size_t> next_idx{0};

    auto worker_fn = [&]() noexcept {
        while (true) {
            const size_t begin = next_idx.fetch_add(kChunkSize, std::memory_order_relaxed);
            if (begin >= count) break;
            const size_t end = std::min(count, begin + kChunkSize);
            for (size_t i = begin; i < end; ++i) {
                evaluate_single_bond(requests[i], responses[i], curve);
            }
        }
    };

    std::array<std::thread, 64> pool{};
    const size_t spawned = workers - 1;
    for (size_t t = 0; t < spawned; ++t) {
        pool[t] = std::thread(worker_fn);
    }
    // Main thread participates directly
    worker_fn();

    for (size_t t = 0; t < spawned; ++t) {
        if (pool[t].joinable()) {
            pool[t].join();
        }
    }
}

}  // namespace yubi

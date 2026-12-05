#include "bench/latency_bench.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

#include "runner/batch_runner.hpp"

namespace yubi {
namespace {

// Deterministic SplitMix64 PRNG for reproducible out-of-sample workload synthesis.
struct SplitMix64 {
    uint64_t state;
    explicit constexpr SplitMix64(uint64_t s) noexcept : state(s) {}

    constexpr uint64_t next_u64() noexcept {
        uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    double uniform(double lo, double hi) noexcept {
        const double u = static_cast<double>(next_u64() >> 11) * (1.0 / 9007199254740992.0);
        return lo + u * (hi - lo);
    }
};

// Pre-allocated fine-grained latency histogram (5 ns bins up to 250 us + coarse tail up to 50 ms)
class NanoHistogram {
public:
    static constexpr size_t kFineBins = 50000;   // 0 .. 250,000 ns at 5 ns resolution
    static constexpr uint64_t kFineStepNs = 5;
    static constexpr size_t kTailBins = 1000;    // 250 us .. 50,250 us at 50 us resolution
    static constexpr uint64_t kTailStepNs = 50000;

    void reset() noexcept {
        fine_.fill(0);
        tail_.fill(0);
        count_ = 0;
        sum_ns_ = 0.0;
        min_ns_ = 1e18;
        max_ns_ = 0.0;
    }

    void record(double ns) noexcept {
        const double clamped = std::max(0.0, ns);
        ++count_;
        sum_ns_ += clamped;
        if (clamped < min_ns_) min_ns_ = clamped;
        if (clamped > max_ns_) max_ns_ = clamped;

        const uint64_t ins = static_cast<uint64_t>(clamped);
        if (ins < kFineBins * kFineStepNs) {
            ++fine_[static_cast<size_t>(ins / kFineStepNs)];
        } else {
            const uint64_t excess = ins - (kFineBins * kFineStepNs);
            const size_t tidx = std::min<size_t>(kTailBins - 1, static_cast<size_t>(excess / kTailStepNs));
            ++tail_[tidx];
        }
    }

    double percentile(double q) const noexcept {
        if (count_ == 0) return 0.0;
        const uint64_t target = std::max<uint64_t>(
            1, static_cast<uint64_t>(std::ceil(q * static_cast<double>(count_))));
        uint64_t cum = 0;
        for (size_t i = 0; i < kFineBins; ++i) {
            cum += fine_[i];
            if (cum >= target) {
                return static_cast<double>(i * kFineStepNs) + 0.5 * static_cast<double>(kFineStepNs);
            }
        }
        for (size_t i = 0; i < kTailBins; ++i) {
            cum += tail_[i];
            if (cum >= target) {
                return static_cast<double>(kFineBins * kFineStepNs + i * kTailStepNs) +
                       0.5 * static_cast<double>(kTailStepNs);
            }
        }
        return max_ns_;
    }

    uint64_t count() const noexcept { return count_; }
    double mean() const noexcept { return count_ > 0 ? (sum_ns_ / static_cast<double>(count_)) : 0.0; }
    double min() const noexcept { return count_ > 0 ? min_ns_ : 0.0; }
    double max() const noexcept { return max_ns_; }

private:
    std::array<uint32_t, kFineBins> fine_{};
    std::array<uint32_t, kTailBins> tail_{};
    uint64_t count_{0};
    double sum_ns_{0.0};
    double min_ns_{0.0};
    double max_ns_{0.0};
};

}  // namespace

BenchmarkReport run_benchmark_suite(
    size_t num_bonds,
    uint32_t num_threads,
    uint64_t seed) noexcept {
    BenchmarkReport report{};
    const size_t n = std::clamp<size_t>(num_bonds, 100, 2000000);
    const uint32_t threads = (num_threads == 0) ? hardware_thread_count() : num_threads;

    const Date settle(2026, 12, 4);
    const YieldCurve curve = YieldCurve::default_india_gsec(settle);

    // Pre-allocate workload buffers outside the timed section
    std::vector<BatchBondRequest> requests(n);
    std::vector<BatchBondResponse> responses_st(n);
    std::vector<BatchBondResponse> responses_mt(n);
    auto hist = std::make_unique<NanoHistogram>();
    hist->reset();

    SplitMix64 rng(seed);
    constexpr int kFreqs[5] = {0, 1, 2, 4, 12};

    for (size_t i = 0; i < n; ++i) {
        BatchBondRequest& req = requests[i];
        req.spec.face_value = 100.0;
        req.spec.frequency = kFreqs[rng.next_u64() % 5];
        req.spec.coupon_rate = (req.spec.frequency == 0) ? 0.0 : rng.uniform(0.015, 0.125);

        const int issue_back_days = static_cast<int>(rng.next_u64() % 1800) + 30;
        const int mat_fwd_months = static_cast<int>(rng.next_u64() % 360) + 6;  // 6M to 30.5Y
        req.spec.issue_date = settle.add_days(-issue_back_days);
        req.spec.settlement_date = settle;
        req.spec.maturity_date = settle.add_months(mat_fwd_months, (i & 3u) == 0u);

        req.spec.day_count = static_cast<DayCountConvention>(rng.next_u64() % 6);
        req.spec.bdc = static_cast<BusinessDayConvention>(rng.next_u64() % 5);
        req.spec.calendar = static_cast<CalendarId>(rng.next_u64() % 4);
        req.spec.stub_rule = static_cast<StubRule>(rng.next_u64() % 4);
        req.spec.end_of_month = ((rng.next_u64() & 1ULL) != 0ULL);
        req.spec.adjust_accrual_dates = false;

        // Mix all 3 institutional valuation modes (Clean->YTM solver, YTM->Price, Curve+ZSpread->YTM)
        const uint64_t mode_pick = i % 3;
        if (mode_pick == 0) {
            req.mode = ValuationMode::FromCleanPrice;
            req.input_value = (req.spec.frequency == 0) ? rng.uniform(35.0, 96.0) : rng.uniform(78.0, 124.0);
        } else if (mode_pick == 1) {
            req.mode = ValuationMode::FromYtm;
            req.input_value = rng.uniform(-0.015, 0.145);
        } else {
            req.mode = ValuationMode::FromCurve;
            req.input_value = rng.uniform(-0.0025, 0.0250);
        }

        req.compute_elasticity = ((i & 7u) == 0u);
        req.elasticity.base_demand = 100.0;
        req.elasticity.issue_supply = 75.0;
        req.elasticity.ref_clean_price = 100.0;
        req.elasticity.ref_yield = 0.0718;
        req.elasticity.price_elasticity_eta = 1.85;
        req.elasticity.yield_sensitivity_beta = 12.0;
    }

    // Warm up instruction & L1/L2 caches
    const size_t warmup = std::min<size_t>(n, 2048);
    for (size_t i = 0; i < warmup; ++i) {
        evaluate_single_bond(requests[i], responses_st[i], &curve);
    }

    // 1. Per-bond latency distribution measurement (batched 8-bond micro-windows for clock overhead amortization)
    const size_t lat_samples = std::min<size_t>(n, 25000);
    constexpr size_t kMicroBatch = 8;
    for (size_t i = 0; i + kMicroBatch <= lat_samples; i += kMicroBatch) {
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t k = 0; k < kMicroBatch; ++k) {
            evaluate_single_bond(requests[i + k], responses_st[i + k], &curve);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double per_bond_ns =
            static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()) /
            static_cast<double>(kMicroBatch);
        for (size_t k = 0; k < kMicroBatch; ++k) {
            hist->record(per_bond_ns);
        }
    }

    // 2. Full single-thread contiguous throughput run
    const auto st_start = std::chrono::steady_clock::now();
    evaluate_batch_parallel(requests.data(), responses_st.data(), n, &curve, 1);
    const auto st_end = std::chrono::steady_clock::now();
    const double st_sec = std::max(
        1e-9, std::chrono::duration<double>(st_end - st_start).count());

    // 3. Full multi-thread lock-free parallel batch throughput run
    const auto mt_start = std::chrono::steady_clock::now();
    evaluate_batch_parallel(requests.data(), responses_mt.data(), n, &curve, threads);
    const auto mt_end = std::chrono::steady_clock::now();
    const double mt_sec = std::max(
        1e-9, std::chrono::duration<double>(mt_end - mt_start).count());

    double checksum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        checksum += responses_mt[i].pricing.dirty_price + responses_mt[i].pricing.ytm;
    }

    report.sample_count = static_cast<uint64_t>(n);
    report.threads_used = threads;
    report.p50_ns = hist->percentile(0.50);
    report.p95_ns = hist->percentile(0.95);
    report.p99_ns = hist->percentile(0.99);
    report.p999_ns = hist->percentile(0.999);
    report.mean_ns = hist->mean();
    report.min_ns = hist->min();
    report.max_ns = hist->max();
    report.single_thread_bonds_per_sec = static_cast<double>(n) / st_sec;
    report.multi_thread_bonds_per_sec = static_cast<double>(n) / mt_sec;
    report.parallel_speedup = report.multi_thread_bonds_per_sec /
                              std::max(1.0, report.single_thread_bonds_per_sec);
    report.total_wall_ms = (st_sec + mt_sec) * 1000.0;
    report.checksum = checksum;
    return report;
}

}  // namespace yubi

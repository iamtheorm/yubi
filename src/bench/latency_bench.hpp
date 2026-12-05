#pragma once

#include <cstddef>
#include <cstdint>

namespace yubi {

struct BenchmarkReport {
    uint64_t sample_count{0};
    uint32_t threads_used{1};
    double p50_ns{0.0};
    double p95_ns{0.0};
    double p99_ns{0.0};
    double p999_ns{0.0};
    double mean_ns{0.0};
    double min_ns{0.0};
    double max_ns{0.0};
    double single_thread_bonds_per_sec{0.0};
    double multi_thread_bonds_per_sec{0.0};
    double parallel_speedup{0.0};
    double total_wall_ms{0.0};
    double checksum{0.0};  // Prevents dead-code elimination & verifies bit-exact parity
};

// Executes deterministic synthetic out-of-sample benchmark across diverse bond conventions,
// tenors (3M to 100Y), stub rules, and yield regimes.
BenchmarkReport run_benchmark_suite(
    size_t num_bonds = 100000,
    uint32_t num_threads = 0,
    uint64_t seed = 0x5955424932303236ULL) noexcept;

}  // namespace yubi

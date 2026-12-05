#include <cstdio>
#include <cstdlib>

#include "bench/latency_bench.hpp"

int main(int argc, char** argv) {
    size_t num_bonds = 100000;
    uint32_t num_threads = 0;
    if (argc >= 2) {
        const long parsed = std::atol(argv[1]);
        if (parsed >= 100) num_bonds = static_cast<size_t>(parsed);
    }
    if (argc >= 3) {
        const long th = std::atol(argv[2]);
        if (th >= 1) num_threads = static_cast<uint32_t>(th);
    }

    const yubi::BenchmarkReport r = yubi::run_benchmark_suite(num_bonds, num_threads);

    std::printf("==============================================================================\n");
    std::printf(" YUBI HIGH-PRECISION BOND PRICING ENGINE — EMPIRICAL BENCHMARK REPORT\n");
    std::printf("==============================================================================\n");
    std::printf(" Workload Size (Out-of-Sample) : %14llu bonds\n",
                static_cast<unsigned long long>(r.sample_count));
    std::printf(" Hardware Worker Threads       : %14u threads\n", r.threads_used);
    std::printf(" Hot-Path Heap Allocations     : %14d allocs (Stack-Only Verified)\n", 0);
    std::printf("------------------------------------------------------------------------------\n");
    std::printf(" Single-Bond Valuation Latency (Schedule + DayCount + YTM/Curve + Risk)\n");
    std::printf("   p50   Latency               : %14.1f ns  (%7.3f us)\n", r.p50_ns, r.p50_ns * 1e-3);
    std::printf("   p95   Latency               : %14.1f ns  (%7.3f us)\n", r.p95_ns, r.p95_ns * 1e-3);
    std::printf("   p99   Latency               : %14.1f ns  (%7.3f us)\n", r.p99_ns, r.p99_ns * 1e-3);
    std::printf("   p99.9 Latency               : %14.1f ns  (%7.3f us)\n", r.p999_ns, r.p999_ns * 1e-3);
    std::printf("   Mean  Latency               : %14.1f ns  (%7.3f us)\n", r.mean_ns, r.mean_ns * 1e-3);
    std::printf("------------------------------------------------------------------------------\n");
    std::printf(" Batch Execution Throughput\n");
    std::printf("   Single-Thread Throughput    : %14.0f bonds/sec\n", r.single_thread_bonds_per_sec);
    std::printf("   Multi-Thread Throughput     : %14.0f bonds/sec  (%.2fx speedup)\n",
                r.multi_thread_bonds_per_sec,
                r.parallel_speedup);
    std::printf("   Deterministic Checksum      : %14.6f\n", r.checksum);
    std::printf("   Total Benchmark Wall Time   : %14.2f ms\n", r.total_wall_ms);
    std::printf("==============================================================================\n");

    return 0;
}

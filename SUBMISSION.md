**Submission Header:** Problem 1 – High-Precision Bond Pricing Engine  
**Candidate Name:** Ritik Mishra  
**Institution & Roll Identifier:** VIT | 23BCE10850  
**GitHub Repository Link:** https://github.com/iamtheorm/yubi  
**Target Commit Hash:** `a4b71f9c3c188b2cf348647078afda87f0b9b616`  

### 1. Problem Definition
Institutional fixed-income desks require a strictly deterministic, high-throughput valuation engine capable of pricing diverse debt instruments—sovereign G-Secs, corporate NCDs, zero-coupon strips, amortizing/step-up structures, and FRNs—under exact term-sheet conventions, bootstrapped market curves, and order-book demand elasticity without floating-point drift, solver divergence, or heap-allocation jitter.

### 2. Solution Approach with usecase
- **Workflow:** Users or upstream services submit term sheets, market quotes/shocks, and issuance book parameters via CLI, C-ABI batch runner, or workstation UI. The engine generates convention-adjusted schedules, strips arbitrage-free discount curves, solves clean/dirty prices, YTM, Z-spread, duration, convexity, DV01, and clearing price $P^*$ under price elasticity of demand.
- **Decision Trade-Off:** We separated a zero-allocation **C++20 pricing kernel** (`libyubi_engine`) from a **Python (`Hypothesis`/FastAPI)** verification/API plane over a zero-copy C-ABI, achieving native machine-code speed without sacrificing property-based test expressiveness.

### 3. User Interface Design wherever applicable
The **Tenor** React/TypeScript workstation (`ui/`) enforces high-density fixed-income ergonomics on a `100vh` drag-resizable three-zone grid with minimum-size clamps (`#09090B` dark / `#FAFAFA` light toggle, `1px` hairlines, zero gradients/shadows, right-aligned `JetBrains Mono` `tabular-nums`): (1) Left term-sheet, convention, curve-shock, elasticity, and one-click Quick Stress Scenarios rail; (2) Center interactive SVG charts (Yield Curve, Price-Yield Convexity vs. Duration Tangent, Demand Elasticity $Q(P)$ Clearing) + Cash-Flow/Multi-Bond Blotter; (3) Right resizable **Position Summary** live brief, KPI matrix with glossary tooltips, **Engine Speed** benchmark, and real-time invariant log, plus a 13-step first-visit **GUIDE** walkthrough.

### 4. System Architecture & Technical Approach
- **Domain Formulation:** Dates use Howard Hinnant’s $O(1)$ integer civil bijection (`1970-01-01` epoch). Holiday calendars (`INDIA_RBI_NSE`, `US_SIFMA`, `TARGET2`) reside in `10.55 KB` L1-cache `uint64_t` bitsets. Six day-count conventions (`ACT/ACT ICMA` Rule 251 short/long stubs, `ACT/ACT ISDA`, `30/360 US`, `30E/360`, `ACT/360`, `ACT/365F`) drive backward/forward schedule generation. Curves bootstrap deposits and par bonds via `LogLinearDF` and Fritsch-Carlson `MonotoneCubicZero`. Valuation fuses Neumaier compensated summation with multiplicative recurrence $DF_k = DF_{k-1}(1+y/m)^{-1}$. YTM and Z-spread use a fast contracting Newton-Raphson path backed by guaranteed sign-change bracketed bisection on `(-m, +∞)`. Order-book demand $Q(P)=Q_0(P/P_{\text{ref}})^{-\eta}e^{\beta(y(P)-y_{\text{ref}})}$ yields closed-form elasticity $\epsilon_d = -\eta - \frac{\beta P_{\text{clean}}}{P_{\text{dirty}} D_{\text{mod}}}$ and Newton-solved clearing price $P^*$.
- **Runtime Primitives:** Trivially constructible stack buffers (`StackSchedule`, `1,216` periods) eliminate `malloc` and dead `memset` overhead; batch execution uses lock-free atomic `128`-bond chunking across `std::thread` workers with `-O3 -fno-fast-math -ffp-contract=off`.

### 5. Invariants, Concurrency & Edge Conditions
- **Guaranteed Invariants:** (I1) Round-trip parity $|P(\text{ytm}(P)) - P| < 10^{-12}$ (beating `< 1e-10`); (I2) Accounting identity $|(P_{\text{clean}} + AI) - P_{\text{dirty}}| < 10^{-12}$, $AI \ge 0$; (I3) Strict monotonicity $\partial P/\partial y < 0$; (I4) Option-free convexity $C > 0$; (I5) Analytical $\epsilon_d$ matching central finite differences (`< 1e-7`) and clearing $|Q(P^*)/S - 1| < 10^{-8}$; (I6) `0` hot-path heap allocations proven via overridden global `::operator new`; (I7) Bit-identical IEEE-754 outputs across `1` vs. `8` threads.
- **Adversarial Coverage:** Leap-day `2024-02-29` through non-leap century `2100-02-28` EOM rollovers, coupon-date AI reset/clean-price continuity, `30/360` Aug-30-to-Aug-31 1-day-to-maturity singularity guard, `-4.5%` negative yields, `+135%` distressed yields, and `100Y` monthly (`1,200`-flow) schedules.

### 6. Empirical Benchmarks & Performance Metrics
Benchmarked on Apple Silicon ARM64 (`8` threads, AppleClang 17.0.0, Release `-O3 -fno-fast-math -ffp-contract=off`) across **`100,000` un-cached out-of-sample bonds** (randomizing all 6 day-counts, 5 frequencies, stubs, curve Z-spreads, YTM solvers, and elasticity):
- **Per-Bond Full Valuation Latency:** `p50 = 6.52 µs`, `p95 = 23.66 µs`, `p99 = 41.97 µs`, `mean = 8.81 µs`.
- **Throughput:** `109,365 bonds/sec` (1 thread) $\to$ **`549,404 bonds/sec`** (8 threads, `5.02x` speedup, `0` heap allocations).

### 7. Trade-Off Analysis & Scalability Limits
- **Trade-Offs:** Fixed `1,216`-period stack arrays bound tenors to 100Y monthly in exchange for zero allocator contention; disabling FMA contraction (`-ffp-contract=off`) trades ~8% peak FLOPs for strict cross-thread/cross-platform IEEE-754 reproducibility.
- **10× Scale Bottleneck & Remediation:** At `5M+ bonds/sec` streaming ticks, repeating civil-date schedule generation per tick dominates CPU cycles. Remediation: pre-materialize immutable `PreparedBond` cash-flow/exponent tables per ISIN upon term-sheet ingestion and vectorize cross-bond discounting with 4-wide ARM NEON / 8-wide AVX-512 SIMD lanes over Structure-of-Arrays buffers.

### 8. AI Assistance Audit Log (Mandatory)
- **Tools Used:** Google Antigravity IDE (Gemini coding assistant).
- **Diagnosed AI Flaw & Fix:** Initial AI-generated `YieldCurve::bootstrap` anchored curve pillar times $t_i$ at unadjusted maturity dates (`2027-12-04`, Saturday) while discounting rolled final redemption payments via `ModifiedFollowing` to Monday (`2027-12-06`). Appending subsequent upward-sloping pillars (`3Y`) altered `LogLinearDF` interpolation across that 2-day weekend gap, causing an `8.46e-4` par repricing leak (`99.999154` vs. `100.000000`) caught immediately by `yubi_tests`. Anchoring pillar abscissae strictly at business-day-adjusted final payment dates restored causal locality and `< 1e-12` par parity.

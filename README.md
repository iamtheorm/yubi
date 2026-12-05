# High-Precision Bond Pricing Engine

**Yubi Engineering Campus Challenge — Problem Statement 1**

An institutional-grade, deterministic, zero-heap-allocation fixed-income valuation, yield-curve bootstrapping, analytical risk, and order-book price-elasticity engine built in **C++20**, verified with **Python (`pytest` + `hypothesis`)** over a zero-copy **C-ABI**, and paired with a three-zone **React + TypeScript** fixed-income terminal.

---

## One-Command Execution (`< 15s`)

Build the C++20 release kernel, execute the C++ zero-heap-allocation hardware guard, run all unit, property-based invariant (`Hypothesis`), and adversarial stress suites, run the `100,000`-bond out-of-sample latency/throughput benchmark, and audit `SUBMISSION.md` word limits in a single command:

```bash
make run
```

### Containerized Execution (`Dockerfile` + Pinned Lockfiles)

Run all verification suites, the `100,000`-bond benchmark, **and** launch the live **Tenor** web workstation at `http://127.0.0.1:8000`:

```bash
make docker-run
```

*(Strictly enforces `uv.lock` via `uv sync --frozen` and `ui/package-lock.json` via `npm ci`. Running `docker run --rm yubi-bond-engine:latest` without `SERVE_UI=1` executes `make run` and exits `0` for automated CI/grading.)*

### Local Execution + Live Web Workstation (`http://127.0.0.1:8000`)

```bash
make ui
```

---

## System Architecture & Execution Flow

```text
[Term Sheet + Holiday Bitset]          [Deposit + Par Bond Market Quotes]
              │                                         │
              ▼                                         ▼
   ┌─────────────────────┐                   ┌─────────────────────┐
   │  src/conventions/   │                   │  src/market_data/   │
   │ Hinnant Civil Dates │                   │ Causal Par & Zero   │
   │ L1 Bitset Calendars │                   │ Curve Bootstrapper  │
   │ 6 Day-Count Engines │                   │ + Parallel/Twist    │
   └──────────┬──────────┘                   └──────────┬──────────┘
              │                                         │
              ▼                                         │
   ┌─────────────────────┐                              │
   │   src/schedule/     │                              │
   │ StackSchedule (0    │                              │
   │ Heap Malloc), Stubs │                              │
   │ & EOM Leap Rolls    │                              │
   └──────────┬──────────┘                              │
              │                                         │
              └────────────────────┬────────────────────┘
                                   ▼
                        ┌─────────────────────┐
                        │    src/pricing/     │
                        │ Neumaier PV, Hybrid │
                        │ NR+Brent YTM/Z-Spd, │
                        │ Duration, Convexity,│
                        │ DV01 & Elasticity   │
                        └──────────┬──────────┘
                                   │
          ┌────────────────────────┼────────────────────────┐
          ▼                        ▼                        ▼
┌───────────────────┐    ┌───────────────────┐    ┌───────────────────┐
│   src/runner/     │    │    src/bench/     │    │   tests/ + ui/    │
│ Lock-Free Atomic  │    │ 5ns Fine-Bin HDR  │    │ Hypothesis Proofs │
│ Batch & C-ABI     │    │ Latency Histogram │    │ & 3-Zone Terminal │
└───────────────────┘    └───────────────────┘    └───────────────────┘
```

---

## Repository Layout

```text
yubi/
├── .agents/skills/institutional-ui-design/SKILL.md  # Institutional UI design tokens & anti-cliché rules
├── CMakeLists.txt      # C++20 build (-O3 -fno-fast-math -ffp-contract=off)
├── Dockerfile          # Multi-stage reproducible container (uv.lock + package-lock.json)
├── Makefile            # One-command `make run`, `make ui`, and `make docker-run` targets
├── pyproject.toml      # Python verification & FastAPI dependencies
├── uv.lock             # Cryptographically pinned Python dependency lockfile
├── README.md           # Architectural overview, math formulation, and run commands
├── SUBMISSION.md       # 8-section Yubi technical engineering write-up (<= 800 words)
├── src/
│   ├── conventions/    # Hinnant O(1) civil dates, L1 bitset calendars, 6 day-count conventions
│   ├── market_data/    # Deposit/Zero/Par curve bootstrapper (LogLinearDF & MonotoneCubicZero)
│   ├── schedule/       # Stack-resident cash-flow generator (stubs, step-ups, FRNs, amortizing)
│   ├── pricing/        # Compensated PV, hybrid NR+Brent YTM/Z-spread solver, risk & elasticity
│   ├── runner/         # Lock-free multi-core batch runner, C-ABI exports, FastAPI server
│   └── bench/          # Pre-allocated nanosecond latency histogram & 100k-bond CLI harness
├── tests/
│   ├── unit/           # C++ zero-heap-allocation guard + day-count, roll, par-bootstrap & API tests
│   ├── invariants/     # Hypothesis property-based proofs: round-trip, monotonicity, convexity, elasticity
│   └── adversarial/    # Leap-year 2100 century rollovers, coupon-drop continuity, -4.5%/+135% yields, 100Y
└── ui/                 # React + TypeScript 3-zone institutional fixed-income workstation
```

---

## Mathematical Formulation

### 1. Day-Count Conventions & Holiday Calendars
- **Civil Calendar Arithmetic:** Exact integer serial days since `1970-01-01` via Howard Hinnant's $O(1)$ bijection (`0001-01-01` to `9999-12-31`), immune to OS timezone or DST state.
- **L1-Cache Holiday Bitsets:** `10.55 KB` `uint64_t` bitmasks covering `1970–2200` for `INDIA_RBI_NSE`, `US_SIFMA`, `TARGET2`, and `WEEKEND_ONLY`, resolving `is_business_day` in a single bit-shift lookup.
- **Supported Conventions:** `ACT/ACT (ICMA)` (including short/long notional quasi-coupon stubs per ICMA Rule 251), `ACT/ACT (ISDA)`, `30/360 (US NASD)`, `30E/360 (Eurobond / Indian Corporate NCD)`, `ACT/360`, and `ACT/365F`, paired with `Unadjusted`, `Following`, `Modified Following`, `Preceding`, `Modified Preceding`, and sticky `End-of-Month (EOM)` roll rules.

### 2. Valuation, Safeguarded Solver & Analytical Sensitivities
- **Neumaier Compensated Discounting & Multiplicative Recurrence:**
  $$P_{\text{dirty}}(y) = \sum_{k=0}^{K-1} CF_k \left(1 + \frac{y}{m}\right)^{-\tau_k}, \qquad P_{\text{clean}} = P_{\text{dirty}} - AI$$
  Regular unit-step periods update discount factors via $DF_k = DF_{k-1} (1 + y/m)^{-1}$ with periodic resynchronization and Neumaier compensated summation, avoiding $O(K)$ `std::pow` calls while preventing IEEE-754 mantissa drift on 1,200-period century schedules.
- **Hybrid Newton-Raphson + Bracketed Fallback Solver:** Evaluates $P_{\text{dirty}}(y)$, $\partial P / \partial y$, and $\partial^2 P / \partial y^2$ in a single fused pass. Converges quadratically in `3–5` iterations to $|P(\text{ytm}(P)) - P| \le 10^{-14} \cdot \max(1, P)$, falling back to guaranteed sign-change bisection across `(-m, +∞)` on extreme negative or distressed yields.
- **Analytical Risk Metrics:** Macaulay Duration $D_{\text{mac}}$, Modified Duration $D_{\text{mod}} = -\frac{1}{P_{\text{dirty}}}\frac{\partial P_{\text{dirty}}}{\partial y}$, Analytical Convexity $C = \frac{1}{P_{\text{dirty}}}\frac{\partial^2 P_{\text{dirty}}}{\partial y^2}$, and $\text{DV01} = -\frac{\partial P_{\text{dirty}}}{\partial y} \times 10^{-4}$.

### 3. Order-Book Price Elasticity of Demand ($\epsilon_d$) & Auction Clearing
Models institutional primary/secondary order-book demand $Q(P) = Q_0 \left(\frac{P}{P_{\text{ref}}}\right)^{-\eta} \exp\big(\beta (y(P) - y_{\text{ref}})\big)$:
$$\epsilon_d(P) = \frac{P}{Q(P)}\frac{dQ}{dP} = -\eta - \frac{\beta \cdot P_{\text{clean}}}{P_{\text{dirty}} \cdot D_{\text{mod}}} < 0, \qquad \frac{1}{Q}\frac{dQ}{dy} = -\epsilon_d(P)\frac{P_{\text{dirty}} \cdot D_{\text{mod}}}{P_{\text{clean}}} > 0$$
Solves $Q(P^*) = Q_{\text{supply}}$ via safeguarded Newton-Raphson for exact market-clearing issuance price $P^*$, clearing yield $y^*$, book coverage ratio, and marginal revenue.

---

## Empirical Benchmark Summary (`make bench`)

Measured on Apple Silicon ARM64 (`8` hardware threads, AppleClang 17.0.0, `-O3 -fno-fast-math -ffp-contract=off`) over **`100,000` un-cached synthetic out-of-sample bonds** (full schedule generation + holiday rolls + curve discounting + YTM/Z-spread root-finding + analytical risk + demand elasticity):

| Metric | Measured Result |
| :--- | ---: |
| **Hot-Path Dynamic Heap Allocations** | **`0` allocs** (verified over 10,000 runs) |
| **Full Valuation Latency (`p50`)** | **`6.52 µs`** (`6,522.5 ns`) |
| **Full Valuation Latency (`p95` / `p99`)** | **`23.66 µs` / `41.97 µs`** |
| **Single-Core Batch Throughput** | **`109,365 bonds/sec`** |
| **Multi-Core Batch Throughput (8T)** | **`549,404 bonds/sec`** (`5.02x` speedup) |
| **YTM ↔ Clean Price Round-Trip Residual** | **`< 1.0e-12`** (`< 1e-10` SLA) |

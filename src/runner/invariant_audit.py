"""Live deterministic invariant verification suite backed by libyubi_engine."""

from __future__ import annotations

import time
from datetime import date

from src.runner.bridge import (
    BondEngine,
    BondSpec,
    BusinessDayRoll,
    Calendar,
    DayCount,
    ElasticityParams,
    StubRule,
    ValuationMode,
    get_engine,
)


def run_live_invariant_audit(
    spec: BondSpec | None = None,
    clean_price: float = 99.625,
    elasticity: ElasticityParams | None = None,
    engine: BondEngine | None = None,
) -> dict:
    """Executes empirical invariant assertions on the active bond + adversarial probes."""
    eng = engine or get_engine()
    t0 = time.perf_counter_ns()

    active = spec or BondSpec()
    el = elasticity or ElasticityParams(ref_clean_price=100.0, ref_yield=active.coupon_rate or 0.07)

    checks: list[dict] = []

    # 1. Round-Trip Price-YTM Parity: |P(ytm(P)) - P| < 1e-10
    v_clean = eng.valuate(active, ValuationMode.FROM_CLEAN_PRICE, clean_price, elasticity=el)
    v_rt = eng.valuate(active, ValuationMode.FROM_YTM, v_clean["ytm"])
    rt_err = abs(v_rt["clean_price"] - clean_price) if (v_clean["ok"] and v_rt["ok"]) else 1.0
    checks.append(
        {
            "id": "INV-01",
            "name": "YTM Round-Trip Parity |P(ytm(P)) - P|",
            "threshold": "< 1.00e-10",
            "residual": rt_err,
            "passed": bool(v_clean["ok"] and v_rt["ok"] and rt_err < 1e-10),
        }
    )

    # 2. Clean / Dirty / Accrued Accounting Identity
    acct_err = abs((v_clean["clean_price"] + v_clean["accrued_interest"]) - v_clean["dirty_price"])
    ai_nonneg = v_clean["accrued_interest"] >= -1e-15
    checks.append(
        {
            "id": "INV-02",
            "name": "Clean + Accrued == Dirty Identity",
            "threshold": "< 1.00e-12",
            "residual": acct_err,
            "passed": bool(v_clean["ok"] and ai_nonneg and acct_err < 1e-12),
        }
    )

    # 3. Strict Yield-Price Monotonicity (dP/dy < 0)
    # Use h_1 = 1e-6 (~eps^(1/3)) for 1st-derivative FD so O(D_mod^3 * h_1^2) truncation stays < 1e-8 even on 100Y bonds
    dy_slope = 1e-6
    v_up_s = eng.valuate(active, ValuationMode.FROM_YTM, v_clean["ytm"] + dy_slope)
    v_dn_s = eng.valuate(active, ValuationMode.FROM_YTM, v_clean["ytm"] - dy_slope)
    dp = v_up_s["dirty_price"] - v_dn_s["dirty_price"]
    fd_slope_err = abs(
        (-dp / (2.0 * dy_slope)) - (v_clean["dirty_price"] * v_clean["modified_duration"])
    ) / max(1.0, v_clean["dirty_price"])
    checks.append(
        {
            "id": "INV-03",
            "name": "Strict Yield-Price Monotonicity (dP/dy < 0)",
            "threshold": "dP < 0 & FD < 1e-6",
            "residual": fd_slope_err,
            "passed": bool(
                v_up_s["ok"]
                and v_dn_s["ok"]
                and dp < 0.0
                and v_clean["modified_duration"] > 0.0
                and fd_slope_err < 1e-6
            ),
        }
    )

    # 4. Option-Free Positive Convexity & 2nd-Order Taylor Bound (h_2 = 1e-4 ~ eps^(1/4))
    dy = 1e-4
    v_up = eng.valuate(active, ValuationMode.FROM_YTM, v_clean["ytm"] + dy)
    v_dn = eng.valuate(active, ValuationMode.FROM_YTM, v_clean["ytm"] - dy)
    d2p_fd = (v_up["dirty_price"] - 2.0 * v_clean["dirty_price"] + v_dn["dirty_price"]) / (dy * dy)
    conv_fd = d2p_fd / max(1e-12, v_clean["dirty_price"])
    conv_rel_err = abs(conv_fd - v_clean["convexity"]) / max(1.0, abs(v_clean["convexity"]))
    checks.append(
        {
            "id": "INV-04",
            "name": "Positive Convexity & 2nd-Order Taylor Parity",
            "threshold": "C > 0 & rel < 1e-5",
            "residual": conv_rel_err,
            "passed": bool(v_clean["convexity"] > 0.0 and conv_rel_err < 1e-5),
        }
    )

    # 5. Price Elasticity of Demand Chain-Rule & Clearing Equilibrium Q(P*) == Supply
    el_out = v_clean["elasticity"]
    if el_out is not None:
        p_star = el_out["clearing_clean_price"]
        v_clear = eng.valuate(active, ValuationMode.FROM_CLEAN_PRICE, p_star, elasticity=el)
        clear_err = abs(v_clear["elasticity"]["subscription_ratio"] - 1.0) if v_clear["elasticity"] else 1.0
        eps_neg = el_out["point_price_elasticity"] < 0.0
        el_pass = bool(eps_neg and clear_err < 1e-8)
    else:
        clear_err = 1.0
        el_pass = False
    checks.append(
        {
            "id": "INV-05",
            "name": "Demand Elasticity dQ/dP < 0 & Clearing |Q(P*)/S - 1|",
            "threshold": "< 1.00e-08",
            "residual": clear_err,
            "passed": el_pass,
        }
    )

    # 6. Leap-Year Century Rollover & Negative-Yield Stress Probe
    century_spec = BondSpec(
        face_value=100.0,
        coupon_rate=0.025,
        frequency=2,
        issue_date=date(2024, 2, 29),
        settlement_date=date(2026, 12, 4),
        maturity_date=date(2100, 2, 28),
        day_count=DayCount.ACT_ACT_ICMA,
        bdc=BusinessDayRoll.MODIFIED_FOLLOWING,
        calendar=Calendar.TARGET2,
        stub_rule=StubRule.SHORT_FRONT,
        end_of_month=True,
    )
    v_neg = eng.valuate(century_spec, ValuationMode.FROM_YTM, -0.0125)
    v_neg_rt = eng.valuate(century_spec, ValuationMode.FROM_CLEAN_PRICE, v_neg["clean_price"])
    neg_err = abs(v_neg_rt["ytm"] - (-0.0125)) if (v_neg["ok"] and v_neg_rt["ok"]) else 1.0
    checks.append(
        {
            "id": "INV-06",
            "name": "Leap-2024->2100 Century & Negative Yield (-1.25%)",
            "threshold": "< 1.00e-11",
            "residual": neg_err,
            "passed": bool(v_neg["ok"] and v_neg_rt["ok"] and neg_err < 1e-11),
        }
    )

    # 7. Multi-Core Bit-Exact IEEE-754 Determinism (1 Thread vs 8 Threads)
    batch_items = [(active, ValuationMode.FROM_CLEAN_PRICE, 92.0 + 0.25 * k) for k in range(64)]
    b1 = eng.valuate_batch(batch_items, num_threads=1)
    b8 = eng.valuate_batch(batch_items, num_threads=8)
    max_thread_diff = max(abs(x["dirty_price"] - y["dirty_price"]) + abs(x["ytm"] - y["ytm"]) for x, y in zip(b1, b8))
    checks.append(
        {
            "id": "INV-07",
            "name": "1-Thread vs 8-Thread Bit-Exact Determinism",
            "threshold": "== 0.00e+00",
            "residual": max_thread_diff,
            "passed": max_thread_diff == 0.0,
        }
    )

    elapsed_us = (time.perf_counter_ns() - t0) / 1_000.0
    return {
        "all_passed": all(c["passed"] for c in checks),
        "passed_count": sum(1 for c in checks if c["passed"]),
        "total_count": len(checks),
        "audit_latency_us": round(elapsed_us, 2),
        "checks": checks,
    }

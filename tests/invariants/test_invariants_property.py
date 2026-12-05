"""Property-based mathematical invariant proofs using Hypothesis over C++20 libyubi_engine."""

from __future__ import annotations

from datetime import date, timedelta

from hypothesis import HealthCheck, given, settings
from hypothesis import strategies as st

from src.runner.bridge import (
    BondSpec,
    BusinessDayRoll,
    Calendar,
    DayCount,
    ElasticityParams,
    StubRule,
    ValuationMode,
    get_engine,
)

ENGINE = get_engine()

# Strategy generating diverse realistic & stress fixed-income term sheets
bond_spec_strategy = st.builds(
    lambda coupon, freq, issue_offset, mat_days, dcc, bdc, cal, stub, eom: BondSpec(
        face_value=100.0,
        coupon_rate=0.0 if freq == 0 else coupon,
        frequency=freq,
        issue_date=date(2026, 12, 4) - timedelta(days=issue_offset),
        settlement_date=date(2026, 12, 4),
        maturity_date=date(2026, 12, 4) + timedelta(days=mat_days),
        day_count=DayCount(dcc),
        bdc=BusinessDayRoll(bdc),
        calendar=Calendar(cal),
        stub_rule=StubRule(stub),
        end_of_month=eom,
    ),
    coupon=st.floats(min_value=0.0, max_value=0.18, allow_nan=False, allow_infinity=False),
    freq=st.sampled_from([0, 1, 2, 4, 12]),
    issue_offset=st.integers(min_value=0, max_value=2500),
    mat_days=st.integers(min_value=35, max_value=365 * 40),
    dcc=st.integers(min_value=0, max_value=5),
    bdc=st.integers(min_value=0, max_value=4),
    cal=st.integers(min_value=0, max_value=3),
    stub=st.integers(min_value=0, max_value=3),
    eom=st.booleans(),
)


@settings(max_examples=250, deadline=None, suppress_health_check=[HealthCheck.too_slow])
@given(
    spec=bond_spec_strategy,
    target_ytm=st.floats(min_value=-0.03, max_value=0.25, allow_nan=False, allow_infinity=False),
)
def test_invariant_ytm_price_round_trip_and_accounting_identity(
    spec: BondSpec, target_ytm: float
) -> None:
    """I1 & I2: |P(ytm(P)) - P| < 1e-10 and |(P_clean + AI) - P_dirty| < 1e-12."""
    v1 = ENGINE.valuate(spec, ValuationMode.FROM_YTM, target_ytm)
    assert v1["ok"]

    # Clean + Accrued == Dirty accounting identity
    assert abs((v1["clean_price"] + v1["accrued_interest"]) - v1["dirty_price"]) < 1e-12
    assert v1["accrued_interest"] >= -1e-14

    if v1["clean_price"] > 1.0:
        v2 = ENGINE.valuate(spec, ValuationMode.FROM_CLEAN_PRICE, v1["clean_price"])
        assert v2["ok"]
        # Round-trip clean price parity strictly < 1e-10
        assert abs(v2["clean_price"] - v1["clean_price"]) < 1e-10 * max(1.0, v1["clean_price"])
        assert abs(v2["ytm"] - target_ytm) < 1e-9


@settings(max_examples=200, deadline=None, suppress_health_check=[HealthCheck.too_slow])
@given(
    spec=bond_spec_strategy,
    y_base=st.floats(min_value=-0.02, max_value=0.20, allow_nan=False, allow_infinity=False),
    delta_y=st.floats(min_value=1e-4, max_value=0.05, allow_nan=False, allow_infinity=False),
)
def test_invariant_strict_monotonicity_and_positive_convexity(
    spec: BondSpec, y_base: float, delta_y: float
) -> None:
    """I3 & I4: y1 < y2 => P_dirty(y1) > P_dirty(y2), ModDur > 0, and Convexity > 0."""
    v_lo = ENGINE.valuate(spec, ValuationMode.FROM_YTM, y_base)
    v_hi = ENGINE.valuate(spec, ValuationMode.FROM_YTM, y_base + delta_y)
    assert v_lo["ok"] and v_hi["ok"]

    # Strict inverse price-yield monotonicity
    assert v_lo["dirty_price"] > v_hi["dirty_price"]
    assert v_lo["modified_duration"] > 0.0
    assert v_lo["dv01"] > 0.0
    assert v_lo["convexity"] > 0.0

    # Convexity tangent inequality: exact convex curve lies strictly above linear tangent!
    tangent_dirty_at_hi = v_lo["dirty_price"] * (1.0 - v_lo["modified_duration"] * delta_y)
    assert v_hi["dirty_price"] > tangent_dirty_at_hi - 1e-11


@settings(max_examples=120, deadline=None, suppress_health_check=[HealthCheck.too_slow])
@given(
    spec=bond_spec_strategy,
    eta=st.floats(min_value=0.5, max_value=4.0, allow_nan=False, allow_infinity=False),
    beta=st.floats(min_value=1.0, max_value=25.0, allow_nan=False, allow_infinity=False),
    supply=st.floats(min_value=40.0, max_value=160.0, allow_nan=False, allow_infinity=False),
)
def test_invariant_price_elasticity_chain_rule_and_clearing(
    spec: BondSpec, eta: float, beta: float, supply: float
) -> None:
    """I5: Analytical price elasticity matches central FD and clearing P* satisfies Q(P*) == S."""
    base_val = ENGINE.valuate(spec, ValuationMode.FROM_YTM, 0.07)
    assert base_val["ok"]
    p0 = base_val["clean_price"]
    if p0 < 5.0:
        return

    el = ElasticityParams(
        base_demand=100.0,
        issue_supply=supply,
        ref_clean_price=p0,
        ref_yield=0.07,
        price_elasticity_eta=eta,
        yield_sensitivity_beta=beta,
    )
    res = ENGINE.valuate(spec, ValuationMode.FROM_CLEAN_PRICE, p0, elasticity=el)
    assert res["ok"] and res["elasticity"] is not None
    el_out = res["elasticity"]

    # Law of demand: dQ/dP < 0 and dQ/dy > 0
    assert el_out["point_price_elasticity"] < 0.0
    assert el_out["yield_semi_elasticity"] > 0.0

    # Verify analytical elasticity against central finite differences across C++ YTM solver
    dp = max(1e-6, 1e-6 * p0)
    r_up = ENGINE.valuate(spec, ValuationMode.FROM_CLEAN_PRICE, p0 + dp, elasticity=el)
    r_dn = ENGINE.valuate(spec, ValuationMode.FROM_CLEAN_PRICE, p0 - dp, elasticity=el)
    q_up = r_up["elasticity"]["quantity_demanded"]
    q_dn = r_dn["elasticity"]["quantity_demanded"]
    q_mid = el_out["quantity_demanded"]
    eps_fd = (p0 / q_mid) * ((q_up - q_dn) / (2.0 * dp))
    assert abs(eps_fd - el_out["point_price_elasticity"]) / abs(el_out["point_price_elasticity"]) < 1e-7

    # Verify market-clearing equilibrium Q(P*) == issue_supply
    p_star = el_out["clearing_clean_price"]
    r_star = ENGINE.valuate(spec, ValuationMode.FROM_CLEAN_PRICE, p_star, elasticity=el)
    assert r_star["ok"] and r_star["elasticity"] is not None
    assert abs(r_star["elasticity"]["subscription_ratio"] - 1.0) < 1e-8

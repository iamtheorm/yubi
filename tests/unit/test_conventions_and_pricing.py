"""Unit verification tests for day-count fractions, holiday rolls, schedules, and structured bonds."""

from __future__ import annotations

import math
from datetime import date

import pytest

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


@pytest.fixture(scope="module")
def engine():
    return get_engine()


def test_day_count_standard_vectors(engine) -> None:
    # ACT/360 and ACT/365F exact day ratios
    assert math.isclose(
        engine.year_fraction("2026-01-01", "2026-07-01", DayCount.ACT_360),
        181.0 / 360.0,
        abs_tol=1e-15,
    )
    assert math.isclose(
        engine.year_fraction("2026-01-01", "2026-07-01", DayCount.ACT_365F),
        181.0 / 365.0,
        abs_tol=1e-15,
    )

    # 30/360 US vs 30E/360 on Feb EOM -> Aug 31
    assert math.isclose(
        engine.year_fraction("2024-02-29", "2024-08-31", DayCount.THIRTY_360_US),
        180.0 / 360.0,
        abs_tol=1e-15,
    )
    assert math.isclose(
        engine.year_fraction("2024-02-29", "2024-08-31", DayCount.THIRTY_E_360),
        181.0 / 360.0,
        abs_tol=1e-15,
    )

    # ACT/ACT ISDA across leap/non-leap boundary (2024 leap -> 2025 non-leap)
    expected_isda = (184.0 / 366.0) + (181.0 / 365.0)
    assert math.isclose(
        engine.year_fraction("2024-07-01", "2025-07-01", DayCount.ACT_ACT_ISDA),
        expected_isda,
        abs_tol=1e-14,
    )

    # ACT/ACT ICMA short front stub: 2 months inside a 6-month notional quasi-period
    alpha_stub = engine.year_fraction(
        "2026-06-15",
        "2026-08-15",
        DayCount.ACT_ACT_ICMA,
        ref1="2026-06-15",
        ref2="2026-08-15",
        frequency=2,
        is_front_stub=True,
    )
    # Quasi-period is [2026-02-15, 2026-08-15] = 181 days; actual = 61 days
    assert math.isclose(alpha_stub, 61.0 / (2.0 * 181.0), abs_tol=1e-14)


def test_holiday_calendar_and_modified_following_rolls(engine) -> None:
    # 2026-01-26 is Monday (India Republic Day -> rolls to Tuesday 2026-01-27)
    assert (
        engine.adjust_date("2026-01-26", Calendar.INDIA_RBI_NSE, BusinessDayRoll.FOLLOWING)
        == "2026-01-27"
    )

    # 2026-05-31 is Sunday (month-end!):
    # Following rolls into June (2026-06-01), whereas Modified Following stays in May (2026-05-29)!
    assert (
        engine.adjust_date("2026-05-31", Calendar.INDIA_RBI_NSE, BusinessDayRoll.FOLLOWING)
        == "2026-06-01"
    )
    assert (
        engine.adjust_date("2026-05-31", Calendar.INDIA_RBI_NSE, BusinessDayRoll.MODIFIED_FOLLOWING)
        == "2026-05-29"
    )


def test_par_bond_at_coupon_equals_par_clean_price(engine) -> None:
    # On an exact coupon boundary with YTM == coupon_rate, Clean Price == Face Value (100.0)
    spec = BondSpec(
        face_value=100.0,
        coupon_rate=0.0750,
        frequency=2,
        issue_date="2024-06-15",
        settlement_date="2026-06-15",
        maturity_date="2034-06-15",
        day_count=DayCount.ACT_ACT_ICMA,
        bdc=BusinessDayRoll.UNADJUSTED,
        calendar=Calendar.WEEKEND_ONLY,
    )
    res = engine.valuate(spec, ValuationMode.FROM_YTM, 0.0750)
    assert res["ok"]
    assert math.isclose(res["accrued_interest"], 0.0, abs_tol=1e-14)
    assert math.isclose(res["clean_price"], 100.0, abs_tol=1e-11)
    assert math.isclose(res["dirty_price"], 100.0, abs_tol=1e-11)


def test_amortizing_and_step_up_cashflow_conservation(engine) -> None:
    spec = BondSpec(
        face_value=1000.0,
        coupon_rate=0.060,
        frequency=2,
        issue_date="2025-01-15",
        settlement_date="2026-04-10",
        maturity_date="2030-01-15",
        day_count=DayCount.THIRTY_E_360,
        amortizing_per_period=0.10,  # 10% per semi-annual period across 10 periods
        steps=(("2027-01-15", 0.070), ("2029-01-15", 0.0825)),
    )
    flows = engine.cashflows(spec, ytm_for_pv=0.068)
    assert len(flows) == 10
    total_principal = sum(r["principal_payment"] for r in flows)
    assert math.isclose(total_principal, 1000.0, abs_tol=1e-11)
    assert math.isclose(flows[0]["coupon_rate"], 0.060, abs_tol=1e-12)
    assert math.isclose(flows[5]["coupon_rate"], 0.070, abs_tol=1e-12)
    assert math.isclose(flows[-1]["coupon_rate"], 0.0825, abs_tol=1e-12)


def test_floating_rate_note_and_elasticity_clearing(engine) -> None:
    frn = BondSpec(
        face_value=100.0,
        coupon_rate=0.0,
        frequency=4,
        issue_date="2025-12-04",
        settlement_date="2026-12-04",
        maturity_date="2031-12-04",
        day_count=DayCount.ACT_365F,
        is_floating=True,
        floating_spread=0.0085,
    )
    el = ElasticityParams(
        base_demand=120.0,
        issue_supply=80.0,
        ref_clean_price=100.0,
        ref_yield=0.078,
        price_elasticity_eta=2.1,
        yield_sensitivity_beta=10.0,
    )
    res = engine.valuate(frn, ValuationMode.FROM_CURVE, 0.0085, elasticity=el)
    assert res["ok"]
    assert res["clean_price"] > 0.0
    assert res["elasticity"] is not None
    assert res["elasticity"]["point_price_elasticity"] < 0.0
    assert res["elasticity"]["clearing_clean_price"] > 0.0

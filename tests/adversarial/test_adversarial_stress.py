"""Adversarial & out-of-sample stress suite: leap rollovers, accrued continuity, extreme yields, 100Y tenors."""

from __future__ import annotations

import math
from datetime import date, timedelta

from src.runner.bridge import (
    BondSpec,
    BusinessDayRoll,
    Calendar,
    DayCount,
    StubRule,
    ValuationMode,
    get_engine,
)
from src.runner.invariant_audit import run_live_invariant_audit

ENGINE = get_engine()


def test_leap_year_feb_29_and_2100_non_leap_century_rollovers() -> None:
    # Issued on leap day 2024-02-29, maturing 2104-02-29 (1,000+ cash flows crossing 2100 non-leap century!)
    spec = BondSpec(
        face_value=100.0,
        coupon_rate=0.0525,
        frequency=12,  # Monthly -> 960 coupon periods!
        issue_date="2024-02-29",
        settlement_date="2026-12-04",
        maturity_date="2104-02-29",
        day_count=DayCount.ACT_ACT_ICMA,
        bdc=BusinessDayRoll.MODIFIED_FOLLOWING,
        calendar=Calendar.TARGET2,
        end_of_month=True,
    )
    flows = ENGINE.cashflows(spec, ytm_for_pv=0.0525)
    assert len(flows) == 960
    # Check 2028 leap year vs 2100 non-leap century year accrual end dates
    accrual_ends = {r["accrual_end"] for r in flows}
    assert "2028-02-29" in accrual_ends
    assert "2100-02-28" in accrual_ends  # 2100 is divisible by 100, not 400 -> non-leap!

    v = ENGINE.valuate(spec, ValuationMode.FROM_CLEAN_PRICE, 94.125)
    assert v["ok"]
    v_rt = ENGINE.valuate(spec, ValuationMode.FROM_YTM, v["ytm"])
    assert abs(v_rt["clean_price"] - 94.125) < 1e-10


def test_accrued_interest_continuity_and_clean_price_smoothness_across_coupon_date() -> None:
    # Coupon paid on 2027-02-14 (semi-annual 7.18% G-Sec)
    coupon_date = date(2027, 2, 14)
    ytm = 0.0718
    clean_prices = []
    accrueds = []

    for offset in (-3, -2, -1, 0, 1, 2, 3):
        settle = coupon_date + timedelta(days=offset)
        spec = BondSpec(
            face_value=100.0,
            coupon_rate=0.0718,
            frequency=2,
            issue_date="2023-08-14",
            settlement_date=settle,
            maturity_date="2033-08-14",
            day_count=DayCount.ACT_ACT_ICMA,
            bdc=BusinessDayRoll.UNADJUSTED,
            calendar=Calendar.WEEKEND_ONLY,
        )
        res = ENGINE.valuate(spec, ValuationMode.FROM_YTM, ytm)
        assert res["ok"]
        clean_prices.append(res["clean_price"])
        accrueds.append(res["accrued_interest"])

    # Before coupon date: AI approaches half-annual coupon (~3.59); on coupon date (idx 3): resets to 0.0!
    assert accrueds[0] < accrueds[1] < accrueds[2]
    assert accrueds[2] > 3.50
    assert math.isclose(accrueds[3], 0.0, abs_tol=1e-14)
    assert accrueds[3] < accrueds[4] < accrueds[5]

    # Clean price at constant par YTM stays continuous (~100.0) without jumping by 3.59 at coupon drop!
    for cp in clean_prices:
        assert abs(cp - 100.0) < 0.02


def test_thirty_360_day_30_to_31_one_day_before_maturity_singularity_guard() -> None:
    # Adversarial edge case: settling 2026-08-30 on a bond maturing 2026-08-31 under 30/360
    for dcc in (DayCount.THIRTY_360_US, DayCount.THIRTY_E_360):
        spec = BondSpec(
            face_value=100.0,
            coupon_rate=0.08,
            frequency=2,
            issue_date="2021-08-31",
            settlement_date="2026-08-30",
            maturity_date="2026-08-31",
            day_count=dcc,
            end_of_month=True,
        )
        v1 = ENGINE.valuate(spec, ValuationMode.FROM_YTM, 0.075)
        assert v1["ok"]
        assert v1["modified_duration"] > 0.0
        v2 = ENGINE.valuate(spec, ValuationMode.FROM_CLEAN_PRICE, v1["clean_price"])
        assert v2["ok"]
        assert abs(v2["clean_price"] - v1["clean_price"]) < 1e-11


def test_extreme_negative_yields_distressed_debt_zero_coupon_and_100y_century() -> None:
    # 1. Deeply negative yield (-4.5%)
    neg_bond = BondSpec(
        face_value=100.0,
        coupon_rate=0.0,
        frequency=0,
        issue_date="2024-01-01",
        settlement_date="2026-12-04",
        maturity_date="2036-01-01",
        day_count=DayCount.ACT_ACT_ISDA,
    )
    v_neg = ENGINE.valuate(neg_bond, ValuationMode.FROM_YTM, -0.045)
    assert v_neg["ok"] and v_neg["clean_price"] > 100.0
    v_neg_rt = ENGINE.valuate(neg_bond, ValuationMode.FROM_CLEAN_PRICE, v_neg["clean_price"])
    assert v_neg_rt["ok"] and abs(v_neg_rt["ytm"] - (-0.045)) < 1e-11

    # 2. Distressed high-yield bond (+135% YTM!)
    distressed = BondSpec(
        face_value=100.0,
        coupon_rate=0.09,
        frequency=2,
        issue_date="2022-06-01",
        settlement_date="2026-12-04",
        maturity_date="2029-06-01",
    )
    v_dist = ENGINE.valuate(distressed, ValuationMode.FROM_YTM, 1.35)
    assert v_dist["ok"] and v_dist["clean_price"] < 40.0
    v_dist_rt = ENGINE.valuate(distressed, ValuationMode.FROM_CLEAN_PRICE, v_dist["clean_price"])
    assert v_dist_rt["ok"] and abs(v_dist_rt["clean_price"] - v_dist["clean_price"]) < 1e-11

    # 3. 100-Year Century Bond (2026 -> 2126, 1,200 monthly coupons)
    century = BondSpec(
        face_value=100.0,
        coupon_rate=0.0615,
        frequency=12,
        issue_date="2026-06-01",
        settlement_date="2026-12-04",
        maturity_date="2126-06-01",
        day_count=DayCount.ACT_ACT_ICMA,
    )
    v_cent = ENGINE.valuate(century, ValuationMode.FROM_CLEAN_PRICE, 88.50)
    assert v_cent["ok"] and v_cent["cashflow_count"] == 1194
    v_cent_rt = ENGINE.valuate(century, ValuationMode.FROM_YTM, v_cent["ytm"])
    assert abs(v_cent_rt["clean_price"] - 88.50) < 1e-10


def test_multithreaded_batch_bit_exact_determinism_and_live_audit() -> None:
    audit = run_live_invariant_audit()
    assert audit["all_passed"]
    assert audit["passed_count"] == audit["total_count"]

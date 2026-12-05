"""Independent closed-form financial math & API graph accuracy verification using mock data."""

from __future__ import annotations

import ctypes
import math
from datetime import date

from fastapi.testclient import TestClient

from src.runner.bridge import (
    BondSpec,
    BusinessDayRoll,
    Calendar,
    CurveInstrumentType,
    DayCount,
    ElasticityParams,
    InterpMode,
    ValuationMode,
    YubiCurveInstrumentC,
    YubiElasticitySpecC,
    YubiValuationOutC,
    date_to_serial,
    get_engine,
)
from src.runner.server import app

client = TestClient(app)
ENGINE = get_engine()


def test_closed_form_bullet_bond_dcf_and_sensitivities() -> None:
    """Verify C++20 engine against independent closed-form Python DCF & derivative formulas."""
    face = 1000.0
    coupon_rate = 0.08  # 8% annual
    freq = 2            # semi-annual -> 40 per period
    ytm = 0.06          # 6% nominal semi-annual -> 3% per period
    n_periods = 6       # 3 years exact on coupon date

    spec = BondSpec(
        face_value=face,
        coupon_rate=coupon_rate,
        frequency=freq,
        issue_date=date(2026, 6, 15),
        settlement_date=date(2026, 6, 15),
        maturity_date=date(2029, 6, 15),
        day_count=DayCount.THIRTY_E_360,
        bdc=BusinessDayRoll.UNADJUSTED,
        calendar=Calendar.WEEKEND_ONLY,
    )
    res = ENGINE.valuate(spec, ValuationMode.FROM_YTM, ytm)
    assert res["ok"]

    # Independent closed-form Python evaluation
    r = ytm / freq
    c = face * coupon_rate / freq
    cfs = [c] * (n_periods - 1) + [c + face]
    expected_dirty = sum(cf * ((1.0 + r) ** (-k)) for k, cf in enumerate(cfs, start=1))
    d1 = sum(k * cf * ((1.0 + r) ** (-k)) for k, cf in enumerate(cfs, start=1))
    d2 = sum(k * (k + 1) * cf * ((1.0 + r) ** (-k)) for k, cf in enumerate(cfs, start=1))

    expected_mac_dur = (d1 / expected_dirty) / freq
    expected_mod_dur = expected_mac_dur / (1.0 + r)
    expected_conv = (d2 / expected_dirty) / ((freq * (1.0 + r)) ** 2)
    expected_dv01 = expected_dirty * expected_mod_dur * 1e-4

    assert math.isclose(res["accrued_interest"], 0.0, abs_tol=1e-12)
    assert math.isclose(res["dirty_price"], expected_dirty, abs_tol=1e-10)
    assert math.isclose(res["clean_price"], expected_dirty, abs_tol=1e-10)
    assert math.isclose(res["macaulay_duration"], expected_mac_dur, abs_tol=1e-10)
    assert math.isclose(res["modified_duration"], expected_mod_dur, abs_tol=1e-10)
    assert math.isclose(res["convexity"], expected_conv, abs_tol=1e-9)
    assert math.isclose(res["dv01"], expected_dv01, abs_tol=1e-10)


def test_closed_form_zero_coupon_bond_and_elasticity() -> None:
    """Verify exact closed-form zero-coupon valuation & isoelastic demand clearing."""
    face = 100.0
    ytm = 0.05
    spec = BondSpec(
        face_value=face,
        coupon_rate=0.0,
        frequency=0,
        issue_date=date(2026, 1, 1),
        settlement_date=date(2026, 1, 1),
        maturity_date=date(2031, 1, 1),  # 1826 days (includes 2028 leap year)
        day_count=DayCount.ACT_365F,
        bdc=BusinessDayRoll.UNADJUSTED,
        calendar=Calendar.WEEKEND_ONLY,
    )
    el = ElasticityParams(
        base_demand=120.0,
        issue_supply=90.0,
        ref_clean_price=100.0,
        ref_yield=0.05,
        price_elasticity_eta=2.0,
        yield_sensitivity_beta=10.0,
    )
    res = ENGINE.valuate(spec, ValuationMode.FROM_YTM, ytm, elasticity=el)
    assert res["ok"] and res["elasticity"] is not None

    t_years = (date(2031, 1, 1) - date(2026, 1, 1)).days / 365.0
    tau = 2.0 * t_years
    expected_price = face * ((1.0 + ytm / 2.0) ** (-tau))
    expected_mac_dur = t_years
    expected_mod_dur = t_years / (1.0 + ytm / 2.0)

    assert math.isclose(res["clean_price"], expected_price, abs_tol=1e-11)
    assert math.isclose(res["macaulay_duration"], expected_mac_dur, abs_tol=1e-11)
    assert math.isclose(res["modified_duration"], expected_mod_dur, abs_tol=1e-11)

    # Closed-form demand at evaluated price & ytm
    expected_q = 120.0 * ((expected_price / 100.0) ** (-2.0)) * math.exp(10.0 * (ytm - 0.05))
    expected_eps = -2.0 - (10.0 * expected_price) / (expected_price * expected_mod_dur)
    assert math.isclose(res["elasticity"]["quantity_demanded"], expected_q, rel_tol=1e-10)
    assert math.isclose(res["elasticity"]["point_price_elasticity"], expected_eps, rel_tol=1e-10)
    assert math.isclose(res["elasticity"]["subscription_ratio"], expected_q / 90.0, rel_tol=1e-10)


def test_custom_curve_bootstrapping_via_c_abi() -> None:
    """Verify dynamic custom curve bootstrapping from mock deposit + par-bond quotes."""
    ref = date(2026, 12, 4)
    ref_serial = date_to_serial(ref)
    quotes = [
        (CurveInstrumentType.DEPOSIT, date(2027, 6, 4), 0.0550, 1, DayCount.ACT_365F),
        (CurveInstrumentType.PAR_BOND, date(2028, 12, 4), 0.0580, 2, DayCount.THIRTY_E_360),
        (CurveInstrumentType.PAR_BOND, date(2031, 12, 4), 0.0610, 2, DayCount.THIRTY_E_360),
        (CurveInstrumentType.PAR_BOND, date(2036, 12, 4), 0.0640, 2, DayCount.THIRTY_E_360),
    ]
    c_inst = (YubiCurveInstrumentC * len(quotes))(
        *(
            YubiCurveInstrumentC(
                type=int(t),
                maturity_serial=date_to_serial(m),
                quote_rate=r,
                frequency=f,
                day_count=int(dcc),
                bdc=int(BusinessDayRoll.MODIFIED_FOLLOWING),
                calendar=int(Calendar.WEEKEND_ONLY),
            )
            for t, m, r, f, dcc in quotes
        )
    )

    # Price a par bond matching the 10Y quote (6.40%) at zero Z-spread -> must price to 100.0000
    par_10y = BondSpec(
        face_value=100.0,
        coupon_rate=0.0640,
        frequency=2,
        issue_date=ref,
        settlement_date=ref,
        maturity_date=date(2036, 12, 4),
        day_count=DayCount.THIRTY_E_360,
        bdc=BusinessDayRoll.MODIFIED_FOLLOWING,
        calendar=Calendar.WEEKEND_ONLY,
    ).to_c()

    for interp in (InterpMode.LOG_LINEAR_DF, InterpMode.MONOTONE_CUBIC_ZERO):
        out = YubiValuationOutC()
        el = YubiElasticitySpecC(100.0, 75.0, 100.0, 0.064, 1.85, 12.0)
        ok = ENGINE._lib.yubi_price_bond_custom_curve(
            ctypes.byref(par_10y),
            int(ValuationMode.FROM_CURVE),
            0.0,
            ref_serial,
            c_inst,
            len(quotes),
            int(interp),
            0.0,
            0.0,
            ctypes.byref(el),
            ctypes.byref(out),
        )
        assert ok == 1
        assert math.isclose(out.clean_price, 100.0, abs_tol=1e-10)


def test_api_graph_data_and_cashflow_pv_reconciliation() -> None:
    """Verify every chart series & cash-flow table returned by /api/v1/workstation."""
    resp = client.post(
        "/api/v1/workstation",
        json={
            "bond": {
                "isin": "TESTMOCK001",
                "name": "Mock 7.50% 2031 Bond",
                "face_value": 100.0,
                "coupon_rate": 0.075,
                "frequency": 2,
                "issue_date": "2024-06-15",
                "settlement_date": "2026-12-04",
                "maturity_date": "2031-06-15",
                "day_count": 3,
                "bdc": 2,
                "calendar": 1,
                "stub_rule": 0,
                "end_of_month": False,
            },
            "mode": "from_clean_price",
            "input_value": 101.25,
            "curve_parallel_bps": 50.0,
            "curve_twist_bps": 0.0,
            "elasticity": {
                "base_demand": 110.0,
                "issue_supply": 80.0,
                "ref_clean_price": 100.0,
                "ref_yield": 0.075,
                "price_elasticity_eta": 2.0,
                "yield_sensitivity_beta": 12.0,
            },
        },
    )
    assert resp.status_code == 200
    data = resp.json()
    val = data["valuation"]

    # 1. Cash-flow PV sum must equal Dirty Price
    future_pv_sum = sum(r["present_value"] for r in data["cashflows"] if r["is_future"])
    assert math.isclose(future_pv_sum, val["dirty_price"], abs_tol=1e-9)

    # 2. Yield Curve graph: +50 bps parallel shock must shift every tenor by exactly +0.0050
    for pt in data["curve_samples"]:
        assert math.isclose(pt["shocked_zero_rate"] - pt["base_zero_rate"], 0.0050, abs_tol=1e-12)
        assert math.isclose(pt["shocked_df"], math.exp(-pt["shocked_zero_rate"] * pt["tenor_years"]), abs_tol=1e-12)

    # 3. Price-Yield Convexity graph: strictly decreasing in YTM & strictly >= linear tangent
    py = data["price_yield_curve"]
    for i in range(len(py) - 1):
        assert py[i]["ytm"] < py[i + 1]["ytm"]
        assert py[i]["clean_price"] > py[i + 1]["clean_price"]
    for pt in py:
        assert pt["clean_price"] >= pt["tangent_clean_price"] - 1e-10

    # 4. Demand Elasticity graph: strictly downward sloping in clean price
    dc = data["demand_curve"]
    for i in range(len(dc) - 1):
        assert dc[i]["clean_price"] < dc[i + 1]["clean_price"]
        assert dc[i]["demand_qty"] > dc[i + 1]["demand_qty"]
        assert dc[i]["point_elasticity"] < 0.0

    # 5. All 7 live invariants pass
    assert data["invariants"]["all_passed"] is True

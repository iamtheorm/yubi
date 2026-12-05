"""FastAPI C-ABI server powering the Institutional Fixed-Income Workstation."""

from __future__ import annotations

from pathlib import Path
from typing import Literal

from fastapi import FastAPI, HTTPException
from fastapi.middleware.cors import CORSMiddleware
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field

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
from src.runner.invariant_audit import run_live_invariant_audit

app = FastAPI(
    title="Yubi High-Precision Bond Pricing Engine API",
    version="1.0.0",
)

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)


class StepTierPayload(BaseModel):
    effective_date: str
    coupon_rate: float


class BondPayload(BaseModel):
    isin: str = "IN0020230085"
    name: str = "7.18% GS 2033 (India Sovereign)"
    face_value: float = Field(default=100.0, gt=0.0, le=1_000_000_000.0)
    coupon_rate: float = Field(default=0.0718, ge=0.0, le=1.0)
    frequency: int = Field(default=2)
    issue_date: str = "2023-08-14"
    settlement_date: str = "2026-12-04"
    maturity_date: str = "2033-08-14"
    day_count: int = Field(default=0, ge=0, le=5)
    bdc: int = Field(default=2, ge=0, le=4)
    calendar: int = Field(default=1, ge=0, le=3)
    stub_rule: int = Field(default=0, ge=0, le=3)
    end_of_month: bool = False
    adjust_accrual_dates: bool = False
    is_floating: bool = False
    floating_spread: float = 0.0
    amortizing_per_period: float = Field(default=0.0, ge=0.0, le=1.0)
    steps: list[StepTierPayload] = Field(default_factory=list)

    def to_spec(self) -> BondSpec:
        return BondSpec(
            face_value=self.face_value,
            coupon_rate=self.coupon_rate,
            frequency=self.frequency,
            issue_date=self.issue_date,
            settlement_date=self.settlement_date,
            maturity_date=self.maturity_date,
            day_count=DayCount(self.day_count),
            bdc=BusinessDayRoll(self.bdc),
            calendar=Calendar(self.calendar),
            stub_rule=StubRule(self.stub_rule),
            end_of_month=self.end_of_month,
            adjust_accrual_dates=self.adjust_accrual_dates,
            is_floating=self.is_floating,
            floating_spread=self.floating_spread,
            amortizing_per_period=self.amortizing_per_period,
            steps=tuple((s.effective_date, s.coupon_rate) for s in self.steps),
        )


class ElasticityPayload(BaseModel):
    base_demand: float = Field(default=100.0, gt=0.0)
    issue_supply: float = Field(default=75.0, gt=0.0)
    ref_clean_price: float = Field(default=100.0, gt=0.0)
    ref_yield: float = Field(default=0.0718)
    price_elasticity_eta: float = Field(default=1.85, ge=0.0, le=25.0)
    yield_sensitivity_beta: float = Field(default=12.0, ge=0.0, le=100.0)

    def to_params(self) -> ElasticityParams:
        return ElasticityParams(
            base_demand=self.base_demand,
            issue_supply=self.issue_supply,
            ref_clean_price=self.ref_clean_price,
            ref_yield=self.ref_yield,
            price_elasticity_eta=self.price_elasticity_eta,
            yield_sensitivity_beta=self.yield_sensitivity_beta,
        )


class WorkstationRequest(BaseModel):
    bond: BondPayload = Field(default_factory=BondPayload)
    mode: Literal["from_ytm", "from_clean_price", "from_curve"] = "from_clean_price"
    input_value: float = 99.625
    curve_parallel_bps: float = Field(default=0.0, ge=-500.0, le=500.0)
    curve_twist_bps: float = Field(default=0.0, ge=-300.0, le=300.0)
    elasticity: ElasticityPayload = Field(default_factory=ElasticityPayload)


class BenchmarkRequest(BaseModel):
    num_bonds: int = Field(default=100_000, ge=1_000, le=500_000)
    num_threads: int = Field(default=0, ge=0, le=64)


INSTITUTIONAL_BLOTTER_PRESETS: list[dict] = [
    {
        "id": "gsec-2033",
        "isin": "IN0020230085",
        "name": "7.18% GS 2033 (India G-Sec)",
        "face_value": 100.0,
        "coupon_rate": 0.0718,
        "frequency": 2,
        "issue_date": "2023-08-14",
        "settlement_date": "2026-12-04",
        "maturity_date": "2033-08-14",
        "day_count": int(DayCount.THIRTY_E_360),
        "bdc": int(BusinessDayRoll.MODIFIED_FOLLOWING),
        "calendar": int(Calendar.INDIA_RBI_NSE),
        "stub_rule": int(StubRule.SHORT_FRONT),
        "end_of_month": False,
        "default_mode": "from_clean_price",
        "default_input": 99.8500,
        "z_spread_bps": 0.0,
    },
    {
        "id": "aaa-ncd-2029",
        "isin": "INE002A08690",
        "name": "8.05% AAA Corp NCD 2029",
        "face_value": 100.0,
        "coupon_rate": 0.0805,
        "frequency": 1,
        "issue_date": "2024-10-21",
        "settlement_date": "2026-12-04",
        "maturity_date": "2029-10-21",
        "day_count": int(DayCount.ACT_ACT_ICMA),
        "bdc": int(BusinessDayRoll.MODIFIED_FOLLOWING),
        "calendar": int(Calendar.INDIA_RBI_NSE),
        "stub_rule": int(StubRule.SHORT_FRONT),
        "end_of_month": False,
        "default_mode": "from_curve",
        "default_input": 0.0082,
        "z_spread_bps": 82.0,
    },
    {
        "id": "ust-10y-2036",
        "isin": "US91282CJZ59",
        "name": "4.25% US Treasury 2036",
        "face_value": 100.0,
        "coupon_rate": 0.0425,
        "frequency": 2,
        "issue_date": "2026-02-15",
        "settlement_date": "2026-12-04",
        "maturity_date": "2036-02-15",
        "day_count": int(DayCount.ACT_ACT_ICMA),
        "bdc": int(BusinessDayRoll.FOLLOWING),
        "calendar": int(Calendar.US_SIFMA),
        "stub_rule": int(StubRule.SHORT_FRONT),
        "end_of_month": True,
        "default_mode": "from_ytm",
        "default_input": 0.0438,
        "z_spread_bps": -245.0,
    },
    {
        "id": "bund-strip-neg",
        "isin": "DE0001102580",
        "name": "0.00% Sovereign Zero Strip",
        "face_value": 100.0,
        "coupon_rate": 0.0,
        "frequency": 0,
        "issue_date": "2024-02-29",
        "settlement_date": "2026-12-04",
        "maturity_date": "2032-02-29",
        "day_count": int(DayCount.ACT_ACT_ISDA),
        "bdc": int(BusinessDayRoll.MODIFIED_FOLLOWING),
        "calendar": int(Calendar.TARGET2),
        "stub_rule": int(StubRule.SHORT_FRONT),
        "end_of_month": True,
        "default_mode": "from_ytm",
        "default_input": -0.0045,
        "z_spread_bps": -710.0,
    },
    {
        "id": "century-2120",
        "isin": "AT0000A2HLC4",
        "name": "2.10% Century Sovereign 2120",
        "face_value": 100.0,
        "coupon_rate": 0.0210,
        "frequency": 1,
        "issue_date": "2020-06-30",
        "settlement_date": "2026-12-04",
        "maturity_date": "2120-06-30",
        "day_count": int(DayCount.ACT_ACT_ICMA),
        "bdc": int(BusinessDayRoll.MODIFIED_FOLLOWING),
        "calendar": int(Calendar.TARGET2),
        "stub_rule": int(StubRule.SHORT_FRONT),
        "end_of_month": True,
        "default_mode": "from_ytm",
        "default_input": 0.0285,
        "z_spread_bps": -430.0,
    },
    {
        "id": "amort-ncd-2031",
        "isin": "INE901X07124",
        "name": "8.65% Amortizing Infra NCD 2031",
        "face_value": 100.0,
        "coupon_rate": 0.0865,
        "frequency": 4,
        "issue_date": "2025-03-31",
        "settlement_date": "2026-12-04",
        "maturity_date": "2031-03-31",
        "day_count": int(DayCount.ACT_365F),
        "bdc": int(BusinessDayRoll.MODIFIED_FOLLOWING),
        "calendar": int(Calendar.INDIA_RBI_NSE),
        "stub_rule": int(StubRule.SHORT_FRONT),
        "end_of_month": True,
        "amortizing_per_period": 0.04,
        "default_mode": "from_curve",
        "default_input": 0.0145,
        "z_spread_bps": 145.0,
    },
]

_MODE_MAP = {
    "from_ytm": ValuationMode.FROM_YTM,
    "from_clean_price": ValuationMode.FROM_CLEAN_PRICE,
    "from_curve": ValuationMode.FROM_CURVE,
}


@app.get("/api/v1/health")
def health() -> dict:
    return {"status": "ok", "engine": "libyubi_engine_cpp20", "zero_alloc_hot_path": True}


@app.get("/api/v1/presets")
def get_presets() -> dict:
    return {"presets": INSTITUTIONAL_BLOTTER_PRESETS}


@app.post("/api/v1/workstation")
def evaluate_workstation(req: WorkstationRequest) -> dict:
    eng = get_engine()
    spec = req.bond.to_spec()
    el_params = req.elasticity.to_params()
    mode = _MODE_MAP[req.mode]

    valuation = eng.valuate(
        spec=spec,
        mode=mode,
        input_value=req.input_value,
        curve_parallel_bps=req.curve_parallel_bps,
        curve_twist_bps=req.curve_twist_bps,
        elasticity=el_params,
    )
    if not valuation["ok"]:
        raise HTTPException(
            status_code=400,
            detail="Invalid term-sheet parameters or settlement >= maturity.",
        )

    cashflows = eng.cashflows(
        spec=spec,
        ytm_for_pv=valuation["ytm"],
        curve_parallel_bps=req.curve_parallel_bps,
        curve_twist_bps=req.curve_twist_bps,
    )

    curve_samples = eng.sample_curve(
        ref_date=req.bond.settlement_date,
        parallel_bps=req.curve_parallel_bps,
        twist_bps=req.curve_twist_bps,
        num_samples=60,
    )

    center_y = valuation["ytm"]
    py_min = max(-0.045, center_y - 0.06)
    py_max = min(0.35, center_y + 0.06)
    price_yield_curve = eng.sample_price_yield(
        spec=spec,
        center_ytm=center_y,
        min_ytm=py_min,
        max_ytm=py_max,
        num_points=65,
    )

    center_p = max(5.0, valuation["clean_price"])
    demand_curve = eng.sample_demand(
        spec=spec,
        elasticity=el_params,
        min_clean_price=max(2.0, center_p * 0.82),
        max_clean_price=center_p * 1.18,
        num_points=65,
    )

    # Evaluate comparative 6-bond institutional blotter under active curve shock
    blotter_items = []
    for preset in INSTITUTIONAL_BLOTTER_PRESETS:
        b_spec = BondSpec(
            face_value=preset["face_value"],
            coupon_rate=preset["coupon_rate"],
            frequency=preset["frequency"],
            issue_date=preset["issue_date"],
            settlement_date=req.bond.settlement_date,
            maturity_date=preset["maturity_date"],
            day_count=DayCount(preset["day_count"]),
            bdc=BusinessDayRoll(preset["bdc"]),
            calendar=Calendar(preset["calendar"]),
            stub_rule=StubRule(preset["stub_rule"]),
            end_of_month=preset["end_of_month"],
            amortizing_per_period=preset.get("amortizing_per_period", 0.0),
        )
        blotter_items.append((b_spec, ValuationMode.FROM_CURVE, preset["z_spread_bps"] * 1e-4))

    blotter_vals = eng.valuate_batch(
        blotter_items,
        curve_parallel_bps=req.curve_parallel_bps,
        curve_twist_bps=req.curve_twist_bps,
        num_threads=4,
    )
    blotter = [
        {
            **preset,
            "valuation": b_val,
        }
        for preset, b_val in zip(INSTITUTIONAL_BLOTTER_PRESETS, blotter_vals)
    ]

    invariants = run_live_invariant_audit(
        spec=spec,
        clean_price=max(1.0, valuation["clean_price"]),
        elasticity=el_params,
        engine=eng,
    )

    return {
        "valuation": valuation,
        "cashflows": cashflows,
        "curve_samples": curve_samples,
        "price_yield_curve": price_yield_curve,
        "demand_curve": demand_curve,
        "blotter": blotter,
        "invariants": invariants,
    }


@app.post("/api/v1/benchmark")
def trigger_benchmark(req: BenchmarkRequest) -> dict:
    eng = get_engine()
    return eng.benchmark(num_bonds=req.num_bonds, num_threads=req.num_threads)


# Serve compiled UI bundle in production mode when ui/dist exists
_UI_DIST = Path(__file__).resolve().parents[2] / "ui" / "dist"
if _UI_DIST.exists():
    app.mount("/", StaticFiles(directory=str(_UI_DIST), html=True), name="ui")

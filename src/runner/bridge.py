"""Typed zero-copy ctypes C-ABI bridge to libyubi_engine."""

from __future__ import annotations

import ctypes
from dataclasses import dataclass
from datetime import date
from enum import IntEnum
from pathlib import Path
from typing import Sequence


class DayCount(IntEnum):
    ACT_ACT_ICMA = 0
    ACT_ACT_ISDA = 1
    THIRTY_360_US = 2
    THIRTY_E_360 = 3
    ACT_360 = 4
    ACT_365F = 5


class BusinessDayRoll(IntEnum):
    UNADJUSTED = 0
    FOLLOWING = 1
    MODIFIED_FOLLOWING = 2
    PRECEDING = 3
    MODIFIED_PRECEDING = 4


class Calendar(IntEnum):
    WEEKEND_ONLY = 0
    INDIA_RBI_NSE = 1
    US_SIFMA = 2
    TARGET2 = 3


class StubRule(IntEnum):
    SHORT_FRONT = 0
    LONG_FRONT = 1
    SHORT_BACK = 2
    LONG_BACK = 3


class ValuationMode(IntEnum):
    FROM_YTM = 0
    FROM_CLEAN_PRICE = 1
    FROM_CURVE = 2


class CurveInstrumentType(IntEnum):
    DEPOSIT = 0
    ZERO_RATE = 1
    PAR_BOND = 2


class InterpMode(IntEnum):
    LOG_LINEAR_DF = 0
    MONOTONE_CUBIC_ZERO = 1


class YubiBondSpecC(ctypes.Structure):
    _fields_ = [
        ("face_value", ctypes.c_double),
        ("coupon_rate", ctypes.c_double),
        ("frequency", ctypes.c_int32),
        ("issue_serial", ctypes.c_int32),
        ("settlement_serial", ctypes.c_int32),
        ("maturity_serial", ctypes.c_int32),
        ("day_count", ctypes.c_int32),
        ("bdc", ctypes.c_int32),
        ("calendar", ctypes.c_int32),
        ("stub_rule", ctypes.c_int32),
        ("end_of_month", ctypes.c_int32),
        ("adjust_accrual_dates", ctypes.c_int32),
        ("is_floating", ctypes.c_int32),
        ("floating_spread", ctypes.c_double),
        ("amortizing_per_period", ctypes.c_double),
        ("step_count", ctypes.c_uint32),
        ("step_dates", ctypes.c_int32 * 8),
        ("step_rates", ctypes.c_double * 8),
    ]


class YubiElasticitySpecC(ctypes.Structure):
    _fields_ = [
        ("base_demand", ctypes.c_double),
        ("issue_supply", ctypes.c_double),
        ("ref_clean_price", ctypes.c_double),
        ("ref_yield", ctypes.c_double),
        ("price_elasticity_eta", ctypes.c_double),
        ("yield_sensitivity_beta", ctypes.c_double),
    ]


class YubiCurveInstrumentC(ctypes.Structure):
    _fields_ = [
        ("type", ctypes.c_int32),
        ("maturity_serial", ctypes.c_int32),
        ("quote_rate", ctypes.c_double),
        ("frequency", ctypes.c_int32),
        ("day_count", ctypes.c_int32),
        ("bdc", ctypes.c_int32),
        ("calendar", ctypes.c_int32),
    ]


class YubiValuationOutC(ctypes.Structure):
    _fields_ = [
        ("ok", ctypes.c_int32),
        ("clean_price", ctypes.c_double),
        ("dirty_price", ctypes.c_double),
        ("accrued_interest", ctypes.c_double),
        ("ytm", ctypes.c_double),
        ("z_spread", ctypes.c_double),
        ("macaulay_duration", ctypes.c_double),
        ("modified_duration", ctypes.c_double),
        ("convexity", ctypes.c_double),
        ("dv01", ctypes.c_double),
        ("solver_iterations", ctypes.c_uint32),
        ("cashflow_count", ctypes.c_uint32),
        ("elasticity_ok", ctypes.c_int32),
        ("quantity_demanded", ctypes.c_double),
        ("subscription_ratio", ctypes.c_double),
        ("point_price_elasticity", ctypes.c_double),
        ("yield_semi_elasticity", ctypes.c_double),
        ("marginal_revenue", ctypes.c_double),
        ("clearing_clean_price", ctypes.c_double),
        ("clearing_ytm", ctypes.c_double),
        ("clearing_spread_bps", ctypes.c_double),
    ]


class YubiCashFlowRowC(ctypes.Structure):
    _fields_ = [
        ("accrual_start_serial", ctypes.c_int32),
        ("accrual_end_serial", ctypes.c_int32),
        ("payment_serial", ctypes.c_int32),
        ("accrual_factor", ctypes.c_double),
        ("coupon_rate", ctypes.c_double),
        ("remaining_notional", ctypes.c_double),
        ("coupon_amount", ctypes.c_double),
        ("principal_payment", ctypes.c_double),
        ("total_cash_flow", ctypes.c_double),
        ("discount_factor", ctypes.c_double),
        ("present_value", ctypes.c_double),
        ("is_stub", ctypes.c_int32),
        ("is_future", ctypes.c_int32),
    ]


class YubiCurveSampleC(ctypes.Structure):
    _fields_ = [
        ("tenor_years", ctypes.c_double),
        ("base_zero_rate", ctypes.c_double),
        ("shocked_zero_rate", ctypes.c_double),
        ("shocked_df", ctypes.c_double),
    ]


class YubiPriceYieldPointC(ctypes.Structure):
    _fields_ = [
        ("ytm", ctypes.c_double),
        ("clean_price", ctypes.c_double),
        ("dirty_price", ctypes.c_double),
        ("tangent_dirty_price", ctypes.c_double),
    ]


class YubiDemandPointC(ctypes.Structure):
    _fields_ = [
        ("clean_price", ctypes.c_double),
        ("ytm", ctypes.c_double),
        ("demand_qty", ctypes.c_double),
        ("point_elasticity", ctypes.c_double),
    ]


class YubiBenchmarkReportC(ctypes.Structure):
    _fields_ = [
        ("sample_count", ctypes.c_uint64),
        ("threads_used", ctypes.c_uint32),
        ("p50_ns", ctypes.c_double),
        ("p95_ns", ctypes.c_double),
        ("p99_ns", ctypes.c_double),
        ("p999_ns", ctypes.c_double),
        ("mean_ns", ctypes.c_double),
        ("min_ns", ctypes.c_double),
        ("max_ns", ctypes.c_double),
        ("single_thread_bonds_per_sec", ctypes.c_double),
        ("multi_thread_bonds_per_sec", ctypes.c_double),
        ("parallel_speedup", ctypes.c_double),
        ("total_wall_ms", ctypes.c_double),
        ("checksum", ctypes.c_double),
    ]


_EPOCH = date(1970, 1, 1)


def date_to_serial(d: date | str) -> int:
    if isinstance(d, str):
        d = date.fromisoformat(d)
    return (d - _EPOCH).days


def serial_to_iso(serial: int) -> str:
    return date.fromordinal(_EPOCH.toordinal() + serial).isoformat()


@dataclass(frozen=True)
class BondSpec:
    face_value: float = 100.0
    coupon_rate: float = 0.0718
    frequency: int = 2
    issue_date: date | str = date(2023, 8, 14)
    settlement_date: date | str = date(2026, 12, 4)
    maturity_date: date | str = date(2033, 8, 14)
    day_count: DayCount = DayCount.ACT_ACT_ICMA
    bdc: BusinessDayRoll = BusinessDayRoll.MODIFIED_FOLLOWING
    calendar: Calendar = Calendar.INDIA_RBI_NSE
    stub_rule: StubRule = StubRule.SHORT_FRONT
    end_of_month: bool = False
    adjust_accrual_dates: bool = False
    is_floating: bool = False
    floating_spread: float = 0.0
    amortizing_per_period: float = 0.0
    steps: tuple[tuple[date | str, float], ...] = ()

    def to_c(self) -> YubiBondSpecC:
        c = YubiBondSpecC()
        c.face_value = self.face_value
        c.coupon_rate = self.coupon_rate
        c.frequency = int(self.frequency)
        c.issue_serial = date_to_serial(self.issue_date)
        c.settlement_serial = date_to_serial(self.settlement_date)
        c.maturity_serial = date_to_serial(self.maturity_date)
        c.day_count = int(self.day_count)
        c.bdc = int(self.bdc)
        c.calendar = int(self.calendar)
        c.stub_rule = int(self.stub_rule)
        c.end_of_month = 1 if self.end_of_month else 0
        c.adjust_accrual_dates = 1 if self.adjust_accrual_dates else 0
        c.is_floating = 1 if self.is_floating else 0
        c.floating_spread = self.floating_spread
        c.amortizing_per_period = self.amortizing_per_period
        n_steps = min(len(self.steps), 8)
        c.step_count = n_steps
        for idx in range(n_steps):
            c.step_dates[idx] = date_to_serial(self.steps[idx][0])
            c.step_rates[idx] = float(self.steps[idx][1])
        return c


@dataclass(frozen=True)
class ElasticityParams:
    base_demand: float = 100.0
    issue_supply: float = 75.0
    ref_clean_price: float = 100.0
    ref_yield: float = 0.0718
    price_elasticity_eta: float = 1.85
    yield_sensitivity_beta: float = 12.0

    def to_c(self) -> YubiElasticitySpecC:
        return YubiElasticitySpecC(
            base_demand=self.base_demand,
            issue_supply=self.issue_supply,
            ref_clean_price=self.ref_clean_price,
            ref_yield=self.ref_yield,
            price_elasticity_eta=self.price_elasticity_eta,
            yield_sensitivity_beta=self.yield_sensitivity_beta,
        )


def _load_library() -> ctypes.CDLL:
    repo_root = Path(__file__).resolve().parents[2]
    candidates = [
        repo_root / "build" / "libyubi_engine.dylib",
        repo_root / "build" / "libyubi_engine.so",
        repo_root / "build" / "yubi_engine.dll",
    ]
    for path in candidates:
        if path.exists():
            lib = ctypes.CDLL(str(path))
            _bind_signatures(lib)
            return lib
    raise FileNotFoundError(
        f"Compiled libyubi_engine not found in {repo_root / 'build'}. Run `make build` first."
    )


def _bind_signatures(lib: ctypes.CDLL) -> None:
    lib.yubi_days_from_ymd.argtypes = [ctypes.c_int32, ctypes.c_int32, ctypes.c_int32]
    lib.yubi_days_from_ymd.restype = ctypes.c_int32

    lib.yubi_ymd_from_days.argtypes = [
        ctypes.c_int32,
        ctypes.POINTER(ctypes.c_int32),
        ctypes.POINTER(ctypes.c_int32),
        ctypes.POINTER(ctypes.c_int32),
    ]
    lib.yubi_ymd_from_days.restype = None

    lib.yubi_adjust_business_day.argtypes = [ctypes.c_int32, ctypes.c_int32, ctypes.c_int32]
    lib.yubi_adjust_business_day.restype = ctypes.c_int32

    lib.yubi_year_fraction.argtypes = [
        ctypes.c_int32,
        ctypes.c_int32,
        ctypes.c_int32,
        ctypes.c_int32,
        ctypes.c_int32,
        ctypes.c_int32,
        ctypes.c_int32,
    ]
    lib.yubi_year_fraction.restype = ctypes.c_double

    lib.yubi_price_bond.argtypes = [
        ctypes.POINTER(YubiBondSpecC),
        ctypes.c_int32,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.POINTER(YubiElasticitySpecC),
        ctypes.POINTER(YubiValuationOutC),
    ]
    lib.yubi_price_bond.restype = ctypes.c_int32

    lib.yubi_price_bond_custom_curve.argtypes = [
        ctypes.POINTER(YubiBondSpecC),
        ctypes.c_int32,
        ctypes.c_double,
        ctypes.c_int32,
        ctypes.POINTER(YubiCurveInstrumentC),
        ctypes.c_size_t,
        ctypes.c_int32,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.POINTER(YubiElasticitySpecC),
        ctypes.POINTER(YubiValuationOutC),
    ]
    lib.yubi_price_bond_custom_curve.restype = ctypes.c_int32

    lib.yubi_generate_cashflows.argtypes = [
        ctypes.POINTER(YubiBondSpecC),
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.POINTER(YubiCashFlowRowC),
        ctypes.c_size_t,
    ]
    lib.yubi_generate_cashflows.restype = ctypes.c_size_t

    lib.yubi_sample_default_curve.argtypes = [
        ctypes.c_int32,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.POINTER(YubiCurveSampleC),
        ctypes.c_size_t,
    ]
    lib.yubi_sample_default_curve.restype = ctypes.c_size_t

    lib.yubi_sample_price_yield.argtypes = [
        ctypes.POINTER(YubiBondSpecC),
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.POINTER(YubiPriceYieldPointC),
        ctypes.c_size_t,
    ]
    lib.yubi_sample_price_yield.restype = ctypes.c_size_t

    lib.yubi_sample_demand.argtypes = [
        ctypes.POINTER(YubiBondSpecC),
        ctypes.POINTER(YubiElasticitySpecC),
        ctypes.c_double,
        ctypes.c_double,
        ctypes.POINTER(YubiDemandPointC),
        ctypes.c_size_t,
    ]
    lib.yubi_sample_demand.restype = ctypes.c_size_t

    lib.yubi_price_batch.argtypes = [
        ctypes.POINTER(YubiBondSpecC),
        ctypes.POINTER(ctypes.c_int32),
        ctypes.POINTER(ctypes.c_double),
        ctypes.c_size_t,
        ctypes.c_double,
        ctypes.c_double,
        ctypes.c_uint32,
        ctypes.POINTER(YubiValuationOutC),
    ]
    lib.yubi_price_batch.restype = ctypes.c_int32

    lib.yubi_run_benchmark.argtypes = [
        ctypes.c_size_t,
        ctypes.c_uint32,
        ctypes.c_uint64,
        ctypes.POINTER(YubiBenchmarkReportC),
    ]
    lib.yubi_run_benchmark.restype = None


class BondEngine:
    """High-level deterministic wrapper around the C++20 libyubi_engine kernel."""

    def __init__(self) -> None:
        self._lib = _load_library()

    def year_fraction(
        self,
        d1: date | str,
        d2: date | str,
        dcc: DayCount,
        ref1: date | str | None = None,
        ref2: date | str | None = None,
        frequency: int = 2,
        is_front_stub: bool = True,
    ) -> float:
        s1 = date_to_serial(d1)
        s2 = date_to_serial(d2)
        r1 = date_to_serial(ref1) if ref1 is not None else 0
        r2 = date_to_serial(ref2) if ref2 is not None else 0
        return float(
            self._lib.yubi_year_fraction(
                s1, s2, int(dcc), r1, r2, int(frequency), 1 if is_front_stub else 0
            )
        )

    def adjust_date(self, d: date | str, calendar: Calendar, bdc: BusinessDayRoll) -> str:
        s = self._lib.yubi_adjust_business_day(date_to_serial(d), int(calendar), int(bdc))
        return serial_to_iso(int(s))

    def valuate(
        self,
        spec: BondSpec,
        mode: ValuationMode = ValuationMode.FROM_CLEAN_PRICE,
        input_value: float = 100.0,
        curve_parallel_bps: float = 0.0,
        curve_twist_bps: float = 0.0,
        elasticity: ElasticityParams | None = None,
    ) -> dict:
        c_spec = spec.to_c()
        c_out = YubiValuationOutC()
        c_el = elasticity.to_c() if elasticity is not None else None
        el_ptr = ctypes.byref(c_el) if c_el is not None else None

        ok = self._lib.yubi_price_bond(
            ctypes.byref(c_spec),
            int(mode),
            float(input_value),
            float(curve_parallel_bps),
            float(curve_twist_bps),
            el_ptr,
            ctypes.byref(c_out),
        )
        return self._out_to_dict(c_out, bool(ok))

    def cashflows(
        self,
        spec: BondSpec,
        ytm_for_pv: float,
        curve_parallel_bps: float = 0.0,
        curve_twist_bps: float = 0.0,
    ) -> list[dict]:
        c_spec = spec.to_c()
        max_rows = 1216
        buf = (YubiCashFlowRowC * max_rows)()
        n = self._lib.yubi_generate_cashflows(
            ctypes.byref(c_spec),
            float(ytm_for_pv),
            float(curve_parallel_bps),
            float(curve_twist_bps),
            buf,
            max_rows,
        )
        rows: list[dict] = []
        for i in range(n):
            r = buf[i]
            rows.append(
                {
                    "period": i + 1,
                    "accrual_start": serial_to_iso(r.accrual_start_serial),
                    "accrual_end": serial_to_iso(r.accrual_end_serial),
                    "payment_date": serial_to_iso(r.payment_serial),
                    "accrual_factor": r.accrual_factor,
                    "coupon_rate": r.coupon_rate,
                    "remaining_notional": r.remaining_notional,
                    "coupon_amount": r.coupon_amount,
                    "principal_payment": r.principal_payment,
                    "total_cash_flow": r.total_cash_flow,
                    "discount_factor": r.discount_factor,
                    "present_value": r.present_value,
                    "is_stub": bool(r.is_stub),
                    "is_future": bool(r.is_future),
                }
            )
        return rows

    def sample_curve(
        self,
        ref_date: date | str = date(2026, 12, 4),
        parallel_bps: float = 0.0,
        twist_bps: float = 0.0,
        num_samples: int = 60,
    ) -> list[dict]:
        buf = (YubiCurveSampleC * num_samples)()
        n = self._lib.yubi_sample_default_curve(
            date_to_serial(ref_date), float(parallel_bps), float(twist_bps), buf, num_samples
        )
        return [
            {
                "tenor_years": buf[i].tenor_years,
                "base_zero_rate": buf[i].base_zero_rate,
                "shocked_zero_rate": buf[i].shocked_zero_rate,
                "shocked_df": buf[i].shocked_df,
            }
            for i in range(n)
        ]

    def sample_price_yield(
        self,
        spec: BondSpec,
        center_ytm: float,
        min_ytm: float = -0.02,
        max_ytm: float = 0.16,
        num_points: int = 65,
    ) -> list[dict]:
        c_spec = spec.to_c()
        buf = (YubiPriceYieldPointC * num_points)()
        n = self._lib.yubi_sample_price_yield(
            ctypes.byref(c_spec), float(center_ytm), float(min_ytm), float(max_ytm), buf, num_points
        )
        return [
            {
                "ytm": buf[i].ytm,
                "clean_price": buf[i].clean_price,
                "dirty_price": buf[i].dirty_price,
                "tangent_clean_price": buf[i].tangent_dirty_price,
            }
            for i in range(n)
        ]

    def sample_demand(
        self,
        spec: BondSpec,
        elasticity: ElasticityParams,
        min_clean_price: float = 85.0,
        max_clean_price: float = 115.0,
        num_points: int = 65,
    ) -> list[dict]:
        c_spec = spec.to_c()
        c_el = elasticity.to_c()
        buf = (YubiDemandPointC * num_points)()
        n = self._lib.yubi_sample_demand(
            ctypes.byref(c_spec),
            ctypes.byref(c_el),
            float(min_clean_price),
            float(max_clean_price),
            buf,
            num_points,
        )
        return [
            {
                "clean_price": buf[i].clean_price,
                "ytm": buf[i].ytm,
                "demand_qty": buf[i].demand_qty,
                "point_elasticity": buf[i].point_elasticity,
            }
            for i in range(n)
        ]

    def valuate_batch(
        self,
        items: Sequence[tuple[BondSpec, ValuationMode, float]],
        curve_parallel_bps: float = 0.0,
        curve_twist_bps: float = 0.0,
        num_threads: int = 0,
    ) -> list[dict]:
        n = len(items)
        if n == 0:
            return []
        specs_arr = (YubiBondSpecC * n)(*(item[0].to_c() for item in items))
        modes_arr = (ctypes.c_int32 * n)(*(int(item[1]) for item in items))
        vals_arr = (ctypes.c_double * n)(*(float(item[2]) for item in items))
        out_arr = (YubiValuationOutC * n)()

        self._lib.yubi_price_batch(
            specs_arr,
            modes_arr,
            vals_arr,
            n,
            float(curve_parallel_bps),
            float(curve_twist_bps),
            int(num_threads),
            out_arr,
        )
        return [self._out_to_dict(out_arr[i], bool(out_arr[i].ok)) for i in range(n)]

    def benchmark(
        self,
        num_bonds: int = 100_000,
        num_threads: int = 0,
        seed: int = 0x5955424932303236,
    ) -> dict:
        rep = YubiBenchmarkReportC()
        self._lib.yubi_run_benchmark(int(num_bonds), int(num_threads), int(seed), ctypes.byref(rep))
        return {
            "sample_count": int(rep.sample_count),
            "threads_used": int(rep.threads_used),
            "p50_ns": rep.p50_ns,
            "p95_ns": rep.p95_ns,
            "p99_ns": rep.p99_ns,
            "p999_ns": rep.p999_ns,
            "mean_ns": rep.mean_ns,
            "min_ns": rep.min_ns,
            "max_ns": rep.max_ns,
            "single_thread_bonds_per_sec": rep.single_thread_bonds_per_sec,
            "multi_thread_bonds_per_sec": rep.multi_thread_bonds_per_sec,
            "parallel_speedup": rep.parallel_speedup,
            "total_wall_ms": rep.total_wall_ms,
            "checksum": rep.checksum,
        }

    @staticmethod
    def _out_to_dict(c_out: YubiValuationOutC, ok: bool) -> dict:
        res = {
            "ok": ok and bool(c_out.ok),
            "clean_price": c_out.clean_price,
            "dirty_price": c_out.dirty_price,
            "accrued_interest": c_out.accrued_interest,
            "ytm": c_out.ytm,
            "z_spread": c_out.z_spread,
            "macaulay_duration": c_out.macaulay_duration,
            "modified_duration": c_out.modified_duration,
            "convexity": c_out.convexity,
            "dv01": c_out.dv01,
            "solver_iterations": int(c_out.solver_iterations),
            "cashflow_count": int(c_out.cashflow_count),
        }
        if c_out.elasticity_ok:
            res["elasticity"] = {
                "quantity_demanded": c_out.quantity_demanded,
                "subscription_ratio": c_out.subscription_ratio,
                "point_price_elasticity": c_out.point_price_elasticity,
                "yield_semi_elasticity": c_out.yield_semi_elasticity,
                "marginal_revenue": c_out.marginal_revenue,
                "clearing_clean_price": c_out.clearing_clean_price,
                "clearing_ytm": c_out.clearing_ytm,
                "clearing_spread_bps": c_out.clearing_spread_bps,
            }
        else:
            res["elasticity"] = None
        return res


_SINGLETON: BondEngine | None = None


def get_engine() -> BondEngine:
    global _SINGLETON
    if _SINGLETON is None:
        _SINGLETON = BondEngine()
    return _SINGLETON

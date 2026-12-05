import React, { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { AnalyticalCharts, type ChartViewMode } from "./components/AnalyticalCharts";
import { GuidedTour, TOUR_STORAGE_KEY } from "./components/GuidedTour";
import { InsightPanel } from "./components/InsightPanel";
import type {
  BenchmarkReport,
  BlotterPreset,
  BondPayload,
  ElasticityPayload,
  ValuationModeKey,
  WorkstationData,
} from "./types";

const INITIAL_BOND: BondPayload = {
  isin: "IN0020230085",
  name: "7.18% GS 2033 (India G-Sec)",
  face_value: 100.0,
  coupon_rate: 0.0718,
  frequency: 2,
  issue_date: "2023-08-14",
  settlement_date: "2026-12-04",
  maturity_date: "2033-08-14",
  day_count: 3, // 30E/360 (India G-Sec / Corporate convention)
  bdc: 2,       // Modified Following
  calendar: 1,  // INDIA_RBI_NSE
  stub_rule: 0, // Short Front
  end_of_month: false,
  adjust_accrual_dates: false,
  is_floating: false,
  floating_spread: 0.0,
  amortizing_per_period: 0.0,
};

const INITIAL_ELASTICITY: ElasticityPayload = {
  base_demand: 100.0,
  issue_supply: 75.0,
  ref_clean_price: 100.0,
  ref_yield: 0.0718,
  price_elasticity_eta: 1.85,
  yield_sensitivity_beta: 12.0,
};

const DAY_COUNT_LABELS: Record<number, string> = {
  0: "ACT/ACT (ICMA)",
  1: "ACT/ACT (ISDA)",
  2: "30/360 (US NASD)",
  3: "30E/360 (IND/EU)",
  4: "ACT/360",
  5: "ACT/365F",
};

const BDC_LABELS: Record<number, string> = {
  0: "Unadjusted",
  1: "Following",
  2: "Modified Following",
  3: "Preceding",
  4: "Modified Preceding",
};

const CALENDAR_LABELS: Record<number, string> = {
  0: "WEEKEND_ONLY",
  1: "INDIA_RBI_NSE",
  2: "US_SIFMA",
  3: "TARGET2",
};

export const App: React.FC = () => {
  const [theme, setTheme] = useState<"dark" | "light">("dark");
  const [bond, setBond] = useState<BondPayload>(INITIAL_BOND);
  const [mode, setMode] = useState<ValuationModeKey>("from_clean_price");
  const [inputValue, setInputValue] = useState<number>(99.85);
  const [parallelBps, setParallelBps] = useState<number>(0);
  const [twistBps, setTwistBps] = useState<number>(0);
  const [elasticity, setElasticity] = useState<ElasticityPayload>(INITIAL_ELASTICITY);

  const [chartTab, setChartTab] = useState<ChartViewMode>("curve");
  const [blotterTab, setBlotterTab] = useState<"cashflows" | "blotter">("cashflows");

  const [data, setData] = useState<WorkstationData | null>(null);
  const [bench, setBench] = useState<BenchmarkReport | null>(null);
  const [benchRunning, setBenchRunning] = useState<boolean>(false);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [showTour, setShowTour] = useState<boolean>(false);

  // Resizable panel layout state (clamped with strict minimum sizes so no panel can collapse)
  const [leftW, setLeftW] = useState<number>(280);
  const [rightW, setRightW] = useState<number>(356);
  const [chartPct, setChartPct] = useState<number>(48);
  const [dockWeights, setDockWeights] = useState<[number, number, number, number]>([1.15, 1.45, 0.95, 1.15]);

  const gridRef = useRef<HTMLElement | null>(null);
  const centerRef = useRef<HTMLElement | null>(null);
  const dockRef = useRef<HTMLElement | null>(null);

  const startColDrag = useCallback(
    (side: "left" | "right", e: React.MouseEvent) => {
      e.preventDefault();
      const startX = e.clientX;
      const initLeft = leftW;
      const initRight = rightW;
      const totalW = gridRef.current?.clientWidth ?? window.innerWidth;
      const minCenter = 420;

      const onMove = (ev: MouseEvent) => {
        const dx = ev.clientX - startX;
        if (side === "left") {
          const maxLeft = Math.min(460, Math.max(230, totalW - initRight - minCenter - 8));
          setLeftW(Math.round(Math.max(230, Math.min(maxLeft, initLeft + dx))));
        } else {
          const maxRight = Math.min(600, Math.max(280, totalW - initLeft - minCenter - 8));
          setRightW(Math.round(Math.max(280, Math.min(maxRight, initRight - dx))));
        }
      };
      const onUp = () => {
        document.body.style.cursor = "";
        window.removeEventListener("mousemove", onMove);
        window.removeEventListener("mouseup", onUp);
      };
      document.body.style.cursor = "col-resize";
      window.addEventListener("mousemove", onMove);
      window.addEventListener("mouseup", onUp);
    },
    [leftW, rightW]
  );

  const startCenterRowDrag = useCallback(
    (e: React.MouseEvent) => {
      e.preventDefault();
      const startY = e.clientY;
      const totalH = centerRef.current?.clientHeight ?? window.innerHeight - 36;
      const availH = Math.max(360, totalH - 4);
      const initTopH = (chartPct / 100) * availH;
      const minPaneH = 180;

      const onMove = (ev: MouseEvent) => {
        const dy = ev.clientY - startY;
        const maxTopH = Math.max(minPaneH, availH - minPaneH);
        const nextTopH = Math.max(minPaneH, Math.min(maxTopH, initTopH + dy));
        setChartPct(Number(((nextTopH / availH) * 100).toFixed(2)));
      };
      const onUp = () => {
        document.body.style.cursor = "";
        window.removeEventListener("mousemove", onMove);
        window.removeEventListener("mouseup", onUp);
      };
      document.body.style.cursor = "row-resize";
      window.addEventListener("mousemove", onMove);
      window.addEventListener("mouseup", onUp);
    },
    [chartPct]
  );

  const startDockDrag = useCallback((idx: 0 | 1 | 2, e: React.MouseEvent) => {
    e.preventDefault();
    const dockEl = dockRef.current;
    if (!dockEl) return;
    const panels = Array.from(dockEl.querySelectorAll<HTMLElement>(":scope > .dock-panel"));
    if (panels.length !== 4) return;

    const startY = e.clientY;
    const initHeights = panels.map((p) => p.getBoundingClientRect().height) as [
      number,
      number,
      number,
      number
    ];
    const minHeights: [number, number, number, number] = [80, 96, 80, 96];

    const onMove = (ev: MouseEvent) => {
      const dy = ev.clientY - startY;
      const next: [number, number, number, number] = [...initHeights];
      const pairTotal = initHeights[idx] + initHeights[idx + 1];
      const minA = minHeights[idx];
      const minB = minHeights[idx + 1];
      const clampedA = Math.max(minA, Math.min(pairTotal - minB, initHeights[idx] + dy));
      next[idx] = clampedA;
      next[idx + 1] = pairTotal - clampedA;
      const sum = next[0] + next[1] + next[2] + next[3];
      if (sum > 0) {
        setDockWeights([
          (next[0] / sum) * 4,
          (next[1] / sum) * 4,
          (next[2] / sum) * 4,
          (next[3] / sum) * 4,
        ]);
      }
    };
    const onUp = () => {
      document.body.style.cursor = "";
      window.removeEventListener("mousemove", onMove);
      window.removeEventListener("mouseup", onUp);
    };
    document.body.style.cursor = "row-resize";
    window.addEventListener("mousemove", onMove);
    window.addEventListener("mouseup", onUp);
  }, []);

  // First-time visitors get the guided walkthrough once the first valuation has loaded.
  const dataReady = data !== null;
  useEffect(() => {
    if (!dataReady) return;
    try {
      if (!window.localStorage.getItem(TOUR_STORAGE_KEY)) {
        const t = window.setTimeout(() => setShowTour(true), 350);
        return () => window.clearTimeout(t);
      }
    } catch {
      /* storage unavailable: skip auto-start */
    }
  }, [dataReady]);

  const closeTour = useCallback(() => {
    setShowTour(false);
    try {
      window.localStorage.setItem(TOUR_STORAGE_KEY, "1");
    } catch {
      /* ignore */
    }
  }, []);

  useEffect(() => {
    document.documentElement.setAttribute("data-theme", theme);
  }, [theme]);

  const fetchWorkstation = useCallback(async () => {
    try {
      const resp = await fetch("/api/v1/workstation", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({
          bond,
          mode,
          input_value: inputValue,
          curve_parallel_bps: parallelBps,
          curve_twist_bps: twistBps,
          elasticity,
        }),
      });
      if (!resp.ok) {
        const err = await resp.json().catch(() => ({ detail: "Valuation error" }));
        setErrorMsg(err.detail || "Invalid term-sheet input");
        return;
      }
      const payload: WorkstationData = await resp.json();
      setData(payload);
      setErrorMsg(null);
    } catch {
      setErrorMsg("Backend C-ABI server unreachable on /api/v1/workstation");
    }
  }, [bond, mode, inputValue, parallelBps, twistBps, elasticity]);

  useEffect(() => {
    const timer = window.setTimeout(() => {
      void fetchWorkstation();
    }, 35);
    return () => window.clearTimeout(timer);
  }, [fetchWorkstation]);

  const runBenchmark = useCallback(async (numBonds = 100000) => {
    setBenchRunning(true);
    try {
      const resp = await fetch("/api/v1/benchmark", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ num_bonds: numBonds, num_threads: 0 }),
      });
      if (resp.ok) {
        const report: BenchmarkReport = await resp.json();
        setBench(report);
      }
    } finally {
      setBenchRunning(false);
    }
  }, []);

  useEffect(() => {
    void runBenchmark(100000);
  }, [runBenchmark]);

  const selectPreset = (p: BlotterPreset) => {
    setBond({
      isin: p.isin,
      name: p.name,
      face_value: p.face_value,
      coupon_rate: p.coupon_rate,
      frequency: p.frequency,
      issue_date: p.issue_date,
      settlement_date: p.settlement_date,
      maturity_date: p.maturity_date,
      day_count: p.day_count,
      bdc: p.bdc,
      calendar: p.calendar,
      stub_rule: p.stub_rule,
      end_of_month: p.end_of_month,
      adjust_accrual_dates: false,
      is_floating: false,
      floating_spread: 0.0,
      amortizing_per_period: p.amortizing_per_period ?? 0.0,
    });
    setMode(p.default_mode);
    setInputValue(p.default_input);
    setElasticity((prev) => ({
      ...prev,
      ref_clean_price: p.face_value,
      ref_yield: Math.max(0.01, p.coupon_rate || 0.045),
    }));
  };

  const handleModeSwitch = (nextMode: ValuationModeKey) => {
    if (nextMode === mode) return;
    if (data?.valuation) {
      if (nextMode === "from_clean_price") {
        setInputValue(Number(data.valuation.clean_price.toFixed(4)));
      } else if (nextMode === "from_ytm") {
        setInputValue(Number(data.valuation.ytm.toFixed(6)));
      } else {
        setInputValue(Number(data.valuation.z_spread.toFixed(6)));
      }
    }
    setMode(nextMode);
  };

  const tenorYears = useMemo(() => {
    const s = Date.parse(bond.settlement_date);
    const m = Date.parse(bond.maturity_date);
    if (Number.isNaN(s) || Number.isNaN(m)) return 5.0;
    return Math.max(0.1, (m - s) / (365.25 * 86400 * 1000));
  }, [bond.settlement_date, bond.maturity_date]);

  const val = data?.valuation ?? null;
  const el = val?.elasticity ?? null;
  const inv = data?.invariants ?? null;

  return (
    <div>
      {/* Top Institutional Command Header */}
      <header className="command-bar">
        <div className="command-left">
          <svg className="brand-logo" width="18" height="18" viewBox="0 0 32 32" aria-hidden="true">
            <rect x="4" y="6" width="24" height="5" fill="#0EA5E9" />
            <rect x="13.5" y="13" width="5" height="13" fill="#10B981" />
          </svg>
          <span className="brand-mark">Tenor</span>
          <span className="brand-tag hide-narrow">Bond pricing &amp; risk</span>
          <span className="divider-v" />
          <select
            aria-label="Select bond"
            title="Switch the bond being priced"
            className="ctrl-select instrument-select"
            data-tour="presets"
            value={bond.isin}
            onChange={(e) => {
              const found = data?.blotter.find((b) => b.isin === e.target.value);
              if (found) selectPreset(found);
            }}
          >
            {(data?.blotter ?? []).map((b) => (
              <option key={b.isin} value={b.isin}>
                {b.name} · {b.isin}
              </option>
            ))}
            {!data && (
              <option value={bond.isin}>
                {bond.name} · {bond.isin}
              </option>
            )}
          </select>
        </div>

        <div className="command-right" data-tour="header-actions">
          <button
            type="button"
            className="btn guide-btn"
            title="Replay the guided walkthrough"
            onClick={() => setShowTour(true)}
          >
            GUIDE
          </button>
          <button
            type="button"
            className="btn icon-btn"
            aria-label={theme === "dark" ? "Switch to light mode" : "Switch to dark mode"}
            title={theme === "dark" ? "Switch to light mode" : "Switch to dark mode"}
            onClick={() => setTheme((t) => (t === "dark" ? "light" : "dark"))}
          >
            {theme === "dark" ? (
              <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="square">
                <circle cx="12" cy="12" r="4" />
                <path d="M12 2v3M12 19v3M2 12h3M19 12h3M4.9 4.9l2.1 2.1M17 17l2.1 2.1M4.9 19.1L7 17M17 7l2.1-2.1" />
              </svg>
            ) : (
              <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="square">
                <path d="M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z" />
              </svg>
            )}
          </button>
        </div>
      </header>

      {/* Main 3-Zone Institutional Grid */}
      <main
        ref={gridRef}
        className="workstation-grid"
        style={
          {
            "--left-w": `${leftW}px`,
            "--right-w": `${rightW}px`,
          } as React.CSSProperties
        }
      >
        {/* ZONE 1: Left Bond & Term-Sheet Parameter Rail */}
        <aside className="rail-left">
          <div className="section-header">
            <span className="section-title">Valuation Driver</span>
          </div>
          <div className="param-group" data-tour="driver">
            <div className="btn-segmented">
              <button
                type="button"
                className={`btn ${mode === "from_clean_price" ? "active" : ""}`}
                onClick={() => handleModeSwitch("from_clean_price")}
              >
                CLEAN PX
              </button>
              <button
                type="button"
                className={`btn ${mode === "from_ytm" ? "active" : ""}`}
                onClick={() => handleModeSwitch("from_ytm")}
              >
                YTM
              </button>
              <button
                type="button"
                className={`btn ${mode === "from_curve" ? "active" : ""}`}
                onClick={() => handleModeSwitch("from_curve")}
              >
                Z-SPREAD
              </button>
            </div>
            <div className="field-row">
              <label className="field-label">
                {mode === "from_clean_price"
                  ? "Clean Price"
                  : mode === "from_ytm"
                  ? "Target YTM (%)"
                  : "Z-Spread (bps)"}
              </label>
              <input
                type="number"
                step={mode === "from_clean_price" ? "0.05" : mode === "from_ytm" ? "0.05" : "5"}
                className="ctrl-input num"
                value={
                  mode === "from_clean_price"
                    ? inputValue
                    : mode === "from_ytm"
                    ? Number((inputValue * 100).toFixed(4))
                    : Number((inputValue * 10000).toFixed(2))
                }
                onChange={(e) => {
                  const raw = parseFloat(e.target.value);
                  if (Number.isNaN(raw)) return;
                  if (mode === "from_clean_price") setInputValue(raw);
                  else if (mode === "from_ytm") setInputValue(raw / 100);
                  else setInputValue(raw / 10000);
                }}
              />
            </div>
          </div>

          <div className="section-header">
            <span className="section-title">Term-Sheet Conventions</span>
          </div>
          <div className="param-group" data-tour="termsheet">
            <div className="field-row">
              <label className="field-label">Face Value</label>
              <input
                type="number"
                step="10"
                className="ctrl-input num"
                value={bond.face_value}
                onChange={(e) => {
                  const fv = Math.max(1, Number(e.target.value) || 100);
                  setBond((b) => ({ ...b, face_value: fv }));
                  setElasticity((elSpec) => ({ ...elSpec, ref_clean_price: fv }));
                }}
              />
            </div>
            <div className="field-row">
              <label className="field-label">Coupon Rate (%)</label>
              <input
                type="number"
                step="0.05"
                className="ctrl-input num"
                value={Number((bond.coupon_rate * 100).toFixed(4))}
                onChange={(e) =>
                  setBond((b) => ({
                    ...b,
                    coupon_rate: Math.max(0, (Number(e.target.value) || 0) / 100),
                  }))
                }
              />
            </div>
            <div className="field-row">
              <label className="field-label">Coupon Freq</label>
              <select
                className="ctrl-select"
                value={bond.frequency}
                onChange={(e) => setBond((b) => ({ ...b, frequency: Number(e.target.value) }))}
              >
                <option value={0}>0 — Zero-Coupon</option>
                <option value={1}>1 — Annual</option>
                <option value={2}>2 — Semi-Annual</option>
                <option value={4}>4 — Quarterly</option>
                <option value={12}>12 — Monthly</option>
              </select>
            </div>
            <div className="field-row">
              <label className="field-label">Issue Date</label>
              <input
                type="date"
                className="ctrl-input mono-inline"
                value={bond.issue_date}
                onChange={(e) => setBond((b) => ({ ...b, issue_date: e.target.value }))}
              />
            </div>
            <div className="field-row">
              <label className="field-label">Settlement</label>
              <input
                type="date"
                className="ctrl-input mono-inline"
                value={bond.settlement_date}
                onChange={(e) => setBond((b) => ({ ...b, settlement_date: e.target.value }))}
              />
            </div>
            <div className="field-row">
              <label className="field-label">Maturity Date</label>
              <input
                type="date"
                className="ctrl-input mono-inline"
                value={bond.maturity_date}
                onChange={(e) => setBond((b) => ({ ...b, maturity_date: e.target.value }))}
              />
            </div>
            <div className="field-row">
              <label className="field-label">Day-Count</label>
              <select
                className="ctrl-select"
                value={bond.day_count}
                onChange={(e) => setBond((b) => ({ ...b, day_count: Number(e.target.value) }))}
              >
                {Object.entries(DAY_COUNT_LABELS).map(([k, v]) => (
                  <option key={k} value={Number(k)}>
                    {v}
                  </option>
                ))}
              </select>
            </div>
            <div className="field-row">
              <label className="field-label">Bus-Day Roll</label>
              <select
                className="ctrl-select"
                value={bond.bdc}
                onChange={(e) => setBond((b) => ({ ...b, bdc: Number(e.target.value) }))}
              >
                {Object.entries(BDC_LABELS).map(([k, v]) => (
                  <option key={k} value={Number(k)}>
                    {v}
                  </option>
                ))}
              </select>
            </div>
            <div className="field-row">
              <label className="field-label">Calendar</label>
              <select
                className="ctrl-select"
                value={bond.calendar}
                onChange={(e) => setBond((b) => ({ ...b, calendar: Number(e.target.value) }))}
              >
                {Object.entries(CALENDAR_LABELS).map(([k, v]) => (
                  <option key={k} value={Number(k)}>
                    {v}
                  </option>
                ))}
              </select>
            </div>
            <div className="field-row">
              <label className="field-label">Stub Rule</label>
              <select
                className="ctrl-select"
                value={bond.stub_rule}
                onChange={(e) => setBond((b) => ({ ...b, stub_rule: Number(e.target.value) }))}
              >
                <option value={0}>Short Front Stub</option>
                <option value={1}>Long Front Stub</option>
                <option value={2}>Short Back Stub</option>
                <option value={3}>Long Back Stub</option>
              </select>
            </div>
            <div className="field-row">
              <label className="field-label">Amort / Period (%)</label>
              <input
                type="number"
                step="1"
                min="0"
                max="50"
                className="ctrl-input num"
                value={Number((bond.amortizing_per_period * 100).toFixed(2))}
                onChange={(e) =>
                  setBond((b) => ({
                    ...b,
                    amortizing_per_period: Math.min(0.5, Math.max(0, (Number(e.target.value) || 0) / 100)),
                  }))
                }
              />
            </div>
            <div className="checkbox-row">
              <span className="field-label">End-of-Month (EOM) Sticky</span>
              <input
                type="checkbox"
                checked={bond.end_of_month}
                onChange={(e) => setBond((b) => ({ ...b, end_of_month: e.target.checked }))}
              />
            </div>
          </div>

          <div className="section-header">
            <span className="section-title">Yield Curve Shocks</span>
            {(parallelBps !== 0 || twistBps !== 0) && (
              <button
                type="button"
                className="btn btn-sm"
                onClick={() => {
                  setParallelBps(0);
                  setTwistBps(0);
                }}
              >
                RESET
              </button>
            )}
          </div>
          <div className="param-group" data-tour="shocks">
            <div className="field-row">
              <label className="field-label">Parallel (bps)</label>
              <input
                type="number"
                step="5"
                className="ctrl-input num"
                value={parallelBps}
                onChange={(e) => setParallelBps(Number(e.target.value) || 0)}
              />
            </div>
            <div className="field-row">
              <label className="field-label">2s10s Twist (bps)</label>
              <input
                type="number"
                step="5"
                className="ctrl-input num"
                value={twistBps}
                onChange={(e) => setTwistBps(Number(e.target.value) || 0)}
              />
            </div>
          </div>

          <div className="section-header">
            <span className="section-title">Demand Elasticity Book</span>
          </div>
          <div className="param-group" data-tour="elasticity">
            <div className="field-row">
              <label className="field-label">Price Eta (η)</label>
              <input
                type="number"
                step="0.15"
                className="ctrl-input num"
                value={elasticity.price_elasticity_eta}
                onChange={(e) =>
                  setElasticity((elSpec) => ({
                    ...elSpec,
                    price_elasticity_eta: Math.max(0.1, Number(e.target.value) || 1.0),
                  }))
                }
              />
            </div>
            <div className="field-row">
              <label className="field-label">Yield Beta (β)</label>
              <input
                type="number"
                step="1"
                className="ctrl-input num"
                value={elasticity.yield_sensitivity_beta}
                onChange={(e) =>
                  setElasticity((elSpec) => ({
                    ...elSpec,
                    yield_sensitivity_beta: Math.max(0, Number(e.target.value) || 0),
                  }))
                }
              />
            </div>
            <div className="field-row-2col">
              <div>
                <div className="field-label" style={{ marginBottom: 2 }}>
                  Base Demand Q0
                </div>
                <input
                  type="number"
                  step="5"
                  className="ctrl-input num"
                  value={elasticity.base_demand}
                  onChange={(e) =>
                    setElasticity((elSpec) => ({
                      ...elSpec,
                      base_demand: Math.max(1, Number(e.target.value) || 100),
                    }))
                  }
                />
              </div>
              <div>
                <div className="field-label" style={{ marginBottom: 2 }}>
                  Issue Supply S
                </div>
                <input
                  type="number"
                  step="5"
                  className="ctrl-input num"
                  value={elasticity.issue_supply}
                  onChange={(e) =>
                    setElasticity((elSpec) => ({
                      ...elSpec,
                      issue_supply: Math.max(1, Number(e.target.value) || 75),
                    }))
                  }
                />
              </div>
            </div>
          </div>

          <div className="rail-footer">
            <div className="section-header">
              <span className="section-title">Quick Stress Scenarios</span>
              {(parallelBps !== 0 || twistBps !== 0) && (
                <button
                  type="button"
                  className="btn btn-sm"
                  onClick={() => {
                    setParallelBps(0);
                    setTwistBps(0);
                  }}
                >
                  CLEAR
                </button>
              )}
            </div>
            <div className="param-group">
              <div className="scenario-grid">
                <button
                  type="button"
                  className={`btn ${parallelBps === 100 && twistBps === 0 ? "active" : ""}`}
                  onClick={() => {
                    setParallelBps(100);
                    setTwistBps(0);
                  }}
                >
                  +100 bp Hike
                </button>
                <button
                  type="button"
                  className={`btn ${parallelBps === -100 && twistBps === 0 ? "active" : ""}`}
                  onClick={() => {
                    setParallelBps(-100);
                    setTwistBps(0);
                  }}
                >
                  -100 bp Cut
                </button>
                <button
                  type="button"
                  className={`btn ${parallelBps === 0 && twistBps === 50 ? "active" : ""}`}
                  onClick={() => {
                    setParallelBps(0);
                    setTwistBps(50);
                  }}
                >
                  +50 bp Steep
                </button>
                <button
                  type="button"
                  className={`btn ${parallelBps === 0 && twistBps === -50 ? "active" : ""}`}
                  onClick={() => {
                    setParallelBps(0);
                    setTwistBps(-50);
                  }}
                >
                  -50 bp Flat
                </button>
              </div>
            </div>
          </div>
        </aside>

        <div
          className="resizer-col"
          role="separator"
          aria-orientation="vertical"
          title="Drag to resize left panel · Double-click to reset"
          onMouseDown={(e) => startColDrag("left", e)}
          onDoubleClick={() => setLeftW(280)}
        />

        {/* ZONE 2: Center Analytical Curves & Cash-Flow / Multi-Bond Blotter */}
        <section
          ref={centerRef}
          className="workspace-center"
          style={{ "--chart-pct": `${chartPct}%` } as React.CSSProperties}
        >
          <div className="chart-pane" data-tour="chart">
            {errorMsg && <div className="error-banner">{errorMsg}</div>}
            <div className="pane-toolbar">
              <div className="tab-strip">
                <button
                  type="button"
                  className={`tab-btn ${chartTab === "curve" ? "active" : ""}`}
                  onClick={() => setChartTab("curve")}
                >
                  Yield Curve
                </button>
                <button
                  type="button"
                  className={`tab-btn ${chartTab === "convexity" ? "active" : ""}`}
                  onClick={() => setChartTab("convexity")}
                >
                  Price-Yield Convexity
                </button>
                <button
                  type="button"
                  className={`tab-btn ${chartTab === "elasticity" ? "active" : ""}`}
                  onClick={() => setChartTab("elasticity")}
                >
                  Demand Elasticity Q(P)
                </button>
              </div>
              <div className="mono-inline toolbar-meta">
                SHOCK {parallelBps >= 0 ? `+${parallelBps}` : parallelBps} /{" "}
                {twistBps >= 0 ? `+${twistBps}` : twistBps} BPS
              </div>
            </div>

            <AnalyticalCharts
              mode={chartTab}
              curveSamples={data?.curve_samples ?? []}
              priceYield={data?.price_yield_curve ?? []}
              demandCurve={data?.demand_curve ?? []}
              valuation={val}
              issueSupply={elasticity.issue_supply}
              tenorYears={tenorYears}
            />
          </div>

          <div
            className="resizer-row"
            role="separator"
            aria-orientation="horizontal"
            title="Drag to resize chart and table · Double-click to reset"
            onMouseDown={startCenterRowDrag}
            onDoubleClick={() => setChartPct(48)}
          />

          <div className="blotter-pane" data-tour="blotter">
            <div className="pane-toolbar">
              <div className="tab-strip">
                <button
                  type="button"
                  className={`tab-btn ${blotterTab === "cashflows" ? "active" : ""}`}
                  onClick={() => setBlotterTab("cashflows")}
                >
                  Cash-Flow Schedule ({data?.cashflows.length ?? 0})
                </button>
                <button
                  type="button"
                  className={`tab-btn ${blotterTab === "blotter" ? "active" : ""}`}
                  onClick={() => setBlotterTab("blotter")}
                >
                  Multi-Bond Blotter ({data?.blotter.length ?? 0})
                </button>
              </div>
              <div className="mono-inline toolbar-meta">
                {DAY_COUNT_LABELS[bond.day_count]} · {CALENDAR_LABELS[bond.calendar]}
              </div>
            </div>

            <div className="table-scroll">
              {blotterTab === "cashflows" ? (
                <table className="data-table">
                  <thead>
                    <tr>
                      <th className="num">#</th>
                      <th>Accrual Start</th>
                      <th>Accrual End</th>
                      <th>Pay Date</th>
                      <th>Type</th>
                      <th className="num">DCF (α)</th>
                      <th className="num">Cpn (%)</th>
                      <th className="num">Notional</th>
                      <th className="num">Coupon CF</th>
                      <th className="num">Principal</th>
                      <th className="num">Total CF</th>
                      <th className="num">DF(y)</th>
                      <th className="num">PV(CF)</th>
                    </tr>
                  </thead>
                  <tbody>
                    {(data?.cashflows ?? []).map((row) => (
                      <tr key={row.period} className={row.is_future ? "" : "paid-row"}>
                        <td className="mono-num text-muted">{row.period}</td>
                        <td className="mono-inline">{row.accrual_start}</td>
                        <td className="mono-inline">{row.accrual_end}</td>
                        <td className="mono-inline">{row.payment_date}</td>
                        <td>
                          <span
                            className={`status-tag ${
                              row.is_stub ? "active" : row.is_future ? "" : ""
                            }`}
                          >
                            {row.is_stub ? "STUB" : row.is_future ? "FUTURE" : "SETTLED"}
                          </span>
                        </td>
                        <td className="mono-num">{row.accrual_factor.toFixed(6)}</td>
                        <td className="mono-num">{(row.coupon_rate * 100).toFixed(3)}</td>
                        <td className="mono-num">{row.remaining_notional.toFixed(2)}</td>
                        <td className="mono-num">{row.coupon_amount.toFixed(4)}</td>
                        <td className="mono-num">{row.principal_payment.toFixed(2)}</td>
                        <td className="mono-num">{row.total_cash_flow.toFixed(4)}</td>
                        <td className="mono-num">{row.discount_factor.toFixed(6)}</td>
                        <td className="mono-num text-act">{row.present_value.toFixed(4)}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              ) : (
                <table className="data-table">
                  <thead>
                    <tr>
                      <th>ISIN</th>
                      <th>Instrument</th>
                      <th className="num">Cpn (%)</th>
                      <th>Maturity</th>
                      <th className="num">Clean Px</th>
                      <th className="num">Dirty Px</th>
                      <th className="num">Accrued</th>
                      <th className="num">YTM (%)</th>
                      <th className="num">Z-Spd (bps)</th>
                      <th className="num">ModDur</th>
                      <th className="num">Convexity</th>
                      <th className="num">DV01</th>
                    </tr>
                  </thead>
                  <tbody>
                    {(data?.blotter ?? []).map((b) => {
                      const bv = b.valuation;
                      const isSelected = b.isin === bond.isin;
                      return (
                        <tr
                          key={b.isin}
                          className={isSelected ? "selected-row" : ""}
                          style={{ cursor: "pointer" }}
                          onClick={() => selectPreset(b)}
                        >
                          <td className="mono-inline text-act">{b.isin}</td>
                          <td>{b.name}</td>
                          <td className="mono-num">{(b.coupon_rate * 100).toFixed(2)}</td>
                          <td className="mono-inline">{b.maturity_date}</td>
                          <td className="mono-num">{bv.clean_price.toFixed(4)}</td>
                          <td className="mono-num">{bv.dirty_price.toFixed(4)}</td>
                          <td className="mono-num">{bv.accrued_interest.toFixed(4)}</td>
                          <td className="mono-num">{(bv.ytm * 100).toFixed(4)}</td>
                          <td
                            className={`mono-num ${
                              b.z_spread_bps >= 0 ? "text-pos" : "text-neg"
                            }`}
                          >
                            {b.z_spread_bps >= 0
                              ? `+${b.z_spread_bps.toFixed(1)}`
                              : b.z_spread_bps.toFixed(1)}
                          </td>
                          <td className="mono-num">{bv.modified_duration.toFixed(4)}</td>
                          <td className="mono-num">{bv.convexity.toFixed(3)}</td>
                          <td className="mono-num">{bv.dv01.toFixed(5)}</td>
                        </tr>
                      );
                    })}
                  </tbody>
                </table>
              )}
            </div>
          </div>
        </section>

        <div
          className="resizer-col"
          role="separator"
          aria-orientation="vertical"
          title="Drag to resize right panel · Double-click to reset"
          onMouseDown={(e) => startColDrag("right", e)}
          onDoubleClick={() => setRightW(356)}
        />

        {/* ZONE 3: Right Valuation KPIs, Benchmark Telemetry & Invariant Assertion Log */}
        <aside
          ref={dockRef}
          className="dock-right"
          style={
            {
              "--dock-r0": `${dockWeights[0].toFixed(4)}fr`,
              "--dock-r1": `${dockWeights[1].toFixed(4)}fr`,
              "--dock-r2": `${dockWeights[2].toFixed(4)}fr`,
              "--dock-r3": `${dockWeights[3].toFixed(4)}fr`,
            } as React.CSSProperties
          }
        >
          <InsightPanel bond={bond} val={val} inv={inv} />

          <div
            className="resizer-row"
            role="separator"
            aria-orientation="horizontal"
            title="Drag to resize · Double-click to reset"
            onMouseDown={(e) => startDockDrag(0, e)}
            onDoubleClick={() => setDockWeights([1.15, 1.45, 0.95, 1.15])}
          />

          {/* Panel 1: Primary Valuation, Sensitivities & Demand Clearing */}
          <div className="dock-panel" data-tour="kpis">
            <div className="section-header">
              <span className="section-title">Valuation, Risk & Elasticity</span>
              <span className="mono-num text-muted" style={{ fontSize: "10px" }}>
                NR+BRENT ({val?.solver_iterations ?? 0} ITER)
              </span>
            </div>
            <div className="dock-panel-scroll">
              <div className="kpi-grid">
              <div className="kpi-cell">
                <span className="kpi-label" title="The quoted price, excluding interest accrued since the last coupon. This is what traders quote.">Clean Price</span>
                <span className="kpi-val active">
                  {val ? val.clean_price.toFixed(6) : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Clean price plus accrued interest: the cash actually paid at settlement.">Dirty (Full) Price</span>
                <span className="kpi-val">
                  {val ? val.dirty_price.toFixed(6) : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Coupon interest earned by the seller since the last coupon date, paid by the buyer.">Accrued Interest</span>
                <span className="kpi-val">
                  {val ? val.accrued_interest.toFixed(6) : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Your annualised return if you buy at this price and hold the bond to maturity.">Yield to Maturity</span>
                <span className="kpi-val">
                  {val ? `${(val.ytm * 100).toFixed(4)}%` : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Extra yield over the government curve, in basis points. Higher means more compensation for credit risk.">Z-Spread (Curve)</span>
                <span
                  className={`kpi-val ${
                    val && val.z_spread >= 0 ? "positive" : "negative"
                  }`}
                >
                  {val
                    ? `${val.z_spread >= 0 ? "+" : ""}${(val.z_spread * 10000).toFixed(2)} bps`
                    : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Price change for a 1 basis point (0.01%) move in yield, per 100 of face value. A direct measure of rate risk.">DV01 (Per 100)</span>
                <span className="kpi-val">{val ? val.dv01.toFixed(6) : "—"}</span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Weighted-average time, in years, until you receive the bond's cash flows.">Macaulay Duration</span>
                <span className="kpi-val">
                  {val ? `${val.macaulay_duration.toFixed(4)} Y` : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Approximate % price change for a 1% change in yield. Bigger means more interest-rate risk.">Modified Duration</span>
                <span className="kpi-val">
                  {val ? val.modified_duration.toFixed(4) : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Curvature of the price-yield relationship. Higher convexity cushions price falls and amplifies gains.">Convexity</span>
                <span className="kpi-val">
                  {val ? val.convexity.toFixed(4) : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="% change in investor demand for a 1% change in price. Negative: a higher price means less demand.">Price Elasticity (ε_d)</span>
                <span className="kpi-val negative">
                  {el ? el.point_price_elasticity.toFixed(4) : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="The price at which investor demand exactly equals the amount being issued.">Clearing Price P*</span>
                <span className="kpi-val positive">
                  {el ? el.clearing_clean_price.toFixed(4) : "—"}
                </span>
              </div>
              <div className="kpi-cell">
                <span className="kpi-label" title="Demand divided by supply. Above 1.0x the issue is oversubscribed; below 1.0x there are not enough buyers.">Book Coverage (Q/S)</span>
                <span
                  className={`kpi-val ${
                    el && el.subscription_ratio >= 1.0 ? "positive" : "negative"
                  }`}
                >
                  {el
                    ? `${el.subscription_ratio.toFixed(2)}x (${(
                        el.clearing_ytm * 100
                      ).toFixed(3)}%)`
                    : "—"}
                </span>
              </div>
              </div>
            </div>
          </div>

          <div
            className="resizer-row"
            role="separator"
            aria-orientation="horizontal"
            title="Drag to resize · Double-click to reset"
            onMouseDown={(e) => startDockDrag(1, e)}
            onDoubleClick={() => setDockWeights([1.15, 1.45, 0.95, 1.15])}
          />

          {/* Panel 2: Live C++20 Latency & Throughput Telemetry */}
          <div className="dock-panel" data-tour="telemetry">
            <div className="section-header">
              <span className="section-title">Engine Speed</span>
              <button
                type="button"
                className={`btn btn-sm ${benchRunning ? "active" : ""}`}
                title="Price 100,000 randomly generated bonds and measure latency and throughput"
                onClick={() => void runBenchmark(100000)}
                disabled={benchRunning}
              >
                {benchRunning ? "RUNNING..." : "RUN BENCHMARK"}
              </button>
            </div>
            <div className="dock-panel-scroll">
              <table className="telemetry-table">
              <colgroup>
                <col style={{ width: "42%" }} />
                <col style={{ width: "58%" }} />
              </colgroup>
              <tbody>
                <tr>
                  <td className="text-muted">Batch Workload / Threads</td>
                  <td className="mono-num">
                    {bench
                      ? `${bench.sample_count.toLocaleString()} bonds / ${bench.threads_used}T`
                      : "Running..."}
                  </td>
                </tr>
                <tr>
                  <td className="text-muted">Latency p50 / p95</td>
                  <td className="mono-num">
                    {bench
                      ? `${(bench.p50_ns / 1000).toFixed(2)} µs / ${(
                          bench.p95_ns / 1000
                        ).toFixed(2)} µs`
                      : "—"}
                  </td>
                </tr>
                <tr>
                  <td className="text-muted">Latency p99 / p99.9</td>
                  <td className="mono-num">
                    {bench
                      ? `${(bench.p99_ns / 1000).toFixed(2)} µs / ${(
                          bench.p999_ns / 1000
                        ).toFixed(2)} µs`
                      : "—"}
                  </td>
                </tr>
                <tr>
                  <td className="text-muted">Single-Core Throughput</td>
                  <td className="mono-num">
                    {bench
                      ? `${Math.round(bench.single_thread_bonds_per_sec).toLocaleString()} bonds/s`
                      : "—"}
                  </td>
                </tr>
                <tr>
                  <td className="text-muted">Multi-Core Throughput</td>
                  <td className="mono-num text-pos" style={{ fontWeight: 600 }}>
                    {bench
                      ? `${Math.round(
                          bench.multi_thread_bonds_per_sec
                        ).toLocaleString()} bonds/s (${bench.parallel_speedup.toFixed(2)}x)`
                      : "—"}
                  </td>
                </tr>
              </tbody>
              </table>
            </div>
          </div>

          <div
            className="resizer-row"
            role="separator"
            aria-orientation="horizontal"
            title="Drag to resize · Double-click to reset"
            onMouseDown={(e) => startDockDrag(2, e)}
            onDoubleClick={() => setDockWeights([1.15, 1.45, 0.95, 1.15])}
          />

          {/* Panel 3: Live Invariant Assertion Log */}
          <div className="dock-panel" data-tour="invariants">
            <div className="section-header">
              <span className="section-title">Invariant Verification Log</span>
              <span className="mono-num text-muted" style={{ fontSize: "10px" }}>
                {inv ? `${inv.audit_latency_us.toFixed(0)} µs` : "—"}
              </span>
            </div>
            <div className="dock-panel-scroll">
              <table className="data-table fixed-dock-table">
                <colgroup>
                  <col style={{ width: "54px" }} />
                  <col />
                  <col style={{ width: "76px" }} />
                  <col style={{ width: "56px" }} />
                </colgroup>
                <thead>
                  <tr>
                    <th>ID</th>
                    <th>Assertion</th>
                    <th className="num">Residual</th>
                    <th className="num">State</th>
                  </tr>
                </thead>
                <tbody>
                  {(inv?.checks ?? []).map((chk) => (
                    <tr key={chk.id}>
                      <td className="mono-inline text-muted">{chk.id}</td>
                      <td
                        className="cell-ellipsis"
                        title={`${chk.name} (${chk.threshold})`}
                      >
                        {chk.name}
                      </td>
                      <td className="mono-num">{chk.residual.toExponential(2)}</td>
                      <td className="mono-num">
                        <span className={`status-tag ${chk.passed ? "pass" : "fail"}`}>
                          {chk.passed ? "PASS" : "FAIL"}
                        </span>
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </div>
        </aside>
      </main>

      <GuidedTour open={showTour} onClose={closeTour} />
    </div>
  );
};

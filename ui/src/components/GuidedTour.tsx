import React, { useCallback, useEffect, useLayoutEffect, useRef, useState } from "react";

export const TOUR_STORAGE_KEY = "yubi_terminal_tour_seen_v1";

export interface TourStep {
  target: string | null; // value of [data-tour="..."]; null = centred welcome card
  title: string;
  body: string;
  focus?: string; // "what to pay attention to" callout
  placement?: "right" | "left" | "top" | "bottom";
}

export const TOUR_STEPS: TourStep[] = [
  {
    target: null,
    title: "Welcome to the bond pricing terminal",
    body:
      "A bond is a loan you give to a government or company in return for regular interest and your money back at the end. This screen answers three questions: what is this bond worth today, how risky is it if interest rates move, and can we trust the numbers? This 2-minute tour shows where to look.",
    focus: "You can replay this guide any time with the GUIDE button in the top-right corner.",
  },
  {
    target: "presets",
    title: "1 · Pick a bond",
    body:
      "Use this menu to choose the bond being priced. Six ready-made examples are included: an Indian government bond, a corporate bond, a US Treasury, a zero-coupon strip, a 100-year bond and an amortizing bond. The code after the name is its ISIN, the bond's unique ID. Every number on the screen recalculates the moment you switch.",
    focus: "After the tour, try switching bonds and watch the right-hand panel update instantly.",
    placement: "bottom",
  },
  {
    target: "summary",
    title: "2 · Read the summary first",
    body:
      "New to bonds? Start with Position Summary. It turns the numbers into quick takeaways: is the bond cheap or expensive, what return you earn, how sensitive it is to interest-rate changes, and whether the maths checks out.",
    focus: "Green lines are good news. Red lines need your attention.",
    placement: "left",
  },
  {
    target: "driver",
    title: "3 · Choose what you already know",
    body:
      "A bond's price and its yield always move in opposite directions, so if you know one we compute the other. Use CLEAN PX if you have a quoted price, YTM if you know the yield, or Z-SPREAD to price the bond off the government yield curve.",
    focus: "Type a new value into the box and watch the results panel respond.",
    placement: "right",
  },
  {
    target: "termsheet",
    title: "4 · The bond's contract (term sheet)",
    body:
      "These are the bond's rules: face value, coupon (the interest it pays), how often it pays, the key dates, and how days are counted. Markets count days differently, which changes accrued interest. The engine supports six standard day-count conventions and holiday calendars.",
    focus: "You rarely need to edit these. Each preset already fills them in correctly.",
    placement: "right",
  },
  {
    target: "shocks",
    title: "5 · What-if: move the market",
    body:
      "Shift the whole yield curve up or down (parallel) or tilt it (2s10s twist). Values are in basis points, where 1 bp = 0.01%. This is how traders stress-test a position before interest rates actually move.",
    focus: "Try +100 bps. Long-dated bonds lose far more value than short ones. A RESET button appears here once a shock is set.",
    placement: "right",
  },
  {
    target: "kpis",
    title: "6 · The headline numbers",
    body:
      "Clean price is the quoted price. Dirty price is what you actually pay (clean plus interest accrued since the last coupon). YTM is your yearly return if you hold to maturity. Lower down, DV01 and duration measure risk: how much the price moves when rates move.",
    focus: "Hover any underlined label for a definition. Higher DV01 and Modified Duration mean more interest-rate risk.",
    placement: "left",
  },
  {
    target: "chart",
    title: "7 · The charts",
    body:
      "Three views: Yield Curve (market interest rates by maturity), Price-Yield Convexity (price versus yield, which is curved rather than a straight line), and Demand Elasticity (how many investors want the bond at each price). Move your mouse over the chart for exact values.",
    focus: "The green marker is this bond. The dashed line is the straight-line estimate that the real curve beats.",
    placement: "bottom",
  },
  {
    target: "blotter",
    title: "8 · Cash flows and the comparison blotter",
    body:
      "The Cash-Flow Schedule lists every payment the bond will make and what each is worth today; added together they equal the price. The Multi-Bond Blotter compares all six benchmark bonds side by side, and clicking a row loads that bond.",
    focus: "Greyed rows are already paid. FUTURE rows are what you are actually buying.",
    placement: "top",
  },
  {
    target: "elasticity",
    title: "9 · Issuer view: demand and clearing price",
    body:
      "When a bond is sold to investors, demand falls as the price rises, and elasticity measures how fast. The model finds P*, the price at which demand exactly equals the amount being issued. Coverage above 1.0x means the issue is oversubscribed.",
    focus: "Results appear in the right panel as Price Elasticity, Clearing Price P* and Book Coverage.",
    placement: "right",
  },
  {
    target: "invariants",
    title: "10 · Can I trust the numbers?",
    body:
      "Every time you change an input, the engine re-checks seven mathematical rules that must always hold. For example, converting price to yield and back must return the same price, and prices must fall when yields rise.",
    focus: "All PASS (green) means the results are reliable. Any FAIL (red) means treat results with caution.",
    placement: "left",
  },
  {
    target: "telemetry",
    title: "11 · Engine speed",
    body:
      "A live speed test of the pricing engine: how many microseconds one bond takes (p50 is typical, p99 is close to worst case) and how many bonds per second it can price across all CPU cores.",
    focus: "Press RUN BENCHMARK to price 100,000 random bonds and re-measure on this machine.",
    placement: "left",
  },
  {
    target: "header-actions",
    title: "You're ready to explore",
    body:
      "Use the sun/moon button to switch between dark and light mode, and press GUIDE whenever you want to replay this walkthrough.",
    focus: "Tip: start by changing the bond, then the valuation input, then a curve shock.",
    placement: "bottom",
  },
];

interface Props {
  open: boolean;
  onClose: () => void;
}

interface Box {
  top: number;
  left: number;
  width: number;
  height: number;
}

const PAD = 4;

export const GuidedTour: React.FC<Props> = ({ open, onClose }) => {
  const [idx, setIdx] = useState(0);
  const [box, setBox] = useState<Box | null>(null);
  const [pos, setPos] = useState<{ top: number; left: number }>({ top: 80, left: 80 });
  const cardRef = useRef<HTMLDivElement | null>(null);
  const nextRef = useRef<HTMLButtonElement | null>(null);

  const step = TOUR_STEPS[idx];
  const last = idx === TOUR_STEPS.length - 1;

  useEffect(() => {
    if (open) setIdx(0);
  }, [open]);

  const measure = useCallback(() => {
    if (!step.target) {
      setBox(null);
      return;
    }
    const el = document.querySelector<HTMLElement>(`[data-tour="${step.target}"]`);
    if (!el) {
      setBox(null);
      return;
    }
    const r = el.getBoundingClientRect();
    if (r.width < 2 || r.height < 2) {
      setBox(null);
      return;
    }
    const vw = window.innerWidth;
    const vh = window.innerHeight;
    const top = Math.max(0, r.top - PAD);
    const left = Math.max(0, r.left - PAD);
    const bottom = Math.min(vh, r.bottom + PAD);
    const right = Math.min(vw, r.right + PAD);
    setBox({ top, left, width: right - left, height: bottom - top });
  }, [step.target]);

  // Scroll the target into view, then measure (twice, so late layout settles).
  useEffect(() => {
    if (!open) return;
    if (step.target) {
      const el = document.querySelector<HTMLElement>(`[data-tour="${step.target}"]`);
      el?.scrollIntoView({ block: "center", inline: "nearest" });
    }
    measure();
    const t = window.setTimeout(measure, 80);
    return () => window.clearTimeout(t);
  }, [open, idx, step.target, measure]);

  useEffect(() => {
    if (!open) return;
    const onResize = () => measure();
    window.addEventListener("resize", onResize);
    window.addEventListener("scroll", onResize, true);
    return () => {
      window.removeEventListener("resize", onResize);
      window.removeEventListener("scroll", onResize, true);
    };
  }, [open, measure]);

  const next = useCallback(() => {
    if (idx >= TOUR_STEPS.length - 1) onClose();
    else setIdx((i) => i + 1);
  }, [idx, onClose]);

  const back = useCallback(() => setIdx((i) => Math.max(0, i - 1)), []);

  useEffect(() => {
    if (!open) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === "Escape") onClose();
      else if (e.key === "ArrowRight") next();
      else if (e.key === "ArrowLeft") back();
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, [open, next, back, onClose]);

  useEffect(() => {
    if (open) nextRef.current?.focus();
  }, [open, idx]);

  // Place the card beside the highlighted region, clamped inside the viewport.
  useLayoutEffect(() => {
    if (!open) return;
    const card = cardRef.current;
    if (!card) return;
    const cw = card.offsetWidth;
    const ch = card.offsetHeight;
    const vw = window.innerWidth;
    const vh = window.innerHeight;
    const gap = 14;
    const m = 12;
    const clamp = (v: number, lo: number, hi: number) => Math.max(lo, Math.min(hi, v));

    if (!box) {
      setPos({ left: Math.round((vw - cw) / 2), top: Math.round((vh - ch) / 2) });
      return;
    }
    const space = {
      right: vw - (box.left + box.width),
      left: box.left,
      bottom: vh - (box.top + box.height),
      top: box.top,
    };
    const fits = {
      right: space.right >= cw + gap + m,
      left: space.left >= cw + gap + m,
      bottom: space.bottom >= ch + gap + m,
      top: space.top >= ch + gap + m,
    };
    const preferred = step.placement ?? "right";
    const order: Array<"right" | "left" | "bottom" | "top"> = [
      preferred,
      "right",
      "left",
      "bottom",
      "top",
    ];
    const side = order.find((s) => fits[s]);

    let left: number;
    let top: number;
    if (side === "right") {
      left = box.left + box.width + gap;
      top = clamp(box.top, m, vh - ch - m);
    } else if (side === "left") {
      left = box.left - cw - gap;
      top = clamp(box.top, m, vh - ch - m);
    } else if (side === "bottom") {
      top = box.top + box.height + gap;
      left = clamp(box.left, m, vw - cw - m);
    } else if (side === "top") {
      top = box.top - ch - gap;
      left = clamp(box.left, m, vw - cw - m);
    } else {
      // Target is huge: dock the card to the bottom-right of the viewport.
      left = vw - cw - m;
      top = vh - ch - m;
    }
    setPos({ left: Math.round(left), top: Math.round(top) });
  }, [open, box, idx, step.placement]);

  if (!open) return null;

  const vw = window.innerWidth;
  const vh = window.innerHeight;

  return (
    <div role="dialog" aria-modal="true" aria-label="Guided tour">
      {box ? (
        <>
          <div className="tour-dim" style={{ top: 0, left: 0, width: vw, height: box.top }} />
          <div
            className="tour-dim"
            style={{ top: box.top + box.height, left: 0, width: vw, height: Math.max(0, vh - box.top - box.height) }}
          />
          <div className="tour-dim" style={{ top: box.top, left: 0, width: box.left, height: box.height }} />
          <div
            className="tour-dim"
            style={{
              top: box.top,
              left: box.left + box.width,
              width: Math.max(0, vw - box.left - box.width),
              height: box.height,
            }}
          />
          <div
            className="tour-ring"
            style={{ top: box.top, left: box.left, width: box.width, height: box.height }}
          />
        </>
      ) : (
        <div className="tour-dim" style={{ top: 0, left: 0, width: vw, height: vh }} />
      )}

      <div ref={cardRef} className="tour-card" style={{ top: pos.top, left: pos.left }}>
        <div className="tour-card-head">
          <span className="tour-step-count mono-inline">
            STEP {idx + 1} / {TOUR_STEPS.length}
          </span>
          <button type="button" className="tour-skip" onClick={onClose}>
            SKIP TOUR (ESC)
          </button>
        </div>
        <div className="tour-progress">
          <div className="tour-progress-fill" style={{ width: `${((idx + 1) / TOUR_STEPS.length) * 100}%` }} />
        </div>
        <div className="tour-card-body">
          <div className="tour-title">{step.title}</div>
          <p className="tour-text">{step.body}</p>
          {step.focus && (
            <div className="tour-focus">
              <span className="tour-focus-label">FOCUS</span>
              <span>{step.focus}</span>
            </div>
          )}
        </div>
        <div className="tour-card-foot">
          <span className="tour-hint mono-inline">&larr; &rarr; keys</span>
          <div className="tour-actions">
            <button type="button" className="btn" onClick={back} disabled={idx === 0}>
              BACK
            </button>
            <button type="button" ref={nextRef} className="btn tour-primary" onClick={next}>
              {last ? "FINISH" : "NEXT"}
            </button>
          </div>
        </div>
      </div>
    </div>
  );
};

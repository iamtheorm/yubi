import React, { useEffect, useRef, useState } from "react";
import type {
  CurveSample,
  DemandPoint,
  PriceYieldPoint,
  ValuationMetrics,
} from "../types";

export type ChartViewMode = "curve" | "convexity" | "elasticity";

interface Props {
  mode: ChartViewMode;
  curveSamples: CurveSample[];
  priceYield: PriceYieldPoint[];
  demandCurve: DemandPoint[];
  valuation: ValuationMetrics | null;
  issueSupply: number;
  tenorYears: number;
}

export const AnalyticalCharts: React.FC<Props> = ({
  mode,
  curveSamples,
  priceYield,
  demandCurve,
  valuation,
  issueSupply,
  tenorYears,
}) => {
  const wrapRef = useRef<HTMLDivElement | null>(null);
  const [dims, setDims] = useState({ width: 680, height: 220 });
  const [hoverIdx, setHoverIdx] = useState<number | null>(null);

  useEffect(() => {
    const el = wrapRef.current;
    if (!el) return;
    const measure = () => {
      const rect = el.getBoundingClientRect();
      if (rect.width > 40 && rect.height > 40) {
        setDims({
          width: Math.floor(rect.width),
          height: Math.floor(rect.height),
        });
      }
    };
    measure();
    const ro = new ResizeObserver(() => measure());
    ro.observe(el);
    return () => ro.disconnect();
  }, []);

  // Generous axis margins so X ticks and right-aligned Y ticks NEVER collide
  const pad = { top: 14, right: 66, bottom: 26, left: 16 };
  const plotW = Math.max(80, dims.width - pad.left - pad.right);
  const plotH = Math.max(60, dims.height - pad.top - pad.bottom);

  if (!valuation) {
    return (
      <>
        <div className="chart-readout-strip mono-inline">INITIALIZING KERNEL...</div>
        <div ref={wrapRef} className="chart-canvas-wrap" />
      </>
    );
  }

  let xMin = 0;
  let xMax = 1;
  let yMin = 0;
  let yMax = 1;
  let xUnit = "";
  let xAxisTitle = "";
  let yFormat = (v: number) => v.toFixed(2);
  let primaryPath = "";
  let secondaryPath = "";
  let refHorizY: number | null = null;
  let markerPoint: { x: number; y: number; label: string } | null = null;
  let defaultLegend = "";
  let hoverReadout = "";
  let hoverXCoord: number | null = null;
  let hoverYCoord: number | null = null;

  const mapX = (x: number) =>
    pad.left + ((x - xMin) / Math.max(1e-9, xMax - xMin)) * plotW;
  const mapY = (y: number) =>
    pad.top + plotH - ((y - yMin) / Math.max(1e-9, yMax - yMin)) * plotH;

  if (mode === "curve" && curveSamples.length > 1) {
    xMin = curveSamples[0].tenor_years;
    xMax = curveSamples[curveSamples.length - 1].tenor_years;
    const allRates = curveSamples.flatMap((s) => [
      s.base_zero_rate * 100,
      s.shocked_zero_rate * 100,
    ]);
    allRates.push(valuation.ytm * 100);
    const rMin = Math.min(...allRates);
    const rMax = Math.max(...allRates);
    const span = Math.max(0.3, rMax - rMin);
    yMin = rMin - 0.16 * span;
    yMax = rMax + 0.18 * span;
    xUnit = "Y";
    xAxisTitle = "TENOR (YEARS)";
    yFormat = (v) => `${v.toFixed(2)}%`;
    defaultLegend = "CYAN: SHOCKED ZERO CURVE  ·  DASHED: BASE PAR-BOOTSTRAPPED CURVE";

    secondaryPath = curveSamples
      .map(
        (s, i) =>
          `${i === 0 ? "M" : "L"}${mapX(s.tenor_years).toFixed(1)},${mapY(
            s.base_zero_rate * 100
          ).toFixed(1)}`
      )
      .join(" ");
    primaryPath = curveSamples
      .map(
        (s, i) =>
          `${i === 0 ? "M" : "L"}${mapX(s.tenor_years).toFixed(1)},${mapY(
            s.shocked_zero_rate * 100
          ).toFixed(1)}`
      )
      .join(" ");

    const clampedTenor = Math.min(xMax, Math.max(xMin, tenorYears));
    markerPoint = {
      x: mapX(clampedTenor),
      y: mapY(valuation.ytm * 100),
      label: `YTM ${(valuation.ytm * 100).toFixed(3)}% (${tenorYears.toFixed(1)}Y)`,
    };

    if (hoverIdx !== null && curveSamples[hoverIdx]) {
      const s = curveSamples[hoverIdx];
      hoverXCoord = mapX(s.tenor_years);
      hoverYCoord = mapY(s.shocked_zero_rate * 100);
      hoverReadout = `TENOR ${s.tenor_years.toFixed(2)}Y  |  BASE ${(
        s.base_zero_rate * 100
      ).toFixed(3)}%  |  SHOCKED ${(s.shocked_zero_rate * 100).toFixed(
        3
      )}%  |  DF ${s.shocked_df.toFixed(5)}`;
    }
  } else if (mode === "convexity" && priceYield.length > 1) {
    xMin = priceYield[0].ytm * 100;
    xMax = priceYield[priceYield.length - 1].ytm * 100;
    const allPrices = priceYield.map((p) => p.clean_price);
    const pMin = Math.min(...allPrices);
    const pMax = Math.max(...allPrices);
    const span = Math.max(1.0, pMax - pMin);
    yMin = pMin - 0.14 * span;
    yMax = pMax + 0.16 * span;
    xUnit = "%";
    xAxisTitle = "YIELD TO MATURITY (%)";
    yFormat = (v) => v.toFixed(2);
    defaultLegend = "CYAN: EXACT CONVEX CLEAN PRICE  ·  DASHED: MOD-DURATION TANGENT";

    secondaryPath = priceYield
      .map(
        (p, i) =>
          `${i === 0 ? "M" : "L"}${mapX(p.ytm * 100).toFixed(1)},${mapY(
            Math.max(yMin, Math.min(yMax, p.tangent_clean_price))
          ).toFixed(1)}`
      )
      .join(" ");
    primaryPath = priceYield
      .map(
        (p, i) =>
          `${i === 0 ? "M" : "L"}${mapX(p.ytm * 100).toFixed(1)},${mapY(
            p.clean_price
          ).toFixed(1)}`
      )
      .join(" ");

    markerPoint = {
      x: mapX(valuation.ytm * 100),
      y: mapY(valuation.clean_price),
      label: `PX ${valuation.clean_price.toFixed(3)} @ ${(valuation.ytm * 100).toFixed(2)}%`,
    };

    if (hoverIdx !== null && priceYield[hoverIdx]) {
      const p = priceYield[hoverIdx];
      hoverXCoord = mapX(p.ytm * 100);
      hoverYCoord = mapY(p.clean_price);
      const convGain = p.clean_price - p.tangent_clean_price;
      hoverReadout = `YTM ${(p.ytm * 100).toFixed(3)}%  |  CLEAN ${p.clean_price.toFixed(
        4
      )}  |  TANGENT ${p.tangent_clean_price.toFixed(
        4
      )}  |  CONVEXITY +${Math.max(0, convGain).toFixed(4)}`;
    }
  } else if (mode === "elasticity" && demandCurve.length > 1) {
    xMin = demandCurve[0].clean_price;
    xMax = demandCurve[demandCurve.length - 1].clean_price;
    const allQ = demandCurve.map((d) => d.demand_qty);
    allQ.push(issueSupply);
    const qMin = Math.min(...allQ);
    const qMax = Math.max(...allQ);
    const span = Math.max(5.0, qMax - qMin);
    yMin = Math.max(0, qMin - 0.14 * span);
    yMax = qMax + 0.18 * span;
    xUnit = "";
    xAxisTitle = "CLEAN OFFER PRICE";
    yFormat = (v) => v.toFixed(1);
    defaultLegend = "CYAN: ORDER-BOOK DEMAND Q(P)  ·  EMERALD: ISSUE SUPPLY S";

    primaryPath = demandCurve
      .map(
        (d, i) =>
          `${i === 0 ? "M" : "L"}${mapX(d.clean_price).toFixed(1)},${mapY(
            d.demand_qty
          ).toFixed(1)}`
      )
      .join(" ");

    refHorizY = mapY(issueSupply);

    if (valuation.elasticity) {
      const pStar = valuation.elasticity.clearing_clean_price;
      if (pStar >= xMin && pStar <= xMax) {
        markerPoint = {
          x: mapX(pStar),
          y: mapY(issueSupply),
          label: `P* ${pStar.toFixed(3)} (${(
            valuation.elasticity.clearing_ytm * 100
          ).toFixed(2)}%)`,
        };
      }
    }

    if (hoverIdx !== null && demandCurve[hoverIdx]) {
      const d = demandCurve[hoverIdx];
      hoverXCoord = mapX(d.clean_price);
      hoverYCoord = mapY(d.demand_qty);
      hoverReadout = `PX ${d.clean_price.toFixed(4)}  |  DEMAND ${d.demand_qty.toFixed(
        2
      )}  |  ELAST ${d.point_elasticity.toFixed(3)}  |  YTM ${(
        d.ytm * 100
      ).toFixed(3)}%`;
    }
  }

  const xTicks = [0, 0.25, 0.5, 0.75, 1.0].map((f) => xMin + f * (xMax - xMin));
  const yTicks = [0, 0.25, 0.5, 0.75, 1.0].map((f) => yMin + f * (yMax - yMin));

  const sampleLen =
    mode === "curve"
      ? curveSamples.length
      : mode === "convexity"
      ? priceYield.length
      : demandCurve.length;

  const handleMouseMove = (e: React.MouseEvent<SVGSVGElement>) => {
    if (sampleLen < 2) return;
    const rect = e.currentTarget.getBoundingClientRect();
    const relX = e.clientX - rect.left - pad.left;
    const frac = Math.max(0, Math.min(1, relX / Math.max(1, plotW)));
    setHoverIdx(Math.round(frac * (sampleLen - 1)));
  };

  // Compute collision-free boxed badge coordinates for markerPoint
  let badge: { rx: number; ry: number; rw: number; rh: number; tx: number; ty: number; label: string } | null = null;
  if (markerPoint) {
    const rw = Math.round(markerPoint.label.length * 6.2 + 12);
    const rh = 18;
    const placeLeft = markerPoint.x > pad.left + plotW * 0.52;
    let rx = placeLeft ? markerPoint.x - rw - 8 : markerPoint.x + 8;
    rx = Math.max(pad.left + 4, Math.min(pad.left + plotW - rw - 4, rx));

    // In elasticity mode, place P* badge below the supply line so it NEVER collides with SUPPLY label above line
    const preferBelow =
      mode === "elasticity"
        ? markerPoint.y < pad.top + plotH - 26
        : markerPoint.y < pad.top + 28;
    let ry = preferBelow ? markerPoint.y + 8 : markerPoint.y - rh - 8;
    ry = Math.max(pad.top + 3, Math.min(pad.top + plotH - rh - 3, ry));

    // Guarantee horizontal separation from right-pinned SUPPLY badge if both sit on the same side of refHorizY
    if (mode === "elasticity" && refHorizY !== null && Math.abs(ry - (refHorizY - 20)) < 18) {
      rx = Math.min(rx, Math.max(pad.left + 4, pad.left + plotW - 112 - rw));
    }

    badge = {
      rx,
      ry,
      rw,
      rh,
      tx: rx + 6,
      ty: ry + 12.5,
      label: markerPoint.label,
    };
  }

  return (
    <>
      <div className="chart-readout-strip mono-inline">
        <span className="chart-readout-primary">
          {hoverReadout || defaultLegend}
        </span>
        <span className="text-muted" style={{ flexShrink: 0 }}>
          X: {xAxisTitle}
        </span>
      </div>

      <div ref={wrapRef} className="chart-canvas-wrap">
        <svg
          width={dims.width}
          height={dims.height}
          onMouseMove={handleMouseMove}
          onMouseLeave={() => setHoverIdx(null)}
          style={{ display: "block", cursor: "crosshair" }}
        >
          <defs>
            <clipPath id="plot-area-clip">
              <rect x={pad.left} y={pad.top} width={plotW} height={plotH} />
            </clipPath>
          </defs>

          {/* Horizontal Grid Hairlines & Right-Aligned Y-Axis Ticks */}
          {yTicks.map((yv, idx) => {
            const py = mapY(yv);
            return (
              <g key={`y-${idx}`}>
                <line
                  x1={pad.left}
                  y1={py}
                  x2={pad.left + plotW}
                  y2={py}
                  stroke="var(--grid-line)"
                  strokeWidth="1"
                />
                <text
                  x={dims.width - 8}
                  y={py + 3.5}
                  textAnchor="end"
                  fill="var(--text-muted)"
                  fontSize="10"
                  fontFamily="JetBrains Mono, monospace"
                >
                  {yFormat(yv)}
                </text>
              </g>
            );
          })}

          {/* Vertical Grid Hairlines & X-Axis Ticks */}
          {xTicks.map((xv, idx) => {
            const px = mapX(xv);
            return (
              <g key={`x-${idx}`}>
                <line
                  x1={px}
                  y1={pad.top}
                  x2={px}
                  y2={pad.top + plotH}
                  stroke="var(--grid-line)"
                  strokeWidth="1"
                />
                <text
                  x={px}
                  y={pad.top + plotH + 16}
                  textAnchor={idx === 0 ? "start" : idx === 4 ? "end" : "middle"}
                  fill="var(--text-muted)"
                  fontSize="10"
                  fontFamily="JetBrains Mono, monospace"
                >
                  {xv.toFixed(mode === "curve" ? 1 : 2)}
                  {xUnit}
                </text>
              </g>
            );
          })}

          {/* Clipped Plot Contents */}
          <g clipPath="url(#plot-area-clip)">
            {refHorizY !== null && (
              <line
                x1={pad.left}
                y1={refHorizY}
                x2={pad.left + plotW}
                y2={refHorizY}
                stroke="var(--accent-positive)"
                strokeWidth="1"
                strokeDasharray="4 3"
              />
            )}

            {secondaryPath && (
              <path
                d={secondaryPath}
                fill="none"
                stroke="var(--text-muted)"
                strokeWidth="1.25"
                strokeDasharray="4 3"
              />
            )}

            {primaryPath && (
              <path
                d={primaryPath}
                fill="none"
                stroke="var(--accent-active)"
                strokeWidth="1.8"
              />
            )}

            {hoverXCoord !== null && hoverYCoord !== null && (
              <g>
                <line
                  x1={hoverXCoord}
                  y1={pad.top}
                  x2={hoverXCoord}
                  y2={pad.top + plotH}
                  stroke="var(--accent-active)"
                  strokeWidth="1"
                  strokeOpacity="0.65"
                />
                <line
                  x1={pad.left}
                  y1={hoverYCoord}
                  x2={pad.left + plotW}
                  y2={hoverYCoord}
                  stroke="var(--accent-active)"
                  strokeWidth="1"
                  strokeOpacity="0.45"
                />
                <circle cx={hoverXCoord} cy={hoverYCoord} r={3} fill="var(--accent-active)" />
              </g>
            )}
          </g>

          {/* Plot Border Frame */}
          <rect
            x={pad.left}
            y={pad.top}
            width={plotW}
            height={plotH}
            fill="none"
            stroke="var(--border-color)"
            strokeWidth="1"
          />

          {/* Supply Badge Pinned Cleanly Above Right End of Supply Line */}
          {refHorizY !== null && refHorizY >= pad.top && refHorizY <= pad.top + plotH && (
            <g>
              {(() => {
                const sText = `SUPPLY ${issueSupply.toFixed(1)}`;
                const sw = Math.round(sText.length * 6.2 + 10);
                const sx = pad.left + plotW - sw - 5;
                const sy = refHorizY > pad.top + 22 ? refHorizY - 20 : refHorizY + 4;
                return (
                  <>
                    <rect
                      x={sx}
                      y={sy}
                      width={sw}
                      height={16}
                      rx={2}
                      fill="var(--bg-panel)"
                      stroke="var(--accent-positive)"
                      strokeWidth="1"
                    />
                    <text
                      x={sx + 5}
                      y={sy + 11.5}
                      fill="var(--accent-positive)"
                      fontSize="9.5"
                      fontFamily="JetBrains Mono, monospace"
                    >
                      {sText}
                    </text>
                  </>
                );
              })()}
            </g>
          )}

          {/* Equilibrium Marker + Opaque Boxed Callout Badge */}
          {markerPoint && badge && (
            <g>
              <line
                x1={markerPoint.x}
                y1={pad.top}
                x2={markerPoint.x}
                y2={pad.top + plotH}
                stroke="var(--border-color)"
                strokeDasharray="2 2"
              />
              <rect
                x={markerPoint.x - 3.5}
                y={markerPoint.y - 3.5}
                width={7}
                height={7}
                fill="var(--bg-canvas)"
                stroke="var(--accent-positive)"
                strokeWidth="1.75"
              />
              <rect
                x={badge.rx}
                y={badge.ry}
                width={badge.rw}
                height={badge.rh}
                rx={2}
                fill="var(--bg-panel)"
                stroke="var(--accent-positive)"
                strokeWidth="1"
              />
              <text
                x={badge.tx}
                y={badge.ty}
                fill="var(--accent-positive)"
                fontSize="10"
                fontFamily="JetBrains Mono, monospace"
              >
                {badge.label}
              </text>
            </g>
          )}
        </svg>
      </div>
    </>
  );
};

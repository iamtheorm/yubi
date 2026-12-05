---
name: institutional-ui-design
description: Enforces high-density, institutional fixed-income and financial engineering UI standards, strict design tokens, and non-AI-generated aesthetics.
---

# Institutional Fixed-Income UI Design Skill

Activate and enforce this skill whenever designing, scaffolding, styling, or auditing any frontend view, component, chart, blotter, wireframe, or telemetry panel in `ui/`. Every surface must look indistinguishable from an institutional fixed-income workstation (Bloomberg Terminal / Linear / Stripe precision).

---

## 1. Strict Anti-AI Cliché Prohibitions

- **NEVER** use purple, indigo, violet, or neon SaaS gradients (`linear-gradient` accents, glowing borders, aura backdrops).
- **NEVER** use floating glassmorphism cards (`backdrop-filter: blur(...)` panels), decorative background blobs, mesh gradients, marketing hero banners, or soft multi-layered drop shadows.
- **NEVER** use rounded pill badges (`border-radius: 9999px`) across data statuses or oversized padding (`24px+` card gutters) that wastes vertical viewport height.
- **NEVER** use decorative icons, emojis, or conversational filler copy inside analytical panels, table headers, or telemetry logs.

---

## 2. Institutional Fixed-Income Palette & Surface Hierarchy

Enforce a high-contrast neutral surface hierarchy separated strictly by `1px solid` structural hairline borders—never drop shadows.

### Surface & Text Tokens

| Token Role | CSS Variable | Dark Mode (Default) | Light Mode |
| :--- | :--- | :--- | :--- |
| **Canvas** | `--bg-canvas` | `#09090B` | `#FAFAFA` |
| **Elevated Panel** | `--bg-panel` | `#111113` | `#FFFFFF` |
| **Interactive Row / Hover** | `--bg-hover` | `#18181B` | `#F4F4F5` |
| **Structural Hairline Border** | `--border-hairline` | `#27272A` | `#E4E4E7` |
| **Primary Text** | `--text-primary` | `#FAFAFA` | `#09090B` |
| **Muted Label** | `--text-muted` | `#A1A1AA` | `#52525B` |

### Functional Financial Semantic Accents Only

Restrict non-neutral color strictly to quantitative state and active cursor/selection focus:

| Semantic State | CSS Variable | Hex | Permitted Usage |
| :--- | :--- | :--- | :--- |
| **Positive / Invariant Pass** | `--accent-positive` | `#10B981` (Emerald) | Positive spread/carry, bid lift, invariant check `PASS`, benchmark SLA met |
| **Negative / Invariant Fail** | `--accent-negative` | `#EF4444` (Crimson) | Negative spread/drawdown, ask hit, invariant violation `FAIL`, risk breach |
| **Active Selection / Focus** | `--accent-active` | `#0EA5E9` (Cyan) | Selected bond row, active curve tenor node, focused input border, primary curve trace |

### Reference CSS Token Block

```css
:root,
[data-theme="dark"] {
  --bg-canvas: #09090B;
  --bg-panel: #111113;
  --bg-hover: #18181B;
  --border-hairline: 1px solid #27272A;
  --border-color: #27272A;
  --text-primary: #FAFAFA;
  --text-muted: #A1A1AA;
  --accent-positive: #10B981;
  --accent-negative: #EF4444;
  --accent-active: #0EA5E9;
}

[data-theme="light"] {
  --bg-canvas: #FAFAFA;
  --bg-panel: #FFFFFF;
  --bg-hover: #F4F4F5;
  --border-hairline: 1px solid #E4E4E7;
  --border-color: #E4E4E7;
  --text-primary: #09090B;
  --text-muted: #52525B;
  --accent-positive: #10B981;
  --accent-negative: #EF4444;
  --accent-active: #0EA5E9;
}
```

---

## 3. Typography & Numerical Alignment Rules

- **UI Chrome & Labels:** Use `Inter` or `Geist` (`12px–14px` body copy and form controls; `11px` uppercase with `0.06em–0.08em` letter-spacing for section and column headers).
- **All Numerical & Telemetry Outputs:** Use `JetBrains Mono` with `font-variant-numeric: tabular-nums` and **strict right-alignment** (`text-align: right`) across every table cell, KPI readout, axis tick, and log metric, including:
  - Clean price & dirty (full) price
  - Yield to Maturity (YTM) & spread (bps)
  - Accrued interest & day-count fraction
  - Macaulay duration, Modified duration, Convexity, & DV01
  - Price elasticity of demand ($\epsilon_d$) & optimal issuance clearing metrics
  - Latency percentiles (`p50`, `p95`, `p99`) & throughput (`bonds/sec`)
- **Precision Formatting:** Maintain consistent fixed decimal places per column (e.g., `4` or `6` decimals for clean/dirty price and accrued interest, `4` decimals for YTM %, `2` decimals for bps/latency, integer/comma-grouped for `bonds/sec`) so decimal points align vertically down every blotter column.

---

## 4. Layout & Information Density

- **Deterministic Multi-Pane Workstation Grid:** Lock the viewport (`100vh` / `100dvh` desktop workstation, overflow-managed per pane) on a strict `4px` / `8px` spacing scale (`4px`, `8px`, `12px`, `16px`) with zero wasted whitespace and crisp `0px–4px` maximum corner radii on controls.
- **Required 3-Zone Institutional Topology:**
  1. **Left Rail — Bond & Term-Sheet Parameter Rail:** Compact, keyboard-navigable form controls for ISIN/instrument selector, face value, coupon rate/frequency, issue/settlement/maturity dates, day-count convention (`ACT/ACT ICMA`, `ACT/ACT ISDA`, `30/360 US`, `30/360 EU`, `ACT/360`, `ACT/365F`), business-day roll rule, EOM flag, yield-curve shock bps, and demand elasticity parameters.
  2. **Center Workspace — Yield-Curve & Elasticity Sensitivity Chart + Pricing Blotter:** Split vertically between high-precision analytical charts (bootstrapped zero/par yield curve, price-yield convexity & demand elasticity sensitivity curves with crosshair readouts) and a dense, sortable cash-flow schedule / multi-bond pricing blotter.
  3. **Right / Bottom Dock — Live Benchmark Telemetry & Invariant Assertion Log:** Real-time execution metrics (`p50`/`p95`/`p99` latency in nanoseconds/microseconds, batch throughput in `bonds/sec`) paired with deterministic invariant verification status rows (`PASS`/`FAIL` in `#10B981`/`#EF4444` with residual error magnitudes such as `|price(ytm(P)) - P| < 1e-10`).

---

## 5. Verification Checklist Before Completing Any UI Work

1. Confirm zero instances of `purple`, `indigo`, `violet`, `backdrop-blur`, `rounded-full` badges, or decorative `box-shadow` exist in `ui/`.
2. Confirm every numerical value renders in `JetBrains Mono` with `tabular-nums` and right alignment.
3. Confirm both Dark Mode (`#09090B` default) and Light Mode (`#FAFAFA`) tokens resolve cleanly with `1px solid` hairline panel dividers (`#27272A` / `#E4E4E7`).
4. Confirm all three workstation zones (Left Parameter Rail, Center Curve/Elasticity + Blotter, Right/Bottom Telemetry & Invariant Log) are visible above the fold on a `1440×900` institutional display without page-level vertical scrolling.

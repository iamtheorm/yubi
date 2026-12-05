import React from "react";
import type { BondPayload, InvariantAudit, ValuationMetrics } from "../types";

interface Props {
  bond: BondPayload;
  val: ValuationMetrics | null;
  inv: InvariantAudit | null;
}

type Tone = "neutral" | "pos" | "neg";

const FREQ_TEXT: Record<number, string> = {
  1: "once a year",
  2: "twice a year",
  4: "every quarter",
  12: "every month",
};

const N: React.FC<{ children: React.ReactNode }> = ({ children }) => (
  <b className="mono-inline insight-num">{children}</b>
);

const Row: React.FC<{ tone: Tone; label: string; children: React.ReactNode }> = ({
  tone,
  label,
  children,
}) => (
  <div className={`insight-row ${tone}`}>
    <span className="insight-label">{label}</span>
    <span className="insight-text">{children}</span>
  </div>
);

export const InsightPanel: React.FC<Props> = ({ bond, val, inv }) => {
  if (!val) {
    return (
      <div className="dock-panel" data-tour="summary">
        <div className="section-header">
          <span className="section-title">Position Summary</span>
        </div>
        <div className="dock-panel-scroll">
          <div className="insight-body text-muted">Pricing the bond...</div>
        </div>
      </div>
    );
  }

  const el = val.elasticity;
  const premium = (val.clean_price / bond.face_value - 1) * 100;
  const atPar = Math.abs(premium) < 0.05;
  const durationBand =
    val.modified_duration > 10 ? "high" : val.modified_duration > 4 ? "moderate" : "low";
  const failed = inv ? inv.total_count - inv.passed_count : 0;

  return (
    <div className="dock-panel" data-tour="summary">
      <div className="section-header">
        <span className="section-title">Position Summary</span>
        <span className="live-indicator mono-inline">
          <span className="live-dot" aria-hidden="true" />
          LIVE
        </span>
      </div>
      <div className="dock-panel-scroll">
        <div className="insight-body">
        <Row tone="neutral" label="BOND">
          {bond.frequency > 0 ? (
            <>
              Pays <N>{(bond.coupon_rate * 100).toFixed(2)}%</N> a year, paid{" "}
              {FREQ_TEXT[bond.frequency] ?? "periodically"}, and returns face value on{" "}
              <N>{bond.maturity_date}</N>.
            </>
          ) : (
            <>
              Pays no coupon. You earn the gap between today's price and face value on{" "}
              <N>{bond.maturity_date}</N>.
            </>
          )}
        </Row>

        <Row tone={val.ytm < 0 ? "neg" : "neutral"} label="PRICE">
          {atPar ? (
            <>
              Quoted at about par (<N>{val.clean_price.toFixed(3)}</N>).
            </>
          ) : (
            <>
              Quoted at <N>{val.clean_price.toFixed(3)}</N>, a{" "}
              <N>{Math.abs(premium).toFixed(2)}%</N> {premium > 0 ? "premium" : "discount"} to face
              value.
            </>
          )}{" "}
          Holding to maturity earns about <N>{(val.ytm * 100).toFixed(2)}%</N> a year
          {val.ytm < 0 ? " (negative: you get back less than you pay)." : "."}
        </Row>

        <Row tone={durationBand === "high" ? "neg" : "neutral"} label="RISK">
          If yields rise 1 bp (0.01%), the price falls about <N>{val.dv01.toFixed(4)}</N>. Duration
          is <N>{val.modified_duration.toFixed(1)}</N>, so interest-rate risk is{" "}
          <N>{durationBand}</N>.
        </Row>

        {el && (
          <Row tone={el.subscription_ratio >= 1 ? "pos" : "neg"} label="DEMAND">
            {el.subscription_ratio >= 1 ? "Oversubscribed" : "Undersubscribed"}: investors want{" "}
            <N>{el.subscription_ratio.toFixed(2)}x</N> the supply at this price. Market-clearing
            price is <N>{el.clearing_clean_price.toFixed(3)}</N>.
          </Row>
        )}

        {inv && (
          <Row tone={failed === 0 ? "pos" : "neg"} label="CHECKS">
            {failed === 0 ? (
              <>
                All <N>{inv.total_count}</N> math checks pass. Results are reliable.
              </>
            ) : (
              <>
                <N>
                  {failed} of {inv.total_count}
                </N>{" "}
                checks failed. Treat these results with caution.
              </>
            )}
          </Row>
        )}
        </div>
      </div>
    </div>
  );
};

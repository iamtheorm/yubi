export type ValuationModeKey = "from_clean_price" | "from_ytm" | "from_curve";

export interface BondPayload {
  isin: string;
  name: string;
  face_value: number;
  coupon_rate: number;
  frequency: number;
  issue_date: string;
  settlement_date: string;
  maturity_date: string;
  day_count: number;
  bdc: number;
  calendar: number;
  stub_rule: number;
  end_of_month: boolean;
  adjust_accrual_dates: boolean;
  is_floating: boolean;
  floating_spread: number;
  amortizing_per_period: number;
}

export interface ElasticityPayload {
  base_demand: number;
  issue_supply: number;
  ref_clean_price: number;
  ref_yield: number;
  price_elasticity_eta: number;
  yield_sensitivity_beta: number;
}

export interface ElasticityMetrics {
  quantity_demanded: number;
  subscription_ratio: number;
  point_price_elasticity: number;
  yield_semi_elasticity: number;
  marginal_revenue: number;
  clearing_clean_price: number;
  clearing_ytm: number;
  clearing_spread_bps: number;
}

export interface ValuationMetrics {
  ok: boolean;
  clean_price: number;
  dirty_price: number;
  accrued_interest: number;
  ytm: number;
  z_spread: number;
  macaulay_duration: number;
  modified_duration: number;
  convexity: number;
  dv01: number;
  solver_iterations: number;
  cashflow_count: number;
  elasticity: ElasticityMetrics | null;
}

export interface CashFlowRow {
  period: number;
  accrual_start: string;
  accrual_end: string;
  payment_date: string;
  accrual_factor: number;
  coupon_rate: number;
  remaining_notional: number;
  coupon_amount: number;
  principal_payment: number;
  total_cash_flow: number;
  discount_factor: number;
  present_value: number;
  is_stub: boolean;
  is_future: boolean;
}

export interface CurveSample {
  tenor_years: number;
  base_zero_rate: number;
  shocked_zero_rate: number;
  shocked_df: number;
}

export interface PriceYieldPoint {
  ytm: number;
  clean_price: number;
  dirty_price: number;
  tangent_clean_price: number;
}

export interface DemandPoint {
  clean_price: number;
  ytm: number;
  demand_qty: number;
  point_elasticity: number;
}

export interface BlotterPreset {
  id: string;
  isin: string;
  name: string;
  face_value: number;
  coupon_rate: number;
  frequency: number;
  issue_date: string;
  settlement_date: string;
  maturity_date: string;
  day_count: number;
  bdc: number;
  calendar: number;
  stub_rule: number;
  end_of_month: boolean;
  amortizing_per_period?: number;
  default_mode: ValuationModeKey;
  default_input: number;
  z_spread_bps: number;
  valuation: ValuationMetrics;
}

export interface InvariantCheck {
  id: string;
  name: string;
  threshold: string;
  residual: number;
  passed: boolean;
}

export interface InvariantAudit {
  all_passed: boolean;
  passed_count: number;
  total_count: number;
  audit_latency_us: number;
  checks: InvariantCheck[];
}

export interface WorkstationData {
  valuation: ValuationMetrics;
  cashflows: CashFlowRow[];
  curve_samples: CurveSample[];
  price_yield_curve: PriceYieldPoint[];
  demand_curve: DemandPoint[];
  blotter: BlotterPreset[];
  invariants: InvariantAudit;
}

export interface BenchmarkReport {
  sample_count: number;
  threads_used: number;
  p50_ns: number;
  p95_ns: number;
  p99_ns: number;
  p999_ns: number;
  mean_ns: number;
  min_ns: number;
  max_ns: number;
  single_thread_bonds_per_sec: number;
  multi_thread_bonds_per_sec: number;
  parallel_speedup: number;
  total_wall_ms: number;
  checksum: number;
}

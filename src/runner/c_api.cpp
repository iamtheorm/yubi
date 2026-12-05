#include "runner/c_api.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "bench/latency_bench.hpp"
#include "conventions/calendar.hpp"
#include "conventions/date.hpp"
#include "conventions/day_count.hpp"
#include "market_data/yield_curve.hpp"
#include "pricing/elasticity.hpp"
#include "pricing/pricer.hpp"
#include "runner/batch_runner.hpp"
#include "schedule/schedule.hpp"

namespace {

yubi::BondTermSheet to_cpp_spec(const YubiBondSpecC& c) noexcept {
    yubi::BondTermSheet s{};
    s.face_value = c.face_value;
    s.coupon_rate = c.coupon_rate;
    s.frequency = c.frequency;
    s.issue_date = yubi::Date(c.issue_serial);
    s.settlement_date = yubi::Date(c.settlement_serial);
    s.maturity_date = yubi::Date(c.maturity_serial);
    s.day_count = static_cast<yubi::DayCountConvention>(c.day_count);
    s.bdc = static_cast<yubi::BusinessDayConvention>(c.bdc);
    s.calendar = static_cast<yubi::CalendarId>(c.calendar);
    s.stub_rule = static_cast<yubi::StubRule>(c.stub_rule);
    s.end_of_month = (c.end_of_month != 0);
    s.adjust_accrual_dates = (c.adjust_accrual_dates != 0);
    s.is_floating = (c.is_floating != 0);
    s.floating_spread = c.floating_spread;
    s.amortizing_per_period = c.amortizing_per_period;
    s.step_count = std::min<uint32_t>(c.step_count, 8u);
    for (uint32_t i = 0; i < s.step_count; ++i) {
        s.steps[i] = {yubi::Date(c.step_dates[i]), c.step_rates[i]};
    }
    return s;
}

yubi::ElasticitySpec to_cpp_elasticity(const YubiElasticitySpecC& e) noexcept {
    yubi::ElasticitySpec out{};
    out.base_demand = e.base_demand;
    out.issue_supply = e.issue_supply;
    out.ref_clean_price = e.ref_clean_price;
    out.ref_yield = e.ref_yield;
    out.price_elasticity_eta = e.price_elasticity_eta;
    out.yield_sensitivity_beta = e.yield_sensitivity_beta;
    return out;
}

void fill_valuation_out(
    const yubi::PricingResult& pr,
    const yubi::ElasticityResult& er,
    YubiValuationOutC& out) noexcept {
    out.ok = pr.ok ? 1 : 0;
    out.clean_price = pr.clean_price;
    out.dirty_price = pr.dirty_price;
    out.accrued_interest = pr.accrued_interest;
    out.ytm = pr.ytm;
    out.z_spread = pr.z_spread;
    out.macaulay_duration = pr.macaulay_duration;
    out.modified_duration = pr.modified_duration;
    out.convexity = pr.convexity;
    out.dv01 = pr.dv01;
    out.solver_iterations = pr.solver_iterations;
    out.cashflow_count = pr.cashflow_count;

    out.elasticity_ok = er.ok ? 1 : 0;
    out.quantity_demanded = er.quantity_demanded;
    out.subscription_ratio = er.subscription_ratio;
    out.point_price_elasticity = er.point_price_elasticity;
    out.yield_semi_elasticity = er.yield_semi_elasticity;
    out.marginal_revenue = er.marginal_revenue;
    out.clearing_clean_price = er.clearing_clean_price;
    out.clearing_ytm = er.clearing_ytm;
    out.clearing_spread_bps = er.clearing_spread_bps;
}

}  // namespace

extern "C" {

int32_t yubi_days_from_ymd(int32_t year, int32_t month, int32_t day) {
    return yubi::Date::days_from_civil(year, month, day);
}

void yubi_ymd_from_days(int32_t serial, int32_t* out_y, int32_t* out_m, int32_t* out_d) {
    int y = 0, m = 0, d = 0;
    yubi::Date(serial).to_ymd(y, m, d);
    if (out_y) *out_y = y;
    if (out_m) *out_m = m;
    if (out_d) *out_d = d;
}

int32_t yubi_adjust_business_day(int32_t serial, int32_t calendar, int32_t bdc) {
    const auto& cal = yubi::HolidayCalendar::get(static_cast<yubi::CalendarId>(calendar));
    return cal.adjust(yubi::Date(serial), static_cast<yubi::BusinessDayConvention>(bdc)).serial;
}

double yubi_year_fraction(
    int32_t d1_serial,
    int32_t d2_serial,
    int32_t dcc,
    int32_t ref1_serial,
    int32_t ref2_serial,
    int32_t frequency,
    int32_t is_front_stub) {
    return yubi::year_fraction(
        yubi::Date(d1_serial),
        yubi::Date(d2_serial),
        static_cast<yubi::DayCountConvention>(dcc),
        yubi::Date(ref1_serial),
        yubi::Date(ref2_serial),
        frequency,
        is_front_stub != 0);
}

int32_t yubi_price_bond(
    const YubiBondSpecC* spec,
    int32_t mode,
    double input_value,
    double curve_parallel_bps,
    double curve_twist_bps,
    const YubiElasticitySpecC* espec,
    YubiValuationOutC* out) {
    if (!spec || !out) return 0;
    *out = YubiValuationOutC{};

    const yubi::BondTermSheet cpp_spec = to_cpp_spec(*spec);
    const yubi::YieldCurve base_curve = yubi::YieldCurve::default_india_gsec(cpp_spec.settlement_date);
    const yubi::YieldCurve curve = base_curve.apply_shock(curve_parallel_bps, curve_twist_bps);

    yubi::BatchBondRequest req{};
    req.spec = cpp_spec;
    req.mode = static_cast<yubi::ValuationMode>(mode);
    req.input_value = input_value;
    if (espec != nullptr) {
        req.compute_elasticity = true;
        req.elasticity = to_cpp_elasticity(*espec);
    }

    yubi::BatchBondResponse resp{};
    yubi::evaluate_single_bond(req, resp, &curve);
    fill_valuation_out(resp.pricing, resp.elasticity, *out);
    return resp.pricing.ok ? 1 : 0;
}

int32_t yubi_price_bond_custom_curve(
    const YubiBondSpecC* spec,
    int32_t mode,
    double input_value,
    int32_t curve_ref_serial,
    const YubiCurveInstrumentC* instruments,
    size_t instrument_count,
    int32_t interp_mode,
    double curve_parallel_bps,
    double curve_twist_bps,
    const YubiElasticitySpecC* espec,
    YubiValuationOutC* out) {
    if (!spec || !instruments || instrument_count == 0 || !out) return 0;
    *out = YubiValuationOutC{};

    std::array<yubi::CurveInstrument, yubi::YieldCurve::kMaxNodes> cpp_inst{};
    const size_t n = std::min(instrument_count, yubi::YieldCurve::kMaxNodes);
    for (size_t i = 0; i < n; ++i) {
        cpp_inst[i].type = static_cast<yubi::CurveInstrumentType>(instruments[i].type);
        cpp_inst[i].maturity_date = yubi::Date(instruments[i].maturity_serial);
        cpp_inst[i].quote_rate = instruments[i].quote_rate;
        cpp_inst[i].frequency = instruments[i].frequency;
        cpp_inst[i].day_count = static_cast<yubi::DayCountConvention>(instruments[i].day_count);
        cpp_inst[i].bdc = static_cast<yubi::BusinessDayConvention>(instruments[i].bdc);
        cpp_inst[i].calendar = static_cast<yubi::CalendarId>(instruments[i].calendar);
    }

    yubi::YieldCurve bootstrapped{};
    if (!yubi::YieldCurve::bootstrap(
            yubi::Date(curve_ref_serial),
            cpp_inst.data(),
            n,
            static_cast<yubi::InterpMode>(interp_mode),
            bootstrapped)) {
        return 0;
    }

    const yubi::YieldCurve shocked = bootstrapped.apply_shock(curve_parallel_bps, curve_twist_bps);
    const yubi::BondTermSheet cpp_spec = to_cpp_spec(*spec);

    yubi::BatchBondRequest req{};
    req.spec = cpp_spec;
    req.mode = static_cast<yubi::ValuationMode>(mode);
    req.input_value = input_value;
    if (espec != nullptr) {
        req.compute_elasticity = true;
        req.elasticity = to_cpp_elasticity(*espec);
    }

    yubi::BatchBondResponse resp{};
    yubi::evaluate_single_bond(req, resp, &shocked);
    fill_valuation_out(resp.pricing, resp.elasticity, *out);
    return resp.pricing.ok ? 1 : 0;
}

size_t yubi_generate_cashflows(
    const YubiBondSpecC* spec,
    double ytm_for_pv,
    double curve_parallel_bps,
    double curve_twist_bps,
    YubiCashFlowRowC* out_rows,
    size_t max_rows) {
    if (!spec || !out_rows || max_rows == 0) return 0;

    const yubi::BondTermSheet cpp_spec = to_cpp_spec(*spec);
    const yubi::YieldCurve curve =
        yubi::YieldCurve::default_india_gsec(cpp_spec.settlement_date)
            .apply_shock(curve_parallel_bps, curve_twist_bps);

    yubi::StackSchedule sched{};
    if (!yubi::generate_schedule(cpp_spec, sched, &curve)) return 0;

    yubi::PreparedBond prep{};
    const bool prep_ok = yubi::prepare_bond(cpp_spec, sched, prep, &curve);
    const double m = static_cast<double>((cpp_spec.frequency > 0) ? cpp_spec.frequency : 2);
    const double one_plus = std::max(1e-6, 1.0 + ytm_for_pv / m);

    const size_t n = std::min(sched.count, max_rows);
    size_t future_cursor = 0;

    for (size_t i = 0; i < n; ++i) {
        const yubi::CashFlowPeriod& p = sched.periods[i];
        YubiCashFlowRowC& r = out_rows[i];
        r.accrual_start_serial = p.accrual_start.serial;
        r.accrual_end_serial = p.accrual_end.serial;
        r.payment_serial = p.payment_date.serial;
        r.accrual_factor = p.accrual_factor;
        r.coupon_rate = p.coupon_rate;
        r.remaining_notional = p.remaining_notional;
        r.coupon_amount = p.coupon_amount;
        r.principal_payment = p.principal_payment;
        r.total_cash_flow = p.total_cash_flow;
        r.is_stub = p.is_stub ? 1 : 0;

        if (prep_ok && p.accrual_end > cpp_spec.settlement_date && future_cursor < prep.count) {
            const double tau = prep.flows[future_cursor].tau;
            const double df = std::pow(1.0 / one_plus, tau);
            r.discount_factor = df;
            r.present_value = p.total_cash_flow * df;
            r.is_future = 1;
            ++future_cursor;
        } else {
            r.discount_factor = 0.0;
            r.present_value = 0.0;
            r.is_future = 0;
        }
    }
    return n;
}

size_t yubi_sample_default_curve(
    int32_t ref_serial,
    double parallel_bps,
    double twist_bps,
    YubiCurveSampleC* out_samples,
    size_t num_samples) {
    if (!out_samples || num_samples == 0) return 0;
    const yubi::Date ref(ref_serial);
    const yubi::YieldCurve base = yubi::YieldCurve::default_india_gsec(ref);
    const yubi::YieldCurve shocked = base.apply_shock(parallel_bps, twist_bps);

    for (size_t i = 0; i < num_samples; ++i) {
        const double frac = (num_samples == 1)
                                ? 0.5
                                : (static_cast<double>(i) / static_cast<double>(num_samples - 1));
        const double t = 0.25 + frac * 29.75;  // 0.25Y to 30.0Y
        out_samples[i].tenor_years = t;
        out_samples[i].base_zero_rate = base.zero_rate(t);
        out_samples[i].shocked_zero_rate = shocked.zero_rate(t);
        out_samples[i].shocked_df = shocked.discount_factor(t);
    }
    return num_samples;
}

size_t yubi_sample_price_yield(
    const YubiBondSpecC* spec,
    double center_ytm,
    double min_ytm,
    double max_ytm,
    YubiPriceYieldPointC* out_points,
    size_t num_points) {
    if (!spec || !out_points || num_points == 0 || max_ytm <= min_ytm) return 0;

    const yubi::BondTermSheet cpp_spec = to_cpp_spec(*spec);
    yubi::StackSchedule sched{};
    if (!yubi::generate_schedule(cpp_spec, sched, nullptr)) return 0;

    yubi::PreparedBond prep{};
    if (!yubi::prepare_bond(cpp_spec, sched, prep, nullptr)) return 0;

    const yubi::YtmJet center_jet = yubi::eval_ytm_jet(prep, center_ytm);

    size_t written = 0;
    for (size_t i = 0; i < num_points; ++i) {
        const double frac = (num_points == 1)
                                ? 0.5
                                : (static_cast<double>(i) / static_cast<double>(num_points - 1));
        const double y = min_ytm + frac * (max_ytm - min_ytm);
        const yubi::YtmJet jet = yubi::eval_ytm_jet(prep, y);
        if (!std::isfinite(jet.dirty_price) || jet.dirty_price >= 1e29) continue;

        const double tangent = center_jet.dirty_price + center_jet.d_price_dy * (y - center_ytm);
        out_points[written++] = {
            y,
            jet.dirty_price - prep.accrued_interest,
            jet.dirty_price,
            tangent - prep.accrued_interest,
        };
    }
    return written;
}

size_t yubi_sample_demand(
    const YubiBondSpecC* spec,
    const YubiElasticitySpecC* espec,
    double min_clean_price,
    double max_clean_price,
    YubiDemandPointC* out_points,
    size_t num_points) {
    if (!spec || !espec || !out_points || num_points == 0) return 0;
    const yubi::BondTermSheet cpp_spec = to_cpp_spec(*spec);
    const yubi::ElasticitySpec cpp_espec = to_cpp_elasticity(*espec);

    std::vector<yubi::DemandCurvePoint> tmp(num_points);
    const size_t n = yubi::sample_demand_curve(
        cpp_spec, cpp_espec, min_clean_price, max_clean_price, tmp.data(), num_points);
    for (size_t i = 0; i < n; ++i) {
        out_points[i] = {
            tmp[i].clean_price, tmp[i].ytm, tmp[i].demand_qty, tmp[i].point_elasticity};
    }
    return n;
}

int32_t yubi_price_batch(
    const YubiBondSpecC* specs,
    const int32_t* modes,
    const double* input_values,
    size_t count,
    double curve_parallel_bps,
    double curve_twist_bps,
    uint32_t num_threads,
    YubiValuationOutC* out_results) {
    if (!specs || !modes || !input_values || !out_results || count == 0) return 0;

    std::vector<yubi::BatchBondRequest> reqs(count);
    std::vector<yubi::BatchBondResponse> resps(count);

    for (size_t i = 0; i < count; ++i) {
        reqs[i].spec = to_cpp_spec(specs[i]);
        reqs[i].mode = static_cast<yubi::ValuationMode>(modes[i]);
        reqs[i].input_value = input_values[i];
        reqs[i].compute_elasticity = false;
    }

    const yubi::Date settle(specs[0].settlement_serial);
    const yubi::YieldCurve curve =
        yubi::YieldCurve::default_india_gsec(settle).apply_shock(curve_parallel_bps, curve_twist_bps);

    yubi::evaluate_batch_parallel(reqs.data(), resps.data(), count, &curve, num_threads);

    for (size_t i = 0; i < count; ++i) {
        fill_valuation_out(resps[i].pricing, resps[i].elasticity, out_results[i]);
    }
    return 1;
}

void yubi_run_benchmark(
    size_t num_bonds,
    uint32_t num_threads,
    uint64_t seed,
    YubiBenchmarkReportC* out_report) {
    if (!out_report) return;
    const yubi::BenchmarkReport r = yubi::run_benchmark_suite(num_bonds, num_threads, seed);
    out_report->sample_count = r.sample_count;
    out_report->threads_used = r.threads_used;
    out_report->p50_ns = r.p50_ns;
    out_report->p95_ns = r.p95_ns;
    out_report->p99_ns = r.p99_ns;
    out_report->p999_ns = r.p999_ns;
    out_report->mean_ns = r.mean_ns;
    out_report->min_ns = r.min_ns;
    out_report->max_ns = r.max_ns;
    out_report->single_thread_bonds_per_sec = r.single_thread_bonds_per_sec;
    out_report->multi_thread_bonds_per_sec = r.multi_thread_bonds_per_sec;
    out_report->parallel_speedup = r.parallel_speedup;
    out_report->total_wall_ms = r.total_wall_ms;
    out_report->checksum = r.checksum;
}

}  // extern "C"

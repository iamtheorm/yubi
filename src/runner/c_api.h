#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#define YUBI_API __declspec(dllexport)
#else
#define YUBI_API __attribute__((visibility("default")))
#endif

typedef struct YubiBondSpecC {
    double face_value;
    double coupon_rate;
    int32_t frequency;
    int32_t issue_serial;
    int32_t settlement_serial;
    int32_t maturity_serial;
    int32_t day_count;
    int32_t bdc;
    int32_t calendar;
    int32_t stub_rule;
    int32_t end_of_month;
    int32_t adjust_accrual_dates;
    int32_t is_floating;
    double floating_spread;
    double amortizing_per_period;
    uint32_t step_count;
    int32_t step_dates[8];
    double step_rates[8];
} YubiBondSpecC;

typedef struct YubiElasticitySpecC {
    double base_demand;
    double issue_supply;
    double ref_clean_price;
    double ref_yield;
    double price_elasticity_eta;
    double yield_sensitivity_beta;
} YubiElasticitySpecC;

typedef struct YubiCurveInstrumentC {
    int32_t type;
    int32_t maturity_serial;
    double quote_rate;
    int32_t frequency;
    int32_t day_count;
    int32_t bdc;
    int32_t calendar;
} YubiCurveInstrumentC;

typedef struct YubiValuationOutC {
    int32_t ok;
    double clean_price;
    double dirty_price;
    double accrued_interest;
    double ytm;
    double z_spread;
    double macaulay_duration;
    double modified_duration;
    double convexity;
    double dv01;
    uint32_t solver_iterations;
    uint32_t cashflow_count;

    int32_t elasticity_ok;
    double quantity_demanded;
    double subscription_ratio;
    double point_price_elasticity;
    double yield_semi_elasticity;
    double marginal_revenue;
    double clearing_clean_price;
    double clearing_ytm;
    double clearing_spread_bps;
} YubiValuationOutC;

typedef struct YubiCashFlowRowC {
    int32_t accrual_start_serial;
    int32_t accrual_end_serial;
    int32_t payment_serial;
    double accrual_factor;
    double coupon_rate;
    double remaining_notional;
    double coupon_amount;
    double principal_payment;
    double total_cash_flow;
    double discount_factor;
    double present_value;
    int32_t is_stub;
    int32_t is_future;
} YubiCashFlowRowC;

typedef struct YubiCurveSampleC {
    double tenor_years;
    double base_zero_rate;
    double shocked_zero_rate;
    double shocked_df;
} YubiCurveSampleC;

typedef struct YubiPriceYieldPointC {
    double ytm;
    double clean_price;
    double dirty_price;
    double tangent_dirty_price;
} YubiPriceYieldPointC;

typedef struct YubiDemandPointC {
    double clean_price;
    double ytm;
    double demand_qty;
    double point_elasticity;
} YubiDemandPointC;

typedef struct YubiBenchmarkReportC {
    uint64_t sample_count;
    uint32_t threads_used;
    double p50_ns;
    double p95_ns;
    double p99_ns;
    double p999_ns;
    double mean_ns;
    double min_ns;
    double max_ns;
    double single_thread_bonds_per_sec;
    double multi_thread_bonds_per_sec;
    double parallel_speedup;
    double total_wall_ms;
    double checksum;
} YubiBenchmarkReportC;

YUBI_API int32_t yubi_days_from_ymd(int32_t year, int32_t month, int32_t day);
YUBI_API void yubi_ymd_from_days(int32_t serial, int32_t* out_y, int32_t* out_m, int32_t* out_d);
YUBI_API int32_t yubi_adjust_business_day(int32_t serial, int32_t calendar, int32_t bdc);
YUBI_API double yubi_year_fraction(
    int32_t d1_serial,
    int32_t d2_serial,
    int32_t dcc,
    int32_t ref1_serial,
    int32_t ref2_serial,
    int32_t frequency,
    int32_t is_front_stub);

// mode: 0 = FromYtm, 1 = FromCleanPrice, 2 = FromCurve
YUBI_API int32_t yubi_price_bond(
    const YubiBondSpecC* spec,
    int32_t mode,
    double input_value,
    double curve_parallel_bps,
    double curve_twist_bps,
    const YubiElasticitySpecC* espec,
    YubiValuationOutC* out);

YUBI_API int32_t yubi_price_bond_custom_curve(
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
    YubiValuationOutC* out);

YUBI_API size_t yubi_generate_cashflows(
    const YubiBondSpecC* spec,
    double ytm_for_pv,
    double curve_parallel_bps,
    double curve_twist_bps,
    YubiCashFlowRowC* out_rows,
    size_t max_rows);

YUBI_API size_t yubi_sample_default_curve(
    int32_t ref_serial,
    double parallel_bps,
    double twist_bps,
    YubiCurveSampleC* out_samples,
    size_t num_samples);

YUBI_API size_t yubi_sample_price_yield(
    const YubiBondSpecC* spec,
    double center_ytm,
    double min_ytm,
    double max_ytm,
    YubiPriceYieldPointC* out_points,
    size_t num_points);

YUBI_API size_t yubi_sample_demand(
    const YubiBondSpecC* spec,
    const YubiElasticitySpecC* espec,
    double min_clean_price,
    double max_clean_price,
    YubiDemandPointC* out_points,
    size_t num_points);

YUBI_API int32_t yubi_price_batch(
    const YubiBondSpecC* specs,
    const int32_t* modes,
    const double* input_values,
    size_t count,
    double curve_parallel_bps,
    double curve_twist_bps,
    uint32_t num_threads,
    YubiValuationOutC* out_results);

YUBI_API void yubi_run_benchmark(
    size_t num_bonds,
    uint32_t num_threads,
    uint64_t seed,
    YubiBenchmarkReportC* out_report);

#ifdef __cplusplus
}
#endif

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

#include "conventions/calendar.hpp"
#include "conventions/date.hpp"
#include "conventions/day_count.hpp"
#include "market_data/yield_curve.hpp"
#include "pricing/elasticity.hpp"
#include "pricing/pricer.hpp"
#include "runner/batch_runner.hpp"
#include "schedule/schedule.hpp"

namespace {

thread_local uint64_t g_thread_alloc_count = 0;

}  // namespace

// Global operator new override to empirically prove ZERO dynamic heap allocations on hot path.
void* operator new(std::size_t size) {
    ++g_thread_alloc_count;
    void* p = std::malloc(size == 0 ? 1 : size);
    if (!p) throw std::bad_alloc();
    return p;
}

void* operator new[](std::size_t size) {
    ++g_thread_alloc_count;
    void* p = std::malloc(size == 0 ? 1 : size);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* p) noexcept {
    std::free(p);
}

void operator delete[](void* p) noexcept {
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept {
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept {
    std::free(p);
}

#define ASSERT_TRUE(cond, msg)                                                           \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg));       \
            std::exit(1);                                                                \
        }                                                                                \
    } while (0)

#define ASSERT_NEAR(actual, expected, tol, msg)                                          \
    do {                                                                                 \
        const double _a = (actual);                                                      \
        const double _e = (expected);                                                    \
        const double _err = std::abs(_a - _e);                                           \
        if (!std::isfinite(_a) || _err > (tol)) {                                        \
            std::fprintf(stderr,                                                         \
                         "[FAIL] %s:%d: %s | actual=%.15f expected=%.15f err=%.3e\n",    \
                         __FILE__, __LINE__, (msg), _a, _e, _err);                       \
            std::exit(1);                                                                \
        }                                                                                \
    } while (0)

int main() {
    using namespace yubi;

    // 1. Civil Calendar Bijection & Century Leap-Year Invariants
    ASSERT_TRUE(Date(1970, 1, 1).serial == 0, "Epoch 1970-01-01 must be serial 0");
    ASSERT_TRUE(Date::is_leap_year(2000), "2000 is leap year");
    ASSERT_TRUE(Date::is_leap_year(2024), "2024 is leap year");
    ASSERT_TRUE(!Date::is_leap_year(2100), "2100 century year is NOT leap year");

    for (int32_t s = -20000; s <= 100000; s += 13) {
        int y = 0, m = 0, d = 0;
        Date(s).to_ymd(y, m, d);
        ASSERT_TRUE(Date(y, m, d).serial == s, "Civil bijection round-trip");
    }

    // Feb 29 leap rollover + EOM preservation
    const Date leap_issue(2024, 2, 29);
    ASSERT_TRUE(leap_issue.add_months(12, true) == Date(2025, 2, 28), "2024-02-29 +1Y -> 2025-02-28");
    ASSERT_TRUE(leap_issue.add_months(48, true) == Date(2028, 2, 29), "2024-02-29 +4Y -> 2028-02-29");
    ASSERT_TRUE(leap_issue.add_months(6, true) == Date(2024, 8, 31), "Sticky EOM Feb 29 +6M -> Aug 31");
    ASSERT_TRUE(leap_issue.add_months(76 * 12, true) == Date(2100, 2, 28), "2100 non-leap rollover");

    // 2. Day-Count Verification Vectors
    const Date d1(2024, 2, 29);
    const Date d2(2024, 8, 31);
    ASSERT_NEAR(year_fraction(d1, d2, DayCountConvention::Thirty360Us), 180.0 / 360.0, 1e-14,
                "30/360 US Feb 29 EOM to Aug 31 == 0.5");
    ASSERT_NEAR(year_fraction(Date(2025, 1, 31), Date(2025, 3, 31), DayCountConvention::ThirtyE360),
                60.0 / 360.0, 1e-14, "30E/360 Jan 31 to Mar 31 == 60/360");
    ASSERT_NEAR(year_fraction(Date(2024, 7, 1), Date(2025, 7, 1), DayCountConvention::ActActIsda),
                184.0 / 366.0 + 181.0 / 365.0, 1e-14, "ACT/ACT ISDA leap-to-nonleap split");
    ASSERT_NEAR(year_fraction(Date(2026, 2, 14), Date(2026, 8, 14), DayCountConvention::ActActIcma,
                              Date(2026, 2, 14), Date(2026, 8, 14), 2),
                0.5, 1e-14, "ACT/ACT ICMA full semi-annual period == 0.5");

    // 3. Bootstrapped Curve Exact Par Repricing
    const Date ref(2026, 12, 4);
    const std::array<CurveInstrument, 6> quotes = {{
        {CurveInstrumentType::Deposit, ref.add_months(6), 0.0670, 1, DayCountConvention::Act365F, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref.add_months(12), 0.0685, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref.add_months(36), 0.0700, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref.add_months(60), 0.0710, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref.add_months(120), 0.0722, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
        {CurveInstrumentType::ParBond, ref.add_months(360), 0.0738, 2, DayCountConvention::ThirtyE360, BusinessDayConvention::ModifiedFollowing, CalendarId::IndiaRbiNse},
    }};
    for (InterpMode im : {InterpMode::LogLinearDF, InterpMode::MonotoneCubicZero}) {
        YieldCurve bootstrapped{};
        ASSERT_TRUE(YieldCurve::bootstrap(ref, quotes.data(), quotes.size(), im, bootstrapped),
                    "Curve bootstrap must succeed");
        for (size_t i = 1; i < quotes.size(); ++i) {
            BondTermSheet par_bond{};
            par_bond.face_value = 100.0;
            par_bond.coupon_rate = quotes[i].quote_rate;
            par_bond.frequency = quotes[i].frequency;
            par_bond.issue_date = ref;
            par_bond.settlement_date = ref;
            par_bond.maturity_date = quotes[i].maturity_date;
            par_bond.day_count = quotes[i].day_count;
            par_bond.bdc = quotes[i].bdc;
            par_bond.calendar = quotes[i].calendar;

            const PricingResult pr = price_from_curve(par_bond, bootstrapped, 0.0);
            ASSERT_TRUE(pr.ok, "Par bond curve valuation ok");
            ASSERT_NEAR(pr.clean_price, 100.0, 1e-11, "Bootstrapped par bond reprices to 100.000000");
        }
    }

    // 4. Zero Heap Allocation Hardware Guard Across 10,000 Hot-Path Valuations
    // Force singleton static holiday calendars to initialize prior to hot-path measurement
    (void)HolidayCalendar::get(CalendarId::WeekendOnly);
    (void)HolidayCalendar::get(CalendarId::IndiaRbiNse);
    (void)HolidayCalendar::get(CalendarId::UsSifma);
    (void)HolidayCalendar::get(CalendarId::Target2);

    const YieldCurve default_curve = YieldCurve::default_india_gsec(ref);
    BatchBondRequest hot_req{};
    hot_req.spec.face_value = 100.0;
    hot_req.spec.coupon_rate = 0.0718;
    hot_req.spec.frequency = 2;
    hot_req.spec.issue_date = Date(2023, 8, 14);
    hot_req.spec.settlement_date = ref;
    hot_req.spec.maturity_date = Date(2033, 8, 14);
    hot_req.spec.day_count = DayCountConvention::ActActIcma;
    hot_req.spec.bdc = BusinessDayConvention::ModifiedFollowing;
    hot_req.spec.calendar = CalendarId::IndiaRbiNse;
    hot_req.mode = ValuationMode::FromCleanPrice;
    hot_req.input_value = 99.625;
    hot_req.compute_elasticity = true;

    BatchBondResponse hot_resp{};

    const uint64_t allocs_before = g_thread_alloc_count;
    double accum = 0.0;
    for (int i = 0; i < 10000; ++i) {
        hot_req.input_value = 95.0 + 0.001 * static_cast<double>(i);
        evaluate_single_bond(hot_req, hot_resp, &default_curve);
        accum += hot_resp.pricing.ytm + hot_resp.elasticity.clearing_clean_price;
    }
    const uint64_t allocs_after = g_thread_alloc_count;
    ASSERT_TRUE(accum != 0.0, "Prevent dead-code optimization");
    ASSERT_TRUE(allocs_after == allocs_before,
                "ZERO heap allocations guaranteed across 10,000 full bond + elasticity valuations");

    // 5. Round-trip YTM Parity & Multi-Thread Bit-Exact Determinism
    const PricingResult p1 = price_from_clean(hot_req.spec, 102.375, &default_curve);
    ASSERT_TRUE(p1.ok, "Clean-to-YTM valuation succeeded");
    const PricingResult p2 = price_from_ytm(hot_req.spec, p1.ytm, &default_curve);
    ASSERT_NEAR(p2.clean_price, 102.375, 1e-12, "YTM round-trip parity < 1e-12");

    std::vector<BatchBondRequest> batch_reqs(512, hot_req);
    for (size_t i = 0; i < batch_reqs.size(); ++i) {
        batch_reqs[i].input_value = 82.0 + 0.07 * static_cast<double>(i);
    }
    std::vector<BatchBondResponse> out_1t(512), out_8t(512);
    evaluate_batch_parallel(batch_reqs.data(), out_1t.data(), 512, &default_curve, 1);
    evaluate_batch_parallel(batch_reqs.data(), out_8t.data(), 512, &default_curve, 8);
    for (size_t i = 0; i < 512; ++i) {
        ASSERT_TRUE(out_1t[i].pricing.ytm == out_8t[i].pricing.ytm &&
                        out_1t[i].pricing.dirty_price == out_8t[i].pricing.dirty_price,
                    "1-thread vs 8-thread bit-identical IEEE-754 determinism");
    }

    std::printf("[PASS] C++20 Core Unit, Par-Bootstrap, Determinism & Zero-Heap-Alloc Suite (0 allocs / 10,000 runs)\n");
    return 0;
}

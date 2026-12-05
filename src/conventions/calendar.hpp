#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "conventions/date.hpp"

namespace yubi {

enum class CalendarId : int32_t {
    WeekendOnly = 0,
    IndiaRbiNse = 1,
    UsSifma = 2,
    Target2 = 3,
};

enum class BusinessDayConvention : int32_t {
    Unadjusted = 0,
    Following = 1,
    ModifiedFollowing = 2,
    Preceding = 3,
    ModifiedPreceding = 4,
};

// L1-cache-resident bitset holiday calendar spanning [1970-01-01, 2200-12-31]
// (84,372 days == 1,319 uint64_t words == 10.55 KB).
class HolidayCalendar {
public:
    static constexpr int32_t kMinSerial = 0;       // 1970-01-01
    static constexpr int32_t kMaxSerial = 84371;   // 2200-12-31
    static constexpr size_t kNumWords = static_cast<size_t>((kMaxSerial - kMinSerial) / 64 + 1);

    HolidayCalendar() noexcept;
    explicit HolidayCalendar(CalendarId id) noexcept;

    bool is_business_day(Date d) const noexcept {
        if (d.serial >= kMinSerial && d.serial <= kMaxSerial) {
            const uint32_t idx = static_cast<uint32_t>(d.serial - kMinSerial);
            return ((non_business_bits_[idx >> 6] >> (idx & 63u)) & 1ull) == 0ull;
        }
        return !d.is_weekend();
    }

    void mark_holiday(Date d) noexcept {
        if (d.serial >= kMinSerial && d.serial <= kMaxSerial) {
            const uint32_t idx = static_cast<uint32_t>(d.serial - kMinSerial);
            non_business_bits_[idx >> 6] |= (1ull << (idx & 63u));
        }
    }

    Date adjust(Date d, BusinessDayConvention bdc) const noexcept;

    CalendarId id() const noexcept { return id_; }

    static const HolidayCalendar& get(CalendarId id) noexcept;

private:
    CalendarId id_{CalendarId::WeekendOnly};
    std::array<uint64_t, kNumWords> non_business_bits_{};
};

}  // namespace yubi

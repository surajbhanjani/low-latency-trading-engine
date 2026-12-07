#pragma once

// Fundamental fixed-width domain types.
//
// Prices are integer *ticks*, never floating-point currency. A tick is the
// smallest permitted price increment for an instrument; conversion between
// display prices (e.g. "101.25") and ticks belongs at the system boundary.
// See docs/decisions/0002-integer-price-ticks.md.

#include <cstdint>
#include <type_traits>

namespace hft {

using OrderId = std::uint64_t;
using InstrumentId = std::uint32_t;
using Price = std::int64_t;  // integer ticks, not floating-point dollars
using Quantity = std::uint32_t;
using Sequence = std::uint64_t;

static_assert(std::is_signed_v<Price>, "Price is signed so differences/spreads are well-defined");
static_assert(std::is_unsigned_v<Quantity>, "Quantity is a non-negative count of units");

enum class Side : std::uint8_t { Buy, Sell };

enum class OrderType : std::uint8_t { Limit };

[[nodiscard]] constexpr Side opposite(Side s) noexcept {
    return s == Side::Buy ? Side::Sell : Side::Buy;
}

[[nodiscard]] constexpr const char* to_string(Side s) noexcept {
    return s == Side::Buy ? "Buy" : "Sell";
}

}  // namespace hft

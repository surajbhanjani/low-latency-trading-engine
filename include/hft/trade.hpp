#pragma once

#include "hft/types.hpp"

namespace hft {

// A single execution between a resting (maker) and incoming (taker) order.
// The execution price is always the maker's resting price.
struct Trade {
    OrderId maker_order_id{};
    OrderId taker_order_id{};
    Price price{};
    Quantity quantity{};
    Side aggressor_side{};
    Sequence sequence{};

    friend constexpr bool operator==(const Trade&, const Trade&) = default;
};

}  // namespace hft

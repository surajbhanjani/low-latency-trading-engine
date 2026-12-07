#pragma once

// Typed internal events. Wire formats are decoded into these at the boundary;
// raw structs are never serialized directly (see guide §8).

#include <variant>

#include "hft/order.hpp"
#include "hft/trade.hpp"

namespace hft {

struct NewOrderEvent {
    Order order;
    friend constexpr bool operator==(const NewOrderEvent&, const NewOrderEvent&) = default;
};

struct CancelOrderEvent {
    OrderId id{};
    friend constexpr bool operator==(const CancelOrderEvent&, const CancelOrderEvent&) = default;
};

struct TradeEvent {
    Trade trade;
    friend constexpr bool operator==(const TradeEvent&, const TradeEvent&) = default;
};

using EngineEvent = std::variant<NewOrderEvent, CancelOrderEvent, TradeEvent>;

}  // namespace hft

#pragma once

#include <stdexcept>

#include "hft/types.hpp"

namespace hft {

struct Order {
    OrderId id{};
    InstrumentId instrument{};
    Side side{};
    Price price{};
    Quantity quantity{};
    Sequence sequence{};

    friend constexpr bool operator==(const Order&, const Order&) = default;
};

// Reasons an order can fail stateless validation. Stateful checks (duplicate
// IDs, risk limits, kill switch) live in the engine / risk manager.
enum class OrderError : std::uint8_t {
    None,
    ZeroId,
    NonPositivePrice,
    ZeroQuantity,
};

[[nodiscard]] constexpr const char* to_string(OrderError e) noexcept {
    switch (e) {
        case OrderError::None:
            return "ok";
        case OrderError::ZeroId:
            return "order id must be non-zero";
        case OrderError::NonPositivePrice:
            return "price must be positive";
        case OrderError::ZeroQuantity:
            return "quantity must be positive";
    }
    return "unknown order error";
}

// Non-throwing check, suitable for latency-sensitive paths.
[[nodiscard]] constexpr OrderError check_order(const Order& o) noexcept {
    if (o.id == 0) return OrderError::ZeroId;
    if (o.price <= 0) return OrderError::NonPositivePrice;
    if (o.quantity == 0) return OrderError::ZeroQuantity;
    return OrderError::None;
}

// Throwing wrapper for use at API boundaries (input decoding, fixtures).
inline void validate_order(const Order& o) {
    if (const OrderError e = check_order(o); e != OrderError::None) {
        throw std::invalid_argument(to_string(e));
    }
}

}  // namespace hft

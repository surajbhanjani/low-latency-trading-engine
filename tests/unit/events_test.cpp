#include <gtest/gtest.h>

#include <variant>

#include "hft/events.hpp"

namespace hft {
namespace {

TEST(Events, VariantHoldsEachAlternative) {
    EngineEvent e = NewOrderEvent{Order{.id = 1, .price = 100, .quantity = 1}};
    EXPECT_TRUE(std::holds_alternative<NewOrderEvent>(e));
    EXPECT_EQ(std::get<NewOrderEvent>(e).order.id, OrderId{1});

    e = CancelOrderEvent{.id = 1};
    EXPECT_TRUE(std::holds_alternative<CancelOrderEvent>(e));

    e = TradeEvent{Trade{.maker_order_id = 1, .taker_order_id = 2, .quantity = 3}};
    ASSERT_TRUE(std::holds_alternative<TradeEvent>(e));
    EXPECT_EQ(std::get<TradeEvent>(e).trade.quantity, Quantity{3});
}

TEST(Events, EqualityComparesPayload) {
    const EngineEvent a = CancelOrderEvent{.id = 5};
    const EngineEvent b = CancelOrderEvent{.id = 5};
    const EngineEvent c = CancelOrderEvent{.id = 6};
    EXPECT_EQ(a, b);
    EXPECT_NE(a, c);
}

}  // namespace
}  // namespace hft

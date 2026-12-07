#include <gtest/gtest.h>

#include <limits>
#include <type_traits>

#include "hft/trade.hpp"
#include "hft/types.hpp"

namespace hft {
namespace {

TEST(Types, FixedWidthAliases) {
    static_assert(sizeof(OrderId) == 8);
    static_assert(sizeof(InstrumentId) == 4);
    static_assert(sizeof(Price) == 8);
    static_assert(sizeof(Quantity) == 4);
    static_assert(sizeof(Sequence) == 8);
    static_assert(std::is_integral_v<Price>, "prices are integer ticks, never floating point");
    static_assert(std::is_signed_v<Price>);
    static_assert(std::is_unsigned_v<Quantity>);
    SUCCEED();
}

TEST(Types, SideOppositeIsAnInvolution) {
    EXPECT_EQ(opposite(Side::Buy), Side::Sell);
    EXPECT_EQ(opposite(Side::Sell), Side::Buy);
    EXPECT_EQ(opposite(opposite(Side::Buy)), Side::Buy);
    static_assert(opposite(Side::Buy) == Side::Sell, "usable in constant expressions");
}

TEST(Types, SideToString) {
    EXPECT_STREQ(to_string(Side::Buy), "Buy");
    EXPECT_STREQ(to_string(Side::Sell), "Sell");
}

TEST(Types, PriceTicksRepresentLargeValuesExactly) {
    // A price of 101.25 with a 0.01 tick size is exactly 10125 ticks; integer
    // arithmetic never accumulates rounding error the way binary doubles do.
    const Price tick_price = 10'125;
    Price sum = 0;
    for (int i = 0; i < 1'000'000; ++i) sum += tick_price;
    EXPECT_EQ(sum, Price{10'125'000'000});
    EXPECT_GT(std::numeric_limits<Price>::max(), Price{1} << 62);
}

TEST(Types, TradeIsValueComparable) {
    const Trade a{.maker_order_id = 1,
                  .taker_order_id = 2,
                  .price = 100,
                  .quantity = 5,
                  .aggressor_side = Side::Buy,
                  .sequence = 1};
    Trade b = a;
    EXPECT_EQ(a, b);
    b.quantity = 6;
    EXPECT_NE(a, b);
}

}  // namespace
}  // namespace hft

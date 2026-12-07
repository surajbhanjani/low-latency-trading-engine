#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>
#include <string>

#include "hft/order.hpp"

namespace hft {
namespace {

constexpr Order valid_order() {
    return Order{.id = 42,
                 .instrument = 7,
                 .side = Side::Buy,
                 .price = 10'000,
                 .quantity = 10,
                 .sequence = 1};
}

TEST(OrderValidation, ValidOrderPasses) {
    EXPECT_EQ(check_order(valid_order()), OrderError::None);
    EXPECT_NO_THROW(validate_order(valid_order()));
    static_assert(check_order(valid_order()) == OrderError::None, "constexpr-evaluable");
}

TEST(OrderValidation, ValidSellOrderPasses) {
    Order o = valid_order();
    o.side = Side::Sell;
    EXPECT_EQ(check_order(o), OrderError::None);
}

TEST(OrderValidation, ZeroIdRejected) {
    Order o = valid_order();
    o.id = 0;
    EXPECT_EQ(check_order(o), OrderError::ZeroId);
    EXPECT_THROW(validate_order(o), std::invalid_argument);
}

TEST(OrderValidation, ZeroPriceRejected) {
    Order o = valid_order();
    o.price = 0;
    EXPECT_EQ(check_order(o), OrderError::NonPositivePrice);
    EXPECT_THROW(validate_order(o), std::invalid_argument);
}

TEST(OrderValidation, NegativePriceRejected) {
    Order o = valid_order();
    o.price = -1;
    EXPECT_EQ(check_order(o), OrderError::NonPositivePrice);
    o.price = std::numeric_limits<Price>::min();
    EXPECT_EQ(check_order(o), OrderError::NonPositivePrice);
}

TEST(OrderValidation, ZeroQuantityRejected) {
    Order o = valid_order();
    o.quantity = 0;
    EXPECT_EQ(check_order(o), OrderError::ZeroQuantity);
    EXPECT_THROW(validate_order(o), std::invalid_argument);
}

TEST(OrderValidation, BoundaryValuesAccepted) {
    Order o = valid_order();
    o.id = 1;
    o.price = 1;
    o.quantity = 1;
    EXPECT_EQ(check_order(o), OrderError::None);
    o.id = std::numeric_limits<OrderId>::max();
    o.price = std::numeric_limits<Price>::max();
    o.quantity = std::numeric_limits<Quantity>::max();
    EXPECT_EQ(check_order(o), OrderError::None);
}

TEST(OrderValidation, FirstFailingFieldIsReported) {
    const Order o{};  // everything zero
    EXPECT_EQ(check_order(o), OrderError::ZeroId);
}

TEST(OrderValidation, ExceptionMessageMatchesErrorText) {
    Order o = valid_order();
    o.quantity = 0;
    try {
        validate_order(o);
        FAIL() << "expected std::invalid_argument";
    } catch (const std::invalid_argument& e) {
        EXPECT_EQ(std::string{e.what()}, to_string(OrderError::ZeroQuantity));
    }
}

TEST(OrderValidation, ErrorStringsAreDistinct) {
    EXPECT_STREQ(to_string(OrderError::None), "ok");
    EXPECT_STREQ(to_string(OrderError::ZeroId), "order id must be non-zero");
    EXPECT_STREQ(to_string(OrderError::NonPositivePrice), "price must be positive");
    EXPECT_STREQ(to_string(OrderError::ZeroQuantity), "quantity must be positive");
}

TEST(OrderValidation, OrderIsValueComparable) {
    Order a = valid_order();
    Order b = valid_order();
    EXPECT_EQ(a, b);
    b.sequence = 2;
    EXPECT_NE(a, b);
}

}  // namespace
}  // namespace hft

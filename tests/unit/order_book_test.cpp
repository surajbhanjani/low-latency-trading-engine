#include <gtest/gtest.h>

#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "hft/order_book.hpp"

namespace hft {
namespace {

Order make_order(OrderId id, Side side, Price price, Quantity quantity, Sequence sequence = 1,
                 InstrumentId instrument = 1) {
    return Order{.id = id,
                 .instrument = instrument,
                 .side = side,
                 .price = price,
                 .quantity = quantity,
                 .sequence = sequence};
}

void expect_ok(const OrderBook& book) {
    EXPECT_EQ(book.invariants(), BookInvariant::Ok) << to_string(book.invariants());
}

struct BookSnapshot {
    std::optional<Price> best_bid{};
    std::optional<Price> best_ask{};
    std::size_t orders{};
    std::size_t bid_levels{};
    std::size_t ask_levels{};
    std::vector<OrderId> bids{};
    std::vector<OrderId> asks{};

    friend bool operator==(const BookSnapshot&, const BookSnapshot&) = default;
};

BookSnapshot snap(const OrderBook& book, Price bid_price, Price ask_price) {
    return BookSnapshot{.best_bid = book.best_bid(),
                        .best_ask = book.best_ask(),
                        .orders = book.order_count(),
                        .bid_levels = book.bid_level_count(),
                        .ask_levels = book.ask_level_count(),
                        .bids = book.ids_at(Side::Buy, bid_price),
                        .asks = book.ids_at(Side::Sell, ask_price)};
}

TEST(OrderBook, EmptyBookHasNoBestBidOrAsk) {
    OrderBook book{1};
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_EQ(book.order_count(), std::size_t{0});
    EXPECT_EQ(book.bid_level_count(), std::size_t{0});
    EXPECT_EQ(book.ask_level_count(), std::size_t{0});
    EXPECT_FALSE(book.contains(1));
    EXPECT_FALSE(book.find(1).has_value());
    EXPECT_FALSE(book.cancel(1));
    expect_ok(book);
}

TEST(OrderBook, BestBidIsHighestAndBestAskIsLowest) {
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(1, Side::Buy, 10, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(2, Side::Buy, 30, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(3, Side::Buy, 20, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(4, Side::Sell, 90, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(5, Side::Sell, 40, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(6, Side::Sell, 70, 1)), AddResult::Added);

    EXPECT_EQ(book.best_bid(), std::optional<Price>{30});
    EXPECT_EQ(book.best_ask(), std::optional<Price>{40});
    EXPECT_EQ(book.bid_level_count(), std::size_t{3});
    EXPECT_EQ(book.ask_level_count(), std::size_t{3});
    EXPECT_EQ(book.order_count(), std::size_t{6});
    expect_ok(book);

    EXPECT_TRUE(book.cancel(2));
    EXPECT_EQ(book.best_bid(), std::optional<Price>{20});
    EXPECT_EQ(book.best_ask(), std::optional<Price>{40});
    EXPECT_EQ(book.bid_level_count(), std::size_t{2});
    expect_ok(book);
}

TEST(OrderBook, NonCrossingOrdersRestInFifoOrder) {
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(1, Side::Buy, 100, 4, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(2, Side::Buy, 100, 5, 2)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(3, Side::Sell, 101, 6, 3)), AddResult::Added);

    const std::vector<OrderId> bids{1, 2};
    const std::vector<OrderId> asks{3};
    EXPECT_EQ(book.ids_at(Side::Buy, 100), bids);
    EXPECT_EQ(book.ids_at(Side::Sell, 101), asks);
    EXPECT_TRUE(book.ids_at(Side::Buy, 101).empty());

    const auto resting = book.find(1);
    ASSERT_TRUE(resting.has_value());
    EXPECT_EQ(resting->side, Side::Buy);
    EXPECT_EQ(resting->price, Price{100});
    EXPECT_EQ(resting->remaining, Quantity{4});
    EXPECT_EQ(resting->sequence, Sequence{1});
    EXPECT_EQ(resting->instrument, InstrumentId{1});
    expect_ok(book);
}

TEST(OrderBook, CancelRemovesOnlyTheRequestedOrder) {
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(1, Side::Sell, 50, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(2, Side::Sell, 50, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(3, Side::Sell, 50, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(4, Side::Buy, 40, 2)), AddResult::Added);

    const BookSnapshot before = snap(book, 40, 50);
    EXPECT_FALSE(book.cancel(99));
    EXPECT_FALSE(book.cancel(0));
    EXPECT_EQ(snap(book, 40, 50), before);

    EXPECT_TRUE(book.cancel(2));
    const std::vector<OrderId> remaining{1, 3};
    EXPECT_EQ(book.ids_at(Side::Sell, 50), remaining);
    EXPECT_FALSE(book.contains(2));
    EXPECT_TRUE(book.contains(4));
    EXPECT_EQ(book.order_count(), std::size_t{3});
    expect_ok(book);

    EXPECT_FALSE(book.cancel(2));
    EXPECT_EQ(book.ids_at(Side::Sell, 50), remaining);
    expect_ok(book);
}

TEST(OrderBook, CancellingTheLastOrderAtAPriceRemovesTheLevel) {
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(1, Side::Buy, 10, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(2, Side::Buy, 8, 1)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(3, Side::Sell, 12, 1)), AddResult::Added);

    EXPECT_TRUE(book.cancel(1));
    EXPECT_EQ(book.best_bid(), std::optional<Price>{8});
    EXPECT_EQ(book.bid_level_count(), std::size_t{1});
    EXPECT_TRUE(book.ids_at(Side::Buy, 10).empty());

    EXPECT_TRUE(book.cancel(3));
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_EQ(book.ask_level_count(), std::size_t{0});
    EXPECT_EQ(book.best_bid(), std::optional<Price>{8});
    expect_ok(book);
}

TEST(OrderBook, InvalidOrdersAreRejectedWithoutMutation) {
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(1, Side::Buy, 10, 3)), AddResult::Added);
    const BookSnapshot before = snap(book, 10, 10);

    Order zero_id = make_order(2, Side::Buy, 9, 1);
    zero_id.id = 0;
    EXPECT_EQ(book.add_resting(zero_id), AddResult::Invalid);

    Order zero_price = make_order(2, Side::Buy, 9, 1);
    zero_price.price = 0;
    EXPECT_EQ(book.add_resting(zero_price), AddResult::Invalid);

    Order negative = make_order(2, Side::Sell, 11, 1);
    negative.price = -5;
    EXPECT_EQ(book.add_resting(negative), AddResult::Invalid);

    Order zero_qty = make_order(2, Side::Sell, 11, 1);
    zero_qty.quantity = 0;
    EXPECT_EQ(book.add_resting(zero_qty), AddResult::Invalid);

    EXPECT_EQ(snap(book, 10, 10), before);
    expect_ok(book);
}

TEST(OrderBook, DuplicateLiveIdIsRejected) {
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(5, Side::Buy, 10, 4)), AddResult::Added);
    EXPECT_EQ(book.add_resting(make_order(5, Side::Buy, 9, 1)), AddResult::DuplicateId);
    EXPECT_EQ(book.add_resting(make_order(5, Side::Sell, 20, 1)), AddResult::DuplicateId);
    EXPECT_EQ(book.order_count(), std::size_t{1});
    const auto resting = book.find(5);
    ASSERT_TRUE(resting.has_value());
    EXPECT_EQ(resting->remaining, Quantity{4});
    EXPECT_EQ(resting->price, Price{10});
    expect_ok(book);
}

TEST(OrderBook, CancelFreesTheLiveId) {
    // The book tracks live orders only. The engine, not the book, forbids
    // reusing an id after it has been accepted.
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(5, Side::Buy, 10, 4)), AddResult::Added);
    EXPECT_TRUE(book.cancel(5));
    EXPECT_EQ(book.add_resting(make_order(5, Side::Sell, 12, 1)), AddResult::Added);
    EXPECT_EQ(book.best_ask(), std::optional<Price>{12});
    EXPECT_FALSE(book.best_bid().has_value());
    expect_ok(book);
}

TEST(OrderBook, CrossingRestIsRejected) {
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(1, Side::Buy, 100, 2)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(2, Side::Sell, 110, 2)), AddResult::Added);
    const BookSnapshot before = snap(book, 100, 110);

    EXPECT_EQ(book.add_resting(make_order(3, Side::Buy, 110, 1)), AddResult::WouldCross);
    EXPECT_EQ(book.add_resting(make_order(4, Side::Buy, 111, 1)), AddResult::WouldCross);
    EXPECT_EQ(book.add_resting(make_order(5, Side::Sell, 100, 1)), AddResult::WouldCross);
    EXPECT_EQ(book.add_resting(make_order(6, Side::Sell, 99, 1)), AddResult::WouldCross);
    EXPECT_EQ(snap(book, 100, 110), before);

    EXPECT_EQ(book.add_resting(make_order(7, Side::Buy, 109, 1)), AddResult::Added);
    EXPECT_EQ(book.add_resting(make_order(8, Side::Sell, 111, 1)), AddResult::Added);
    EXPECT_EQ(book.best_bid(), std::optional<Price>{109});
    EXPECT_EQ(book.best_ask(), std::optional<Price>{110});
    expect_ok(book);
}

TEST(OrderBook, WrongInstrumentIsRejected) {
    OrderBook book{7};
    EXPECT_EQ(book.instrument(), InstrumentId{7});
    EXPECT_EQ(book.add_resting(make_order(1, Side::Buy, 10, 1, 1, 8)), AddResult::WrongInstrument);
    EXPECT_EQ(book.order_count(), std::size_t{0});
    EXPECT_EQ(book.add_resting(make_order(1, Side::Buy, 10, 1, 1, 7)), AddResult::Added);
    EXPECT_EQ(book.add_resting(make_order(2, Side::Sell, 11, 1, 1, 7)), AddResult::Added);
    expect_ok(book);
}

TEST(OrderBook, BoundaryPricesRestWhenTheyDoNotCross) {
    OrderBook book{1};
    constexpr Price k_max = std::numeric_limits<Price>::max();
    EXPECT_EQ(book.add_resting(make_order(1, Side::Buy, 1, 1)), AddResult::Added);
    EXPECT_EQ(book.add_resting(make_order(2, Side::Sell, k_max, 1)), AddResult::Added);
    EXPECT_EQ(book.best_bid(), std::optional<Price>{1});
    EXPECT_EQ(book.best_ask(), std::optional<Price>{k_max});
    expect_ok(book);
}

TEST(OrderBook, MoveKeepsTheCancellationIndex) {
    OrderBook book{1};
    ASSERT_EQ(book.add_resting(make_order(7, Side::Buy, 15, 4, 3)), AddResult::Added);
    ASSERT_EQ(book.add_resting(make_order(8, Side::Sell, 16, 1, 4)), AddResult::Added);

    OrderBook moved{std::move(book)};
    expect_ok(moved);
    const auto found = moved.find(7);
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->remaining, Quantity{4});
    EXPECT_EQ(found->price, Price{15});
    EXPECT_TRUE(moved.cancel(7));
    EXPECT_FALSE(moved.contains(7));
    EXPECT_TRUE(moved.contains(8));
    EXPECT_EQ(moved.order_count(), std::size_t{1});
    EXPECT_EQ(moved.best_ask(), std::optional<Price>{16});
    EXPECT_FALSE(moved.best_bid().has_value());
    expect_ok(moved);
}

TEST(OrderBook, InvariantsHoldAcrossRestAndCancel) {
    OrderBook book{1};
    expect_ok(book);
    const Order orders[] = {
        make_order(1, Side::Buy, 5, 2, 1),  make_order(2, Side::Buy, 5, 3, 2),
        make_order(3, Side::Buy, 4, 1, 3),  make_order(4, Side::Sell, 9, 8, 4),
        make_order(5, Side::Sell, 8, 1, 5), make_order(6, Side::Sell, 8, 1, 6),
    };
    for (const Order& order : orders) {
        EXPECT_EQ(book.add_resting(order), AddResult::Added) << order.id;
        expect_ok(book);
    }
    EXPECT_EQ(book.best_bid(), std::optional<Price>{5});
    EXPECT_EQ(book.best_ask(), std::optional<Price>{8});
    const std::vector<OrderId> at_eight{5, 6};
    EXPECT_EQ(book.ids_at(Side::Sell, 8), at_eight);

    for (const OrderId id : {OrderId{2}, OrderId{5}, OrderId{1}, OrderId{6}, OrderId{4}, OrderId{3}}) {
        EXPECT_TRUE(book.cancel(id)) << id;
        expect_ok(book);
    }
    EXPECT_EQ(book.order_count(), std::size_t{0});
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    expect_ok(book);
}

}  // namespace
}  // namespace hft

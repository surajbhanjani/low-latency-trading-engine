#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "hft/matching_engine.hpp"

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

struct Top {
    std::optional<Price> bid{};
    std::optional<Price> ask{};
    std::size_t orders{};
    Sequence next_trade{1};

    friend bool operator==(const Top&, const Top&) = default;
};

Top top_of(const MatchingEngine& engine) {
    return Top{.bid = engine.book().best_bid(),
               .ask = engine.book().best_ask(),
               .orders = engine.book().order_count(),
               .next_trade = engine.next_trade_sequence()};
}

void expect_accepted(const ExecutionReport& report, const Order& order) {
    EXPECT_EQ(report.status, SubmitStatus::Accepted) << to_string(report.status);
    EXPECT_EQ(report.validation, OrderError::None);
    EXPECT_EQ(report.order_id, order.id);
    EXPECT_EQ(report.accepted_quantity, order.quantity);
    const auto accounted =
        static_cast<std::uint64_t>(report.filled_quantity) + report.leaves_quantity;
    EXPECT_EQ(accounted, static_cast<std::uint64_t>(order.quantity));
    EXPECT_EQ(report.resting, report.leaves_quantity > 0);

    std::uint64_t traded = 0;
    Sequence previous = 0;
    for (const Trade& trade : report.trades) {
        EXPECT_EQ(trade.taker_order_id, order.id);
        EXPECT_EQ(trade.aggressor_side, order.side);
        EXPECT_GT(trade.quantity, Quantity{0});
        EXPECT_GT(trade.sequence, previous);
        previous = trade.sequence;
        if (order.side == Side::Buy) {
            EXPECT_LE(trade.price, order.price);
        } else {
            EXPECT_GE(trade.price, order.price);
        }
        traded += trade.quantity;
    }
    EXPECT_EQ(traded, static_cast<std::uint64_t>(report.filled_quantity));
}

void expect_rejected(const ExecutionReport& report, SubmitStatus status, OrderId id,
                     OrderError validation = OrderError::None) {
    EXPECT_EQ(report.status, status) << to_string(report.status);
    EXPECT_EQ(report.validation, validation);
    EXPECT_EQ(report.order_id, id);
    EXPECT_EQ(report.accepted_quantity, Quantity{0});
    EXPECT_EQ(report.filled_quantity, Quantity{0});
    EXPECT_EQ(report.leaves_quantity, Quantity{0});
    EXPECT_FALSE(report.resting);
    EXPECT_TRUE(report.trades.empty());
}

void expect_trade(const Trade& trade, OrderId maker, OrderId taker, Price price, Quantity quantity,
                  Side aggressor, Sequence sequence) {
    EXPECT_EQ(trade.maker_order_id, maker);
    EXPECT_EQ(trade.taker_order_id, taker);
    EXPECT_EQ(trade.price, price);
    EXPECT_EQ(trade.quantity, quantity);
    EXPECT_EQ(trade.aggressor_side, aggressor);
    EXPECT_EQ(trade.sequence, sequence);
}

ExecutionReport submit(MatchingEngine& engine, const Order& order) {
    ExecutionReport report = engine.submit(order);
    expect_ok(engine.book());
    return report;
}

TEST(MatchingEngine, EmptyBookOrderRests) {
    MatchingEngine engine{1};
    const Order order = make_order(1, Side::Buy, 100, 10, 4);
    const ExecutionReport report = submit(engine, order);
    expect_accepted(report, order);
    EXPECT_TRUE(report.trades.empty());
    EXPECT_TRUE(report.resting);
    EXPECT_EQ(report.leaves_quantity, Quantity{10});
    EXPECT_EQ(engine.book().best_bid(), std::optional<Price>{100});
    EXPECT_FALSE(engine.book().best_ask().has_value());
    EXPECT_EQ(engine.next_trade_sequence(), Sequence{1});
}

TEST(MatchingEngine, NonCrossingOrdersRestOnBothSides) {
    MatchingEngine engine{1};
    const Order bid = make_order(1, Side::Buy, 100, 4);
    const Order ask = make_order(2, Side::Sell, 101, 5);
    expect_accepted(submit(engine, bid), bid);
    expect_accepted(submit(engine, ask), ask);
    EXPECT_EQ(engine.book().best_bid(), std::optional<Price>{100});
    EXPECT_EQ(engine.book().best_ask(), std::optional<Price>{101});
    EXPECT_EQ(engine.book().order_count(), std::size_t{2});
    EXPECT_EQ(engine.next_trade_sequence(), Sequence{1});
}

TEST(MatchingEngine, BuyAboveAskExecutesAtTheAsk) {
    MatchingEngine engine{1};
    const Order ask = make_order(1, Side::Sell, 100, 10);
    expect_accepted(submit(engine, ask), ask);
    const Order buy = make_order(2, Side::Buy, 140, 10);
    const ExecutionReport report = submit(engine, buy);
    expect_accepted(report, buy);
    ASSERT_EQ(report.trades.size(), std::size_t{1});
    expect_trade(report.trades[0], 1, 2, 100, 10, Side::Buy, 1);
    EXPECT_FALSE(report.resting);
    EXPECT_EQ(report.leaves_quantity, Quantity{0});
    EXPECT_FALSE(engine.book().find(1).has_value());
    EXPECT_FALSE(engine.book().find(2).has_value());
    EXPECT_FALSE(engine.book().best_bid().has_value());
    EXPECT_FALSE(engine.book().best_ask().has_value());
}

TEST(MatchingEngine, BuyAtTheAskExecutes) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 100, 5));
    const Order buy = make_order(2, Side::Buy, 100, 5);
    const ExecutionReport report = submit(engine, buy);
    expect_accepted(report, buy);
    ASSERT_EQ(report.trades.size(), std::size_t{1});
    expect_trade(report.trades[0], 1, 2, 100, 5, Side::Buy, 1);
    EXPECT_FALSE(report.resting);
}

TEST(MatchingEngine, SellBelowBidExecutesAtTheBid) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Buy, 100, 10));
    const Order sell = make_order(2, Side::Sell, 80, 10);
    const ExecutionReport report = submit(engine, sell);
    expect_accepted(report, sell);
    ASSERT_EQ(report.trades.size(), std::size_t{1});
    expect_trade(report.trades[0], 1, 2, 100, 10, Side::Sell, 1);
    EXPECT_FALSE(report.resting);
    EXPECT_EQ(engine.book().order_count(), std::size_t{0});
}

TEST(MatchingEngine, SellAtTheBidExecutes) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Buy, 100, 4));
    const Order sell = make_order(2, Side::Sell, 100, 4);
    const ExecutionReport report = submit(engine, sell);
    expect_accepted(report, sell);
    ASSERT_EQ(report.trades.size(), std::size_t{1});
    expect_trade(report.trades[0], 1, 2, 100, 4, Side::Sell, 1);
}

TEST(MatchingEngine, OneTickAwayDoesNotCross) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 100, 2));
    const Order bid = make_order(2, Side::Buy, 99, 2);
    const ExecutionReport buy = submit(engine, bid);
    expect_accepted(buy, bid);
    EXPECT_TRUE(buy.trades.empty());
    EXPECT_EQ(engine.book().best_bid(), std::optional<Price>{99});
    EXPECT_EQ(engine.book().best_ask(), std::optional<Price>{100});

    MatchingEngine other{1};
    submit(other, make_order(1, Side::Buy, 100, 2));
    const Order ask = make_order(2, Side::Sell, 101, 2);
    const ExecutionReport sell = submit(other, ask);
    expect_accepted(sell, ask);
    EXPECT_TRUE(sell.trades.empty());
    EXPECT_EQ(other.book().best_bid(), std::optional<Price>{100});
    EXPECT_EQ(other.book().best_ask(), std::optional<Price>{101});
}

TEST(MatchingEngine, BetterPriceMatchesBeforeAnOlderWorseOrder) {
    MatchingEngine bids{1};
    submit(bids, make_order(1, Side::Buy, 100, 10, 1));
    submit(bids, make_order(2, Side::Buy, 101, 10, 2));
    const Order sell = make_order(3, Side::Sell, 100, 10, 3);
    const ExecutionReport hit_bid = submit(bids, sell);
    expect_accepted(hit_bid, sell);
    ASSERT_EQ(hit_bid.trades.size(), std::size_t{1});
    expect_trade(hit_bid.trades[0], 2, 3, 101, 10, Side::Sell, 1);
    const auto older = bids.book().find(1);
    ASSERT_TRUE(older.has_value());
    EXPECT_EQ(older->remaining, Quantity{10});
    EXPECT_EQ(older->price, Price{100});

    MatchingEngine asks{1};
    submit(asks, make_order(1, Side::Sell, 100, 10, 1));
    submit(asks, make_order(2, Side::Sell, 99, 10, 2));
    const Order buy = make_order(3, Side::Buy, 100, 10, 3);
    const ExecutionReport hit_ask = submit(asks, buy);
    expect_accepted(hit_ask, buy);
    ASSERT_EQ(hit_ask.trades.size(), std::size_t{1});
    expect_trade(hit_ask.trades[0], 2, 3, 99, 10, Side::Buy, 1);
    const auto worse = asks.book().find(1);
    ASSERT_TRUE(worse.has_value());
    EXPECT_EQ(worse->remaining, Quantity{10});
}

TEST(MatchingEngine, SamePriceExecutesFifo) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 50, 1, 1));
    submit(engine, make_order(2, Side::Sell, 50, 1, 2));
    submit(engine, make_order(3, Side::Sell, 50, 1, 3));
    const Order buy = make_order(4, Side::Buy, 50, 2, 4);
    const ExecutionReport report = submit(engine, buy);
    expect_accepted(report, buy);
    ASSERT_EQ(report.trades.size(), std::size_t{2});
    expect_trade(report.trades[0], 1, 4, 50, 1, Side::Buy, 1);
    expect_trade(report.trades[1], 2, 4, 50, 1, Side::Buy, 2);
    const std::vector<OrderId> left{3};
    EXPECT_EQ(engine.book().ids_at(Side::Sell, 50), left);
    EXPECT_FALSE(report.resting);
}

TEST(MatchingEngine, PartialFillKeepsTheMakerAtTheFront) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 100, 10));
    submit(engine, make_order(2, Side::Sell, 100, 10));
    submit(engine, make_order(3, Side::Sell, 110, 10));

    const Order buy = make_order(4, Side::Buy, 100, 4);
    const ExecutionReport report = submit(engine, buy);
    expect_accepted(report, buy);
    ASSERT_EQ(report.trades.size(), std::size_t{1});
    expect_trade(report.trades[0], 1, 4, 100, 4, Side::Buy, 1);
    EXPECT_FALSE(report.resting);

    const std::vector<OrderId> queue{1, 2};
    EXPECT_EQ(engine.book().ids_at(Side::Sell, 100), queue);
    const auto maker = engine.book().find(1);
    ASSERT_TRUE(maker.has_value());
    EXPECT_EQ(maker->remaining, Quantity{6});
    const auto second = engine.book().find(2);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->remaining, Quantity{10});
    const auto next_level = engine.book().find(3);
    ASSERT_TRUE(next_level.has_value());
    EXPECT_EQ(next_level->remaining, Quantity{10});
    EXPECT_EQ(engine.book().best_ask(), std::optional<Price>{100});

    const Order finish = make_order(5, Side::Buy, 100, 6);
    const ExecutionReport second_take = submit(engine, finish);
    expect_accepted(second_take, finish);
    ASSERT_EQ(second_take.trades.size(), std::size_t{1});
    expect_trade(second_take.trades[0], 1, 5, 100, 6, Side::Buy, 2);
    const std::vector<OrderId> after{2};
    EXPECT_EQ(engine.book().ids_at(Side::Sell, 100), after);
    EXPECT_FALSE(engine.book().contains(1));
}

TEST(MatchingEngine, PartialTakerRestsTheRemainder) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 100, 5));
    const Order buy = make_order(2, Side::Buy, 100, 8);
    const ExecutionReport report = submit(engine, buy);
    expect_accepted(report, buy);
    ASSERT_EQ(report.trades.size(), std::size_t{1});
    expect_trade(report.trades[0], 1, 2, 100, 5, Side::Buy, 1);
    EXPECT_TRUE(report.resting);
    EXPECT_EQ(report.filled_quantity, Quantity{5});
    EXPECT_EQ(report.leaves_quantity, Quantity{3});
    EXPECT_FALSE(engine.book().contains(1));
    const auto remainder = engine.book().find(2);
    ASSERT_TRUE(remainder.has_value());
    EXPECT_EQ(remainder->remaining, Quantity{3});
    EXPECT_EQ(remainder->price, Price{100});
    EXPECT_EQ(remainder->side, Side::Buy);
    EXPECT_EQ(engine.book().best_bid(), std::optional<Price>{100});
    EXPECT_FALSE(engine.book().best_ask().has_value());
}

TEST(MatchingEngine, SweepStopsWhenTheNextLevelDoesNotCross) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 100, 2));
    submit(engine, make_order(2, Side::Sell, 101, 3));
    submit(engine, make_order(3, Side::Sell, 105, 4));

    const Order buy = make_order(4, Side::Buy, 101, 6);
    const ExecutionReport report = submit(engine, buy);
    expect_accepted(report, buy);
    ASSERT_EQ(report.trades.size(), std::size_t{2});
    expect_trade(report.trades[0], 1, 4, 100, 2, Side::Buy, 1);
    expect_trade(report.trades[1], 2, 4, 101, 3, Side::Buy, 2);
    EXPECT_EQ(report.filled_quantity, Quantity{5});
    EXPECT_EQ(report.leaves_quantity, Quantity{1});
    EXPECT_TRUE(report.resting);
    EXPECT_EQ(engine.book().best_bid(), std::optional<Price>{101});
    EXPECT_EQ(engine.book().best_ask(), std::optional<Price>{105});
    const auto untouched = engine.book().find(3);
    ASSERT_TRUE(untouched.has_value());
    EXPECT_EQ(untouched->remaining, Quantity{4});
    expect_ok(engine.book());
}

TEST(MatchingEngine, SellSweepsBidsFromHighToLowAndRests) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Buy, 100, 2));
    submit(engine, make_order(2, Side::Buy, 99, 2));
    submit(engine, make_order(3, Side::Buy, 90, 2));

    const Order sell = make_order(4, Side::Sell, 99, 5);
    const ExecutionReport report = submit(engine, sell);
    expect_accepted(report, sell);
    ASSERT_EQ(report.trades.size(), std::size_t{2});
    expect_trade(report.trades[0], 1, 4, 100, 2, Side::Sell, 1);
    expect_trade(report.trades[1], 2, 4, 99, 2, Side::Sell, 2);
    EXPECT_EQ(report.leaves_quantity, Quantity{1});
    EXPECT_EQ(engine.book().best_ask(), std::optional<Price>{99});
    EXPECT_EQ(engine.book().best_bid(), std::optional<Price>{90});
    const auto deep = engine.book().find(3);
    ASSERT_TRUE(deep.has_value());
    EXPECT_EQ(deep->remaining, Quantity{2});
}

TEST(MatchingEngine, ExactFillAcrossLevelsDoesNotRest) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 100, 2));
    submit(engine, make_order(2, Side::Sell, 101, 3));
    const Order buy = make_order(3, Side::Buy, 101, 5);
    const ExecutionReport report = submit(engine, buy);
    expect_accepted(report, buy);
    EXPECT_EQ(report.filled_quantity, Quantity{5});
    EXPECT_FALSE(report.resting);
    EXPECT_EQ(report.leaves_quantity, Quantity{0});
    EXPECT_EQ(engine.book().order_count(), std::size_t{0});
    EXPECT_FALSE(engine.cancel(3));
    EXPECT_FALSE(engine.cancel(1));
}

TEST(MatchingEngine, CancelPreservesTimePriority) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 10, 1));
    submit(engine, make_order(2, Side::Sell, 10, 1));
    submit(engine, make_order(3, Side::Sell, 10, 1));
    EXPECT_TRUE(engine.cancel(2));
    expect_ok(engine.book());
    const std::vector<OrderId> queue{1, 3};
    EXPECT_EQ(engine.book().ids_at(Side::Sell, 10), queue);

    const Order buy = make_order(4, Side::Buy, 10, 2);
    const ExecutionReport report = submit(engine, buy);
    expect_accepted(report, buy);
    ASSERT_EQ(report.trades.size(), std::size_t{2});
    expect_trade(report.trades[0], 1, 4, 10, 1, Side::Buy, 1);
    expect_trade(report.trades[1], 3, 4, 10, 1, Side::Buy, 2);
    EXPECT_EQ(engine.book().order_count(), std::size_t{0});
}

TEST(MatchingEngine, InvalidSubmitDoesNotMutateTheBookOrConsumeTheId) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Buy, 100, 4));
    const Top before = top_of(engine);

    Order zero_id = make_order(2, Side::Buy, 90, 1);
    zero_id.id = 0;
    expect_rejected(submit(engine, zero_id), SubmitStatus::RejectedInvalid, 0, OrderError::ZeroId);

    Order bad_price = make_order(8, Side::Sell, 110, 1);
    bad_price.price = 0;
    expect_rejected(submit(engine, bad_price), SubmitStatus::RejectedInvalid, 8,
                    OrderError::NonPositivePrice);
    bad_price.price = -1;
    expect_rejected(submit(engine, bad_price), SubmitStatus::RejectedInvalid, 8,
                    OrderError::NonPositivePrice);

    Order bad_qty = make_order(8, Side::Sell, 110, 1);
    bad_qty.quantity = 0;
    expect_rejected(submit(engine, bad_qty), SubmitStatus::RejectedInvalid, 8, OrderError::ZeroQuantity);

    EXPECT_EQ(top_of(engine), before);
    const Order retry = make_order(8, Side::Sell, 110, 1);
    expect_accepted(submit(engine, retry), retry);
    EXPECT_EQ(engine.book().best_ask(), std::optional<Price>{110});
}

TEST(MatchingEngine, DuplicateAcceptedIdDoesNotMutateTheBook) {
    MatchingEngine engine{1};
    const Order original = make_order(1, Side::Buy, 100, 4);
    submit(engine, original);
    const Top before = top_of(engine);
    const Order again = make_order(1, Side::Sell, 90, 1, 2);
    expect_rejected(submit(engine, again), SubmitStatus::RejectedDuplicate, 1);
    EXPECT_EQ(top_of(engine), before);
    const auto resting = engine.book().find(1);
    ASSERT_TRUE(resting.has_value());
    EXPECT_EQ(resting->remaining, Quantity{4});
    EXPECT_EQ(resting->side, Side::Buy);
}

TEST(MatchingEngine, FilledAndCancelledIdsCannotBeReused) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 100, 1));
    const Order buy = make_order(2, Side::Buy, 100, 1);
    const ExecutionReport filled = submit(engine, buy);
    expect_accepted(filled, buy);
    EXPECT_FALSE(engine.book().contains(2));
    const Order reuse = make_order(2, Side::Buy, 50, 1);
    expect_rejected(submit(engine, reuse), SubmitStatus::RejectedDuplicate, 2);
    EXPECT_EQ(engine.book().order_count(), std::size_t{0});

    submit(engine, make_order(3, Side::Buy, 40, 2));
    EXPECT_TRUE(engine.cancel(3));
    EXPECT_FALSE(engine.book().contains(3));
    const Order cancelled = make_order(3, Side::Buy, 40, 2);
    expect_rejected(submit(engine, cancelled), SubmitStatus::RejectedDuplicate, 3);
    EXPECT_EQ(engine.book().order_count(), std::size_t{0});
    expect_ok(engine.book());
}

TEST(MatchingEngine, WrongInstrumentDoesNotTradeOrConsumeTheId) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Buy, 100, 5));
    const Top before = top_of(engine);
    const Order other = make_order(2, Side::Sell, 90, 5, 1, 2);
    expect_rejected(submit(engine, other), SubmitStatus::RejectedInstrument, 2);
    EXPECT_EQ(top_of(engine), before);
    const auto resting = engine.book().find(1);
    ASSERT_TRUE(resting.has_value());
    EXPECT_EQ(resting->remaining, Quantity{5});

    const Order same = make_order(2, Side::Sell, 90, 5);
    const ExecutionReport report = submit(engine, same);
    expect_accepted(report, same);
    ASSERT_EQ(report.trades.size(), std::size_t{1});
    expect_trade(report.trades[0], 1, 2, 100, 5, Side::Sell, 1);
}

TEST(MatchingEngine, UnknownCancelDoesNotChangeTheBook) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Buy, 10, 1));
    submit(engine, make_order(2, Side::Sell, 12, 1));
    const Top before = top_of(engine);
    EXPECT_FALSE(engine.cancel(99));
    EXPECT_FALSE(engine.cancel(0));
    EXPECT_EQ(top_of(engine), before);
    expect_ok(engine.book());
}

TEST(MatchingEngine, CancelRemovesAPartialRemainder) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 70, 10));
    const Order buy = make_order(2, Side::Buy, 70, 4);
    expect_accepted(submit(engine, buy), buy);
    const auto maker = engine.book().find(1);
    ASSERT_TRUE(maker.has_value());
    EXPECT_EQ(maker->remaining, Quantity{6});

    const Sequence sequence_before = engine.next_trade_sequence();
    EXPECT_TRUE(engine.cancel(1));
    EXPECT_FALSE(engine.book().contains(1));
    EXPECT_FALSE(engine.book().best_ask().has_value());
    EXPECT_EQ(engine.next_trade_sequence(), sequence_before);
    EXPECT_FALSE(engine.cancel(1));
    expect_ok(engine.book());
}

TEST(MatchingEngine, TradeSequencesAreMonotonicAndRejectionsDoNotConsumeThem) {
    MatchingEngine engine{1};
    submit(engine, make_order(1, Side::Sell, 10, 1));
    submit(engine, make_order(2, Side::Sell, 11, 1));
    const Order buy = make_order(3, Side::Buy, 11, 2);
    const ExecutionReport sweep = submit(engine, buy);
    expect_accepted(sweep, buy);
    ASSERT_EQ(sweep.trades.size(), std::size_t{2});
    EXPECT_EQ(sweep.trades[0].sequence, Sequence{1});
    EXPECT_EQ(sweep.trades[1].sequence, Sequence{2});
    EXPECT_EQ(engine.next_trade_sequence(), Sequence{3});

    const Order duplicate = make_order(3, Side::Buy, 11, 1);
    expect_rejected(submit(engine, duplicate), SubmitStatus::RejectedDuplicate, 3);
    EXPECT_EQ(engine.next_trade_sequence(), Sequence{3});

    submit(engine, make_order(4, Side::Sell, 12, 1));
    const Order again = make_order(5, Side::Buy, 12, 1);
    const ExecutionReport next = submit(engine, again);
    expect_accepted(next, again);
    ASSERT_EQ(next.trades.size(), std::size_t{1});
    EXPECT_EQ(next.trades[0].sequence, Sequence{3});
    EXPECT_EQ(engine.next_trade_sequence(), Sequence{4});
}

std::vector<ExecutionReport> run_mixed_scenario(MatchingEngine& engine) {
    std::vector<ExecutionReport> reports;
    const auto step = [&](const Order& order) {
        const ExecutionReport report = engine.submit(order);
        expect_ok(engine.book());
        reports.push_back(report);
        return report;
    };

    const Order bid = make_order(1, Side::Buy, 100, 10, 1);
    const ExecutionReport first = step(bid);
    expect_accepted(first, bid);
    EXPECT_TRUE(first.trades.empty());
    EXPECT_EQ(engine.book().best_bid(), std::optional<Price>{100});

    const Order second_bid = make_order(2, Side::Buy, 99, 5, 2);
    expect_accepted(step(second_bid), second_bid);
    EXPECT_EQ(engine.book().bid_level_count(), std::size_t{2});

    const Order ask = make_order(3, Side::Sell, 101, 4, 3);
    expect_accepted(step(ask), ask);
    EXPECT_EQ(engine.book().best_ask(), std::optional<Price>{101});

    const Order crossing_sell = make_order(4, Side::Sell, 100, 8, 4);
    const ExecutionReport sold = step(crossing_sell);
    expect_accepted(sold, crossing_sell);
    if (sold.trades.size() == 1) {
        expect_trade(sold.trades[0], 1, 4, 100, 8, Side::Sell, 1);
    } else {
        ADD_FAILURE() << "expected the sell to trade once";
    }
    const auto maker = engine.book().find(1);
    if (maker.has_value()) {
        EXPECT_EQ(maker->remaining, Quantity{2});
    } else {
        ADD_FAILURE() << "partially filled bid should remain";
    }

    const Order crossing_buy = make_order(5, Side::Buy, 101, 3, 5);
    const ExecutionReport bought = step(crossing_buy);
    expect_accepted(bought, crossing_buy);
    if (bought.trades.size() == 1) {
        expect_trade(bought.trades[0], 3, 5, 101, 3, Side::Buy, 2);
    } else {
        ADD_FAILURE() << "expected the buy to trade once";
    }

    EXPECT_TRUE(engine.cancel(3));
    expect_ok(engine.book());
    EXPECT_FALSE(engine.book().best_ask().has_value());
    EXPECT_FALSE(engine.cancel(50));
    expect_ok(engine.book());
    EXPECT_TRUE(engine.cancel(1));
    expect_ok(engine.book());
    EXPECT_EQ(engine.book().best_bid(), std::optional<Price>{99});

    const Order clear = make_order(6, Side::Sell, 99, 5, 6);
    const ExecutionReport cleared = step(clear);
    expect_accepted(cleared, clear);
    if (cleared.trades.size() == 1) {
        expect_trade(cleared.trades[0], 2, 6, 99, 5, Side::Sell, 3);
    } else {
        ADD_FAILURE() << "expected the book to clear in one trade";
    }
    EXPECT_EQ(engine.book().order_count(), std::size_t{0});

    const Order tail = make_order(7, Side::Buy, 50, 1, 7);
    expect_accepted(step(tail), tail);
    const Order duplicate = make_order(7, Side::Buy, 50, 1, 8);
    expect_rejected(step(duplicate), SubmitStatus::RejectedDuplicate, 7);

    Order zero = make_order(8, Side::Buy, 50, 1);
    zero.quantity = 0;
    expect_rejected(step(zero), SubmitStatus::RejectedInvalid, 8, OrderError::ZeroQuantity);

    const Top parked = top_of(engine);
    const Order foreign = make_order(9, Side::Sell, 40, 1, 1, 2);
    expect_rejected(step(foreign), SubmitStatus::RejectedInstrument, 9);
    EXPECT_EQ(top_of(engine), parked);

    EXPECT_TRUE(engine.cancel(7));
    expect_ok(engine.book());
    expect_rejected(step(make_order(7, Side::Buy, 50, 1)), SubmitStatus::RejectedDuplicate, 7);
    EXPECT_EQ(engine.book().order_count(), std::size_t{0});
    EXPECT_EQ(engine.next_trade_sequence(), Sequence{4});
    EXPECT_FALSE(engine.book().best_bid().has_value());
    EXPECT_FALSE(engine.book().best_ask().has_value());
    return reports;
}

TEST(MatchingEngine, MixedScenarioIsDeterministicAndKeepsInvariants) {
    MatchingEngine first{1};
    MatchingEngine second{1};
    const std::vector<ExecutionReport> left = run_mixed_scenario(first);
    const std::vector<ExecutionReport> right = run_mixed_scenario(second);
    EXPECT_EQ(left, right);
    EXPECT_EQ(first.next_trade_sequence(), Sequence{4});
    EXPECT_EQ(second.next_trade_sequence(), Sequence{4});
    EXPECT_EQ(first.book().order_count(), std::size_t{0});
    EXPECT_EQ(second.book().order_count(), std::size_t{0});
    expect_ok(first.book());
    expect_ok(second.book());
}

}  // namespace
}  // namespace hft

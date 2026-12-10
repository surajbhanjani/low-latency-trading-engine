#include <gtest/gtest.h>

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "hft/event_log.hpp"
#include "hft/event_source.hpp"

namespace hft {
namespace {

Order make_order(OrderId id, Side side, Price price, Quantity quantity, Sequence sequence = 1) {
    return Order{.id = id,
                 .instrument = 1,
                 .side = side,
                 .price = price,
                 .quantity = quantity,
                 .sequence = sequence};
}

StampedEvent stamped_order(Sequence sequence, std::int64_t timestamp_ns, Order order) {
    return StampedEvent{.sequence = sequence,
                        .timestamp_ns = timestamp_ns,
                        .event = NewOrderEvent{order}};
}

StampedEvent stamped_cancel(Sequence sequence, std::int64_t timestamp_ns, OrderId id) {
    return StampedEvent{.sequence = sequence,
                        .timestamp_ns = timestamp_ns,
                        .event = CancelOrderEvent{.id = id}};
}

std::vector<StampedEvent> crossing_fixture() {
    return {stamped_order(1, 1'000, make_order(1, Side::Buy, 100, 10, 1)),
            stamped_order(2, 1'000, make_order(2, Side::Buy, 99, 5, 2)),
            stamped_order(3, 1'200, make_order(3, Side::Sell, 101, 4, 3)),
            stamped_order(4, 1'300, make_order(4, Side::Sell, 100, 8, 4)),
            stamped_cancel(5, 1'400, 3),
            stamped_order(6, 1'500, make_order(5, Side::Sell, 100, 2, 6))};
}

void expect_book_ok(const OrderBook& book) {
    EXPECT_EQ(book.invariants(), BookInvariant::Ok) << to_string(book.invariants());
}

TEST(ReplayStream, AcceptsContiguousSequencesAndEqualTimestamps) {
    const std::vector<StampedEvent> events = crossing_fixture();
    EXPECT_EQ(check_stream(events), StreamError::Ok);
    EXPECT_EQ(events[0].timestamp_ns, events[1].timestamp_ns);
}

TEST(ReplayStream, RejectsGapsRewindsAndNegativeTime) {
    std::vector<StampedEvent> gap = crossing_fixture();
    gap[2].sequence = 9;
    EXPECT_EQ(check_stream(gap), StreamError::SequenceNotContiguous);

    std::vector<StampedEvent> rewind = crossing_fixture();
    rewind[3].timestamp_ns = 1'100;
    EXPECT_EQ(check_stream(rewind), StreamError::TimestampRewind);

    std::vector<StampedEvent> negative = {stamped_order(1, -1, make_order(1, Side::Buy, 10, 1))};
    EXPECT_EQ(check_stream(negative), StreamError::NegativeTimestamp);
    EXPECT_EQ(check_stream({}), StreamError::Ok);
}

TEST(ReplayStream, MemorySourceYieldsEachEventOnce) {
    const std::vector<StampedEvent> events = {
        stamped_order(1, 10, make_order(1, Side::Buy, 10, 1)),
        stamped_cancel(2, 10, 1),
    };
    MemoryEventSource source{events};
    const auto first = source.next();
    const auto second = source.next();
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(*first, events[0]);
    EXPECT_EQ(*second, events[1]);
    EXPECT_FALSE(source.next().has_value());
    EXPECT_FALSE(source.next().has_value());
}

TEST(ReplayStream, MemorySourceRejectsABrokenStream) {
    try {
        MemoryEventSource source{{stamped_order(2, 0, make_order(1, Side::Buy, 10, 1))}};
        FAIL() << "expected std::invalid_argument";
        (void)source;
    } catch (const std::invalid_argument& error) {
        EXPECT_EQ(std::string{error.what()}, to_string(StreamError::SequenceNotContiguous));
    }
}

TEST(EventLog, EmptyLogRoundTrips) {
    const std::vector<std::byte> bytes = encode_event_log({});
    EXPECT_EQ(bytes.size(), std::size_t{16});
    const LogDecode decoded = decode_event_log(bytes);
    EXPECT_EQ(decoded.error, LogError::Ok) << to_string(decoded.error);
    EXPECT_TRUE(decoded.events.empty());
}

TEST(EventLog, FixtureRoundTripsIncludingATrade) {
    std::vector<StampedEvent> events = {
        stamped_order(1, 5, make_order(1, Side::Sell, 20, 3, 9)),
        stamped_cancel(2, 5, 1),
    };
    Trade trade{.maker_order_id = 7,
                .taker_order_id = 8,
                .price = 20,
                .quantity = 3,
                .aggressor_side = Side::Buy,
                .sequence = 4};
    events.push_back(StampedEvent{.sequence = 3, .timestamp_ns = 6, .event = TradeEvent{trade}});

    const LogDecode decoded = decode_event_log(encode_event_log(events));
    EXPECT_EQ(decoded.error, LogError::Ok) << to_string(decoded.error);
    EXPECT_EQ(decoded.events, events);
}

TEST(EventLog, DecodeRejectsCorruptBuffers) {
    const StampedEvent only = stamped_order(1, 10, make_order(1, Side::Buy, 15, 2, 1));
    const std::vector<std::byte> encoded = encode_event_log(std::span{&only, 1});
    ASSERT_GT(encoded.size(), std::size_t{52});
    ASSERT_EQ(encoded[52], std::byte{0});

    EXPECT_EQ(decode_event_log({}).error, LogError::Truncated);
    EXPECT_EQ(decode_event_log(std::span{encoded}.first(10)).error, LogError::Truncated);

    std::vector<std::byte> magic = encoded;
    magic[0] = std::byte{'X'};
    EXPECT_EQ(decode_event_log(magic).error, LogError::BadMagic);

    std::vector<std::byte> version = encoded;
    version[4] = std::byte{9};
    EXPECT_EQ(decode_event_log(version).error, LogError::BadVersion);

    std::vector<std::byte> short_length = encoded;
    short_length[16] = std::byte{4};
    EXPECT_EQ(decode_event_log(short_length).error, LogError::BadLength);

    std::vector<std::byte> padded = encoded;
    padded.push_back(std::byte{0});
    padded[16] = std::byte{61};
    EXPECT_EQ(decode_event_log(padded).error, LogError::BadLength);

    std::vector<std::byte> type = encoded;
    type[20] = std::byte{9};
    EXPECT_EQ(decode_event_log(type).error, LogError::BadType);

    std::vector<std::byte> side = encoded;
    side[52] = std::byte{7};
    EXPECT_EQ(decode_event_log(side).error, LogError::BadSide);

    std::vector<std::byte> trailing = encoded;
    trailing.push_back(std::byte{0});
    EXPECT_EQ(decode_event_log(trailing).error, LogError::TrailingBytes);
    EXPECT_TRUE(decode_event_log(trailing).events.empty());
}

TEST(EventLog, DecodeRejectsASequenceGap) {
    std::vector<StampedEvent> events = crossing_fixture();
    events[1].sequence = 9;
    const LogDecode decoded = decode_event_log(encode_event_log(events));
    EXPECT_EQ(decoded.error, LogError::BadStream);
    EXPECT_TRUE(decoded.events.empty());
}

TEST(Replay, SameFixtureProducesTheSameTradesAndBook) {
    const std::vector<StampedEvent> fixture = crossing_fixture();
    const LogDecode decoded = decode_event_log(encode_event_log(fixture));
    ASSERT_EQ(decoded.error, LogError::Ok) << to_string(decoded.error);

    MemoryEventSource memory{fixture};
    MemoryEventSource from_bytes{decoded.events};
    MatchingEngine first{1};
    MatchingEngine second{1};
    const ReplayResult left = replay(first, memory);
    const ReplayResult right = replay(second, from_bytes);

    EXPECT_EQ(left.status, ReplayStatus::Completed);
    EXPECT_EQ(left, right);
    EXPECT_EQ(first.book().live_orders(), second.book().live_orders());
    EXPECT_EQ(first.next_trade_sequence(), second.next_trade_sequence());
    expect_book_ok(first.book());

    ASSERT_EQ(left.steps.size(), std::size_t{6});
    ASSERT_TRUE(left.steps[3].report.has_value());
    ASSERT_EQ(left.steps[3].report->trades.size(), std::size_t{1});
    const Trade& first_trade = left.steps[3].report->trades[0];
    EXPECT_EQ(first_trade.maker_order_id, OrderId{1});
    EXPECT_EQ(first_trade.taker_order_id, OrderId{4});
    EXPECT_EQ(first_trade.price, Price{100});
    EXPECT_EQ(first_trade.quantity, Quantity{8});
    EXPECT_EQ(first_trade.aggressor_side, Side::Sell);
    EXPECT_EQ(first_trade.sequence, Sequence{1});

    ASSERT_TRUE(left.steps[4].cancel_removed.has_value());
    EXPECT_TRUE(*left.steps[4].cancel_removed);

    ASSERT_TRUE(left.steps[5].report.has_value());
    ASSERT_EQ(left.steps[5].report->trades.size(), std::size_t{1});
    const Trade& second_trade = left.steps[5].report->trades[0];
    EXPECT_EQ(second_trade.maker_order_id, OrderId{1});
    EXPECT_EQ(second_trade.taker_order_id, OrderId{5});
    EXPECT_EQ(second_trade.price, Price{100});
    EXPECT_EQ(second_trade.quantity, Quantity{2});
    EXPECT_EQ(second_trade.sequence, Sequence{2});

    ASSERT_EQ(first.book().live_orders().size(), std::size_t{1});
    EXPECT_EQ(first.book().live_orders()[0].id, OrderId{2});
    EXPECT_EQ(first.book().live_orders()[0].price, Price{99});
    EXPECT_EQ(first.book().live_orders()[0].remaining, Quantity{5});
    EXPECT_EQ(first.book().best_bid(), std::optional<Price>{99});
    EXPECT_FALSE(first.book().best_ask().has_value());
}

TEST(Replay, SameTimestampFollowsSequence) {
    const std::vector<StampedEvent> events = {
        stamped_order(1, 50, make_order(1, Side::Sell, 10, 1, 1)),
        stamped_order(2, 50, make_order(2, Side::Sell, 10, 1, 2)),
        stamped_order(3, 50, make_order(3, Side::Buy, 10, 1, 3)),
    };
    MemoryEventSource source{events};
    MatchingEngine engine{1};
    const ReplayResult result = replay(engine, source);
    EXPECT_EQ(result.status, ReplayStatus::Completed);
    ASSERT_TRUE(result.steps[2].report.has_value());
    ASSERT_EQ(result.steps[2].report->trades.size(), std::size_t{1});
    EXPECT_EQ(result.steps[2].report->trades[0].maker_order_id, OrderId{1});
    EXPECT_TRUE(engine.book().contains(2));
    EXPECT_FALSE(engine.book().contains(1));
}

TEST(Replay, RejectedOrderDoesNotMutateAndDoesNotConsumeTheId) {
    Order invalid = make_order(4, Side::Buy, 10, 1, 1);
    invalid.quantity = 0;
    const std::vector<StampedEvent> events = {
        stamped_order(1, 0, invalid),
        stamped_order(2, 0, make_order(4, Side::Buy, 10, 1, 2)),
    };
    MemoryEventSource source{events};
    MatchingEngine engine{1};
    const ReplayResult result = replay(engine, source);
    EXPECT_EQ(result.status, ReplayStatus::Completed);
    ASSERT_TRUE(result.steps[0].report.has_value());
    EXPECT_EQ(result.steps[0].report->status, SubmitStatus::RejectedInvalid);
    EXPECT_EQ(result.steps[0].report->validation, OrderError::ZeroQuantity);
    ASSERT_TRUE(result.steps[1].report.has_value());
    EXPECT_EQ(result.steps[1].report->status, SubmitStatus::Accepted);
    EXPECT_EQ(engine.book().order_count(), std::size_t{1});
    expect_book_ok(engine.book());
}

TEST(Replay, UnknownCancelLeavesTheBookUnchanged) {
    const std::vector<StampedEvent> events = {
        stamped_order(1, 1, make_order(1, Side::Buy, 40, 2, 1)),
        stamped_cancel(2, 1, 99),
    };
    MemoryEventSource source{events};
    MatchingEngine engine{1};
    const ReplayResult result = replay(engine, source);
    ASSERT_TRUE(result.steps[1].cancel_removed.has_value());
    EXPECT_FALSE(*result.steps[1].cancel_removed);
    ASSERT_EQ(engine.book().live_orders().size(), std::size_t{1});
    EXPECT_EQ(engine.book().live_orders()[0].id, OrderId{1});
    EXPECT_EQ(engine.book().live_orders()[0].remaining, Quantity{2});
    expect_book_ok(engine.book());
}

TEST(Replay, TradeEventStopsWithoutBeingApplied) {
    const std::vector<StampedEvent> events = {
        stamped_order(1, 1, make_order(1, Side::Buy, 40, 2, 1)),
        StampedEvent{.sequence = 2,
                     .timestamp_ns = 1,
                     .event = TradeEvent{Trade{.maker_order_id = 1,
                                               .taker_order_id = 2,
                                               .price = 40,
                                               .quantity = 2,
                                               .aggressor_side = Side::Sell,
                                               .sequence = 1}}},
        stamped_cancel(3, 2, 1),
    };
    MemoryEventSource source{events};
    MatchingEngine engine{1};
    const ReplayResult result = replay(engine, source);
    EXPECT_EQ(result.status, ReplayStatus::UnexpectedTrade) << to_string(result.status);
    EXPECT_EQ(result.steps.size(), std::size_t{1});
    EXPECT_TRUE(engine.book().contains(1));
    EXPECT_EQ(engine.book().live_orders()[0].remaining, Quantity{2});
    expect_book_ok(engine.book());
}

}  // namespace
}  // namespace hft

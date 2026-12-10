#pragma once

// Price-time limit book for a single instrument.
//
// Bids are ordered highest price first, asks lowest price first. Each price
// level is a FIFO queue (std::list, so cancellation can hold a stable
// iterator). The book never stores a crossed market: an order that would
// trade belongs to MatchingEngine::submit, not add_resting.
//
// Live order ids are unique. Lifetime uniqueness of accepted ids is enforced
// by MatchingEngine; cancelling here frees the id for a later add_resting.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

#include "hft/order.hpp"
#include "hft/trade.hpp"

namespace hft {

struct RestingOrder {
    OrderId id{};
    InstrumentId instrument{};
    Side side{};
    Price price{};
    Quantity remaining{};
    Sequence sequence{};

    friend bool operator==(const RestingOrder&, const RestingOrder&) = default;
};

enum class AddResult : std::uint8_t {
    Added,
    Invalid,
    DuplicateId,
    WouldCross,
    WrongInstrument,
};

enum class BookInvariant : std::uint8_t {
    Ok,
    ZeroQuantity,
    EmptyLevel,
    SortOrder,
    IndexMismatch,
    CrossedBook,
    InstrumentMismatch,
};

[[nodiscard]] constexpr const char* to_string(AddResult result) noexcept {
    switch (result) {
        case AddResult::Added:
            return "added";
        case AddResult::Invalid:
            return "invalid order";
        case AddResult::DuplicateId:
            return "duplicate order id";
        case AddResult::WouldCross:
            return "order would cross the book";
        case AddResult::WrongInstrument:
            return "wrong instrument";
    }
    return "unknown add result";
}

[[nodiscard]] constexpr const char* to_string(BookInvariant invariant) noexcept {
    switch (invariant) {
        case BookInvariant::Ok:
            return "ok";
        case BookInvariant::ZeroQuantity:
            return "resting order has zero quantity";
        case BookInvariant::EmptyLevel:
            return "empty price level";
        case BookInvariant::SortOrder:
            return "price levels are out of order";
        case BookInvariant::IndexMismatch:
            return "cancellation index does not match the queues";
        case BookInvariant::CrossedBook:
            return "best bid is not strictly below best ask";
        case BookInvariant::InstrumentMismatch:
            return "resting order instrument does not match the book";
    }
    return "unknown book invariant";
}

class MatchingEngine;

class OrderBook {
public:
    explicit OrderBook(InstrumentId instrument) : instrument_(instrument) {}

    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;
    OrderBook(OrderBook&&) noexcept = default;
    OrderBook& operator=(OrderBook&&) noexcept = default;
    ~OrderBook() = default;

    // Rest a limit order that does not cross. Does not match.
    [[nodiscard]] AddResult add_resting(const Order& order);

    // Remove one live order. False if the id is not resting. Relative order of
    // every other order is unchanged.
    [[nodiscard]] bool cancel(OrderId id) noexcept;

    [[nodiscard]] std::optional<Price> best_bid() const noexcept;
    [[nodiscard]] std::optional<Price> best_ask() const noexcept;

    [[nodiscard]] std::size_t bid_level_count() const noexcept { return bids_.size(); }
    [[nodiscard]] std::size_t ask_level_count() const noexcept { return asks_.size(); }
    [[nodiscard]] std::size_t order_count() const noexcept { return index_.size(); }

    [[nodiscard]] bool contains(OrderId id) const noexcept { return index_.contains(id); }
    [[nodiscard]] InstrumentId instrument() const noexcept { return instrument_; }

    [[nodiscard]] std::optional<RestingOrder> find(OrderId id) const noexcept;

    // Front of the queue is the oldest order at this price. Empty if none.
    [[nodiscard]] std::vector<OrderId> ids_at(Side side, Price price) const;

    // Bids from highest price to lowest, then asks from lowest to highest.
    // Each level is oldest first. The order is deterministic for replay diffs.
    [[nodiscard]] std::vector<RestingOrder> live_orders() const;

    [[nodiscard]] BookInvariant invariants() const noexcept;

private:
    friend class MatchingEngine;

    using Level = std::list<RestingOrder>;
    using BidLevels = std::map<Price, Level, std::greater<Price>>;
    using AskLevels = std::map<Price, Level, std::less<Price>>;

    struct IndexEntry {
        Side side{};
        Price price{};
        Level::iterator position{};
    };

    template <typename Levels>
    [[nodiscard]] AddResult insert_level(Levels& levels, const Order& order);

    template <typename Levels>
    void unlink(Levels& levels, const IndexEntry& entry) noexcept;

    // Fill up to `quantity` against one price level.
    template <typename Levels>
    [[nodiscard]] std::optional<Trade> take_best(Levels& levels, Price best_price, Side maker_side,
                                                 Side aggressor_side, OrderId taker_id,
                                                 Quantity quantity, Sequence trade_sequence);

    [[nodiscard]] std::optional<Trade> match_one(Side aggressor_side, Price limit, OrderId taker_id,
                                                 Quantity quantity, Sequence trade_sequence);

    void debug_check() const noexcept;

    BidLevels bids_;
    AskLevels asks_;
    std::unordered_map<OrderId, IndexEntry> index_;
    InstrumentId instrument_;
};

}  // namespace hft

#pragma once

// Single-threaded limit matcher for one instrument.
//
// Not safe to share across threads. Matching does not consult wall-clock time
// and does not sleep. An accepted order id is consumed for the life of this
// engine, including after a full fill or cancel. Rejected submissions do not
// consume an id.

#include <cstdint>
#include <unordered_set>
#include <vector>

#include "hft/order.hpp"
#include "hft/order_book.hpp"
#include "hft/trade.hpp"

namespace hft {

enum class SubmitStatus : std::uint8_t {
    Accepted,
    RejectedInvalid,
    RejectedDuplicate,
    RejectedInstrument,
};

[[nodiscard]] constexpr const char* to_string(SubmitStatus status) noexcept {
    switch (status) {
        case SubmitStatus::Accepted:
            return "accepted";
        case SubmitStatus::RejectedInvalid:
            return "rejected invalid order";
        case SubmitStatus::RejectedDuplicate:
            return "rejected duplicate order id";
        case SubmitStatus::RejectedInstrument:
            return "rejected wrong instrument";
    }
    return "unknown submit status";
}

// Result of one submit. `trades` are in match order. A rejected report does
// not change the book. This is the matcher's return value; separate ack / fill
// / reject events are a later milestone.
struct ExecutionReport {
    SubmitStatus status{SubmitStatus::RejectedInvalid};
    OrderError validation{OrderError::None};
    OrderId order_id{};
    Quantity accepted_quantity{};
    Quantity filled_quantity{};
    Quantity leaves_quantity{};
    bool resting{false};
    std::vector<Trade> trades{};

    friend bool operator==(const ExecutionReport&, const ExecutionReport&) = default;
};

class MatchingEngine {
public:
    explicit MatchingEngine(InstrumentId instrument) : book_(instrument) {}

    [[nodiscard]] ExecutionReport submit(const Order& order);
    [[nodiscard]] bool cancel(OrderId order_id) noexcept;

    [[nodiscard]] const OrderBook& book() const noexcept { return book_; }
    [[nodiscard]] InstrumentId instrument() const noexcept { return book_.instrument(); }
    [[nodiscard]] Sequence next_trade_sequence() const noexcept { return next_trade_sequence_; }

private:
    OrderBook book_;
    Sequence next_trade_sequence_{1};
    std::unordered_set<OrderId> accepted_ids_;
};

}  // namespace hft

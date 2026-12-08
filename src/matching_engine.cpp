#include "hft/matching_engine.hpp"

#include <cassert>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>

namespace hft {

ExecutionReport MatchingEngine::submit(const Order& order) {
    ExecutionReport report;
    report.order_id = order.id;

    const OrderError error = check_order(order);
    if (error != OrderError::None) {
        report.status = SubmitStatus::RejectedInvalid;
        report.validation = error;
        return report;
    }
    if (accepted_ids_.contains(order.id)) {
        report.status = SubmitStatus::RejectedDuplicate;
        return report;
    }
    if (order.instrument != book_.instrument()) {
        report.status = SubmitStatus::RejectedInstrument;
        return report;
    }

    // Consume the id before any book mutation so a partially applied match
    // cannot be replayed with the same id.
    accepted_ids_.insert(order.id);

    Quantity remaining = order.quantity;
    while (remaining > 0) {
        const std::optional<Trade> trade = book_.match_one(
            order.side, order.price, order.id, remaining, next_trade_sequence_);
        if (!trade.has_value()) {
            break;
        }
        if (trade->quantity == 0 || trade->quantity > remaining) {
            throw std::logic_error("matcher returned an impossible fill");
        }
        remaining -= trade->quantity;
        ++next_trade_sequence_;
        report.trades.push_back(*trade);
    }

    if (remaining > 0) {
        const Order resting{.id = order.id,
                            .instrument = order.instrument,
                            .side = order.side,
                            .price = order.price,
                            .quantity = remaining,
                            .sequence = order.sequence};
        const AddResult added = book_.add_resting(resting);
        if (added != AddResult::Added) {
            throw std::logic_error("unmatched remainder was rejected by the book");
        }
        report.resting = true;
        report.leaves_quantity = remaining;
    }

    std::uint64_t filled = 0;
    for (const Trade& trade : report.trades) {
        filled += trade.quantity;
    }
    if (filled + remaining != static_cast<std::uint64_t>(order.quantity) ||
        filled > std::numeric_limits<Quantity>::max()) {
        throw std::logic_error("fill quantity does not match the order");
    }

    report.filled_quantity = static_cast<Quantity>(filled);
    report.accepted_quantity = order.quantity;
    report.status = SubmitStatus::Accepted;
    report.validation = OrderError::None;
    assert(book_.invariants() == BookInvariant::Ok);
    return report;
}

bool MatchingEngine::cancel(OrderId order_id) noexcept { return book_.cancel(order_id); }

}  // namespace hft

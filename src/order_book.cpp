#include "hft/order_book.hpp"

#include <algorithm>
#include <cassert>
#include <iterator>
#include <optional>
#include <stdexcept>

namespace hft {

template <typename Levels>
AddResult OrderBook::insert_level(Levels& levels, const Order& order) {
    const auto level_it = levels.try_emplace(order.price).first;
    bool linked = false;
    try {
        level_it->second.push_back(RestingOrder{.id = order.id,
                                                .instrument = order.instrument,
                                                .side = order.side,
                                                .price = order.price,
                                                .remaining = order.quantity,
                                                .sequence = order.sequence});
        linked = true;
        const auto position = std::prev(level_it->second.end());
        const bool inserted =
            index_
                .try_emplace(order.id, IndexEntry{.side = order.side,
                                                  .price = order.price,
                                                  .position = position})
                .second;
        if (!inserted) {
            level_it->second.pop_back();
            linked = false;
            if (level_it->second.empty()) {
                levels.erase(level_it);
            }
            return AddResult::DuplicateId;
        }
    } catch (...) {
        if (linked) {
            level_it->second.pop_back();
        }
        if (level_it->second.empty()) {
            levels.erase(level_it);
        }
        throw;
    }
    return AddResult::Added;
}

template <typename Levels>
void OrderBook::unlink(Levels& levels, const IndexEntry& entry) noexcept {
    const auto level_it = levels.find(entry.price);
    assert(level_it != levels.end());
    level_it->second.erase(entry.position);
    if (level_it->second.empty()) {
        levels.erase(level_it);
    }
}

template <typename Levels>
std::optional<Trade> OrderBook::take_best(Levels& levels, Price best_price, Side maker_side,
                                          Side aggressor_side, OrderId taker_id, Quantity quantity,
                                          Sequence trade_sequence) {
    const auto level_it = levels.find(best_price);
    if (level_it == levels.end() || level_it->second.empty()) {
        return std::nullopt;
    }

    RestingOrder& maker = level_it->second.front();
    if (maker.side != maker_side || maker.price != best_price) {
        throw std::logic_error("resting order does not match its price level");
    }
    if (maker.remaining == 0 || quantity == 0) {
        throw std::logic_error("match called with no quantity");
    }

    const Quantity traded = std::min(quantity, maker.remaining);
    const Trade trade{.maker_order_id = maker.id,
                      .taker_order_id = taker_id,
                      .price = best_price,
                      .quantity = traded,
                      .aggressor_side = aggressor_side,
                      .sequence = trade_sequence};

    maker.remaining -= traded;
    if (maker.remaining == 0) {
        const OrderId maker_id = maker.id;
        level_it->second.pop_front();
        index_.erase(maker_id);
        if (level_it->second.empty()) {
            levels.erase(level_it);
        }
    }
    debug_check();
    return trade;
}

void OrderBook::debug_check() const noexcept {
#ifndef NDEBUG
    assert(invariants() == BookInvariant::Ok);
#endif
}

BookInvariant OrderBook::invariants() const noexcept {
    std::size_t seen = 0;
    const auto inspect = [&](const auto& levels, Side side) noexcept -> BookInvariant {
        std::optional<Price> previous;
        for (const auto& [price, level] : levels) {
            if (level.empty()) {
                return BookInvariant::EmptyLevel;
            }
            if (previous.has_value()) {
                const bool in_order = side == Side::Buy ? *previous > price : *previous < price;
                if (!in_order) {
                    return BookInvariant::SortOrder;
                }
            }
            previous = price;

            for (auto cursor = level.begin(); cursor != level.end(); ++cursor) {
                const RestingOrder& resting = *cursor;
                if (resting.remaining == 0) {
                    return BookInvariant::ZeroQuantity;
                }
                if (resting.instrument != instrument_) {
                    return BookInvariant::InstrumentMismatch;
                }
                if (resting.side != side || resting.price != price) {
                    return BookInvariant::IndexMismatch;
                }
                const auto indexed = index_.find(resting.id);
                if (indexed == index_.end()) {
                    return BookInvariant::IndexMismatch;
                }
                const IndexEntry& entry = indexed->second;
                if (entry.side != side || entry.price != price || &*entry.position != &*cursor) {
                    return BookInvariant::IndexMismatch;
                }
                ++seen;
            }
        }
        return BookInvariant::Ok;
    };

    if (const BookInvariant bids = inspect(bids_, Side::Buy); bids != BookInvariant::Ok) {
        return bids;
    }
    if (const BookInvariant asks = inspect(asks_, Side::Sell); asks != BookInvariant::Ok) {
        return asks;
    }
    if (seen != index_.size()) {
        return BookInvariant::IndexMismatch;
    }

    const std::optional<Price> bid = best_bid();
    const std::optional<Price> ask = best_ask();
    if (bid.has_value() && ask.has_value() && *bid >= *ask) {
        return BookInvariant::CrossedBook;
    }
    return BookInvariant::Ok;
}

AddResult OrderBook::add_resting(const Order& order) {
    if (check_order(order) != OrderError::None) {
        return AddResult::Invalid;
    }
    if (index_.contains(order.id)) {
        return AddResult::DuplicateId;
    }
    if (order.instrument != instrument_) {
        return AddResult::WrongInstrument;
    }

    switch (order.side) {
        case Side::Buy: {
            if (const std::optional<Price> ask = best_ask();
                ask.has_value() && order.price >= *ask) {
                return AddResult::WouldCross;
            }
            const AddResult result = insert_level(bids_, order);
            debug_check();
            return result;
        }
        case Side::Sell: {
            if (const std::optional<Price> bid = best_bid();
                bid.has_value() && order.price <= *bid) {
                return AddResult::WouldCross;
            }
            const AddResult result = insert_level(asks_, order);
            debug_check();
            return result;
        }
    }
    return AddResult::Invalid;
}

bool OrderBook::cancel(OrderId id) noexcept {
    const auto found = index_.find(id);
    if (found == index_.end()) {
        return false;
    }
    const IndexEntry entry = found->second;
    assert(entry.position->id == id);
    if (entry.side == Side::Buy) {
        unlink(bids_, entry);
    } else {
        unlink(asks_, entry);
    }
    index_.erase(found);
    debug_check();
    return true;
}

std::optional<Trade> OrderBook::match_one(Side aggressor_side, Price limit, OrderId taker_id,
                                          Quantity quantity, Sequence trade_sequence) {
    if (quantity == 0) {
        return std::nullopt;
    }
    switch (aggressor_side) {
        case Side::Buy: {
            if (asks_.empty()) {
                return std::nullopt;
            }
            const Price best = asks_.begin()->first;
            if (limit < best) {
                return std::nullopt;
            }
            return take_best(asks_, best, Side::Sell, aggressor_side, taker_id, quantity,
                             trade_sequence);
        }
        case Side::Sell: {
            if (bids_.empty()) {
                return std::nullopt;
            }
            const Price best = bids_.begin()->first;
            if (limit > best) {
                return std::nullopt;
            }
            return take_best(bids_, best, Side::Buy, aggressor_side, taker_id, quantity,
                             trade_sequence);
        }
    }
    return std::nullopt;
}

std::optional<Price> OrderBook::best_bid() const noexcept {
    if (bids_.empty()) {
        return std::nullopt;
    }
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::best_ask() const noexcept {
    if (asks_.empty()) {
        return std::nullopt;
    }
    return asks_.begin()->first;
}

std::optional<RestingOrder> OrderBook::find(OrderId id) const noexcept {
    const auto found = index_.find(id);
    if (found == index_.end()) {
        return std::nullopt;
    }
    return *found->second.position;
}

std::vector<OrderId> OrderBook::ids_at(Side side, Price price) const {
    const Level* level = nullptr;
    if (side == Side::Buy) {
        const auto found = bids_.find(price);
        if (found != bids_.end()) {
            level = &found->second;
        }
    } else {
        const auto found = asks_.find(price);
        if (found != asks_.end()) {
            level = &found->second;
        }
    }
    std::vector<OrderId> ids;
    if (level == nullptr) {
        return ids;
    }
    ids.reserve(level->size());
    for (const RestingOrder& resting : *level) {
        ids.push_back(resting.id);
    }
    return ids;
}

std::vector<RestingOrder> OrderBook::live_orders() const {
    std::vector<RestingOrder> orders;
    orders.reserve(index_.size());
    const auto append = [&](const auto& levels) {
        for (const auto& entry : levels) {
            for (const RestingOrder& resting : entry.second) {
                orders.push_back(resting);
            }
        }
    };
    append(bids_);
    append(asks_);
    return orders;
}

}  // namespace hft

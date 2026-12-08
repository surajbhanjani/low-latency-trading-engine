# ADR 0003: Price-time book with an iterator cancellation index

**Status:** Accepted

## Context
The matching rules have to be correct and deterministic before any performance
work. A transparent price-time book is the baseline those rules can be tested
against. Cancellation must not scan every price level, and it must not disturb
the FIFO order of the orders that remain.

## Decision
- One `OrderBook` and one `MatchingEngine` are bound to a single instrument.
  Orders for any other instrument are rejected and do not trade.
- Bids live in a `std::map` ordered highest price first. Asks live in a
  `std::map` ordered lowest price first.
- Each price level is a `std::list` FIFO queue. The guide's sketch used
  `std::deque`; a list is used instead so a cancellation index can store a
  stable iterator. Arrival order at the book is the time priority.
- `std::unordered_map<OrderId, iterator>` points at the queue node. Cancel
  erases that node and drops the price level when it becomes empty.
- `add_resting` refuses an order that would cross. `MatchingEngine::submit`
  matches first, at the resting order's price, then rests any remainder.
- Accepted order ids are unique for the life of the engine. A rejected
  submission does not consume an id. The book itself only indexes live orders.

## Consequences
- Best price is the first map node. Add is logarithmic in the number of price
  levels. Cancel is a hash lookup plus an O(1) list erase.
- Each resting order is its own list node. That allocation is accepted until
  the measurement milestone has a profile to compare against.
- Replacing the map or the list is a later, measured change. The invariants in
  `OrderBook::invariants` are the check that a replacement has to keep passing.
- There is no partial cancel, market order, or self-trade prevention. Those
  need a richer order and account model than this milestone.

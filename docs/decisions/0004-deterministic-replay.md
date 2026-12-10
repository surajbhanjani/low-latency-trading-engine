# ADR 0004: Deterministic replay from an explicit byte log

**Status:** Accepted

## Context
The matcher is already deterministic for a sequence of calls. A fixture has to
enter through one path so a second run can be compared without depending on
how the test called `submit` and `cancel`. Wall-clock time must not change
who trades.

## Decision
- Input events are `NewOrder` and `Cancel`, each stamped with a sequence
  number and a simulated timestamp in nanoseconds.
- Sequences are exactly 1, 2, 3, ... . Timestamps are non-negative and never
  move backwards. Equal timestamps are allowed; sequence is the order.
- `replay` applies that stream to a `MatchingEngine`. It does not call the
  wall clock. A `Trade` event is an output, so replay stops instead of
  applying it.
- The byte log is little-endian. Every field has an explicit width, and the
  record length is checked against the message type. Structs are not written
  with `memcpy`.

## Consequences
- Two replays of the same bytes produce the same trades and the same
  `live_orders()` snapshot.
- Risk, strategy, and P&L are not part of this log yet. They consume the
  same ordered stream later.
- A decode failure returns an error and no events. A truncated buffer is not
  a partial book.

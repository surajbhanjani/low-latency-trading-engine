# ADR 0002: Integer price ticks and integer quantities

**Status:** Accepted

## Context
Binary floating point cannot exactly represent most decimal prices (`0.1` has no
exact `double` representation). Using `double` as a price key makes equality,
ordering and accumulation subtly wrong: two prices that should be equal can
compare unequal, and repeated addition drifts.

## Decision
- `hft::Price` is `std::int64_t` and counts **ticks**: the smallest permitted
  price increment for an instrument. With a tick size of 0.01, a display price
  of `101.25` is stored as `10125`.
- `hft::Quantity` is `std::uint32_t` (whole units/lots).
- Conversion between display prices and ticks happens only at the boundary
  (input decoding, reporting). The core never sees floating-point prices.
- `Price` is signed so that spreads and price differences are well-defined;
  valid order prices are nevertheless strictly positive (`check_order`).

## Consequences
- Price comparison, map keys and arithmetic are exact and deterministic.
- Notional (`price * quantity`) can overflow for extreme inputs; risk checks
  must use checked arithmetic (see Milestone C).
- Instruments with different tick sizes need per-instrument conversion metadata
  at the boundary.

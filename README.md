# low-latency-trading-engine

An educational C++20 exchange and trading-system simulator featuring a deterministic
limit order book, price-time matching, risk controls, event replay and performance
benchmarking.

> **Scope:** all orders, fills, market events and network traffic are simulated.
> This project does not connect to any broker, exchange, real account or live
> order-routing endpoint, and must not be used to place real orders.

## Prerequisites

- CMake ≥ 3.20
- A C++20 compiler (GCC ≥ 11 or Clang ≥ 14 / Apple Clang ≥ 15)

## Build

Using presets (`debug`, `release`, `asan`):

```sh
cmake --preset debug
cmake --build --preset debug -j
./build-debug/hft_sim
```

Or without presets:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
```

Run the tests:

```sh
ctest --preset debug          # or: ctest --test-dir build-debug --output-on-failure
cmake --preset asan && cmake --build --preset asan -j && ctest --preset asan
```

GoogleTest v1.15.2 is fetched automatically at configure time (pinned by SHA-256).

| Option | Default | Meaning |
|---|---|---|
| `HFT_WARNINGS_AS_ERRORS` | `ON` | Strict warning set (`-Wall -Wextra -Wpedantic -Wconversion ...`) is fatal |
| `HFT_ENABLE_SANITIZERS` | `OFF` | AddressSanitizer + UBSan (used by the `asan` preset) |
| `HFT_BUILD_TESTS` | `ON` | Build unit tests |

Sanitizer builds are for correctness checking only; never use them for performance numbers.

## Domain model

Prices are integer **ticks**, never floating point; quantities are integer units.
See [ADR 0002](docs/decisions/0002-integer-price-ticks.md). Orders are validated
with the non-throwing `hft::check_order()` (returns `hft::OrderError`) or the
throwing `hft::validate_order()` used at API boundaries.

## Order book

One `MatchingEngine` is bound to a single instrument. Bids are ordered highest
price first, asks lowest first, and each price level is a FIFO queue. A
crossing order executes at the resting order's price; any unfilled remainder
rests. Cancel removes one live order and leaves the relative order of the
others unchanged. Accepted order ids are unique for the life of the engine.
See [ADR 0003](docs/decisions/0003-price-time-order-book.md).

Debug builds check book invariants after every mutation. The unit tests check
them after every step, including in Release builds.

## Replay

`replay` feeds `NewOrder` and `Cancel` events into a `MatchingEngine` in
sequence order. Timestamps are a simulated clock and do not affect matching.
The same input produces the same trades and the same `live_orders()` snapshot.
The byte log (`event_log.hpp`) is little-endian with an explicit width for
every field. See [ADR 0004](docs/decisions/0004-deterministic-replay.md).

## Layout

```
include/hft/   public headers (types, order, trade, events, book, matching, replay)
src/           order book, matching engine, replay, simulator executable
tests/unit/    GoogleTest unit tests
docs/          architecture decisions
cmake/         warning and sanitizer helpers
```

## Status

| Milestone | Scope | State |
|---|---|---|
| A — Foundation | build system, domain types, validation tests | done |
| B — Correct order book | price levels, matching, cancellation, invariants | done |
| C — Full simulator | replay done; risk, execution events, strategy, P&L still to do | in progress |
| D — Measurement | metrics, benchmarks, profiling | planned |
| E — Engineering quality | CI, sanitizers, randomized tests, docs, v1.0 | planned |

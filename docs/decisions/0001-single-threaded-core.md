# ADR 0001: Single-threaded, deterministic core

**Status:** Accepted

## Context
The matching rules and state transitions must be established and proven correct
before any performance work. Concurrency introduces races and nondeterminism
that make correctness failures hard to reproduce.

## Decision
The order book, matching engine and risk checks run on a single thread and
process events strictly in sequence-number order. No wall-clock time influences
matching priority.

## Consequences
- The same input event stream always yields the same trades, book state and P&L.
- Throughput is bounded by one core; this is acceptable until profiling shows a
  specific stage (e.g. feed decoding) is the bottleneck. Any later split uses a
  bounded queue with explicit backpressure and is justified by measurements.

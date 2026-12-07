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

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
./build/hft_sim
```

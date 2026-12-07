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

| Option | Default | Meaning |
|---|---|---|
| `HFT_WARNINGS_AS_ERRORS` | `ON` | Strict warning set (`-Wall -Wextra -Wpedantic -Wconversion ...`) is fatal |
| `HFT_ENABLE_SANITIZERS` | `OFF` | AddressSanitizer + UBSan (used by the `asan` preset) |

Sanitizer builds are for correctness checking only; never use them for performance numbers.

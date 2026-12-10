#pragma once

// Explicit little-endian log. Fields are written one integer at a time.
// C++ structs are not dumped, so padding cannot change the bytes.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "hft/event_source.hpp"

namespace hft {

inline constexpr std::uint16_t event_log_version = 1;

enum class LogError : std::uint8_t {
    Ok,
    Truncated,
    BadMagic,
    BadVersion,
    BadHeader,
    BadType,
    BadLength,
    BadSide,
    BadStream,
    TrailingBytes,
};

[[nodiscard]] constexpr const char* to_string(LogError error) noexcept {
    switch (error) {
        case LogError::Ok:
            return "ok";
        case LogError::Truncated:
            return "event log is truncated";
        case LogError::BadMagic:
            return "event log magic is not HFT1";
        case LogError::BadVersion:
            return "unsupported event log version";
        case LogError::BadHeader:
            return "event log header is not version 1";
        case LogError::BadType:
            return "unknown event type";
        case LogError::BadLength:
            return "event record length does not match its type";
        case LogError::BadSide:
            return "event side is not buy or sell";
        case LogError::BadStream:
            return "decoded events are not a valid stream";
        case LogError::TrailingBytes:
            return "event log has trailing bytes";
    }
    return "unknown log error";
}

struct LogDecode {
    LogError error{LogError::Ok};
    std::vector<StampedEvent> events{};
};

[[nodiscard]] std::vector<std::byte> encode_event_log(std::span<const StampedEvent> events);
[[nodiscard]] LogDecode decode_event_log(std::span<const std::byte> bytes);

}  // namespace hft

#pragma once

// Deterministic event input. Matching never reads the wall clock.
// Sequence numbers are 1, 2, 3, ... and timestamps are a simulated clock.

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "hft/events.hpp"
#include "hft/matching_engine.hpp"

namespace hft {

struct StampedEvent {
    Sequence sequence{};
    std::int64_t timestamp_ns{};
    EngineEvent event{};

    friend bool operator==(const StampedEvent&, const StampedEvent&) = default;
};

enum class StreamError : std::uint8_t {
    Ok,
    SequenceNotContiguous,
    NegativeTimestamp,
    TimestampRewind,
};

[[nodiscard]] constexpr const char* to_string(StreamError error) noexcept {
    switch (error) {
        case StreamError::Ok:
            return "ok";
        case StreamError::SequenceNotContiguous:
            return "event sequence must be 1, 2, 3, ...";
        case StreamError::NegativeTimestamp:
            return "event timestamp must be non-negative";
        case StreamError::TimestampRewind:
            return "event timestamps must not go backwards";
    }
    return "unknown stream error";
}

[[nodiscard]] StreamError check_stream(std::span<const StampedEvent> events) noexcept;

// Pulls the next event. End of stream is an empty optional, and further calls
// stay empty.
class EventSource {
public:
    virtual ~EventSource() = default;
    EventSource(const EventSource&) = delete;
    EventSource& operator=(const EventSource&) = delete;
    EventSource(EventSource&&) = delete;
    EventSource& operator=(EventSource&&) = delete;

    [[nodiscard]] virtual std::optional<StampedEvent> next() = 0;

protected:
    EventSource() = default;
};

class MemoryEventSource final : public EventSource {
public:
    // Throws std::invalid_argument if check_stream fails.
    explicit MemoryEventSource(std::vector<StampedEvent> events);

    [[nodiscard]] std::optional<StampedEvent> next() override;

private:
    std::vector<StampedEvent> events_;
    std::size_t index_{0};
};

enum class ReplayStatus : std::uint8_t { Completed, UnexpectedTrade };

[[nodiscard]] constexpr const char* to_string(ReplayStatus status) noexcept {
    switch (status) {
        case ReplayStatus::Completed:
            return "completed";
        case ReplayStatus::UnexpectedTrade:
            return "trade events are outputs and cannot be replayed as commands";
    }
    return "unknown replay status";
}

// A new-order step fills `report`. A cancel step fills `cancel_removed`.
struct ReplayStep {
    Sequence sequence{};
    std::int64_t timestamp_ns{};
    std::optional<ExecutionReport> report{};
    std::optional<bool> cancel_removed{};

    friend bool operator==(const ReplayStep&, const ReplayStep&) = default;
};

struct ReplayResult {
    ReplayStatus status{ReplayStatus::Completed};
    std::vector<ReplayStep> steps{};

    friend bool operator==(const ReplayResult&, const ReplayResult&) = default;
};

// Applies NewOrder and Cancel in stream order. A Trade event stops the replay
// without being applied. Book invariants are checked after every applied event.
[[nodiscard]] ReplayResult replay(MatchingEngine& engine, EventSource& source);

}  // namespace hft

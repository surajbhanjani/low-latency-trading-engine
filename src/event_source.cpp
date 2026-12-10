#include "hft/event_source.hpp"

#include <stdexcept>
#include <utility>
#include <variant>

namespace hft {

StreamError check_stream(std::span<const StampedEvent> events) noexcept {
    Sequence expected = 1;
    std::int64_t previous_time = 0;
    bool have_time = false;
    for (const StampedEvent& event : events) {
        if (event.sequence != expected) {
            return StreamError::SequenceNotContiguous;
        }
        if (event.timestamp_ns < 0) {
            return StreamError::NegativeTimestamp;
        }
        if (have_time && event.timestamp_ns < previous_time) {
            return StreamError::TimestampRewind;
        }
        previous_time = event.timestamp_ns;
        have_time = true;
        ++expected;
    }
    return StreamError::Ok;
}

MemoryEventSource::MemoryEventSource(std::vector<StampedEvent> events) : events_(std::move(events)) {
    if (const StreamError error = check_stream(events_); error != StreamError::Ok) {
        throw std::invalid_argument(to_string(error));
    }
}

std::optional<StampedEvent> MemoryEventSource::next() {
    if (index_ >= events_.size()) {
        return std::nullopt;
    }
    return events_[index_++];
}

ReplayResult replay(MatchingEngine& engine, EventSource& source) {
    ReplayResult result;
    while (const std::optional<StampedEvent> stamped = source.next()) {
        ReplayStep step;
        step.sequence = stamped->sequence;
        step.timestamp_ns = stamped->timestamp_ns;

        if (const auto* order = std::get_if<NewOrderEvent>(&stamped->event)) {
            step.report = engine.submit(order->order);
        } else if (const auto* cancel = std::get_if<CancelOrderEvent>(&stamped->event)) {
            step.cancel_removed = engine.cancel(cancel->id);
        } else {
            result.status = ReplayStatus::UnexpectedTrade;
            return result;
        }

        if (engine.book().invariants() != BookInvariant::Ok) {
            throw std::logic_error(to_string(engine.book().invariants()));
        }
        result.steps.push_back(std::move(step));
    }
    result.status = ReplayStatus::Completed;
    return result;
}

}  // namespace hft

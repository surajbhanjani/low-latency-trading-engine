#include "hft/event_log.hpp"

#include <bit>
#include <limits>
#include <stdexcept>
#include <variant>

namespace hft {
namespace {

constexpr std::uint16_t k_header_bytes = 16;
constexpr std::uint8_t k_new_order = 1;
constexpr std::uint8_t k_cancel = 2;
constexpr std::uint8_t k_trade = 3;
constexpr std::uint32_t k_prefix_bytes = 20;
constexpr std::uint32_t k_order_payload = 40;
constexpr std::uint32_t k_cancel_payload = 8;
constexpr std::uint32_t k_new_order_body = k_prefix_bytes + k_order_payload;
constexpr std::uint32_t k_cancel_body = k_prefix_bytes + k_cancel_payload;
constexpr std::uint32_t k_trade_body = k_prefix_bytes + k_order_payload;

void append_uint(std::vector<std::byte>& out, std::uint64_t value, int width) {
    for (int i = 0; i < width; ++i) {
        const unsigned shift = static_cast<unsigned>(i) * 8u;
        const auto piece = static_cast<unsigned char>((value >> shift) & 0xffu);
        out.push_back(std::byte{piece});
    }
}

void append_i64(std::vector<std::byte>& out, std::int64_t value) {
    append_uint(out, std::bit_cast<std::uint64_t>(value), 8);
}

class Cursor {
public:
    explicit Cursor(std::span<const std::byte> bytes) : bytes_(bytes) {}

    [[nodiscard]] std::size_t offset() const noexcept { return offset_; }
    [[nodiscard]] std::size_t remaining() const noexcept {
        return offset_ > bytes_.size() ? 0 : bytes_.size() - offset_;
    }
    [[nodiscard]] bool empty() const noexcept { return remaining() == 0; }

    [[nodiscard]] bool u8(std::uint8_t& value) { return read_uint(value, 1); }
    [[nodiscard]] bool u16(std::uint16_t& value) { return read_uint(value, 2); }
    [[nodiscard]] bool u32(std::uint32_t& value) { return read_uint(value, 4); }
    [[nodiscard]] bool u64(std::uint64_t& value) { return read_uint(value, 8); }

    [[nodiscard]] bool i64(std::int64_t& value) {
        std::uint64_t bits = 0;
        if (!u64(bits)) {
            return false;
        }
        value = std::bit_cast<std::int64_t>(bits);
        return true;
    }

private:
    template <typename T>
    [[nodiscard]] bool read_uint(T& value, int width) {
        if (remaining() < static_cast<std::size_t>(width)) {
            return false;
        }
        std::uint64_t assembled = 0;
        for (int i = 0; i < width; ++i) {
            const auto piece = static_cast<std::uint64_t>(
                std::to_integer<unsigned char>(bytes_[offset_ + static_cast<std::size_t>(i)]));
            const unsigned shift = static_cast<unsigned>(i) * 8u;
            assembled |= piece << shift;
        }
        offset_ += static_cast<std::size_t>(width);
        value = static_cast<T>(assembled);
        return true;
    }

    std::span<const std::byte> bytes_;
    std::size_t offset_{0};
};

[[nodiscard]] std::optional<Side> decode_side(std::uint8_t raw) {
    if (raw == 0) {
        return Side::Buy;
    }
    if (raw == 1) {
        return Side::Sell;
    }
    return std::nullopt;
}

void append_prefix(std::vector<std::byte>& out, std::uint8_t type, const StampedEvent& event,
                   std::uint32_t body_bytes) {
    append_uint(out, body_bytes, 4);
    append_uint(out, type, 1);
    append_uint(out, 0, 1);
    append_uint(out, 0, 2);
    append_uint(out, event.sequence, 8);
    append_i64(out, event.timestamp_ns);
}

void append_order_payload(std::vector<std::byte>& out, const Order& order) {
    append_uint(out, order.id, 8);
    append_uint(out, order.instrument, 4);
    append_uint(out, static_cast<std::uint8_t>(order.side), 1);
    append_uint(out, 0, 1);
    append_uint(out, 0, 2);
    append_i64(out, order.price);
    append_uint(out, order.quantity, 4);
    append_uint(out, 0, 4);
    append_uint(out, order.sequence, 8);
}

}  // namespace

std::vector<std::byte> encode_event_log(std::span<const StampedEvent> events) {
    if (events.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("event log exceeds uint32 event count");
    }

    std::vector<std::byte> out;
    out.reserve(static_cast<std::size_t>(k_header_bytes) + events.size() * 64u);
    out.push_back(std::byte{'H'});
    out.push_back(std::byte{'F'});
    out.push_back(std::byte{'T'});
    out.push_back(std::byte{'1'});
    append_uint(out, event_log_version, 2);
    append_uint(out, k_header_bytes, 2);
    append_uint(out, static_cast<std::uint32_t>(events.size()), 4);
    append_uint(out, 0, 4);

    for (const StampedEvent& event : events) {
        if (const auto* order = std::get_if<NewOrderEvent>(&event.event)) {
            append_prefix(out, k_new_order, event, k_new_order_body);
            append_order_payload(out, order->order);
        } else if (const auto* cancel = std::get_if<CancelOrderEvent>(&event.event)) {
            append_prefix(out, k_cancel, event, k_cancel_body);
            append_uint(out, cancel->id, 8);
        } else {
            const auto& trade = std::get<TradeEvent>(event.event).trade;
            append_prefix(out, k_trade, event, k_trade_body);
            append_uint(out, trade.maker_order_id, 8);
            append_uint(out, trade.taker_order_id, 8);
            append_i64(out, trade.price);
            append_uint(out, trade.quantity, 4);
            append_uint(out, static_cast<std::uint8_t>(trade.aggressor_side), 1);
            append_uint(out, 0, 1);
            append_uint(out, 0, 2);
            append_uint(out, trade.sequence, 8);
        }
    }
    return out;
}

LogDecode decode_event_log(std::span<const std::byte> bytes) {
    LogDecode result;
    Cursor cursor{bytes};
    std::uint8_t magic[4] = {};
    for (std::uint8_t& byte : magic) {
        if (!cursor.u8(byte)) {
            result.error = LogError::Truncated;
            return result;
        }
    }
    if (magic[0] != static_cast<unsigned char>('H') || magic[1] != static_cast<unsigned char>('F') ||
        magic[2] != static_cast<unsigned char>('T') || magic[3] != static_cast<unsigned char>('1')) {
        result.error = LogError::BadMagic;
        return result;
    }

    std::uint16_t version = 0;
    std::uint16_t header_bytes = 0;
    std::uint32_t event_count = 0;
    std::uint32_t flags = 0;
    if (!cursor.u16(version) || !cursor.u16(header_bytes) || !cursor.u32(event_count) ||
        !cursor.u32(flags)) {
        result.error = LogError::Truncated;
        return result;
    }
    if (version != event_log_version) {
        result.error = LogError::BadVersion;
        return result;
    }
    if (header_bytes != k_header_bytes || flags != 0 || cursor.offset() != k_header_bytes) {
        result.error = LogError::BadHeader;
        return result;
    }

    std::vector<StampedEvent> events;
    for (std::uint32_t index = 0; index < event_count; ++index) {
        std::uint32_t body_bytes = 0;
        if (!cursor.u32(body_bytes)) {
            result.error = LogError::Truncated;
            return result;
        }
        if (cursor.remaining() < body_bytes) {
            result.error = LogError::Truncated;
            return result;
        }
        if (body_bytes < k_prefix_bytes) {
            result.error = LogError::BadLength;
            return result;
        }
        const std::size_t record_end = cursor.offset() + body_bytes;
        std::uint8_t type = 0;
        std::uint8_t reserved8 = 0;
        std::uint16_t reserved16 = 0;
        StampedEvent stamped;
        if (!cursor.u8(type) || !cursor.u8(reserved8) || !cursor.u16(reserved16) ||
            !cursor.u64(stamped.sequence) || !cursor.i64(stamped.timestamp_ns)) {
            result.error = LogError::Truncated;
            return result;
        }
        if (reserved8 != 0 || reserved16 != 0) {
            result.error = LogError::BadHeader;
            return result;
        }

        const std::optional<std::uint32_t> payload_bytes = [&]() -> std::optional<std::uint32_t> {
            if (type == k_new_order || type == k_trade) {
                return k_order_payload;
            }
            if (type == k_cancel) {
                return k_cancel_payload;
            }
            return std::nullopt;
        }();
        if (!payload_bytes.has_value()) {
            result.error = LogError::BadType;
            return result;
        }
        if (body_bytes != k_prefix_bytes + *payload_bytes) {
            result.error = LogError::BadLength;
            return result;
        }
        if (record_end - cursor.offset() != *payload_bytes) {
            result.error = LogError::BadLength;
            return result;
        }

        if (type == k_new_order) {
            Order order;
            std::uint8_t side_raw = 0;
            std::uint8_t pad8 = 0;
            std::uint16_t pad16 = 0;
            std::uint32_t pad32 = 0;
            if (!cursor.u64(order.id) || !cursor.u32(order.instrument) || !cursor.u8(side_raw) ||
                !cursor.u8(pad8) || !cursor.u16(pad16) || !cursor.i64(order.price) ||
                !cursor.u32(order.quantity) || !cursor.u32(pad32) || !cursor.u64(order.sequence)) {
                result.error = LogError::Truncated;
                return result;
            }
            if (pad8 != 0 || pad16 != 0 || pad32 != 0) {
                result.error = LogError::BadHeader;
                return result;
            }
            const std::optional<Side> side = decode_side(side_raw);
            if (!side.has_value()) {
                result.error = LogError::BadSide;
                return result;
            }
            order.side = *side;
            stamped.event = NewOrderEvent{order};
        } else if (type == k_cancel) {
            OrderId id = 0;
            if (!cursor.u64(id)) {
                result.error = LogError::Truncated;
                return result;
            }
            stamped.event = CancelOrderEvent{.id = id};
        } else {
            Trade trade;
            std::uint8_t side_raw = 0;
            std::uint8_t pad8 = 0;
            std::uint16_t pad16 = 0;
            if (!cursor.u64(trade.maker_order_id) || !cursor.u64(trade.taker_order_id) ||
                !cursor.i64(trade.price) || !cursor.u32(trade.quantity) || !cursor.u8(side_raw) ||
                !cursor.u8(pad8) || !cursor.u16(pad16) || !cursor.u64(trade.sequence)) {
                result.error = LogError::Truncated;
                return result;
            }
            if (pad8 != 0 || pad16 != 0) {
                result.error = LogError::BadHeader;
                return result;
            }
            const std::optional<Side> side = decode_side(side_raw);
            if (!side.has_value()) {
                result.error = LogError::BadSide;
                return result;
            }
            trade.aggressor_side = *side;
            stamped.event = TradeEvent{trade};
        }
        if (cursor.offset() != record_end) {
            result.error = LogError::BadLength;
            return result;
        }
        events.push_back(std::move(stamped));
    }

    if (!cursor.empty()) {
        result.error = LogError::TrailingBytes;
        return result;
    }
    if (const StreamError stream = check_stream(events); stream != StreamError::Ok) {
        result.error = LogError::BadStream;
        return result;
    }
    result.events = std::move(events);
    result.error = LogError::Ok;
    return result;
}

}  // namespace hft

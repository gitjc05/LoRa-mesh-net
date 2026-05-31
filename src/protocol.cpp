#include "mesh_comm/protocol.hpp"

#include <stdexcept>

namespace mesh_comm::protocol {
namespace {

// This is a deliberately small protobuf wire codec. It implements only the
// primitive wire types needed by the Meshtastic messages used in this project.
enum class WireType : std::uint8_t {
    varint = 0,
    fixed_64 = 1,
    length_delimited = 2,
    fixed_32 = 5
};

void append_varint(Bytes& output, std::uint64_t value) {
    do {
        auto byte = static_cast<std::uint8_t>(value & 0x7F);
        value >>= 7;
        if (value != 0) {
            byte |= 0x80;
        }
        output.push_back(byte);
    } while (value != 0);
}

void append_key(Bytes& output, std::uint32_t field, WireType type) {
    append_varint(output, (static_cast<std::uint64_t>(field) << 3) |
                              static_cast<std::uint8_t>(type));
}

void append_varint_field(Bytes& output, std::uint32_t field, std::uint64_t value) {
    append_key(output, field, WireType::varint);
    append_varint(output, value);
}

void append_fixed_32_field(Bytes& output, std::uint32_t field, std::uint32_t value) {
    append_key(output, field, WireType::fixed_32);
    for (std::size_t index = 0; index < 4; ++index) {
        output.push_back(static_cast<std::uint8_t>(value >> (index * 8)));
    }
}

void append_bytes_field(Bytes& output, std::uint32_t field, std::span<const std::uint8_t> value) {
    append_key(output, field, WireType::length_delimited);
    append_varint(output, value.size());
    output.insert(output.end(), value.begin(), value.end());
}

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    bool empty() const {
        return position_ >= bytes_.size();
    }

    bool read_key(std::uint32_t& field, WireType& type) {
        std::uint64_t key = 0;
        if (!read_varint(key)) {
            return false;
        }
        field = static_cast<std::uint32_t>(key >> 3);
        type = static_cast<WireType>(key & 0x07);
        return field != 0;
    }

    bool read_varint(std::uint64_t& value) {
        value = 0;
        for (std::size_t shift = 0; shift < 64 && position_ < bytes_.size(); shift += 7) {
            const auto byte = bytes_[position_++];
            value |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
            if ((byte & 0x80) == 0) {
                return true;
            }
        }
        return false;
    }

    bool read_fixed_32(std::uint32_t& value) {
        if (position_ + 4 > bytes_.size()) {
            return false;
        }
        value = 0;
        for (std::size_t index = 0; index < 4; ++index) {
            value |= static_cast<std::uint32_t>(bytes_[position_++]) << (index * 8);
        }
        return true;
    }

    bool read_bytes(std::span<const std::uint8_t>& value) {
        std::uint64_t size = 0;
        if (!read_varint(size) || size > bytes_.size() - position_) {
            return false;
        }
        value = bytes_.subspan(position_, static_cast<std::size_t>(size));
        position_ += static_cast<std::size_t>(size);
        return true;
    }

    bool skip(WireType type) {
        std::uint64_t ignored = 0;
        std::span<const std::uint8_t> ignored_bytes;
        switch (type) {
        case WireType::varint:
            return read_varint(ignored);
        case WireType::fixed_64:
            return advance(8);
        case WireType::length_delimited:
            return read_bytes(ignored_bytes);
        case WireType::fixed_32:
            return advance(4);
        default:
            return false;
        }
    }

private:
    bool advance(std::size_t count) {
        if (count > bytes_.size() - position_) {
            return false;
        }
        position_ += count;
        return true;
    }

    std::span<const std::uint8_t> bytes_;
    std::size_t position_{};
};

Bytes encode_data(std::uint32_t port_num, std::span<const std::uint8_t> payload) {
    Bytes output;
    append_varint_field(output, 1, port_num);
    append_bytes_field(output, 2, payload);
    return output;
}

Bytes encode_mesh_packet(
    std::uint32_t port_num,
    std::span<const std::uint8_t> payload,
    std::uint32_t destination,
    std::uint32_t packet_id,
    std::uint32_t hop_limit,
    std::uint32_t priority,
    std::uint32_t channel_index) {
    Bytes output;
    append_fixed_32_field(output, 2, destination);
    // Protobuf omits scalar defaults. Leaving channel 0 absent matches the
    // official SDK representation while secondary channels are explicit.
    if (channel_index != public_channel_index) {
        append_varint_field(output, 3, channel_index);
    }
    const auto data = encode_data(port_num, payload);
    append_bytes_field(output, 4, data);
    append_fixed_32_field(output, 6, packet_id);
    append_varint_field(output, 9, hop_limit);
    append_varint_field(output, 11, priority);
    return output;
}

bool decode_data(std::span<const std::uint8_t> bytes, ReceivedPacket& packet) {
    Reader reader(bytes);
    while (!reader.empty()) {
        std::uint32_t field = 0;
        WireType type{};
        if (!reader.read_key(field, type)) {
            return false;
        }
        if (field == 1 && type == WireType::varint) {
            std::uint64_t value = 0;
            if (!reader.read_varint(value)) {
                return false;
            }
            packet.port_num = static_cast<std::uint32_t>(value);
        } else if (field == 2 && type == WireType::length_delimited) {
            std::span<const std::uint8_t> payload;
            if (!reader.read_bytes(payload)) {
                return false;
            }
            packet.payload.assign(payload.begin(), payload.end());
        } else {
            // Ignore fields added by newer firmware when their wire type is
            // understood, keeping this intentionally small decoder tolerant.
            if (!reader.skip(type)) {
                return false;
            }
        }
    }
    return true;
}

bool decode_mesh_packet(std::span<const std::uint8_t> bytes, ReceivedPacket& packet) {
    Reader reader(bytes);
    while (!reader.empty()) {
        std::uint32_t field = 0;
        WireType type{};
        if (!reader.read_key(field, type)) {
            return false;
        }

        if ((field == 1 || field == 2 || field == 6) && type == WireType::fixed_32) {
            std::uint32_t value = 0;
            if (!reader.read_fixed_32(value)) {
                return false;
            }
            if (field == 1) {
                packet.from = value;
            } else if (field == 2) {
                packet.to = value;
            } else {
                packet.id = value;
            }
        } else if (field == 3 && type == WireType::varint) {
            std::uint64_t value = 0;
            if (!reader.read_varint(value)) {
                return false;
            }
            packet.channel = static_cast<std::uint32_t>(value);
        } else if (field == 4 && type == WireType::length_delimited) {
            std::span<const std::uint8_t> data;
            if (!reader.read_bytes(data) || !decode_data(data, packet)) {
                return false;
            }
        } else if (!reader.skip(type)) {
            return false;
        }
    }
    return true;
}

}  // namespace

Bytes encode_to_radio_packet(
    std::uint32_t port_num,
    std::span<const std::uint8_t> payload,
    std::uint32_t destination,
    std::uint32_t packet_id,
    std::uint32_t hop_limit,
    std::uint32_t priority,
    std::uint32_t channel_index) {
    if (payload.size() > maximum_data_payload_size) {
        throw std::length_error("Meshtastic application payload exceeds 233 bytes");
    }
    if (packet_id == 0) {
        throw std::invalid_argument("Meshtastic packet ID must be nonzero");
    }
    if (channel_index > maximum_channel_index) {
        throw std::invalid_argument("Meshtastic channel index must be between 0 and 7");
    }

    Bytes output;
    const auto packet = encode_mesh_packet(
        port_num, payload, destination, packet_id, hop_limit, priority, channel_index);
    append_bytes_field(output, 1, packet);
    return output;
}

Bytes encode_want_config(std::uint32_t nonce) {
    Bytes output;
    append_varint_field(output, 3, nonce);
    return output;
}

Bytes encode_heartbeat(std::uint32_t nonce) {
    Bytes heartbeat;
    if (nonce != 0) {
        append_varint_field(heartbeat, 1, nonce);
    }

    Bytes output;
    append_bytes_field(output, 7, heartbeat);
    return output;
}

Bytes encode_disconnect() {
    Bytes output;
    append_varint_field(output, 4, 1);
    return output;
}

Bytes make_serial_frame(std::span<const std::uint8_t> protobuf_payload) {
    if (protobuf_payload.size() > maximum_radio_payload_size) {
        throw std::length_error("Meshtastic serial payload exceeds 512 bytes");
    }

    Bytes output{
        frame_start_1,
        frame_start_2,
        static_cast<std::uint8_t>(protobuf_payload.size() >> 8),
        static_cast<std::uint8_t>(protobuf_payload.size())
    };
    output.insert(output.end(), protobuf_payload.begin(), protobuf_payload.end());
    return output;
}

std::optional<ReceivedPacket> decode_from_radio(
    std::span<const std::uint8_t> protobuf_payload) {
    Reader reader(protobuf_payload);
    while (!reader.empty()) {
        std::uint32_t field = 0;
        WireType type{};
        if (!reader.read_key(field, type)) {
            return std::nullopt;
        }
        if (field == 2 && type == WireType::length_delimited) {
            std::span<const std::uint8_t> packet_bytes;
            ReceivedPacket packet;
            if (!reader.read_bytes(packet_bytes) || !decode_mesh_packet(packet_bytes, packet)) {
                return std::nullopt;
            }
            return packet;
        }
        if (!reader.skip(type)) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

std::optional<std::uint32_t> decode_config_complete_id(
    std::span<const std::uint8_t> protobuf_payload) {
    Reader reader(protobuf_payload);
    while (!reader.empty()) {
        std::uint32_t field = 0;
        WireType type{};
        if (!reader.read_key(field, type)) {
            return std::nullopt;
        }
        if (field == 7 && type == WireType::fixed_32) {
            std::uint32_t config_id = 0;
            if (!reader.read_fixed_32(config_id)) {
                return std::nullopt;
            }
            return config_id;
        }
        if (!reader.skip(type)) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

std::vector<Bytes> SerialFrameDecoder::consume(std::span<const std::uint8_t> bytes) {
    // Device logs and partial reads may be interleaved with API frames. This
    // state machine resynchronizes on the two-byte frame marker.
    std::vector<Bytes> frames;
    for (const auto byte : bytes) {
        switch (state_) {
        case State::wait_start_1:
            if (byte == frame_start_1) {
                state_ = State::wait_start_2;
            }
            break;
        case State::wait_start_2:
            if (byte == frame_start_2) {
                state_ = State::length_high;
            } else if (byte != frame_start_1) {
                reset();
            }
            break;
        case State::length_high:
            expected_size_ = static_cast<std::size_t>(byte) << 8;
            state_ = State::length_low;
            break;
        case State::length_low:
            expected_size_ |= byte;
            payload_.clear();
            if (expected_size_ > maximum_radio_payload_size) {
                reset();
            } else if (expected_size_ == 0) {
                frames.emplace_back();
                reset();
            } else {
                payload_.reserve(expected_size_);
                state_ = State::payload;
            }
            break;
        case State::payload:
            payload_.push_back(byte);
            if (payload_.size() == expected_size_) {
                frames.push_back(payload_);
                reset();
            }
            break;
        }
    }
    return frames;
}

void SerialFrameDecoder::reset() {
    state_ = State::wait_start_1;
    expected_size_ = 0;
    payload_.clear();
}

}  // namespace mesh_comm::protocol

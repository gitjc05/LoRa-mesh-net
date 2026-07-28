#include "mesh_comm/geolocation.hpp"

#include <bit>

namespace mesh_comm {
namespace {

void write_float_le(std::span<std::uint8_t, 4> output, float value) {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (std::size_t index = 0; index < output.size(); ++index) {
        output[index] = static_cast<std::uint8_t>(bits >> (index * 8));
    }
}

float read_float_le(std::span<const std::uint8_t, 4> input) {
    std::uint32_t bits = 0;
    for (std::size_t index = 0; index < input.size(); ++index) {
        bits |= static_cast<std::uint32_t>(input[index]) << (index * 8);
    }
    return std::bit_cast<float>(bits);
}

}  // namespace

std::array<std::uint8_t, geolocation_payload_size> encode_geolocation(
    const GeolocationMessage& message) {
    // Value initialization intentionally leaves ICD bytes 11 and 12 at zero.
    std::array<std::uint8_t, geolocation_payload_size> payload{};
    payload[0] = message.track_id;
    payload[1] = message.type;
    payload[2] = static_cast<std::uint8_t>(message.prediction_code & 0x7F);
    if (message.tak_forward) {
        payload[2] |= 0x80;
    }
    write_float_le(std::span<std::uint8_t, 4>{payload.data() + 3, 4}, message.longitude);
    write_float_le(std::span<std::uint8_t, 4>{payload.data() + 7, 4}, message.latitude);
    write_float_le(std::span<std::uint8_t, 4>{payload.data() + 13, 4}, message.hae);
    return payload;
}

std::optional<GeolocationMessage> decode_geolocation(
    std::span<const std::uint8_t> payload) {
    if (payload.size() != geolocation_payload_size) {
        return std::nullopt;
    }

    return GeolocationMessage{
        payload[0],
        payload[1],
        (payload[2] & 0x80) != 0,
        static_cast<std::uint8_t>(payload[2] & 0x7F),
        read_float_le(std::span<const std::uint8_t, 4>{payload.data() + 3, 4}),
        read_float_le(std::span<const std::uint8_t, 4>{payload.data() + 7, 4}),
        read_float_le(std::span<const std::uint8_t, 4>{payload.data() + 13, 4})
    };
}

}  // namespace mesh_comm
